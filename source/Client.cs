using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;
namespace AC6CameraTrial {
public static class Log {static readonly object gate=new object();public static string Root=AppDomain.CurrentDomain.BaseDirectory;public static void Write(string text){lock(gate){try{Directory.CreateDirectory(Path.Combine(Root,"data"));File.AppendAllText(Path.Combine(Root,"data","client.log"),DateTime.Now.ToString("s")+" "+text+Environment.NewLine);}catch{}}}}
public class ClientForm:PreviewForm {
 Bridge bridge;InputCapture input;System.Windows.Forms.Timer tick=new System.Windows.Forms.Timer();bool busy;DateTime nextLog;int? desiredDirection;
 string config=Path.Combine(Log.Root,"camera-settings.xml");
 public ClientForm():this(true){}
 public ClientForm(bool captureInput){
  input=new InputCapture(captureInput){GameFocused=()=>bridge!=null&&Native.Foreground(bridge.Game.Id),CameraEnabled=()=>bridge!=null&&(bridge.Last.State==2||bridge.Last.State==3),CameraUnlocked=()=>bridge==null||bridge.Last.State!=3,Hotkey=Hotkey};ApplyKeys();
  if(!string.IsNullOrEmpty(loadError))SetStatus(loadError);else if(!string.IsNullOrEmpty(settings.UpgradeNote))SetStatus(settings.UpgradeNote);
  tick.Interval=8;tick.Tick+=(s,e)=>Poll();tick.Start();
  FormClosing+=(s,e)=>{tick.Stop();try{if(bridge!=null)bridge.Dispose();}finally{input.Dispose();tick.Dispose();}};
 }
 public static string RunUiTests(){return Tests.RunUi();}
 void ApplyKeys(){input.Shortcuts=new HashSet<int>(settings.Bindings.Where(b=>Settings.Shortcut(b.Action)).Select(b=>b.Key));input.Continuous=new HashSet<int>(settings.Bindings.Where(b=>!Settings.Shortcut(b.Action)).Select(b=>b.Key));}
 protected override void OnRefresh(){var games=Process.GetProcessesByName("armoredcore6");try{gameAvailable=games.Length==1;processText=games.Length==1?"armoredcore6.exe · PID "+games[0].Id:games.Length==0?"未检测到游戏":"检测到多个游戏进程，请保留一个";}finally{foreach(var game in games)game.Dispose();}Invalidate();}
 protected override void OnDisconnect(){desiredDirection=null;if(bridge!=null){bridge.Dispose();bridge=null;}input.Clear();UpdateRuntimeView(false,0,0);SetStatus("未连接");}
 protected override void OnCommand(uint command){Command(command);}
 protected override void OnDirection(int index){if(bridge==null){SetStatus("请先连接游戏");return;}desiredDirection=index==0?0:index==1?90:-90;}
 protected override void OnSave(){Save();}
 protected override void OnCaptureKey(){CaptureKey();}
 protected override void OnInject(){Inject();}
 void Hotkey(int key,bool ctrl){if(InvokeRequired){BeginInvoke((Action)(()=>Hotkey(key,ctrl)));return;}var binding=settings.Bindings.FirstOrDefault(b=>b.Key==key);if(binding==null)return;uint command=Settings.Command(binding.Action);if(command!=0){if(command==1||command==16||command==128)desiredDirection=null;Command(command);}}
 void Command(uint command){try{if(bridge!=null&&!busy)bridge.Command(command);}catch(Exception e){Log.Write(e.ToString());SetStatus(e.Message);}}
 internal void CommitKey(int index,int key){
  Binding[] bindings=pendingBindings??settings.Bindings;int previous=bindings[index].Key;bindings[index].Key=key;
  try{if(pendingBindings!=null)new Settings{Bindings=bindings}.Validate();else{settings.Validate();settings.Save(config);}}
  catch{bindings[index].Key=previous;throw;}
  if(pendingBindings==null){ApplyKeys();input.Clear();}RefreshKeys();SetStatus(pendingBindings==null?"按键已保存并应用":"按键已修改，保存后生效");
 }
 void CaptureKey(){if(page!=1)return;using(var dialog=new KeyDialog()){if(dialog.ShowDialog(this)!=DialogResult.OK)return;CommitKey(selectedKey,dialog.Key);}}
 void Save(){
  Binding[] previous=settings.Bindings;
  try{ReadSettingsPage();if(page==1&&pendingBindings!=null)settings.Bindings=pendingBindings;settings.Validate();settings.Save(config);}
  catch{settings.Bindings=previous;throw;}
  if(page==1)pendingBindings=null;loadError="";ApplyKeys();input.Clear();SetStatus("设置已保存并应用");
 }
 async void Inject(){
  if(busy)return;
  var games=Process.GetProcessesByName("armoredcore6");if(games.Length!=1){MessageBox.Show(this,"请先启动唯一一个AC6进程并进入场景。");return;}
  busy=true;injectionBusy=true;desiredDirection=null;Invalidate();
  try{if(bridge!=null)bridge.Dispose();bridge=new Bridge(games[0]);Bridge target=bridge;await System.Threading.Tasks.Task.Run(()=>target.Inject(Path.Combine(Log.Root,"AC6CameraCore.dll")));SetStatus("已加载，等待相机初始化");Log.Write("Injected DLL into AC6 pid="+games[0].Id);}
  catch(Exception e){Log.Write(e.ToString());if(bridge!=null){bridge.Dispose();bridge=null;}MessageBox.Show(this,e.Message,"注入失败");}
  finally{busy=false;injectionBusy=false;OnRefresh();}
 }
 double Axis(string positive,string negative){return(input.Down(settings.Key(positive))?1:0)-(input.Down(settings.Key(negative))?1:0);}
 void Poll(){
  if(bridge==null||busy)return;
  try{
   if(bridge.Game.HasExited){bridge.Dispose();bridge=null;desiredDirection=null;UpdateRuntimeView(false,0,0);OnRefresh();SetStatus("游戏已退出");return;}
   V3 mouse=input.MouseDelta();bool focus=Native.Foreground(bridge.Game.Id);
   bridge.Update(p=>{p.Heartbeat=Win.GetTickCount64();p.Focused=focus?1u:0u;p.MoveX=focus?(float)Axis("右移","左移"):0;p.MoveY=focus?(float)Axis("世界上升","世界下降"):0;p.MoveZ=focus?(float)Axis("前进","后退"):0;
    p.TurnX=focus?(float)Axis("向下转","向上转"):0;p.TurnY=focus?(float)Axis("向右转","向左转"):0;p.TurnZ=focus?(float)Axis("左倾斜","右倾斜"):0;p.Zoom=focus?(float)Axis("增大FOV","缩小FOV"):0;
    p.MouseX+=(float)mouse.X;p.MouseY+=(float)mouse.Y;p.Wheel+=(float)mouse.Z;p.Speed=(float)settings.MovementSpeed;p.TurnSpeed=(float)settings.RotationSpeed;p.Sensitivity=(float)settings.MouseSensitivity;p.Smoothing=(float)settings.Smoothing;p.FastMultiplier=(float)settings.FastMultiplier;p.Fast=focus&&input.Down(settings.Key("按住加速"))?1u:0u;Native.RECT bounds;if(Native.GetClientRect(bridge.Game.MainWindowHandle,out bounds)&&bounds.Right>0&&bounds.Bottom>0)p.Aspect=Math.Max(.25f,Math.Min(8f,(float)bounds.Right/bounds.Bottom));p.ScreenControls=1;p.KeepFraming=settings.PortraitKeepVerticalFraming?1u:0u;p.SlowMultiplier=(float)settings.SlowMultiplier;return p;});
   Packet current=bridge.Last;
   if(desiredDirection.HasValue){if(current.State==2||current.State==3){if(current.OutputRotation==desiredDirection.Value)desiredDirection=null;else if((current.Commands&128)==0)bridge.Command(128);}else{desiredDirection=null;}}
   UpdateRuntimeView(true,current.OutputRotation==90?1:current.OutputRotation==-90?2:0,current.EffectFlags);
   string label=current.State==0?"已断开 / 等待初始化":current.State==1?"已连接，按相机开关键开启":current.State==2?"相机开启":current.State==3?"相机锁定":"DLL拒绝接管（错误 "+current.Error+"）";
   if(current.Error==5)label+="：镜头函数被改动、版本不符或钩子初始化失败；退出其他镜头工具后重启游戏。";
   if(current.FeatureError!=0)label+=" | 功能错误 "+current.FeatureError+(current.FeatureError==10?"（UI更新暂时无法同步）":current.FeatureError==11?"（UI指令被其他模组修改）":"（UI内存保护操作失败）");
   SetStatus(label);
   if(DateTime.UtcNow>=nextLog){nextLog=DateTime.UtcNow.AddSeconds(2);Log.Write("STATE="+current.State+" ERROR="+current.Error+" frames="+current.Frames+" notice="+current.Notice+" xyz="+current.X+","+current.Y+","+current.Z+" fov="+current.Fov+" output="+current.OutputRotation+" effects="+current.EffectFlags+" feature-error="+current.FeatureError+" render-fov="+current.RenderFov+" time-scale="+current.TimeScale);}
  }catch(Exception e){Log.Write(e.ToString());SetStatus(e.Message);}
 }
}
public static class UiCheck {
 public static void Run(){using(var form=new ClientForm(false)){form.ShowInTaskbar=false;form.Opacity=0;form.Show();Application.DoEvents();Directory.CreateDirectory(Path.Combine(Log.Root,"preview"));for(int i=0;i<6;i++){form.ShowPage(i);Application.DoEvents();using(var bitmap=new Bitmap(form.Width,form.Height)){form.DrawToBitmap(bitmap,new Rectangle(Point.Empty,bitmap.Size));bitmap.Save(Path.Combine(Log.Root,"preview","final-"+i+".png"));}}form.Close();}}
}
sealed class RepositoryLinkProbe:PreviewForm {
 string opened;protected override void OpenRepository(string url){opened=url;}
 public string ClickRepository(){ClickView("项目仓库");return opened;}
}
public class KeyDialog:DarkDialog {
 public int Key;public KeyDialog():base("录入按键",432,196){KeyPrompt();}
 protected override bool ProcessCmdKey(ref Message msg,Keys keyData){int raw=(int)keyData&255;if(raw==27){DialogResult=DialogResult.Cancel;return true;}if((keyData&(Keys.Control|Keys.Shift|Keys.Alt))!=0||raw==16||raw==17||raw==18)return true;int flags=((msg.LParam.ToInt64()>>24)&1)!=0?1:0;Key=InputCapture.NormalizeKey(raw,flags);DialogResult=DialogResult.OK;return true;}
}
public static class Program {
 [STAThread]public static int Main(string[] args){
  if(args.Contains("--test-host")){Thread.Sleep(60000);return 0;}
  if(args.Contains("--ui-self-test")){Directory.CreateDirectory(Path.Combine(Log.Root,"data"));PreviewDpi.Enable();Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);try{File.WriteAllText(Path.Combine(Log.Root,"data","ui-self-test.txt"),ClientForm.RunUiTests());return 0;}catch(Exception e){File.WriteAllText(Path.Combine(Log.Root,"data","ui-self-test.txt"),e.ToString());return 1;}}
  if(args.Contains("--rotation-test")){try{Directory.CreateDirectory(Path.Combine(Log.Root,"data"));File.WriteAllText(Path.Combine(Log.Root,"data","rotation-test.txt"),Tests.RunRotation());return 0;}catch(Exception e){File.WriteAllText(Path.Combine(Log.Root,"data","rotation-test.txt"),e.ToString());return 1;}}
  if(args.Contains("--self-test")){try{Directory.CreateDirectory(Path.Combine(Log.Root,"data"));File.WriteAllText(Path.Combine(Log.Root,"data","self-test.txt"),Tests.Run());return 0;}catch(Exception e){File.WriteAllText(Path.Combine(Log.Root,"data","self-test.txt"),e.ToString());return 1;}}
  PreviewDpi.Enable();
  Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);if(args.Contains("--preview-render")){PreviewForm.Render();return 0;}if(args.Contains("--preview")){Application.Run(new PreviewForm());return 0;}if(args.Contains("--ui-check")){UiCheck.Run();return 0;}try{Application.Run(new ClientForm());return 0;}catch(Exception e){Log.Write(e.ToString());MessageBox.Show(e.Message);return 1;}
 }
}
}
