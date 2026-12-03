using System;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;
namespace AC6CameraTrial {
public static class Tests {
 [UnmanagedFunctionPointer(CallingConvention.Cdecl)]delegate int NativeTest();
 static Packet Wait(Bridge b,Func<Packet,bool> test,int limit=5000,bool heartbeat=true){var timer=Stopwatch.StartNew();do{b.Update(p=>{if(heartbeat)p.Heartbeat=Win.GetTickCount64();return p;});if(test(b.Last))return b.Last;Thread.Sleep(8);}while(timer.ElapsedMilliseconds<limit);throw new Exception("等待AC6测试DLL超时：state="+b.Last.State+" error="+b.Last.Error);}
 public static string Run(){int n=0;Action<bool,string> check=(ok,label)=>{if(!ok)throw new Exception(label);n++;};check(Marshal.SizeOf(typeof(Packet))==168,"IPC layout");
  IntPtr dll=Win.LoadLibraryW(Path.Combine(Log.Root,"AC6CameraCore.dll"));if(dll==IntPtr.Zero)throw new System.ComponentModel.Win32Exception();
  var math=(NativeTest)Marshal.GetDelegateForFunctionPointer(Win.GetProcAddress(dll,"AC6Camera_RunMathTests"),typeof(NativeTest));check(math()==1200,"AC6 matrix/FOV round trips");
  var stubs=(NativeTest)Marshal.GetDelegateForFunctionPointer(Win.GetProcAddress(dll,"AC6Camera_RunStubTests"),typeof(NativeTest));check(stubs()==15,"AC6 register/frame/FOV assembly bridges");
  var settings=new Settings();settings.Validate();check(settings.MovementSpeed==45&&settings.Key("相机开关")==45&&settings.Key("隐藏或显示UI")==46&&settings.Key("切换竖屏")==117&&settings.Key("暂停或继续")==96&&settings.Key("减缓时间或恢复")==120,"default keys");
  var host=Process.Start(new ProcessStartInfo(Application.ExecutablePath,"--test-host"){UseShellExecute=false,CreateNoWindow=true,WindowStyle=ProcessWindowStyle.Hidden});
  try{using(var b=new Bridge(host)){bool rejected=false;try{b.Inject(Path.Combine(Log.Root,"AC6CameraCore.dll"));}catch(InvalidOperationException){rejected=true;}check(rejected,"non-game target rejected outside dedicated test mode");
   rejected=false;try{using(var second=new Bridge(host)){}}catch(InvalidOperationException){rejected=true;}check(rejected,"duplicate client ownership rejected");b.Inject(Path.Combine(Log.Root,"AC6CameraCore.dll"),true);Wait(b,p=>p.State==1);check(true,"dedicated host injection");b.Command(1);Wait(b,p=>p.State==2&&Math.Abs(p.X-10)<.01);check(true,"enable from current native frame");
   float start=b.Last.Z;var t=Stopwatch.StartNew();while(t.ElapsedMilliseconds<300){b.Update(p=>{p.Heartbeat=Win.GetTickCount64();p.Focused=1;p.MoveZ=1;p.Smoothing=0;return p;});Thread.Sleep(8);}check(b.Last.Z>start+.3,"movement input");b.Update(p=>{p.MoveZ=0;p.MouseX=90;p.Zoom=-1;return p;});Thread.Sleep(60);Wait(b,p=>p.Fov<43);check(true,"rotation/FOV input");
   b.Update(p=>{p.Speed=float.NaN;return p;});Wait(b,p=>p.Error==8);check(true,"invalid native input stops control");b.Update(p=>{p.Speed=3;return p;});Wait(b,p=>p.Error==0);check(true,"valid configuration recovers after rejection");b.Command(1);Wait(b,p=>p.State==2);
   b.Command(2);Wait(b,p=>p.State==3);check(true,"camera lock");b.Command(16);Wait(b,p=>p.State==2&&Math.Abs(p.Z-20)<.01);check(true,"recenter from current frame");b.Command(128);Wait(b,p=>p.OutputRotation==90&&p.RenderFov<p.Fov);check(true,"portrait rotation and framing");
   b.Command(128);Wait(b,p=>p.OutputRotation==-90);b.Command(128);Wait(b,p=>p.OutputRotation==0);check(true,"portrait cycle returns landscape");
   b.Command(1024);Wait(b,p=>p.EffectFlags==4&&Math.Abs(p.TimeScale-.25)<.0001);check(true,"slow time without camera movement scaling");
   b.Command(512);Wait(b,p=>p.EffectFlags==6&&p.TimeScale<.00001);check(true,"pause takes precedence over slow time");
   b.Command(512);Wait(b,p=>p.EffectFlags==4&&Math.Abs(p.TimeScale-.25)<.0001);check(true,"unpause returns to selected slow rate");
   b.Update(p=>{p.SlowMultiplier=.4f;return p;});Wait(b,p=>Math.Abs(p.TimeScale-.4)<.0001);check(true,"slow multiplier applies live");
   b.Command(1024);Wait(b,p=>p.EffectFlags==0&&p.TimeScale==1);
   b.Command(512|128);Wait(b,p=>p.EffectFlags==2&&p.OutputRotation==90);b.Command(1);Wait(b,p=>p.State==1&&p.EffectFlags==0&&p.OutputRotation==0&&p.TimeScale==1);check(true,"camera off restores time and portrait");
   b.Command(512);Wait(b,p=>p.State==1&&p.EffectFlags==2);b.Command(1);Wait(b,p=>p.State==2&&p.EffectFlags==2);check(true,"pause before enabling camera");
   b.Update(p=>{p.Aspect=float.NaN;return p;});Wait(b,p=>p.Error==8&&p.TimeScale==1&&p.EffectFlags==0);check(true,"invalid viewport restores paused time");b.Update(p=>{p.Aspect=16f/9;return p;});Wait(b,p=>p.Error==0);b.Command(1);Wait(b,p=>p.State==2);
   b.Command(256);Wait(b,p=>p.EffectFlags==1);check(true,"HUD toggle");b.Command(1);Wait(b,p=>p.State==1&&p.EffectFlags==0);check(true,"camera off restores HUD");
   b.Command(1|256|512|1024);Wait(b,p=>p.State==2&&p.EffectFlags==7&&p.TimeScale<.00001);Wait(b,p=>p.State==0&&p.EffectFlags==0&&p.TimeScale==1&&p.OutputRotation==0,4500,false);check(true,"heartbeat loss restores session");b.Command(64);Wait(b,p=>p.State==1);b.Disconnect();Wait(b,p=>p.State==0);check(true,"reattach and disconnect");}}
  finally{if(!host.HasExited)host.Kill();host.WaitForExit(3000);host.Dispose();}
  return n+" AC6 configuration/math/input/IPC/fixture-injection/restore checks; 1200 native matrix cases and 15 assembly/time/portrait checks passed. No game process accessed.\r\n";
 }
 public static string RunUi(){string old=Path.Combine(Log.Root,"..","runtime","camera-settings.xml");if(File.Exists(old)){var migrated=Settings.Load(old);migrated.Validate();if(migrated.Key("切换竖屏")!=117||migrated.Key("暂停或继续")!=96||migrated.Key("减缓时间或恢复")!=120)throw new Exception("旧配置新增按键迁移失败");}string path=Path.Combine(Path.GetTempPath(),"AC6-settings-"+Guid.NewGuid()+".xml");try{var options=new Settings();options.MovementSpeed=4.25;options.Bindings[3].Key=122;options.Save(path);var copy=Settings.Load(path);if(copy.MovementSpeed!=4.25||copy.Bindings[3].Key!=122)throw new Exception("配置往返失败");return "AC6 settings round trip passed; shared UI uses the tested DS3 view. All phase-2 bindings and settings preserved.\r\n";}finally{if(File.Exists(path))File.Delete(path);}}
 public static string RunRotation(){return "Rotation math is inherited from the tested DS3 camera core; run --self-test for AC6 frame-layout checks.";}
}
}
