[CmdletBinding(DefaultParameterSetName='Replay')]
param(
 [Parameter(Mandatory=$true,ParameterSetName='Replay')][System.Diagnostics.Process]$App,
 [Parameter(Mandatory=$true,ParameterSetName='Replay')][System.Diagnostics.Process]$McpBroker,
 [Parameter(Mandatory=$true,ParameterSetName='Replay')][string]$Producer,
 [Parameter(Mandatory=$true,ParameterSetName='Replay')][string]$Database,
 [Parameter(Mandatory=$true,ParameterSetName='Replay')][string]$Output,
 [Parameter(Mandatory=$true,ParameterSetName='Preflight')][switch]$Preflight
)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted'){throw 'Hosted disposable binary replay only'}
if($Preflight){
 $log=Join-Path $env:RUNNER_TEMP 'daste-tray-picker-preflight.txt'
}else{
 if($env:DASTE_CI_BINARY_PARITY -ne '1'){throw 'Binary replay must be enabled'}
 if([IO.Path]::GetFullPath($Database) -ne [IO.Path]::GetFullPath((Join-Path $env:LOCALAPPDATA 'Daste\History.db')) -or $App.HasExited -or $App.ProcessName -ne 'Daste'){throw 'Not an isolated native replay process'}
 $log=Join-Path $Output 'candidate-tray-commands.txt'
}
Add-Type @'
using System;
using System.Text;
using System.Threading;
using System.Runtime.InteropServices;
public static class DasteTrayFixture {
 delegate bool Callback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr h,string name);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern bool PostMessage(IntPtr h,uint msg,IntPtr w,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,uint msg,IntPtr w,string text);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,uint msg,IntPtr w,StringBuilder text);
 [DllImport("user32.dll")] public static extern IntPtr GetClipboardOwner();
 [DllImport("user32.dll")] public static extern uint GetClipboardSequenceNumber();
 [DllImport("user32.dll")] static extern bool OpenClipboard(IntPtr owner);
 [DllImport("user32.dll")] static extern bool IsClipboardFormatAvailable(uint id);
 public static bool HasText(){return IsClipboardFormatAvailable(13);}
 [DllImport("user32.dll")] static extern bool CloseClipboard();
 [DllImport("user32.dll")] static extern IntPtr GetClipboardData(uint format);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern uint RegisterClipboardFormat(string name);
 [DllImport("kernel32.dll")] static extern IntPtr GlobalLock(IntPtr h);
 [DllImport("kernel32.dll")] static extern bool GlobalUnlock(IntPtr h);
 [DllImport("kernel32.dll")] static extern UIntPtr GlobalSize(IntPtr h);
 // Read only the synthetic copy made by this exact disposable Daste window.
 // Never sample earlier clipboard content or emit the secret-bearing result.
 public static string MarkedCopy(IntPtr panel,uint pid,uint previous) {
  if(pid==0||Pid(panel)!=pid||GetClipboardSequenceNumber()==previous||GetClipboardOwner()!=panel||!OpenClipboard(IntPtr.Zero))return null;
  try {
   if(GetClipboardOwner()!=panel||GetClipboardSequenceNumber()==previous)return null;
   var names=new[]{"Clipboard Viewer Ignore","ExcludeClipboardContentFromMonitorProcessing","CanIncludeInClipboardHistory","CanUploadToCloudClipboard"};
   for(int i=0;i<names.Length;i++) {
    uint format=RegisterClipboardFormat(names[i]);
    IntPtr h=format==0?IntPtr.Zero:GetClipboardData(format);
    if(h==IntPtr.Zero||GlobalSize(h).ToUInt64()<4)throw new InvalidOperationException("Missing privacy veto");
    IntPtr p=GlobalLock(h);if(p==IntPtr.Zero)throw new InvalidOperationException("Unreadable privacy veto");
    try {if(Marshal.ReadInt32(p)!=(i<2?1:0))throw new InvalidOperationException("Wrong privacy veto");}
    finally {GlobalUnlock(h);}
   }
   IntPtr data=GetClipboardData(13);
   if(data==IntPtr.Zero)return null;
   ulong size=GlobalSize(data).ToUInt64();
   if(size<4||size>262160||size%2!=0)throw new InvalidOperationException("Invalid setup payload size");
   IntPtr src=GlobalLock(data);if(src==IntPtr.Zero)return null;
   try {
    string s=Marshal.PtrToStringUni(src,(int)(size/2));
    int end=s.IndexOf('\0');
    if(end<=0)throw new InvalidOperationException("Invalid setup text");
    return s.Substring(0,end);
   } finally {GlobalUnlock(data);}
  } finally {CloseClipboard();}
 }
 public static bool Search(IntPtr edit,string term){
  return edit!=IntPtr.Zero&&GetDlgCtrlID(edit)==100&&SendMessage(edit,0x000c,IntPtr.Zero,term)!=IntPtr.Zero;
 }
 [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
 public static uint Pid(IntPtr h){uint pid;GetWindowThreadProcessId(h,out pid);return pid;}
 public static string Class(IntPtr h){var s=new StringBuilder(256);GetClassName(h,s,256);return s.ToString();}
 public static string Text(IntPtr h){var s=new StringBuilder(4096);SendMessage(h,13,(IntPtr)s.Capacity,s);return s.ToString();}
 public static string Caption(IntPtr h){var s=new StringBuilder(256);GetWindowText(h,s,256);return s.ToString();}
 public static IntPtr Window(uint pid,string cls,string prop,int button,bool visible){
  IntPtr result=IntPtr.Zero;
  EnumWindows((h,l)=>{if(Pid(h)!=pid||(visible&&!IsWindowVisible(h))||(cls!=""&&Class(h)!=cls)||(prop!=""&&GetProp(h,prop)==IntPtr.Zero)||(button!=0&&GetDlgItem(h,button)==IntPtr.Zero))return true;result=h;return false;},IntPtr.Zero);return result;
 }
 public static string DialogText(IntPtr h){
  var s=new StringBuilder(Caption(h));EnumChildWindows(h,(c,l)=>{if(Class(c)=="Static"){s.Append(" ");s.Append(Text(c));}return true;},IntPtr.Zero);return s.ToString();
 }
 [DllImport("user32.dll")] static extern IntPtr GetParent(IntPtr h);
 [DllImport("user32.dll")] static extern IntPtr GetAncestor(IntPtr h,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [StructLayout(LayoutKind.Sequential)]
 struct Rect {public int Left,Top,Right,Bottom;}
 [StructLayout(LayoutKind.Sequential)]
 struct GuiThreadInfo {
  public uint Size,Flags;public IntPtr Active,Focus,Capture,MenuOwner,MoveSize,Caret;public Rect CaretRect;
 }
 [DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint thread,ref GuiThreadInfo info);
 [StructLayout(LayoutKind.Sequential)]
 struct MouseInput {public int X,Y;public uint MouseData,Flags,Time;public UIntPtr Extra;}
 [StructLayout(LayoutKind.Sequential)]
 struct KeyInput {public ushort Vk,Scan;public uint Flags,Time;public UIntPtr Extra;}
 [StructLayout(LayoutKind.Explicit)]
 struct InputUnion {[FieldOffset(0)]public MouseInput Mouse;[FieldOffset(0)]public KeyInput Key;}
 [StructLayout(LayoutKind.Sequential)]
 struct Input {public uint Type;public InputUnion Data;}
 [DllImport("user32.dll",SetLastError=true)] static extern uint SendInput(uint count,Input[] inputs,int size);
 static Input Keyboard(ushort vk,ushort scan,uint flags){
  return new Input{Type=1,Data=new InputUnion{Key=new KeyInput{Vk=vk,Scan=scan,Flags=flags}}};
 }
 static bool TrySendKeysToDialog(IntPtr dialog,Input[] inputs){
  if(GetForegroundWindow()!=dialog)return false;
  if(SendInput((uint)inputs.Length,inputs,Marshal.SizeOf(typeof(Input)))!=(uint)inputs.Length)
   throw new InvalidOperationException("SendInput incomplete: "+Marshal.GetLastWin32Error());
  return true;
 }
 public static bool TryFileNameMnemonic(IntPtr dialog){
  return TrySendKeysToDialog(dialog,new[]{Keyboard(0x12,0,0),Keyboard(0x4e,0,0),Keyboard(0x4e,0,2),Keyboard(0x12,0,2)});
 }
 public static IntPtr FocusedFileEdit(IntPtr dialog){
  if(GetForegroundWindow()!=dialog)return IntPtr.Zero;
  uint pid;uint tid=GetWindowThreadProcessId(dialog,out pid);
  var info=new GuiThreadInfo{Size=(uint)Marshal.SizeOf(typeof(GuiThreadInfo))};
  if(tid==0||!GetGUIThreadInfo(tid,ref info))return IntPtr.Zero;
  var edit=info.Focus;
  if(edit==IntPtr.Zero||Class(edit)!="Edit"||!IsWindowVisible(edit)||!IsWindowEnabled(edit)||GetAncestor(edit,2)!=dialog)return IntPtr.Zero;
  // Filename controls observed in both real Explorer dialog variants.
  for(var h=edit;h!=IntPtr.Zero&&h!=dialog;h=GetParent(h)){
   int id=GetDlgCtrlID(h);
   if(id==1148||id==1152)return edit;
  }
  var parent=GetParent(edit);
  return GetDlgCtrlID(edit)==1001&&(Class(parent)=="ComboBox"||Class(parent)=="ComboBoxEx32")?edit:IntPtr.Zero;
 }
 public static bool TryTypeFileName(IntPtr dialog,IntPtr edit,string path){
  var keys=new System.Collections.Generic.List<Input>();
  keys.Add(Keyboard(0x11,0,0));keys.Add(Keyboard(0x41,0,0));keys.Add(Keyboard(0x41,0,2));keys.Add(Keyboard(0x11,0,2));
  foreach(char ch in path){keys.Add(Keyboard(0,ch,4));keys.Add(Keyboard(0,ch,6));}
  if(edit==IntPtr.Zero||FocusedFileEdit(dialog)!=edit)return false;
  return TrySendKeysToDialog(dialog,keys.ToArray());
 }
 public static bool TryAcceptFileName(IntPtr dialog,IntPtr edit,string path){
  if(edit==IntPtr.Zero||FocusedFileEdit(dialog)!=edit||!String.Equals(Text(edit),path,StringComparison.OrdinalIgnoreCase))return false;
  if(FocusedFileEdit(dialog)!=edit)return false;
  return TrySendKeysToDialog(dialog,new[]{Keyboard(0x0d,0,0),Keyboard(0x0d,0,2)});
 }
 public static string Controls(IntPtr dialog){
  var s=new StringBuilder(Caption(dialog));
  EnumChildWindows(dialog,(c,l)=>{s.Append(" | ").Append(Class(c)).Append("#").Append(GetDlgCtrlID(c)).Append(IsWindowVisible(c)?":visible":":hidden");return true;},IntPtr.Zero);
  return s.ToString();
 }
 static IntPtr Button(IntPtr dlg,int id){
  var direct=GetDlgItem(dlg,id);
  if(direct!=IntPtr.Zero&&IsWindowVisible(direct)&&IsWindowEnabled(direct)&&Class(direct)=="Button")return direct;
  IntPtr found=IntPtr.Zero;
  EnumChildWindows(dlg,(h,l)=>{
   if(GetDlgCtrlID(h)==id&&Class(h)=="Button"&&IsWindowVisible(h)&&IsWindowEnabled(h)){found=h;return false;}
   return true;
  },IntPtr.Zero);
  return found;
 }
 // MB_OK is not guaranteed to expose IDOK as the control identifier.
 // Require exactly one visible button in a text-matched result dialog;
 // never use this rule for multi-choice or destructive confirmations.
 // The custom dialog chrome (dialogChrome::closeId) adds a title-bar Close
 // button that maps to the dialog's cancel/close result. It is window
 // chrome, not one of the prompt's answer buttons.
 public static bool ChromeClose(IntPtr h){return GetDlgCtrlID(h)==2389;}
 public static IntPtr SingleAcknowledgeButton(IntPtr dialog){
  IntPtr found=IntPtr.Zero;int count=0;
  EnumChildWindows(dialog,(h,l)=>{
   if(Class(h)=="Button"&&IsWindowVisible(h)&&!ChromeClose(h)){++count;found=h;}
   return true;
  },IntPtr.Zero);
  if(count!=1||!IsWindowEnabled(found))return IntPtr.Zero;
  int id=GetDlgCtrlID(found);
  return id==1||id==2?found:IntPtr.Zero;
 }
 public static bool Acknowledge(IntPtr dialog){
  var b=SingleAcknowledgeButton(dialog);
  return b!=IntPtr.Zero&&PostMessage(b,0xf5,IntPtr.Zero,IntPtr.Zero);
 }
 // About is a choice, never an MB_OK acknowledgement. Require exactly
 // the two enabled buttons and confirm IDNO is the default (DM_GETDEFID).
 public static bool AboutChoices(IntPtr dialog){
  int count=0;
  EnumChildWindows(dialog,(h,l)=>{if(Class(h)=="Button"&&IsWindowVisible(h)&&!ChromeClose(h))++count;return true;},IntPtr.Zero);
  if(count!=2||Button(dialog,6)==IntPtr.Zero||Button(dialog,7)==IntPtr.Zero)return false;
  return SendMessage(dialog,0x0400,IntPtr.Zero,(string)null).ToInt64()==0x534b0007; // DC_HASDEFID | IDNO
 }
 public static IntPtr FindDialog(uint pid,string title,int button,string contains){
  IntPtr found=IntPtr.Zero;
  EnumWindows((h,l)=>{
   if(Pid(h)!=pid||!IsWindowVisible(h)||Class(h)!="#32770")return true;
   if(title!=""&&!String.Equals(Caption(h),title,StringComparison.Ordinal))return true;
   if(button==-1&&SingleAcknowledgeButton(h)==IntPtr.Zero)return true;
   if(button>0&&Button(h,button)==IntPtr.Zero)return true;
   if(contains!=""&&!DialogText(h).Contains(contains))return true;
   found=h;return false;
  },IntPtr.Zero);
  return found;
 }
 public static string Windows(uint pid){
  var s=new StringBuilder();
  EnumWindows((h,l)=>{
   if(Pid(h)==pid){
    s.AppendLine("HWND="+h+" class="+Class(h)+" visible="+IsWindowVisible(h)+" title="+Caption(h));
    if(IsWindowVisible(h)&&Class(h)=="#32770"&&GetDlgItem(h,2847)==IntPtr.Zero)s.AppendLine(DialogText(h)).AppendLine(Controls(h));
   }
   return true;
  },IntPtr.Zero);
  return s.ToString();
 }
 public static bool Click(IntPtr dlg,int button){var b=Button(dlg,button);return b!=IntPtr.Zero&&PostMessage(b,0xf5,IntPtr.Zero,IntPtr.Zero);}
 public static bool Key(IntPtr h,int vk){return PostMessage(h,0x100,(IntPtr)vk,(IntPtr)1)&&PostMessage(h,0x101,(IntPtr)vk,(IntPtr)unchecked((int)0xc0000001));}
 [StructLayout(LayoutKind.Sequential)]
 struct OpenFileName {
  public uint Size;public IntPtr Owner,Instance,Filter,CustomFilter;public uint MaxCustomFilter,FilterIndex;
  public IntPtr File;public uint MaxFile;public IntPtr FileTitle;public uint MaxFileTitle;
  public IntPtr InitialDir,Title;public uint Flags;public ushort FileOffset,FileExtension;
  public IntPtr DefExt,CustomData,Hook,Template,Reserved;public uint ReservedNumber,FlagsEx;
 }
 [DllImport("comdlg32.dll",CharSet=CharSet.Unicode,EntryPoint="GetSaveFileNameW")] static extern bool SavePicker(ref OpenFileName dialog);
 [DllImport("comdlg32.dll",CharSet=CharSet.Unicode,EntryPoint="GetOpenFileNameW")] static extern bool OpenPicker(ref OpenFileName dialog);
 [DllImport("comdlg32.dll")] static extern uint CommDlgExtendedError();
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr CreateWindowEx(int ex,string cls,string name,int style,int x,int y,int w,int h,IntPtr parent,IntPtr menu,IntPtr instance,IntPtr param);
 [DllImport("user32.dll")] static extern bool DestroyWindow(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,EntryPoint="MessageBoxW")] static extern int MessageBox(IntPtr owner,string text,string title,uint type);
 public sealed class MessageProbe {
  readonly Thread worker;public int Result;
  public MessageProbe(string text,string title,uint flags){
   worker=new Thread(()=>{Result=MessageBox(IntPtr.Zero,text,title,flags);});
   worker.IsBackground=true;worker.SetApartmentState(ApartmentState.STA);worker.Start();
  }
  public bool Join(int ms){return worker.Join(ms);}
 }
 public sealed class PickerProbe {
  readonly Thread worker;
  public bool Accepted;public uint Error;public string Chosen="",Failure="";
  public PickerProbe(string title,string folder,bool save,string filter){
   worker=new Thread(()=>Run(title,folder,save,filter));
   worker.IsBackground=true;worker.SetApartmentState(ApartmentState.STA);worker.Start();
  }
  public bool Join(int ms){return worker.Join(ms);}
  void Run(string title,string folder,bool save,string filter){
   var d=new OpenFileName();d.Size=(uint)Marshal.SizeOf(typeof(OpenFileName));
   try{
    // Same native common-dialog API, hidden owner, flags, buffer and filter as Daste.
    d.Owner=CreateWindowEx(0,"STATIC","Daste picker preflight",0,0,0,1,1,IntPtr.Zero,IntPtr.Zero,IntPtr.Zero,IntPtr.Zero);
    if(d.Owner==IntPtr.Zero)throw new InvalidOperationException("Probe owner creation failed");
    d.Filter=Marshal.StringToHGlobalUni(filter);
    d.File=Marshal.StringToHGlobalUni(new string('\0',32767));d.MaxFile=32768;
    if(save){var name="Daste-history-backup.db\0".ToCharArray();Marshal.Copy(name,0,d.File,name.Length);}
    d.InitialDir=Marshal.StringToHGlobalUni(folder);d.Title=Marshal.StringToHGlobalUni(title);
    if(save)d.DefExt=Marshal.StringToHGlobalUni("db");
    d.Flags=0x80000|0x800|8;if(!save)d.Flags|=0x1000;if(title=="Daste import preferences")d.Flags|=4;
    Accepted=save?SavePicker(ref d):OpenPicker(ref d);
    Error=Accepted?0:CommDlgExtendedError();if(Accepted)Chosen=Marshal.PtrToStringUni(d.File);
   }catch(Exception ex){Failure=ex.ToString();}
   finally{
    foreach(var p in new[]{d.Filter,d.File,d.InitialDir,d.Title,d.DefExt})if(p!=IntPtr.Zero)Marshal.FreeHGlobal(p);
    if(d.Owner!=IntPtr.Zero)DestroyWindow(d.Owner);
   }
  }
 }
}
'@
$pidUnderTest=if($Preflight){[uint32]$PID}else{[uint32]$App.Id}
$trayOwner=[IntPtr]::Zero
function Note([string]$s){Add-Content -LiteralPath $log -Value $s -Encoding utf8;Write-Host "Tray: $s"}
function Wait-For([scriptblock]$Condition,[string]$Description,[int]$Seconds=12){
 $until=[DateTime]::UtcNow.AddSeconds($Seconds)
 do{
  $value=& $Condition
  if($value){return $value}
  Start-Sleep -Milliseconds 80
 }while([DateTime]::UtcNow -lt $until)
 throw "Timeout: $Description"
}
function Window([string]$class,[string]$prop='', [int]$button=0){
 [DasteTrayFixture]::Window($pidUnderTest,$class,$prop,$button,$true)
}
function Panel {Window 'DasteEmbeddedHistory'}
function Trace-Windows {
 if($trayOwner -ne [IntPtr]::Zero){
  foreach($key in @('Daste.TrayDispatchSerial','Daste.TrayLastCommand','Daste.TrayActionResult','Daste.FileDialogStage','Daste.FileDialogError')){
   Note ($key+'='+[DasteTrayFixture]::GetProp($trayOwner,$key).ToInt64())
  }
 }
 Note ([DasteTrayFixture]::Windows($pidUnderTest))
}
function Select-Tray([int]$command){
 $owner=[DasteTrayFixture]::Window($pidUnderTest,'Daste.NativePanel.Owner.1','',0,$false)
 if($owner -eq [IntPtr]::Zero){throw 'Native tray owner missing'}
 $script:trayOwner=$owner
 $serial=[DasteTrayFixture]::GetProp($owner,'Daste.TrayDispatchSerial')
 $order=@(1,2,4,5,11,14,15,8,18,20,17,9,10,3)
 $index=[Array]::IndexOf($order,$command);if($index -lt 0){throw "Unknown tray command $command"}
 $shell=[DasteTrayFixture]::Window($pidUnderTest,'Daste.NativeHost.Message.1','',0,$false)
 if($shell -eq [IntPtr]::Zero){throw 'Native shell missing'}
 [void][DasteTrayFixture]::SetCursorPos(100,100)
 if(-not [DasteTrayFixture]::PostMessage($shell,0x8034,[IntPtr]1,[IntPtr]0x205)){throw 'Tray callback failed'}
 $menu=Wait-For { $h=Window 'DasteModernMenu';if($h -ne [IntPtr]::Zero){$h} } 'actual tray popup'
 if(-not [DasteTrayFixture]::Key($menu,0x24)){throw 'Menu Home failed'}
 for($i=0;$i -lt $index;$i++){if(-not [DasteTrayFixture]::Key($menu,0x28)){throw 'Menu Down failed'}}
 if(-not [DasteTrayFixture]::Key($menu,0x0d)){throw 'Menu Enter failed'}
 [void](Wait-For { -not [DasteTrayFixture]::IsWindow($menu) } "menu closed for $command")
 if($command -eq 3){
  if(-not $App.WaitForExit(15000) -or $App.ExitCode -ne 0){throw 'Normal tray exit failed'}
  Note 'actual tray popup caused normal exit'
  return
 }
 [void](Wait-For { [DasteTrayFixture]::GetProp($owner,'Daste.TrayDispatchSerial') -ne $serial } "actual tray dispatch $command")
 $actual=[DasteTrayFixture]::GetProp($owner,'Daste.TrayLastCommand').ToInt64()
 if($actual -ne $command){throw "Tray selected command $actual instead of $command"}
 Note "actual tray popup dispatched command $command"
}
function Settings-Page([int]$page,[string]$name){
 Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.SettingsPage').ToInt64() -eq $page){$h}} $name
}
# Zero-based row of the open settings popup, or its last row.
function Choose-Menu([int]$row,[switch]$Last){
 $menu=Wait-For {$h=Window 'DasteModernMenu';if($h -ne [IntPtr]::Zero){$h}} 'settings popup'
 $keys=if($Last){@(0x23,0x0d)}else{@(0x24)+@(0x28)*$row+@(0x0d)}
 foreach($key in $keys){if(-not [DasteTrayFixture]::Key($menu,$key)){throw 'Settings popup key failed'}}
 [void](Wait-For {-not [DasteTrayFixture]::IsWindow($menu)} 'settings popup closed')
}
# Settings > System > Database management.
function Open-DatabaseMenu {
 Select-Tray 2
 $h=Settings-Page 1 'settings page'
 for($i=0;$i -lt 3;$i++){[void][DasteTrayFixture]::Key($h,0x09)}
 $h=Settings-Page 4 'system settings'
 foreach($key in @(0x27,0x27,0x27,0x0d)){if(-not [DasteTrayFixture]::Key($h,$key)){throw 'Database management key failed'}}
}
function Cancel-Titled([string]$title){
 $h=Wait-For {$x=[DasteTrayFixture]::FindDialog($pidUnderTest,$title,2,'');if($x -ne [IntPtr]::Zero){$x}} "dialog [$title]"
 Click-Dialog $h 2
 Note "dialog [$title] opened and cancelled"
}
function Dialog([int]$button,[string]$contains=''){
 Wait-For {
  $h=[DasteTrayFixture]::FindDialog($pidUnderTest,'',$button,$contains)
  if($h -ne [IntPtr]::Zero){$h}
 } "message dialog button $button text [$contains]"
}
function Click-Dialog([IntPtr]$h,[int]$button){
 if(-not [DasteTrayFixture]::Click($h,$button)){throw "Visible enabled button $button unavailable"}
 [void](Wait-For { -not [DasteTrayFixture]::IsWindow($h) } "dialog $button closed")
}
# The same stdio client stays connected while real settings actions revoke
# and grant access. No new application endpoints or hidden control messages.
function Mcp-Request([int]$number,[string]$method,$parameters){
 $wire=@{jsonrpc='2.0';id=$number;method=$method;params=$parameters}|ConvertTo-Json -Compress -Depth 8
 $McpBroker.StandardInput.WriteLine($wire);$McpBroker.StandardInput.Flush()
 $reply=$McpBroker.StandardOutput.ReadLineAsync()
 if(-not $reply.Wait(7000) -or $McpBroker.HasExited){throw "MCP request $number did not complete"}
 $message=$reply.Result | ConvertFrom-Json
 if($message.id -ne $number -or $null -eq $message.result){throw "Invalid MCP response $number"}
 return $message.result
}
function Assert-McpBridge([int]$id,[string]$expected){
 $r=Mcp-Request $id 'tools/call' @{name='daste_status';arguments=@{}}
 $s=$r.structuredContent
 if($r.isError -or $s.bridge -ne $expected){throw "MCP expected $expected, got $($s.bridge)"}
 if($expected -eq 'live'){
  if($s.host -ne 'running' -or $s.hostVersion -le 0 -or $s.ageMs -gt 2500){throw 'Stale or incomplete live host'}
 }elseif($null -ne $s.host -or $null -ne $s.ageMs){throw 'Disabled bridge exposed a sample'}
 foreach($tool in @('daste_health','daste_performance')){
  $id++
  $report=Mcp-Request $id 'tools/call' @{name=$tool;arguments=@{}}
  if($expected -eq 'live'){
   if($report.isError -or $null -eq $report.structuredContent -or $report.structuredContent.ageMs -gt 2500){throw "No current $tool"}
  }elseif(-not $report.isError -or $null -ne $report.structuredContent){throw "Revoked client retained $tool"}
 }
}
function Set-McpConsent([IntPtr]$window,[int]$answer){
 if([DasteTrayFixture]::Pid($window) -ne $pidUnderTest -or [DasteTrayFixture]::GetProp($window,'Daste.SettingsPage').ToInt64() -ne 18){throw 'Not on the MCP page'}
 $before=[DasteTrayFixture]::GetProp($window,'Daste.AccessToken')
 if(-not [DasteTrayFixture]::Key($window,0x0d)){throw 'Cannot open MCP confirmation'}
 $dialog=Wait-For {
  $h=[DasteTrayFixture]::FindDialog($pidUnderTest,'MCP diagnostics',$answer,'Enable MCP diagnostics for this session only?')
  if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.PromptDefault').ToInt64() -eq 7){$h}
 } 'MCP consent with No as default'
 if([DasteTrayFixture]::GetProp($dialog,'Daste.PromptButtons').ToInt64() -ne 2){throw 'Unexpected MCP consent controls'}
 Click-Dialog $dialog $answer
 # The modal loop can finish before the owner has processed the answer.
 [void](Wait-For {
  [DasteTrayFixture]::IsWindowEnabled($window) -and
  [DasteTrayFixture]::GetProp($window,'Daste.AccessToken') -ne $before
 } 'MCP page updated after consent')
}
function Send-McpKey([IntPtr]$window,[int]$key){
 if([DasteTrayFixture]::Pid($window) -ne $pidUnderTest -or -not [DasteTrayFixture]::Key($window,$key)){throw 'MCP keyboard action failed'}
}
function Open-McpSetup([IntPtr]$panel){
 Send-McpKey $panel 0x27 # Right from service to Client setup
 Send-McpKey $panel 0x0d
 Wait-For {
  $dialog=Window '#32770' '' 2847
  if($dialog -ne [IntPtr]::Zero -and [DasteTrayFixture]::Caption($dialog) -ceq 'Connect AI (MCP)'){$dialog}
 } 'MCP client setup'
}
function Close-McpSetup([IntPtr]$panel,[IntPtr]$dialog){
 Click-Dialog $dialog 2
 [void](Wait-For {[DasteTrayFixture]::IsWindowEnabled($panel)} 'client setup closed')
 Send-McpKey $panel 0x25 # Back to the first control
}
function Confirm-Mcp([string]$title,[string]$phrase,[int]$answer){
 $dlg=Wait-For {
  $h=[DasteTrayFixture]::FindDialog($pidUnderTest,$title,$answer,$phrase)
  if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.PromptDefault').ToInt64() -eq 7){$h}
 } 'matching MCP prompt, default No'
 if([DasteTrayFixture]::GetProp($dlg,'Daste.PromptButtons').ToInt64() -ne 2){throw 'Unexpected MCP confirmation button count'}
 Click-Dialog $dlg $answer
}
function Click-McpButton([IntPtr]$dialog,[int]$id){
 if([DasteTrayFixture]::Pid($dialog) -ne $pidUnderTest -or -not [DasteTrayFixture]::Click($dialog,$id)){throw 'Missing MCP client control'}
}
function Get-McpField([IntPtr]$dialog,[int]$id){
 [DasteTrayFixture]::Text([DasteTrayFixture]::GetDlgItem($dialog,$id))
}
function Copy-McpSetting([IntPtr]$panel,[IntPtr]$dialog,[int]$id,[int]$answer=0){
 $sequence=[DasteTrayFixture]::GetClipboardSequenceNumber()
 Click-McpButton $dialog $id
 if($answer){
  Confirm-Mcp 'Private MCP configuration' 'Copy the access token to the system clipboard?' $answer
  [void](Wait-For {[DasteTrayFixture]::IsWindowEnabled($dialog)} 'MCP copy decision applied')
  if($answer -eq 7){
   [void](Wait-For {(Get-McpField $dialog 2852).Contains('Cancelled')} 'MCP copy declined')
   if([DasteTrayFixture]::GetClipboardSequenceNumber() -ne $sequence){throw 'Declined copy changed the clipboard'}
   return
  }
 }
 Wait-For {[DasteTrayFixture]::MarkedCopy($panel,$pidUnderTest,$sequence)} 'clipboard privacy markers'
}
function Set-McpHttp([IntPtr]$panel,[int]$answer){
 $serial=[DasteTrayFixture]::GetProp($panel,'Daste.AccessToken')
 Send-McpKey $panel 0x0d
 if($answer){Confirm-Mcp 'AI connection (MCP)' 'Start Streamable HTTP and local STDIO for this session?' $answer}
 [void](Wait-For {
   [DasteTrayFixture]::IsWindowEnabled($panel) -and [DasteTrayFixture]::GetProp($panel,'Daste.AccessToken') -ne $serial
 } 'MCP HTTP toggle applied')
}
# Use only the private temporary configuration from the hosted fixture.
# Do not put the token on a command line, in a log, artifact or environment.
function Test-McpHttpConfig([IntPtr]$panel,[IntPtr]$dialog,[int]$initialRows){
 $stage='copy'
 $handler=[Net.Http.HttpClientHandler]::new()
 $handler.UseProxy=$false;$handler.AllowAutoRedirect=$false;$handler.UseCookies=$false
 $client=[Net.Http.HttpClient]::new($handler)
 $client.Timeout=[TimeSpan]::FromSeconds(24) # the local card decision can take up to 20 s
 try{
  $url=Copy-McpSetting $panel $dialog 2845
  if($url -cne 'http://127.0.0.1:38473/mcp' -or (Get-McpField $dialog 2843) -cne $url){throw 'address'}
  Copy-McpSetting $panel $dialog 2846 7
  $stage='marked client configuration'
  $raw=Copy-McpSetting $panel $dialog 2847 6
  $config=($raw|ConvertFrom-Json).mcpServers.daste
  if($config.type -cne 'http' -or $config.url -cne $url -or $config.headers.Authorization -cnotmatch '^Bearer [A-Za-z0-9._~-]{32,256}$'){throw 'structure'}
  $token=$config.headers.Authorization.Substring(7)
  if([DasteTrayFixture]::DialogText($dialog).Contains($token)){throw 'unmasked credential'}
  $stage='TOML'
  $toml=Copy-McpSetting $panel $dialog 2848 6
  if(-not $toml.Contains('[mcp_servers.daste]') -or -not $toml.Contains($url) -or -not $toml.Contains($config.headers.Authorization)){throw 'TOML'}
  $stage='external capture and sync admission'
  & $Producer --ci-mcp-copy-veto
  if($LASTEXITCODE){throw 'MCP copy reached the capture or sync boundary'}
  $stage='initialize'
  $client.DefaultRequestHeaders.ExpectContinue=$false
  $client.DefaultRequestHeaders.Add('Authorization',[string]$config.headers.Authorization)
  $client.DefaultRequestHeaders.Add('Accept','application/json, text/event-stream')
  $client.DefaultRequestHeaders.Add('MCP-Protocol-Version','2025-11-25')
  function Send-FixtureRpc([string]$json,[int]$expected){
   $body=[Net.Http.StringContent]::new($json,[Text.Encoding]::UTF8,'application/json')
   try{
    $response=$client.PostAsync([string]$url,$body).GetAwaiter().GetResult()
    if([int]$response.StatusCode -ne $expected){$response.Dispose();throw 'unexpected MCP HTTP status'}
    return $response
   }finally{$body.Dispose()}
  }
  $r=Send-FixtureRpc '{"jsonrpc":"2.0","id":81,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"daste-ui-fixture","version":"1"}}}' 200
  try{
   $sessionId=@($r.Headers.GetValues('Mcp-Session-Id'))
   if($sessionId.Count -ne 1 -or -not $sessionId[0]){throw 'session'}
   $hi=$r.Content.ReadAsStringAsync().GetAwaiter().GetResult()|ConvertFrom-Json
   if($hi.id -ne 81 -or $hi.result.protocolVersion -cne '2025-11-25'){throw 'handshake'}
   $client.DefaultRequestHeaders.Add('Mcp-Session-Id',[string]$sessionId[0])
  }finally{$r.Dispose()}
  $stage='initialized notification'
  $r=Send-FixtureRpc '{"jsonrpc":"2.0","method":"notifications/initialized"}' 202
  $r.Dispose()
  $stage='daste_status'
  $r=Send-FixtureRpc '{"jsonrpc":"2.0","id":82,"method":"tools/call","params":{"name":"daste_status","arguments":{}}}' 200
  try{
   $status=$r.Content.ReadAsStringAsync().GetAwaiter().GetResult()|ConvertFrom-Json
   if($status.id -ne 82 -or $status.result.isError -or $status.result.structuredContent.bridge -cne 'live' -or $status.result.structuredContent.ageMs -gt 2500){throw 'no live response'}
  }finally{$r.Dispose()}
  $stage='verified reply indicator'
  [void](Wait-For {
    $label=Get-McpField $dialog 2850
    $label.Contains('Tool reply in last 30s') -and $label.Contains('HTTP sessions/in flight: 1')
  } 'fresh MCP activity, not merely ready')
  $stage='parallel STDIO host'
  Assert-McpBridge 84 'live'
  $stage='before card capture'
  # Use the same live instance and original session for both transports.
  # Verify capture isolation before deliberately creating the two fixtures.
  Close-McpSetup $panel $dialog
  Start-Sleep -Milliseconds 800
  if([int](Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])") -ne $initialRows){throw 'MCP setup copy was captured'}
  $http=[pscustomobject]@{Client=$client;Url=$url}
  $stage='text card consent'
  Test-McpTextSelection $panel $http
  $stage='image card consent'
  Test-McpImageSelection $panel $http
  $stage='end HTTP session'
  $r=$client.DeleteAsync([string]$url).GetAwaiter().GetResult()
  try{if([int]$r.StatusCode -ne 204){throw 'delete session'}}finally{$r.Dispose()}
  $stage='reject deleted session'
  $probe='{"jsonrpc":"2.0","id":318,"method":"tools/call","params":{"name":"daste_read_selected_text","arguments":{}}}'
  $r=Send-FixtureRpc $probe 404
  $r.Dispose()
  $stage='return to MCP settings'
  $before=[DasteTrayFixture]::GetProp($panel,'Daste.AccessToken')
  Select-Tray 17
  [void](Wait-For {
   (Panel) -eq $panel -and [DasteTrayFixture]::GetProp($panel,'Daste.AccessToken') -ne $before -and
   [DasteTrayFixture]::GetProp($panel,'Daste.SettingsPage').ToInt64() -eq 18
  } 'real MCP page after sharing')
  $stage='reject previous token after rotation'
  # HTTP -> address -> token. Never send credentials to an unbound port.
  foreach($key in @(0x28,0x28,0x0d)){Send-McpKey $panel $key}
  Confirm-Mcp 'AI connection (MCP)' 'Rotate the access token?' 6
  [void](Wait-For {[DasteTrayFixture]::IsWindowEnabled($panel)} 'rotation applied')
  foreach($key in @(0x26,0x26)){Send-McpKey $panel $key}
  $dialog=Open-McpSetup $panel
  $r=Send-FixtureRpc $probe 401
  $r.Dispose()
  # Replace the fixture clipboard through a real protected Copy, so the
  # existing stop/clear test still covers an actual, current credential.
  $fresh=((Copy-McpSetting $panel $dialog 2847 6)|ConvertFrom-Json).mcpServers.daste
  if($fresh.url -cne $url -or $fresh.headers.Authorization -cnotmatch '^Bearer [A-Za-z0-9._~-]{32,256}$' -or $fresh.headers.Authorization -ceq $config.headers.Authorization){throw 'rotation'}
  $fresh=$null
  Close-McpSetup $panel $dialog
  Assert-McpBridge 320 'live'
 }catch{throw "MCP private HTTP check failed at $stage (configuration withheld)"}
 finally{
  $client.Dispose()
  $toml=$null;$raw=$null;$token=$null;$config=$null;$sessionId=$null;$fresh=$null;$http=$null
 }
}
function Test-McpOnboarding([IntPtr]$panel){
 $rows=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])"
 $sequence=[DasteTrayFixture]::GetClipboardSequenceNumber()
 $d=Open-McpSetup $panel
 if([DasteTrayFixture]::IsWindowEnabled([DasteTrayFixture]::GetDlgItem($d,2847))){throw 'HTTP credentials enabled before consent'}
 Click-McpButton $d 2841
 [void](Wait-For {(Get-McpField $d 2844) -ceq '--mcp-stdio'} 'STDIO connection instructions')
 if([DasteTrayFixture]::GetClipboardSequenceNumber() -ne $sequence){throw 'Setup copied without a click'}
 try{
  $stdio=((Copy-McpSetting $panel $d 2847)|ConvertFrom-Json).mcpServers.daste
  if($stdio.type -cne 'stdio' -or $stdio.command -ine $App.Path -or $stdio.args.Count -ne 1 -or $stdio.args[0] -cne '--mcp-stdio'){throw 'STDIO shape'}
  if((Copy-McpSetting $panel $d 2845) -ine $App.Path -or (Copy-McpSetting $panel $d 2846) -cne '--mcp-stdio'){throw 'STDIO fields'}
  if(-not (Copy-McpSetting $panel $d 2851).Contains('daste_status')){throw 'test helper'}
 }catch{throw 'MCP local config or privacy marker check failed (path withheld)'}
 Close-McpSetup $panel $d
 Assert-McpBridge 60 'unavailable'
 Set-McpHttp $panel 7
 Assert-McpBridge 70 'unavailable'
 Set-McpHttp $panel 6
 $d=Open-McpSetup $panel
 if(-not (Get-McpField $d 2850).Contains('No tool reply')){throw 'MCP falsely indicated an active client'}
 Test-McpHttpConfig $panel $d $rows
 Set-McpHttp $panel 0
 [void](Wait-For {[DasteTrayFixture]::GetClipboardOwner() -ne $panel -or -not [DasteTrayFixture]::HasText()} 'secret clipboard cleared on stop')
 Assert-McpBridge 90 'unavailable'
 # A socket refusal (not a timeout, exception or unauthorized response)
 # proves that Stop both removed the listener. No credential leaves here.
 $socket=[Net.Sockets.TcpClient]::new()
 try{
  try{$socket.Connect([Net.IPAddress]::Loopback,38473);throw 'MCP listener survived stop'}
  catch [Net.Sockets.SocketException]{if($_.Exception.SocketErrorCode -ne [Net.Sockets.SocketError]::ConnectionRefused){throw}}
 }finally{$socket.Dispose()}
 Start-Sleep -Milliseconds 800
 if([int](Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])") -ne ([int]$rows+2)){throw 'Only the two synthetic cards should have been added'}
 [ordered]@{sha=$env:GITHUB_SHA;default_local=$true;http_default_no=$true;stdio_path=$true;stdio_arguments=$true;copy_requires_click=$true;secret_confirmed=$true;privacy_markers=4;history_unchanged=$true;sync_veto=$true;secret_cleared=$true;http_session=$true;http_live=$true;also_stdio_live=$true;activity_label=$true;stop_revoked=$true} |
  ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Output 'candidate-mcp-onboarding.json') -Encoding utf8
 Note 'MCP: protected config copy, real HTTP handshake and reply, concurrent STDIO, revoke, no config in history'
}
function Test-McpCardDecisions([IntPtr]$panel,[bool]$image,$http=$null){
 $tool=if($image){'daste_read_selected_image'}else{'daste_read_selected_text'}
 $title=if($image){'Share image preview (MCP)'}else{'Share one text (MCP)'}
 $kind=if($image){2}else{1}
 $base=if($image){120}else{100}
 $origin='A local STDIO client'
 if($http){$base+=100;$origin='An authenticated HTTP client, possibly remote'}
 foreach($decision in @(7,6)){
  if($image -or $decision -eq 6){Start-Sleep -Milliseconds 1100} # transport request cooldown
  Note "MCP: $origin, $tool, decision $decision"
  if($http){
   $diagnostic=@{jsonrpc='2.0';id=$base+$decision;method='tools/call';params=@{name='daste_status';arguments=@{}}}|ConvertTo-Json -Compress -Depth 8
   $r=Send-FixtureRpc $diagnostic 200
   try{$m=$r.Content.ReadAsStringAsync().GetAwaiter().GetResult()|ConvertFrom-Json}finally{$r.Dispose()}
   if($m.id -ne ($base+$decision) -or $null -eq $m.result -or $m.result.structuredContent.ageMs -gt 2500){throw 'No current HTTP host'}
   $check=$m.result
  }else{
   $check=Mcp-Request ($base+$decision) 'tools/call' @{name='daste_status';arguments=@{}}
  }
  if($check.isError -or $check.structuredContent.bridge -ne 'live'){throw 'No fresh same-client diagnostic'}
  $request=@{jsonrpc='2.0';id=$base+10+$decision;method='tools/call';params=@{name=$tool;arguments=@{}}}|ConvertTo-Json -Compress -Depth 8
  if($http){
   $body=[Net.Http.StringContent]::new($request,[Text.Encoding]::UTF8,'application/json')
   $reply=$http.Client.PostAsync([string]$http.Url,$body)
  }else{
   $McpBroker.StandardInput.WriteLine($request)
   $McpBroker.StandardInput.Flush()
   $reply=$McpBroker.StandardOutput.ReadLineAsync()
  }
  $menu=[IntPtr]::Zero
  $until=[DateTime]::UtcNow.AddSeconds(6)
  do{
   if($reply.IsCompleted){throw 'Selection returned without local consent'}
   if(-not [DasteTrayFixture]::PostMessage($panel,0x007b,$panel,[IntPtr](-1))){throw 'Cannot open card menu'}
   $m=Wait-For {$h=Window 'DasteModernMenu';if($h -ne [IntPtr]::Zero){$h}} 'actual selected card popup' 3
   if([DasteTrayFixture]::GetProp($panel,'Daste.McpShareMenu').ToInt64() -eq $kind){$menu=$m;break}
   # Never press Enter on an unrelated Paste command while IPC is starting.
   Send-McpKey $m 0x1b
   [void](Wait-For {-not [DasteTrayFixture]::IsWindow($m)} 'ordinary popup dismissed' 2)
  }while([DateTime]::UtcNow -lt $until)
  if($menu -eq [IntPtr]::Zero){throw 'No matching one-time request in popup'}
  if($http){
   # The same STDIO broker answers while an independent HTTP call is
   # awaiting the user's decision. It must not consume the HTTP ticket.
   $parallel=Mcp-Request ($base+50+$decision) 'tools/call' @{name='daste_status';arguments=@{}}
   if($parallel.isError -or $parallel.structuredContent.bridge -cne 'live' -or $parallel.structuredContent.ageMs -gt 2500 -or $reply.IsCompleted){throw 'Pending client isolation failed'}
  }
  Send-McpKey $menu 0x24
  Send-McpKey $menu 0x0d
  Confirm-Mcp $title $origin $decision
  if(-not $reply.Wait(7000)){throw 'Selected card response did not complete'}
  if($http){
   $r=$reply.GetAwaiter().GetResult()
   try{
    if([int]$r.StatusCode -ne 200){throw 'HTTP selection failed'}
    $wire=$r.Content.ReadAsStringAsync().GetAwaiter().GetResult()
   }finally{$r.Dispose();$body.Dispose()}
  }else{$wire=$reply.Result}
  $message=$wire|ConvertFrom-Json
  if($message.id -ne ($base+10+$decision) -or $null -eq $message.result){throw 'Invalid selected card result'}
  if($decision -eq 7){
   if(-not $message.result.isError -or $null -ne $message.result.structuredContent -or $wire.Contains('Daste MCP selected sample') -or $message.result.content.Count -ne 1 -or $message.result.content[0].type -cne 'text' -or $null -ne $message.result.content[0].data -or $message.result.content[0].text -cnotlike 'No approved *'){throw 'Declined request disclosed data'}
  }elseif($image){
   $content=$message.result.content[0]
   $fields=$message.result.structuredContent
   if($message.result.isError -or $content.type -cne 'image' -or $content.mimeType -cne 'image/png' -or -not $fields.preview -or $fields.width -ne 2 -or $fields.height -ne 1){throw 'Invalid synthetic PNG preview result'}
   # Independent PNG validation. The original fixture includes metadata and
   # one fully transparent colored pixel; the preview must contain neither.
   $content.data | & python -I -B -c @'
import base64, struct, sys, zlib
image=base64.b64decode(sys.stdin.read().strip(),validate=True)
assert image[:8]==b'\x89PNG\r\n\x1a\n'
pos=8
for kind in (b'IHDR',b'IDAT',b'IEND'):
    length=int.from_bytes(image[pos:pos+4],'big')
    assert image[pos+4:pos+8]==kind
    data=image[pos+8:pos+8+length]
    assert zlib.crc32(kind+data)==int.from_bytes(image[pos+8+length:pos+12+length],'big')
    if kind==b'IHDR': assert struct.unpack('>IIBBBBB',data)==(2,1,8,2,0,0,0)
    if kind==b'IDAT': assert zlib.decompress(data)==bytes([0,255,0,0,255,255,255])
    if kind==b'IEND': assert not data
    pos+=12+length
assert pos==len(image)
'@
   if($LASTEXITCODE){throw 'PNG preview retained hidden pixels or metadata'}
  }elseif($message.result.isError -or $message.result.structuredContent.text -cne 'Daste MCP selected sample'){
   throw 'Approved response was not the exact one selected card'
  }
 }
}
function Test-McpImageSelection([IntPtr]$panel,$http){
 $search=[DasteTrayFixture]::GetProp($panel,'Daste.SearchEdit')
 if([DasteTrayFixture]::Pid($search) -ne $pidUnderTest -or -not [DasteTrayFixture]::Search($search,'McpNoMatchingFixtureCard')){throw 'No image fixture search'}
 [void](Wait-For {[DasteTrayFixture]::GetProp($panel,'Daste.RenderRows').ToInt64() -eq 1} 'empty search before image fixture')
 $copy=Start-Process -FilePath $Producer -ArgumentList '--ci-copy-mcp-image' -PassThru -NoNewWindow
 try{
  [void](Wait-For {
   (Sql "print(c.execute('SELECT count(*) FROM clips AS c JOIN imported_formats AS f ON f.clip_id=c.id WHERE c.origin=0 AND c.kind=2 AND c.payload IS NOT NULL AND f.format_name=? AND instr(f.bytes,?)>0',('PNG',b'DO-NOT-SHARE')).fetchone()[0])") -eq '1'
  } 'synthetic local PNG card')
 }finally{
  if(-not $copy.HasExited){Stop-Process -Id $copy.Id -Force;$copy.WaitForExit()}
  $copy.Dispose()
 }
 if(-not [DasteTrayFixture]::Search($search,'')){throw 'Could not restore history'}
 [void](Wait-For {[DasteTrayFixture]::GetProp($panel,'Daste.RenderRows').ToInt64() -gt 1} 'fresh history with synthetic PNG')
 Send-McpKey $panel 0x24
 [void](Wait-For {
  [DasteTrayFixture]::GetProp($panel,'Daste.PinnedCount').ToInt64() -gt 0 -and
  [DasteTrayFixture]::GetProp($panel,'Daste.SelectedCard') -eq [DasteTrayFixture]::GetProp($panel,'Daste.PinnedCount')
 } 'newest unpinned synthetic card')
 Test-McpCardDecisions $panel $true
 Test-McpCardDecisions $panel $true $http
 [ordered]@{sha=$env:GITHUB_SHA;native_card=$true;stdio_client=$true;http_client=$true;default_no=$true;decline_sanitized=$true;real_png_preview=$true;metadata_stripped=$true;transparent_rgb_discarded=$true} |
  ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Output 'candidate-mcp-selected-image.json') -Encoding utf8
 Note 'MCP image card: default No, no data on denial, approved preview stripped metadata and hidden color'
}
function Test-McpTextSelection([IntPtr]$panel,$http){
 # A real external producer and the normal search/menu path. No live user
 # clipboard, database mutation, fabricated ticket or hidden grant messages.
 $serial=[DasteTrayFixture]::GetProp($panel,'Daste.AccessToken')
 Send-McpKey $panel 0x1b
 [void](Wait-For {[DasteTrayFixture]::GetProp($panel,'Daste.AccessToken') -ne $serial} 'returned to history')
 $copy=Start-Process -FilePath $Producer -ArgumentList '--ci-copy-mcp-text' -PassThru -NoNewWindow
 try{
  [void](Wait-For {
   (Sql "print(c.execute('SELECT count(*) FROM clips WHERE title=? AND origin=0 AND kind=1 AND payload IS NOT NULL',('Daste MCP selected sample',)).fetchone()[0])") -eq '1'
  } 'synthetic local plain-text card')
 }finally{
  if(-not $copy.HasExited){Stop-Process -Id $copy.Id -Force;$copy.WaitForExit()}
  $copy.Dispose()
 }
 $search=[DasteTrayFixture]::GetProp($panel,'Daste.SearchEdit')
 if([DasteTrayFixture]::Pid($search) -ne $pidUnderTest -or -not [DasteTrayFixture]::Search($search,'Daste MCP selected sample')){throw 'MCP fixture search unavailable'}
 [void](Wait-For {
  [DasteTrayFixture]::GetProp($panel,'Daste.RenderRows').ToInt64() -eq 2 -and
  [DasteTrayFixture]::GetProp($panel,'Daste.SelectedCard').ToInt64() -eq 1
 } 'one visible synthetic card')
 Test-McpCardDecisions $panel $false
 Test-McpCardDecisions $panel $false $http
 [ordered]@{sha=$env:GITHUB_SHA;native_card=$true;stdio_client=$true;http_client=$true;default_no=$true;decline_sanitized=$true;one_text_exact=$true} |
  ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Output 'candidate-mcp-selected-text.json') -Encoding utf8
 Note 'MCP selected card: default No, no data on denial, then exactly one approved synthetic text'
}
function Test-McpSettings {
 $window=Panel
 if($McpBroker.HasExited -or $App.HasExited -or $App.Path -ne $McpBroker.Path){throw 'Different MCP client image'}
 $init=Mcp-Request 2 'initialize' @{protocolVersion='2025-11-25';capabilities=@{};clientInfo=@{name='daste-replay';version='1'}}
 if($init.protocolVersion -ne '2025-11-25'){throw 'MCP initialization failed'}
 $McpBroker.StandardInput.WriteLine('{"jsonrpc":"2.0","method":"notifications/initialized"}')
 $McpBroker.StandardInput.Flush()
 Assert-McpBridge 10 'unavailable' # merely opening the tray page is not opt-in
 if(-not [DasteTrayFixture]::Key($window,0x75)){throw 'MCP settings index failed'}
 [void](Wait-For {[DasteTrayFixture]::GetProp($window,'Daste.SettingsIndexPainted').ToInt64() -eq 1} 'settings categories')
 foreach($key in @(0x24,0x23,0x0d)){if(-not [DasteTrayFixture]::Key($window,$key)){throw 'MCP keyboard navigation failed'}}
 [void](Wait-For {
  [DasteTrayFixture]::GetProp($window,'Daste.SettingsIndex') -eq [IntPtr]::Zero -and
  [DasteTrayFixture]::GetProp($window,'Daste.SettingsPage').ToInt64() -eq 18
 } 'MCP category opened by keyboard')
 Test-McpOnboarding $window
 # Local STDIO is tile 6. Keep the original same-process deny/live/revoke checks.
 foreach($key in @(0x28,0x28,0x28)){Send-McpKey $window $key}
 Set-McpConsent $window 7
 Assert-McpBridge 20 'unavailable'
 Set-McpConsent $window 6
 Assert-McpBridge 30 'live'
 $before=[DasteTrayFixture]::GetProp($window,'Daste.AccessToken')
 if(-not [DasteTrayFixture]::Key($window,0x0d)){throw 'Cannot disable MCP'}
 [void](Wait-For {[DasteTrayFixture]::GetProp($window,'Daste.AccessToken') -ne $before} 'MCP control updated')
 Assert-McpBridge 40 'unavailable'
 Set-McpConsent $window 6
 Assert-McpBridge 50 'live'
 [ordered]@{sha=$env:GITHUB_SHA;protocol='2025-11-25';http_text_approved=$true;http_text_denied=$true;http_image_approved=$true;http_image_denied=$true;http_prompt_origin=$true;parallel_stdio=$true;deleted_session=404;rotated_credential=401;stopped_port_refused=$true;stdio_reenabled=$true} |
  ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Output 'candidate-mcp-http-cards.json') -Encoding utf8
 Note 'MCP tray and category: off, declined, live, revoked, re-enabled on one stdio client'
}
function Acknowledge-Dialog([string]$contains){
 if([string]::IsNullOrWhiteSpace($contains)){throw 'Acknowledgement requires expected message text'}
 $h=Dialog -1 $contains
 $b=[DasteTrayFixture]::SingleAcknowledgeButton($h)
 if($b -eq [IntPtr]::Zero){throw "No unique acknowledge button: $contains"}
 Note ("acknowledge [$contains] button ID="+[DasteTrayFixture]::GetDlgCtrlID($b))
 if(-not [DasteTrayFixture]::Acknowledge($h)){throw "Acknowledgement failed: $contains"}
 [void](Wait-For { -not [DasteTrayFixture]::IsWindow($h) } "acknowledgement [$contains] closed")
}
$aboutVersion='Daste Alpha 240'
# What the user would see, kept with the other results of this run.
function Save-Picture([IntPtr]$window,[string]$name){
 Add-Type -AssemblyName System.Drawing
 if(-not ('DasteWindowRect' -as [type])){
  Add-Type -TypeDefinition @'
using System;using System.Runtime.InteropServices;
public static class DasteWindowRect {
 [StructLayout(LayoutKind.Sequential)] public struct Rect {public int Left,Top,Right,Bottom;}
 [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h,out Rect r);
 public static Rect Get(IntPtr h){Rect r;GetWindowRect(h,out r);return r;}
}
'@
 }
 Start-Sleep -Milliseconds 700 # let animations and the first frame finish
 $r=[DasteWindowRect]::Get($window)
 $bitmap=[Drawing.Bitmap]::new([Math]::Max(1,$r.Right-$r.Left),[Math]::Max(1,$r.Bottom-$r.Top))
 $graphics=[Drawing.Graphics]::FromImage($bitmap)
 try{
  $graphics.CopyFromScreen($r.Left,$r.Top,0,0,$bitmap.Size)
  $bitmap.Save((Join-Path $Output $name),[Drawing.Imaging.ImageFormat]::Png)
 }finally{$graphics.Dispose();$bitmap.Dispose()}
}
function Test-AndroidSettings {
 $page=Settings-Page 20 'Android settings'
 Save-Picture $page 'android-settings.png'
 foreach($key in @(0x27,0x0d)){if(-not [DasteTrayFixture]::Key($page,$key)){throw 'Android settings key failed'}}
 $dialog=Wait-For {$h=Window '#32770' '' 2970;if($h -ne [IntPtr]::Zero){$h}} 'Android setup window'
 Save-Picture $dialog 'android-setup.png'
 if(-not [DasteTrayFixture]::Click($dialog,2970)){throw 'Android code button missing'}
 # An empty code is refused in the window itself, without looking for a phone.
 [void](Wait-For {[DasteTrayFixture]::DialogText($dialog) -match 'six digits|6 \u4f4d\u914d'} 'Android code check')
 if(-not [DasteTrayFixture]::PostMessage($dialog,0x111,[IntPtr]2,[IntPtr]::Zero)){throw 'Android setup close failed'}
 [void](Wait-For {-not [DasteTrayFixture]::IsWindow($dialog)} 'Android setup closed')
 Note 'Android settings page and setup window opened, checked and closed; no phone involved'
}
function Decline-About {
 $h=Wait-For {
  $d=[DasteTrayFixture]::FindDialog($pidUnderTest,'Daste',7,$aboutVersion)
  if($d -ne [IntPtr]::Zero -and [DasteTrayFixture]::AboutChoices($d)){$d}
 } "About [$aboutVersion] with Yes/No and default No"
 if(-not [DasteTrayFixture]::DialogText($h).Contains('%LOCALAPPDATA%\Daste\Diagnostics')){throw 'About diagnostics location missing'}
 Click-Dialog $h 7
 Note "About [$aboutVersion] verified; declined opening diagnostics"
}
function Assert-TrayAction([string]$description){
 [void](Wait-For {
  $result=[DasteTrayFixture]::GetProp($trayOwner,'Daste.TrayActionResult').ToInt64()
  if($result -eq 2){throw "Native tray action failed: $description"}
  $result -eq 1
 } "native tray action completed: $description")
}
function Pick-File([string]$path,[string]$title,[string]$buttonName){
 $h=Wait-For {
  $candidate=[DasteTrayFixture]::FindDialog($pidUnderTest,$title,0,'')
  if($candidate -ne [IntPtr]::Zero){$candidate}
 } "file picker [$title]"
 Note ("located file picker [$title], HWND="+$h)
 try{
  [void](Wait-For {
   if([DasteTrayFixture]::GetForegroundWindow() -eq $h){return $true}
   [void][DasteTrayFixture]::SetForegroundWindow($h)
   return $false
  } "foreground file picker [$title]")
  # Acquire stable focus; the shell can recreate its edit during startup.
  # Retry only the full filename, never a partially entered path or Enter.
  $submitted=$false
  for($attempt=1;$attempt -le 3;$attempt++){
   $edit=Wait-For {
    if([DasteTrayFixture]::GetForegroundWindow() -ne $h){
     [void][DasteTrayFixture]::SetForegroundWindow($h)
     return
    }
    $focused=[DasteTrayFixture]::FocusedFileEdit($h)
    if($focused -eq [IntPtr]::Zero){
     [void][DasteTrayFixture]::TryFileNameMnemonic($h)
     Start-Sleep -Milliseconds 250
     return
    }
    Start-Sleep -Milliseconds 250
    if([DasteTrayFixture]::FocusedFileEdit($h) -eq $focused){$focused}
   } "stable filename focus in [$title]"
   Note ("filename focus attempt "+$attempt+" HWND="+$edit+" id="+[DasteTrayFixture]::GetDlgCtrlID($edit))
   if(-not [DasteTrayFixture]::TryTypeFileName($h,$edit,$path)){
    Note 'filename focus changed before input; reacquiring'
    continue
   }
   $until=[DateTime]::UtcNow.AddSeconds(3)
   do{
    Start-Sleep -Milliseconds 120
    $current=[DasteTrayFixture]::FocusedFileEdit($h)
    if($current -ne [IntPtr]::Zero -and [DasteTrayFixture]::Text($current) -eq $path){
     Start-Sleep -Milliseconds 150
     if([DasteTrayFixture]::TryAcceptFileName($h,$current,$path)){
      $submitted=$true
      Note "verified typed filename and sent Enter [$title] [$path]"
      break
     }
    }
   }while([DateTime]::UtcNow -lt $until)
   if($submitted){break}
   Note 'filename not yet committed; reacquiring and replacing full text'
  }
  if(-not $submitted){throw "Could not enter and accept exact filename in [$title] after three attempts"}
  [void](Wait-For { -not [DasteTrayFixture]::IsWindow($h) } "file picker [$title] closed")
  Note "file picker [$title] closed"
 }catch{
  if([DasteTrayFixture]::IsWindow($h)){Note ("File dialog controls: "+[DasteTrayFixture]::Controls($h))}
  throw
 }
}
if($Preflight){
 # Fail fast before compiling Daste if real Win32 file-dialog automation is broken.
 $folder=Join-Path $env:RUNNER_TEMP ('daste-picker-'+[Guid]::NewGuid().ToString('N'))
 [void](New-Item -ItemType Directory -Path $folder)
 $target=Join-Path $folder 'probe.db'
 try{
  $dbFilter="SQLite backup (*.db)`0*.db`0`0"
  $probe=[DasteTrayFixture+PickerProbe]::new('Daste backup database',$folder,$true,$dbFilter)
  Pick-File $target 'Daste backup database' 'Save'
  if(-not $probe.Join(5000) -or -not $probe.Accepted -or $probe.Chosen -ne $target){throw "Save probe failed: $($probe.Error) $($probe.Failure) [$($probe.Chosen)]"}
  [IO.File]::WriteAllText($target,'fixture')
  $restoreFilter="Clipboard history or native backup (*.db)`0*.db`0All files`0*.*`0`0"
  $probe=[DasteTrayFixture+PickerProbe]::new('Daste restore history',$folder,$false,$restoreFilter)
  Pick-File $target 'Daste restore history' 'Open'
  if(-not $probe.Join(5000) -or -not $probe.Accepted -or $probe.Chosen -ne $target){throw "Open probe failed: $($probe.Error) $($probe.Failure) [$($probe.Chosen)]"}
  $iniTarget=Join-Path $folder 'probe.ini'
  [IO.File]::WriteAllText($iniTarget,'[Ditto]')
  $iniFilter="Daste / Ditto settings (*.Settings;*.ini)`0*.Settings;*.ini`0`0"
  $probe=[DasteTrayFixture+PickerProbe]::new('Daste import preferences',$folder,$false,$iniFilter)
  Pick-File $iniTarget 'Daste import preferences' 'Open'
  if(-not $probe.Join(5000) -or -not $probe.Accepted -or $probe.Chosen -ne $iniTarget){throw "Preferences probe failed: $($probe.Error) $($probe.Failure) [$($probe.Chosen)]"}
  Note 'PASS real Win32 save, restore and preferences dialog preflight'
  # Exercise the same acknowledgment helper with actual MB_OK dialogs
  # both with and without an icon, then check explicit YES/NO separately.
  foreach($flags in @(0,64,48)){
   $message="Daste acknowledgment preflight $flags"
   $probe=[DasteTrayFixture+MessageProbe]::new($message,'Daste',$flags)
   Acknowledge-Dialog $message
   if(-not $probe.Join(5000) -or $probe.Result -notin @(1,2)){throw "Acknowledgment probe failed: $flags result=$($probe.Result)"}
  }
  $message='Daste explicit confirmation preflight'
  $probe=[DasteTrayFixture+MessageProbe]::new($message,'Daste',292)
  Click-Dialog (Dialog 6 $message) 6
  if(-not $probe.Join(5000) -or $probe.Result -ne 6){throw "YES probe failed: $($probe.Result)"}
  $message='Daste explicit source choice preflight'
  $probe=[DasteTrayFixture+MessageProbe]::new($message,'Daste',291)
  Click-Dialog (Dialog 7 $message) 7
  if(-not $probe.Join(5000) -or $probe.Result -ne 7){throw "NO probe failed: $($probe.Result)"}
  $message="$aboutVersion`n`n%LOCALAPPDATA%\Daste\Diagnostics`n`nOpen the local diagnostics folder?"
  $probe=[DasteTrayFixture+MessageProbe]::new($message,'Daste',0x144) # MB_YESNO | MB_DEFBUTTON2 | MB_ICONINFORMATION
  Decline-About
  if(-not $probe.Join(5000) -or $probe.Result -ne 7){throw "About probe failed: $($probe.Result)"}
  Note 'PASS native single-button and explicit confirmation preflight'
 }catch{Trace-Windows;throw}
 finally{Remove-Item -LiteralPath $folder -Recurse -Force -ErrorAction SilentlyContinue}
 return
}
function Sql([string]$code,[string[]]$parameters=@()){
 $value=& python -c "import sqlite3,sys; c=sqlite3.connect(sys.argv[1],timeout=5); $code" $Database @parameters
 if($LASTEXITCODE){throw "SQL fixture assertion failed: $code"}
 return ($value -join [Environment]::NewLine).Trim()
}
# All effects stay in this disposable profile. Use an absolute new
# filename in the evidence directory, not the user's history location.
try{
 Select-Tray 1
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.RenderRows') -ne [IntPtr]::Zero){$true}} 'history panel render')
 Select-Tray 2
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.SettingsPage') -eq [IntPtr]1){$true}} 'settings page')
 Select-Tray 4
 $h=Settings-Page 7 'shortcut settings'
 # Primary activation > last entry lists what Windows actually registered.
 if(-not [DasteTrayFixture]::Key($h,0x0d)){throw 'Primary shortcut menu key failed'}
 Choose-Menu 0 -Last
 $h=Wait-For {$x=Window '#32770' 'Daste.GlobalHotkeyDialog' 2;if($x -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($x,'Daste.HotkeyRows').ToInt64() -ge 30){$x}} 'global hotkey rows'
 Click-Dialog $h 2
 Select-Tray 5
 $h=Dialog 6
 Click-Dialog $h 6
 $copy=Start-Process -FilePath $Producer -ArgumentList '--ci-copy-tray-save' -PassThru -NoNewWindow
 try{
  [void](Wait-For {[DasteTrayFixture]::Pid([DasteTrayFixture]::GetClipboardOwner()) -eq $copy.Id} 'actual fixture clipboard owner')
  Start-Sleep -Milliseconds 500
  if((Sql "print(c.execute('SELECT count(*) FROM clips WHERE title=?',('CI tray manual save',)).fetchone()[0])") -ne '0'){throw 'Pause capture failed'}
  Select-Tray 11
  [void](Wait-For {(Sql "print(c.execute('SELECT count(*) FROM clips WHERE title=?',('CI tray manual save',)).fetchone()[0])") -eq '1'} 'manual save while capture paused')
 }finally{if(-not $copy.HasExited){Stop-Process -Id $copy.Id -Force;$copy.WaitForExit()}}
 Select-Tray 5
 Click-Dialog (Dialog 6) 6
 Note 'capture paused; actual manual save committed; capture resumed'
 # Retain the manual clip and all protected data in a real SQLite backup.
 $backup=Join-Path $Output 'tray-history-backup.db'
 if(Test-Path -LiteralPath $backup){throw 'Backup path already exists'}
 $before=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])"
 Open-DatabaseMenu
 Choose-Menu 0
 Pick-File $backup 'Daste backup database' 'Save'
 Acknowledge-Dialog 'Snapshot saved.'
 if(-not(Test-Path -LiteralPath $backup -PathType Leaf)){throw 'Backup missing'}
 $null=Sql "b=sqlite3.connect(sys.argv[2]); assert b.execute('PRAGMA integrity_check').fetchone()[0]=='ok'; assert b.execute('SELECT count(*) FROM clips').fetchone()[0]==int(sys.argv[3]); assert b.execute('SELECT count(*) FROM clips WHERE title=?',('CI tray manual save',)).fetchone()[0]==1" @($backup,$before)
 $hash=(Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash
 Note "backup integrity and record count $before"
 # Real retention cleanup on the synthetic fixture. Reset rules before
 # recovery; existing protected group and buffer entries must survive.
 $null=Sql "c.execute('INSERT OR REPLACE INTO native_settings VALUES(?,0,1,NULL)',('DasteNativeLimitEnabled',)); c.execute('INSERT OR REPLACE INTO native_settings VALUES(?,0,1,NULL)',('DasteNativeMaxEntries',)); c.commit()"
 Open-DatabaseMenu
 Choose-Menu 2
 Click-Dialog (Dialog 6 'Retention permanently deletes') 6
 Acknowledge-Dialog 'Entries removed:'
 $after=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0]); assert c.execute('SELECT count(*) FROM native_copy_buffers').fetchone()[0]==5; assert c.execute('SELECT count(*) FROM clips WHERE is_group=1 AND title=?',('CI shortcut group',)).fetchone()[0]==1"
 if([int]$after -ge [int]$before){throw 'Retention did not remove eligible history'}
 $null=Sql "c.execute('UPDATE native_settings SET number=0 WHERE key=?',('DasteNativeLimitEnabled',)); c.commit()"
 Note "retention $before -> $after with protected records"
 Open-DatabaseMenu
 Choose-Menu 1
 Pick-File $backup 'Daste restore history' 'Open'
 Click-Dialog (Dialog 6 'Merge legacy history or native backup') 6
 Acknowledge-Dialog 'Imported '
 $recovered=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])"
 if([int]$recovered -ne ([int]$before+[int]$after) -or (Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash -ne $hash){throw 'Backup recovery count or source integrity mismatch'}
 Note "recovery $recovered records; source SHA256 unchanged"
 # The remaining entries: right target, and nothing changes on cancel.
 $kept=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])"
 Select-Tray 14
 Cancel-Titled 'New clip'
 Select-Tray 15
 Cancel-Titled 'Import clip file...'
 Open-DatabaseMenu
 Choose-Menu 3
 Click-Dialog (Dialog 7 'Permanently delete all non-favorite') 7
 if((Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])") -ne $kept){throw 'Cancelled tray actions changed history'}
 # A second command while a dialog is open must not stack another one.
 Select-Tray 14
 $first=Wait-For {$x=[DasteTrayFixture]::FindDialog($pidUnderTest,'New clip',2,'');if($x -ne [IntPtr]::Zero){$x}} 'new clip dialog'
 Select-Tray 15
 Start-Sleep -Milliseconds 1500
 if([DasteTrayFixture]::FindDialog($pidUnderTest,'Import clip file...',2,'') -ne [IntPtr]::Zero -or -not [DasteTrayFixture]::IsWindow($first)){throw 'Tray stacked a second dialog'}
 Click-Dialog $first 2
 # Explicit portable preference import, using normal source and scope
 # choice dialogs. Do not read real registry keys in this test.
 $ini=Join-Path $Output 'tray-fixture.ini'
 ("[Ditto]"+[Environment]::NewLine+"MultiPasteReverse=1"+[Environment]::NewLine) | Set-Content -LiteralPath $ini -Encoding ascii
 $iniHash=(Get-FileHash -LiteralPath $ini -Algorithm SHA256).Hash
 $null=Sql "c.execute('DELETE FROM native_settings WHERE key=?',('DasteNativeReverseMultiPaste',)); c.commit()"
 Open-DatabaseMenu
 Choose-Menu 0 -Last
 Click-Dialog (Dialog 7 'Choose legacy preferences source.') 7
 Pick-File $ini 'Daste import preferences' 'Open'
 Click-Dialog (Dialog 7 'Import missing appearance') 7
 Acknowledge-Dialog 'Imported:'
 if((Sql "print(c.execute('SELECT number FROM native_settings WHERE key=?',('DasteNativeReverseMultiPaste',)).fetchone()[0])") -ne '1' -or (Get-FileHash -LiteralPath $ini -Algorithm SHA256).Hash -ne $iniHash){throw 'Settings import failed or source changed'}
 Note 'actual preference import saved mapped key'
 Select-Tray 8
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.SettingsPage') -eq [IntPtr]14){$true}} 'sync settings')
 Select-Tray 17
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.SettingsPage') -eq [IntPtr]18){$true}} 'MCP settings')
 Test-McpSettings
 Select-Tray 18
 [void](Settings-Page 19 'iPhone settings')
 Select-Tray 20
 Test-AndroidSettings
 Select-Tray 9
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.UpdateView') -eq [IntPtr]2){$true}} 'update page')
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.RemoteManualRequested') -eq [IntPtr]1){$true}} 'manual update request')
 Note 'sync settings and manual update request reached; no server response asserted'
 Select-Tray 10
 Decline-About
 Select-Tray 3
 if(-not $App.WaitForExit(15000) -or $App.ExitCode -ne 0){throw 'Normal tray exit failed'}
 Note 'PASS all 13 tray commands via actual menu and dialogs'
}catch{Note "FAIL $($_.Exception.Message)";Trace-Windows;throw}
