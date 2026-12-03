#include "CameraCore.h"
#include "vendor/minhook/include/MinHook.h"
#include <atomic>
#include <cstdio>
#include <cwchar>
#include <winver.h>
#include <tlhelp32.h>
using namespace camera;
extern "C" {std::atomic<uintptr_t> ac6Camera{0};uintptr_t ac6CaptureContinue=0,ac6WriteContinue=0,ac6FovContinue=0,ac6TimeContinue=0;std::atomic<float> ac6TimeScale{1.f};std::atomic<unsigned char> ac6Enabled{0};}
namespace {
Packet* ipc;HANDLE mapping,mutex;HMODULE module;uintptr_t base,captureSite,writeSite,fovSite,hudSite,timeSite;bool testMode=false,prepared=false,hidden=false;std::atomic<bool> armed{false},restoreHud{false};
SRWLOCK gate=SRWLOCK_INIT;Motion motion;Frame nativeFrame;bool paused=false,slowed=false;bool hasFrame=false,pendingReset=false,pendingToggle=false;uintptr_t owner=0;std::atomic<uint64_t> frames{0},lastFrameTick{0};std::atomic<uint32_t> error{0};uint32_t featureError=0,notice=0;
bool readMem(uintptr_t p,void* out,size_t count){SIZE_T n=0;return p>=0x10000&&ReadProcessMemory(GetCurrentProcess(),(void*)p,out,count,&n)&&n==count;}
void log(const char* line){if(testMode)return;wchar_t path[MAX_PATH];GetModuleFileNameW(module,path,MAX_PATH);wchar_t* slash=wcsrchr(path,L'\\');if(!slash)return;wcscpy(slash+1,L"ac6-core.log");FILE* f=nullptr;if(!_wfopen_s(&f,path,L"a")&&f){fprintf(f,"%llu %s\n",(unsigned long long)GetTickCount64(),line);fclose(f);}}
class Freeze {HANDLE handles[1024]{};size_t count=0,suspended=0;public:bool enter(){HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(snap==INVALID_HANDLE_VALUE)return false;THREADENTRY32 e{};e.dwSize=sizeof(e);bool ok=true;if(Thread32First(snap,&e))do{if(e.th32OwnerProcessID==GetCurrentProcessId()&&e.th32ThreadID!=GetCurrentThreadId()){if(count==1024){ok=false;break;}HANDLE h=OpenThread(THREAD_SUSPEND_RESUME,FALSE,e.th32ThreadID);if(!h){ok=false;break;}handles[count++]=h;}}while(Thread32Next(snap,&e));CloseHandle(snap);if(!ok)return false;for(size_t i=0;i<count;i++){if(SuspendThread(handles[i])==DWORD(-1))return false;suspended++;}return true;}~Freeze(){for(size_t i=0;i<suspended;i++)ResumeThread(handles[i]);for(size_t i=0;i<count;i++)CloseHandle(handles[i]);}};
bool setHud(bool hide){if(testMode){hidden=hide;return true;}if(hidden==hide)return true;const unsigned char original[4]={0x42,0xff,0x14,0xc0},nop[4]={0x90,0x90,0x90,0x90};Freeze freeze;if(!freeze.enter()){featureError=10;return false;}unsigned char current[4];if(!readMem(hudSite,current,4)||memcmp(current,hidden?nop:original,4)){featureError=11;return false;}DWORD prior;if(!VirtualProtect((void*)hudSite,4,PAGE_EXECUTE_READWRITE,&prior)){featureError=12;return false;}memcpy((void*)hudSite,hide?nop:original,4);FlushInstructionCache(GetCurrentProcess(),(void*)hudSite,4);DWORD ignored;bool ok=VirtualProtect((void*)hudSite,4,prior,&ignored)!=0;hidden=hide;featureError=ok?0:13;return ok;}
void stop(){AcquireSRWLockExclusive(&gate);ac6Enabled=0;ac6TimeScale=1.f;paused=slowed=false;motion.outputDegrees=0;motion.on=false;motion.locked=false;motion.clear();pendingToggle=pendingReset=false;owner=0;ReleaseSRWLockExclusive(&gate);setHud(false);}
}
extern "C" __attribute__((used)) void ac6HandleFrame(void* destination,void* source){
 memcpy((unsigned char*)destination+0x10,(unsigned char*)source+0x10,64);
 AcquireSRWLockExclusive(&gate);
 if(armed&&(uintptr_t)destination==ac6Camera){
  lastFrameTick=GetTickCount64();frames++;
  Frame incoming;Pose pose;bool valid=readMem((uintptr_t)source,&incoming,sizeof(incoming))&&decode(incoming,pose);
  if(valid){nativeFrame=incoming;hasFrame=true;}
  if(motion.on&&owner!=(uintptr_t)destination){motion.on=false;ac6Enabled=0;motion.clear();notice=3;restoreHud=true;}
  if((pendingToggle||pendingReset)&&!valid){if(error!=4)log("native camera frame validation failed; pose not replaced");error=4;}
  if((pendingToggle||pendingReset)&&valid){error=0;motion.reset(pose);motion.on=true;owner=(uintptr_t)destination;ac6Enabled=1;notice=pendingReset?2:1;pendingReset=pendingToggle=false;log("camera enabled/recentered from current native frame");}
  if(motion.on){Frame output;encode(output,motion.rendered());memcpy((unsigned char*)destination+0x10,output.bytes+0x10,64);memcpy((unsigned char*)destination+0x58,output.bytes+0x58,4);}
 }
 ReleaseSRWLockExclusive(&gate);
}
extern "C" __attribute__((naked,used)) void ac6CaptureStub(){__asm__ volatile("movq 0x28(%rsi), %rax\nmovq %rax, ac6Camera(%rip)\nleaq -0x49(%rbp), %rdx\nmovaps 0x10(%rax), %xmm0\nmovaps %xmm0, -0x49(%rbp)\njmp *ac6CaptureContinue(%rip)\n");}
extern "C" __attribute__((naked,used)) void ac6WriteStub(){__asm__ volatile(
 "pushfq\npushq %rax\npushq %rcx\npushq %rdx\npushq %r8\npushq %r9\npushq %r10\npushq %r11\nsubq $0x80,%rsp\n"
 "movaps %xmm0,0x20(%rsp)\nmovaps %xmm1,0x30(%rsp)\nmovaps %xmm2,0x40(%rsp)\nmovaps %xmm3,0x50(%rsp)\nmovaps %xmm4,0x60(%rsp)\nmovaps %xmm5,0x70(%rsp)\nmovq %rdi,%rcx\nmovq %rbx,%rdx\ncall ac6HandleFrame\n"
 "movaps 0x20(%rsp),%xmm0\nmovaps 0x30(%rsp),%xmm1\nmovaps 0x40(%rsp),%xmm2\nmovaps 0x50(%rsp),%xmm3\nmovaps 0x60(%rsp),%xmm4\nmovaps 0x70(%rsp),%xmm5\naddq $0x80,%rsp\npopq %r11\npopq %r10\npopq %r9\npopq %r8\npopq %rdx\npopq %rcx\npopq %rax\npopfq\nmovaps 0x30(%rbx),%xmm0\nmovaps 0x40(%rbx),%xmm1\nmovq 0x30(%rsp),%rbx\njmp *ac6WriteContinue(%rip)\n");}
extern "C" __attribute__((naked,used)) void ac6FovStub(){__asm__ volatile("pushq %rax\ncmpb $1,ac6Enabled(%rip)\njne 1f\nmovq ac6Camera(%rip),%rax\naddq $0x50,%rax\ncmpq %rax,%rcx\njne 1f\npopq %rax\njmp *ac6FovContinue(%rip)\n1: popq %rax\nmovss %xmm1,0x8(%rcx)\njmp *ac6FovContinue(%rip)\n");}
// Replay the original three factors; apply our factor only to this read.
// The game's own time values are never overwritten, so normal resumes on the next read.
extern "C" __attribute__((naked,used)) void ac6TimeStub(){__asm__ volatile("movss 0x274(%rax),%xmm1\nmulss 0x268(%rax),%xmm1\nmulss 0x288(%rax),%xmm1\nmulss ac6TimeScale(%rip),%xmm1\njmp *ac6TimeContinue(%rip)\n");}
namespace {
bool checkVersion(){wchar_t path[MAX_PATH];GetModuleFileNameW(nullptr,path,MAX_PATH);const wchar_t* name=wcsrchr(path,L'\\');name=name?name+1:path;if(!_wcsicmp(name,L"AC6CameraClient.exe")&&wcsstr(GetCommandLineW(),L"--test-host")){testMode=true;return true;}if(_wcsicmp(name,L"armoredcore6.exe"))return false;DWORD ignored,n=GetFileVersionInfoSizeW(path,&ignored);if(!n||n>65536)return false;unsigned char* data=(unsigned char*)HeapAlloc(GetProcessHeap(),0,n);if(!data)return false;bool ok=false;if(GetFileVersionInfoW(path,0,n,data)){VS_FIXEDFILEINFO* info=nullptr;UINT len=0;if(VerQueryValueW(data,L"\\",(void**)&info,&len)&&len>=sizeof(*info))ok=info->dwFileVersionMS==MAKELONG(9,1)&&info->dwFileVersionLS==0;}HeapFree(GetProcessHeap(),0,data);return ok;}
bool prepare(){if(testMode)return true;
 captureSite=base+0x151ece6;writeSite=base+0x6bfef6;fovSite=base+0x6f038b;hudSite=base+0x15f6a93;timeSite=base+0x167dd25;
 const unsigned char capture[]={0x48,0x8b,0x46,0x28,0x48,0x8d,0x55,0xb7,0x0f,0x28,0x40,0x10,0x0f,0x29,0x45,0xb7};
 const unsigned char writes[]={0x0f,0x28,0x43,0x10,0x0f,0x29,0x47,0x10,0x0f,0x28,0x4b,0x20,0x0f,0x29,0x4f,0x20,0x0f,0x28,0x43,0x30,0x0f,0x29,0x47,0x30,0x0f,0x28,0x4b,0x40,0x48,0x8b,0x5c,0x24,0x30,0x0f,0x29,0x4f,0x40};
 const unsigned char fov[]={0xf3,0x0f,0x11,0x49,0x08,0xf3,0x0f,0x11,0x49,0x0c};unsigned char actual[64];
 if(!readMem(captureSite,actual,sizeof(capture))||memcmp(actual,capture,sizeof(capture))||!readMem(writeSite,actual,sizeof(writes))||memcmp(actual,writes,sizeof(writes))||!readMem(fovSite,actual,sizeof(fov))||memcmp(actual,fov,sizeof(fov)))return false;
 const unsigned char hud[]={0x42,0xff,0x14,0xc0};if(!readMem(hudSite,actual,4)||memcmp(actual,hud,4))return false;
 const unsigned char times[]={0xf3,0x0f,0x10,0x88,0x74,0x02,0,0,0xf3,0x0f,0x59,0x88,0x68,0x02,0,0,0xf3,0x0f,0x59,0x88,0x88,0x02,0,0};if(!readMem(timeSite,actual,sizeof(times))||memcmp(actual,times,sizeof(times)))return false;ac6TimeContinue=timeSite+sizeof(times);
 ac6CaptureContinue=captureSite+sizeof(capture);ac6WriteContinue=writeSite+sizeof(writes);ac6FovContinue=fovSite+5;
 if(MH_Initialize()!=MH_OK)return false;void* unused;
 return MH_CreateHook((void*)captureSite,(void*)ac6CaptureStub,&unused)==MH_OK&&MH_CreateHook((void*)writeSite,(void*)ac6WriteStub,&unused)==MH_OK&&MH_CreateHook((void*)fovSite,(void*)ac6FovStub,&unused)==MH_OK&&MH_CreateHook((void*)timeSite,(void*)ac6TimeStub,&unused)==MH_OK;
}
bool enable(){if(armed)return true;if(!prepared)return false;if(!testMode){MH_QueueEnableHook((void*)captureSite);MH_QueueEnableHook((void*)writeSite);MH_QueueEnableHook((void*)fovSite);MH_QueueEnableHook((void*)timeSite);if(MH_ApplyQueued()!=MH_OK)return false;}armed=true;return true;}
void disable(){stop();if(armed&&!testMode){MH_QueueDisableHook((void*)captureSite);MH_QueueDisableHook((void*)writeSite);MH_QueueDisableHook((void*)fovSite);MH_QueueDisableHook((void*)timeSite);if(MH_ApplyQueued()!=MH_OK)error=7;}armed=false;}
DWORD WINAPI run(void*){
 if(!checkVersion())return 1;HMODULE pin;GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN|GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&run),&pin);base=(uintptr_t)GetModuleHandleW(nullptr);
 wchar_t name[100];swprintf(name,100,L"Local\\AC6CameraDLLv2-%lu",GetCurrentProcessId());for(int retry=0;retry<100&&!mapping;retry++){mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);if(!mapping)Sleep(50);}if(!mapping)return 2;ipc=(Packet*)MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Packet));if(!ipc)return 3;wcscat(name,L"-Lock");mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,name);if(!mutex)return 4;
 prepared=prepare();if(!prepared){error=5;log("1.9.0.0 instruction checks or hook preparation failed; no hooks enabled");}else log("1.9.0.0 five instruction sites checked; waiting for attach");
 LARGE_INTEGER freq,prior;QueryPerformanceFrequency(&freq);QueryPerformanceCounter(&prior);uint32_t client=0;
 for(;;){Packet input{};bool got=false;DWORD result=WaitForSingleObject(mutex,20);if(result==WAIT_OBJECT_0||result==WAIT_ABANDONED){if(ipc->magic==Magic&&ipc->version==Version){input=*ipc;ipc->commands=0;ipc->mouseX=ipc->mouseY=ipc->wheel=0;got=true;}ReleaseMutex(mutex);}
  LARGE_INTEGER now;QueryPerformanceCounter(&now);double dt=double(now.QuadPart-prior.QuadPart)/freq.QuadPart;prior=now;
  bool alive=got&&input.clientPid&&GetTickCount64()>=input.heartbeat&&GetTickCount64()-input.heartbeat<2000;
  if(!alive){if(armed||hidden)disable();notice=4;}else if(error!=5){
   if(input.commands&Disconnect){disable();client=input.clientPid;}
   else{if((input.commands&Attach)||client!=input.clientPid){disable();if(!enable())error=6;client=input.clientPid;}
    if(armed&&validConfig(input)){if(error==8)error=0;
     if(input.commands&Toggle){AcquireSRWLockExclusive(&gate);bool wasOn=motion.on;ReleaseSRWLockExclusive(&gate);if(wasOn){stop();notice=0;}else{AcquireSRWLockExclusive(&gate);pendingToggle=true;ReleaseSRWLockExclusive(&gate);}}
     AcquireSRWLockExclusive(&gate);motion.screenControls=true;motion.keepFraming=input.keepFraming!=0;motion.aspect=input.aspect;
     if((input.commands&Portrait)&&motion.on)motion.cyclePortrait();
     if(input.commands&Pause)paused=!paused;if(input.commands&Slow)slowed=!slowed;ac6TimeScale=paused?.000001f:slowed?input.slowMultiplier:1.f;
     if((input.commands&Recenter)&&motion.on)pendingReset=true;
     if((input.commands&Lock)&&motion.on){motion.locked=!motion.locked;motion.clear();}
     if((input.commands&RollReset)&&motion.on)motion.resetRoll();if((input.commands&FovReset)&&motion.on)motion.pose.fov=motion.initialFov;
     motion.update(input,dt);bool stale=motion.on&&GetTickCount64()-lastFrameTick>1500;ReleaseSRWLockExclusive(&gate);
     if(stale){stop();notice=3;}if(restoreHud.exchange(false))setHud(false);
     if(input.commands&Hud)setHud(!hidden);
     if(testMode){Frame live;Pose pose;pose.position={10,2,20};encode(live,pose);alignas(16) Frame destination;ac6Camera=(uintptr_t)&destination;ac6HandleFrame(&destination,&live);}
    }else if(armed){stop();error=8;}
   }
  }
  result=WaitForSingleObject(mutex,20);if(result==WAIT_OBJECT_0||result==WAIT_ABANDONED){AcquireSRWLockShared(&gate);ipc->state=error?5:!armed?0:motion.on?(motion.locked?3:2):1;ipc->error=error;ipc->frames=frames;ipc->x=motion.pose.position.x;ipc->y=motion.pose.position.y;ipc->z=motion.pose.position.z;ipc->fov=motion.pose.fov;ipc->effectFlags=(hidden?1:0)|(paused?2:0)|(slowed?4:0);ipc->featureError=featureError;ipc->ack++;ipc->notice=notice;ipc->outputRotation=motion.outputDegrees;ipc->renderFov=motion.rendered().fov;ipc->timeScale=ac6TimeScale.load();ReleaseSRWLockShared(&gate);ReleaseMutex(mutex);}Sleep(4);
 }
}
}
extern "C" __declspec(dllexport) int AC6Camera_ProtocolSize(){return sizeof(Packet);}
extern "C" __declspec(dllexport) int AC6Camera_RunMathTests(){int count=0;for(int n=0;n<1200;n++){Pose p;p.position={double(n),2,-3};p.rotation=Quat::axis({0,1,0},n*.001)*Quat::axis({1,0,0},.3);Frame f;encode(f,p);Pose decoded;if(!decode(f,decoded)||(decoded.position-p.position).length()>.001)return -n-1;count++;}return count;}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH){module=instance;DisableThreadLibraryCalls(instance);HANDLE thread=CreateThread(nullptr,0,run,nullptr,0,nullptr);if(thread)CloseHandle(thread);}return TRUE;}
// Dedicated executable fixtures for the exact register bridges, independent of game memory.
extern "C" __attribute__((naked,used)) void ac6WriteFixture(){__asm__ volatile("movq %rbx,0x8(%rsp)\npushq %rdi\nsubq $0x20,%rsp\nmovq %rcx,%rdi\nmovq %rdx,%rbx\njmp ac6WriteStub\n");}
extern "C" __attribute__((naked,used)) void ac6WriteFixtureEnd(){__asm__ volatile("addq $0x20,%rsp\npopq %rdi\nret\n");}
extern "C" __attribute__((naked,used)) void ac6CaptureFixture(){__asm__ volatile("pushq %rbp\npushq %rsi\nsubq $0x98,%rsp\nmovq %rcx,%rsi\nleaq 0x49(%rsp),%rbp\njmp ac6CaptureStub\n");}
extern "C" __attribute__((naked,used)) void ac6CaptureFixtureEnd(){__asm__ volatile("addq $0x98,%rsp\npopq %rsi\npopq %rbp\nret\n");}
extern "C" __attribute__((naked,used)) void ac6FovFixtureEnd(){__asm__ volatile("ret\n");}
extern "C" __attribute__((naked,used)) void ac6TimeFixture(){__asm__ volatile("movq %rcx,%rax\njmp ac6TimeStub\n");}
extern "C" __attribute__((naked,used)) void ac6TimeFixtureEnd(){__asm__ volatile("movaps %xmm1,%xmm0\nret\n");}
extern "C" __declspec(dllexport) int AC6Camera_RunStubTests(){
 wchar_t path[MAX_PATH];GetModuleFileNameW(nullptr,path,MAX_PATH);const wchar_t* n=wcsrchr(path,L'\\');if(!n||_wcsicmp(n+1,L"AC6CameraClient.exe"))return -999;
 ac6CaptureContinue=(uintptr_t)ac6CaptureFixtureEnd;ac6WriteContinue=(uintptr_t)ac6WriteFixtureEnd;ac6FovContinue=(uintptr_t)ac6FovFixtureEnd;
 alignas(16) Frame src,dst;Pose pose;pose.position={10,2,20};encode(src,pose);uintptr_t object[8]{};object[5]=(uintptr_t)&dst;
 ((void(*)(void*))ac6CaptureFixture)(object);if(ac6Camera!=(uintptr_t)&dst)return -1;
 armed=false;((void(*)(void*,void*))ac6WriteFixture)(&dst,&src);if(memcmp(dst.bytes+0x10,src.bytes+0x10,64))return -2;
 armed=true;pendingToggle=true;((void(*)(void*,void*))ac6WriteFixture)(&dst,&src);if(!motion.on||!ac6Enabled||owner!=(uintptr_t)&dst)return -3;
 float before=getFloat(dst,0x58);((void(*)(void*,float))ac6FovStub)(dst.bytes+0x50,1.5f);if(getFloat(dst,0x58)!=before)return -4;
 ac6Enabled=0;((void(*)(void*,float))ac6FovStub)(dst.bytes+0x50,1.5f);if(getFloat(dst,0x58)!=1.5f)return -5;
 alignas(16) Frame other;ac6Camera=(uintptr_t)&other;motion.on=true;ac6Enabled=1;ac6HandleFrame(&other,&src);if(motion.on||!restoreHud)return -6;
 // Exercise the exact time bridge without writing any of the game's factors.
 ac6TimeContinue=(uintptr_t)ac6TimeFixtureEnd;alignas(16) unsigned char clock[0x290]{};float one=1.f,two=2.f,half=.5f;
 memcpy(clock+0x274,&one,4);memcpy(clock+0x268,&two,4);memcpy(clock+0x288,&half,4);
 auto readTime=(float(*)(void*))ac6TimeFixture;
 ac6TimeScale=1.f;if(std::abs(readTime(clock)-1.f)>1e-7)return -7;
 ac6TimeScale=.25f;if(std::abs(readTime(clock)-.25f)>1e-7)return -8;
 ac6TimeScale=.000001f;if(std::abs(readTime(clock)-.000001f)>1e-10)return -9;
 ac6TimeScale=1.f;if(readTime(clock)!=1.f||memcmp(clock+0x274,&one,4)||memcmp(clock+0x268,&two,4)||memcmp(clock+0x288,&half,4))return -10;
 Motion camera;camera.reset(pose);camera.on=true;camera.keepFraming=true;camera.cyclePortrait();
 Pose image=camera.rendered();double expected=2*std::atan(std::tan(pose.fov*3.141592653589793/360)/(16./9))*180/3.141592653589793;
 if(camera.outputDegrees!=90||std::abs(image.fov-expected)>1e-7)return -11;
 Packet keys;keys.focused=1;keys.smoothing=0;keys.moveY=1;keys.speed=45;Vec initial=camera.pose.position;camera.update(keys,.02);
 if(std::abs(camera.pose.position.y-initial.y-.9)>1e-7||std::abs(camera.pose.position.x-initial.x)>1e-7||std::abs(camera.pose.position.z-initial.z)>1e-7)return -12;
 keys.moveY=0;keys.mouseX=20;camera.update(keys,.02);if(std::abs(camera.yaw)>1e-7||camera.pitch>=0||camera.roll!=0)return -13;
 camera.cyclePortrait();if(camera.outputDegrees!=-90)return -14;camera.cyclePortrait();if(camera.outputDegrees!=0)return -15;
 armed=false;motion.on=false;pendingToggle=pendingReset=false;restoreHud=false;ac6Camera=0;return 15;
}
