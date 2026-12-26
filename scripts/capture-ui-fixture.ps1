# Explicitly disposable runner profile. Captures only the Daste window, never the desktop.
param([Parameter(Mandatory=$true)][string]$BuildOutput,[Parameter(Mandatory=$true)][string]$Output,[switch]$VerifyInteractions,[switch]$VerifyBoards,[switch]$VerifySettings,[switch]$VerifyLayout,[switch]$VerifyVisual,[switch]$CaptureVariants,[switch]$VerifyLiveClipboard,[switch]$VerifyCoreChinese,[switch]$VerifyFocusDismiss,[switch]$VerifyPinned,[switch]$VerifyRealPaste)
$ErrorActionPreference='Stop'
if (-not $env:GITHUB_ACTIONS -or -not $env:RUNNER_TEMP) { throw 'GitHub Actions disposable runner only' }
$dir=Join-Path $env:RUNNER_TEMP ("daste-panel-smoke-"+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $dir | Out-Null
Copy-Item (Join-Path $BuildOutput '*') $dir -Recurse
New-Item -ItemType File -Force (Join-Path $dir 'portable') | Out-Null
@('[Daste]','DBPath3=Ditto.db','ConnectedToClipboard=0','EnsureConnected2=0','DisableRecieve=1','AllowFriends=0','CheckForUpdates=0','ShowStartupMessage=0','PromptWhenDeletingClips=1','DasteAppearance=1','DasteAnimations=0','DittoHotKey=704','DasteAcrylic=0','DasteAcrylicTint=20','DasteUiAutoUpdate=0','DastePanelWidth=96','DasteCacheMiB=4','DastePanelHeight=386','DasteCardWidth=220') | Set-Content (Join-Path $dir 'Daste.Settings') -Encoding Unicode
Add-Type -AssemblyName System.Drawing.Common
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class DasteCapture {
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool OpenClipboard(IntPtr owner);
 [DllImport("user32.dll")] private static extern bool CloseClipboard();
 [DllImport("user32.dll")] private static extern bool EmptyClipboard();
 [DllImport("user32.dll")] private static extern IntPtr SetClipboardData(uint format,IntPtr memory);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern uint RegisterClipboardFormat(string format);
 [DllImport("kernel32.dll")] private static extern IntPtr GlobalAlloc(uint flags,UIntPtr bytes);
 [DllImport("kernel32.dll")] private static extern IntPtr GlobalLock(IntPtr memory);
 [DllImport("kernel32.dll")] private static extern bool GlobalUnlock(IntPtr memory);
 [DllImport("kernel32.dll")] private static extern IntPtr GlobalFree(IntPtr memory);
 private static bool PutClipboardBytes(uint format,byte[] data){
   var h=GlobalAlloc(2,(UIntPtr)data.Length);if(h==IntPtr.Zero)return false;
   var p=GlobalLock(h);if(p==IntPtr.Zero){GlobalFree(h);return false;}
   Marshal.Copy(data,0,p,data.Length);GlobalUnlock(h);
   if(SetClipboardData(format,h)!=IntPtr.Zero)return true;
   GlobalFree(h);return false;
 }
 public static bool WritePrivateClipboard(IntPtr owner,string value,string marker,byte[] data){
   uint format=RegisterClipboardFormat(marker);if(format==0||owner==IntPtr.Zero)return false;
   for(int i=0;i<30;i++){
     if(!OpenClipboard(owner)){System.Threading.Thread.Sleep(30);continue;}
     try{return EmptyClipboard()&&PutClipboardBytes(format,data)&&PutClipboardBytes(13,Encoding.Unicode.GetBytes(value+"\0"));}
     finally{CloseClipboard();}
   }
   return false;
 }
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumChildWindows(IntPtr parent,EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassName(IntPtr hwnd,StringBuilder cls,int max);
 [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr hwnd);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd,out RECT rect);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd,out RECT rect);
 [DllImport("user32.dll")] public static extern bool InvalidateRect(IntPtr hwnd,IntPtr rect,bool erase);
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hwnd,IntPtr after,int x,int y,int cx,int cy,uint flags);
 public static bool OutsidePanel(IntPtr child,IntPtr parent){RECT a,b;return GetWindowRect(child,out a)&&GetWindowRect(parent,out b)&&(a.Right<=b.Left||a.Left>=b.Right||a.Bottom<=b.Top||a.Top>=b.Bottom);}
 public static bool PhysicalClickControl(IntPtr hwnd){
   RECT r;if(!IsWindowVisible(hwnd)||!IsWindowEnabled(hwnd)||!GetWindowRect(hwnd,out r))return false;
   var p=new Point{X=(r.Left+r.Right)/2,Y=(r.Top+r.Bottom)/2};
   if(WindowFromPoint(p)!=hwnd||!SetCursorPos(p.X,p.Y))return false;
   mouse_event(2,0,0,0,UIntPtr.Zero);mouse_event(4,0,0,0,UIntPtr.Zero);return true;
 }
 public static bool DoubleClick(IntPtr hwnd,int x,int y){var lp=(IntPtr)((y<<16)|(x&65535));return PostMessage(hwnd,0x203,(IntPtr)1,lp)&&PostMessage(hwnd,0x202,IntPtr.Zero,lp);}
 [StructLayout(LayoutKind.Sequential)] private struct Point {public int X,Y;}
 [DllImport("user32.dll")] private static extern bool ClientToScreen(IntPtr hwnd,ref Point point);
 [DllImport("user32.dll")] private static extern IntPtr WindowFromPoint(Point point);
 [DllImport("user32.dll")] private static extern IntPtr GetDC(IntPtr hwnd);
 [DllImport("user32.dll")] private static extern int ReleaseDC(IntPtr hwnd,IntPtr dc);
 [DllImport("gdi32.dll")] private static extern uint GetPixel(IntPtr dc,int x,int y);
 public static uint PanelPixel(IntPtr hwnd){
   var p=new Point {X=30,Y=64};
   if(!ClientToScreen(hwnd,ref p)||WindowFromPoint(p)!=hwnd)return uint.MaxValue;
   var dc=GetDC(IntPtr.Zero);
   try{return GetPixel(dc,p.X,p.Y);}finally{ReleaseDC(IntPtr.Zero,dc);}
 }
 [DllImport("user32.dll",EntryPoint="GetWindowLongW")] private static extern int InputStyle(IntPtr hwnd,int index);
 public static bool InputEdgesRemoved(IntPtr hwnd){
   return (InputStyle(hwnd,-16)&0x00800000)==0&&(InputStyle(hwnd,-20)&0x00020201)==0;
 }
 public static uint InlineTextBlankPixel(IntPtr dialog,int id){
   var child=GetDlgItem(dialog,id);RECT r;
   if(child==IntPtr.Zero||!GetWindowRect(child,out r))return uint.MaxValue;
   return ScreenPixel(r.Right-8,(r.Top+r.Bottom)/2);
 }
 public static IntPtr FindHotkeyDialog(uint processId,IntPtr owner){
   IntPtr result=IntPtr.Zero;EnumWindows((hwnd,arg)=>{uint pid;GetWindowThreadProcessId(hwnd,out pid);
    if(pid==processId&&IsWindowVisible(hwnd)&&GetWindow(hwnd,4)==owner&&GetDlgItem(hwnd,2310)!=IntPtr.Zero){result=hwnd;return false;}return true;},IntPtr.Zero);return result;
 }
 [DllImport("dwmapi.dll")] private static extern int DwmFlush();
 public static void FlushDesktop(){DwmFlush();}
 public static int ColorDistance(uint a,uint b){
   if(a==uint.MaxValue||b==uint.MaxValue)return -1;
   int d=0;for(int i=0;i<24;i+=8)d+=Math.Abs((int)((a>>i)&255)-(int)((b>>i)&255));return d;
 }
 public static uint PreviewBlankPixel(IntPtr edit){
   RECT r;if(edit==IntPtr.Zero||!GetWindowRect(edit,out r))return uint.MaxValue;
   return ScreenPixel(r.Right-Math.Max(8,(r.Right-r.Left)/5),r.Top+(r.Bottom-r.Top)*3/4);
 }
 public static uint InlineNumberBlankPixel(IntPtr dialog,int id){
   var child=GetDlgItem(dialog,id);RECT r;
   if(child==IntPtr.Zero||!GetWindowRect(child,out r))return uint.MaxValue;
   return ScreenPixel(r.Left+4,(r.Top+r.Bottom)/2);
 }
 public static uint InlineNumberReferencePixel(IntPtr dialog,int id){
   var child=GetDlgItem(dialog,id);RECT r;
   if(child==IntPtr.Zero||!GetWindowRect(child,out r))return uint.MaxValue;
   // Adjacent to the left blank part of the numeric field, on the same
   // material and row, rather than a remote margin or another control.
   return ScreenPixel(r.Left-5,(r.Top+r.Bottom)/2);
 }
 public static uint ControlBlankPixel(IntPtr dialog,int id,bool slider){
   var child=GetDlgItem(dialog,id);RECT r;
   if(child==IntPtr.Zero||!GetWindowRect(child,out r))return uint.MaxValue;
   return ScreenPixel(slider?(r.Left+r.Right)/2:r.Right-8,slider?r.Top+2:(r.Top+r.Bottom)/2);
 }
 public static uint DialogMarginPixel(IntPtr hwnd){
   var p=new Point {X=10,Y=35};if(!ClientToScreen(hwnd,ref p))return uint.MaxValue;
   return ScreenPixel(p.X,p.Y);
 }
 // Verify fractional edge coverage on the real desktop. A hard HRGN
 // produces only outside/inside samples, even with identical radii.
 public static int SmoothCornerCoverage(IntPtr dialog,int radius){
   RECT r;if(radius<6||radius>100||!GetWindowRect(dialog,out r))return -1;
   var dc=GetDC(IntPtr.Zero);if(dc==IntPtr.Zero)return -1;
   try{
     uint outside=GetPixel(dc,r.Left-3,r.Top+2);
     uint inside=GetPixel(dc,r.Left+radius+2,r.Top+2);
     uint tip=GetPixel(dc,r.Left+1,r.Top+1);
     if(outside==uint.MaxValue||inside==uint.MaxValue||tip==uint.MaxValue)return -1;
     int[] a=new int[3],b=new int[3];double contrast=0,tipError=0;
     for(int c=0;c<3;c++){a[c]=(int)((outside>>(8*c))&255);b[c]=(int)((inside>>(8*c))&255);double d=b[c]-a[c];contrast+=d*d;double e=(int)((tip>>(8*c))&255)-a[c];tipError+=e*e;}
     if(contrast<900)return -2;
     if(tipError>Math.Max(225,contrast*.06))return -3;
     int partial=0;
     for(int y=1;y<radius;y++)for(int x=1;x<radius;x++){
       double dx=radius-x-.5,dy=radius-y-.5;
       if(Math.Abs(Math.Sqrt(dx*dx+dy*dy)-radius)>1.25)continue;
       uint p=GetPixel(dc,r.Left+x,r.Top+y);if(p==uint.MaxValue)return -1;
       double dot=0;
       for(int c=0;c<3;c++)dot+=((int)((p>>(8*c))&255)-a[c])*(b[c]-a[c]);
       double alpha=dot/contrast;if(alpha>.08&&alpha<.92)partial++;
     }
     return partial;
   }finally{ReleaseDC(IntPtr.Zero,dc);}
 }
 public static uint ScreenPixel(int x,int y){
   var dc=GetDC(IntPtr.Zero);
   try{return GetPixel(dc,x,y);}finally{ReleaseDC(IntPtr.Zero,dc);}
 }
 [DllImport("user32.dll")] private static extern bool SetCursorPos(int x,int y);
 [DllImport("user32.dll")] private static extern void mouse_event(uint flags,uint x,uint y,uint data,UIntPtr extra);
 public static bool ClickTwice(IntPtr hwnd,int x,int y){
   var p=new Point {X=x,Y=y};
   if(!ClientToScreen(hwnd,ref p)||!SetCursorPos(p.X,p.Y))return false;
   for(int i=0;i<2;i++){mouse_event(2,0,0,0,UIntPtr.Zero);mouse_event(4,0,0,0,UIntPtr.Zero);}
   return true;
 }
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hwnd,IntPtr dc,uint flags);
 [DllImport("user32.dll",EntryPoint="PostMessageW",ExactSpelling=true)] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 [DllImport("user32.dll")] public static extern bool IsWindowUnicode(IntPtr hwnd);
 [StructLayout(LayoutKind.Sequential)] private struct SearchNotify {public IntPtr hwndFrom;public UIntPtr idFrom;public uint code;public uint detail;}
 public static bool SearchCompositionNotice(IntPtr panel,IntPtr edit,bool start){
   // WM_NOTIFY cannot be marshalled across processes by SendMessage.
   // Use native IME messages on the actual editor instead.
   return PostMessage(edit,start?0x10Du:0x10Eu,IntPtr.Zero,IntPtr.Zero);
 }
 public static bool TypeText(IntPtr hwnd,string text){if(!IsWindowUnicode(hwnd))return false;foreach(char c in text)if(!PostMessage(hwnd,0x102,(IntPtr)(int)c,(IntPtr)1))return false;return true;}
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr hwnd,string name);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr hwnd,int id);
 [DllImport("user32.dll")] private static extern int GetWindowRgn(IntPtr hwnd,IntPtr region);
 [DllImport("gdi32.dll")] private static extern IntPtr CreateRectRgn(int l,int t,int r,int b);
 [DllImport("gdi32.dll")] private static extern bool DeleteObject(IntPtr objectHandle);
 [DllImport("user32.dll")] private static extern bool GetLayeredWindowAttributes(IntPtr hwnd,out uint key,out byte alpha,out uint flags);
 public static bool OwnedTextGeometry(IntPtr panel,IntPtr host,IntPtr edit,int id){
   RECT a,b;
   return host!=IntPtr.Zero&&edit!=IntPtr.Zero&&GetProp(host,"Daste.OwnedTextSurface").ToInt64()==1
     &&GetWindow(host,4)==panel&&GetDlgItem(host,id)==edit&&GetWindowRect(host,out a)&&GetWindowRect(edit,out b)
     &&a.Left==b.Left&&a.Top==b.Top&&a.Right==b.Right&&a.Bottom==b.Bottom&&!OutsidePanel(edit,panel);
 }
 public static bool SearchIsolated(IntPtr panel,IntPtr edit){var host=GetProp(panel,"Daste.SearchHost");return host!=IntPtr.Zero&&GetWindow(host,4)==panel&&GetDlgItem(host,100)==edit;}
 public static bool SearchKeyed(IntPtr hwnd,uint expected){uint key,flags;byte alpha;bool ok=GetLayeredWindowAttributes(hwnd,out key,out alpha,out flags);Console.WriteLine("Search layered attributes: read={0}, flags=0x{1:X}, alpha={2}, key=0x{3:X6}, expected=0x{4:X6}",ok,flags,alpha,key,expected);return ok&&(flags&3)==3&&alpha==255&&key==expected;}
 public static bool SearchAvailable(IntPtr panel,IntPtr edit){return IsWindow(edit)&&Visible(panel)&&GetProp(panel,"Daste.SearchWidth").ToInt64()>0&&!OutsidePanel(edit,panel);}
 public static bool SearchSurfaceEmpty(IntPtr hwnd){IntPtr r=CreateRectRgn(0,0,0,0);if(r==IntPtr.Zero)return false;try{return GetWindowRgn(hwnd,r)==1;}finally{DeleteObject(r);}}
 [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hwnd);
 [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr hwnd);
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
 [DllImport("kernel32.dll")] private static extern uint GetCurrentThreadId();
 [DllImport("user32.dll")] private static extern bool AttachThreadInput(uint attach,uint attachTo,bool attachState);
 [DllImport("user32.dll")] private static extern bool BringWindowToTop(IntPtr hwnd);
 [DllImport("user32.dll")] private static extern IntPtr SetActiveWindow(IntPtr hwnd);
 [DllImport("user32.dll")] private static extern IntPtr SetFocus(IntPtr hwnd);
 [DllImport("user32.dll")] private static extern bool ShowWindow(IntPtr hwnd,int command);
 public static bool ActivateForeground(IntPtr hwnd){
   uint current=GetCurrentThreadId(),pid=0;
   uint foregroundThread=GetWindowThreadProcessId(GetForegroundWindow(),out pid);
   bool attached=foregroundThread!=0&&foregroundThread!=current&&AttachThreadInput(current,foregroundThread,true);
   try{
     ShowWindow(hwnd,5);BringWindowToTop(hwnd);SetForegroundWindow(hwnd);SetActiveWindow(hwnd);SetFocus(hwnd);
     return GetForegroundWindow()==hwnd;
   }finally{if(attached)AttachThreadInput(current,foregroundThread,false);}
 }
 [DllImport("user32.dll",EntryPoint="IsWindowVisible")] public static extern bool Visible(IntPtr hwnd);
 [DllImport("user32.dll",EntryPoint="SendMessageTimeoutW",CharSet=CharSet.Unicode)] private static extern IntPtr SetTextMessage(IntPtr hwnd,uint msg,IntPtr wp,string text,uint flags,uint timeout,out IntPtr result);
 [DllImport("user32.dll",EntryPoint="SendMessageTimeoutW",CharSet=CharSet.Unicode)] private static extern IntPtr GetTextMessage(IntPtr hwnd,uint msg,IntPtr wp,StringBuilder text,uint flags,uint timeout,out IntPtr result);
 public static string WindowClass(IntPtr hwnd){var cls=new StringBuilder(256);GetClassName(hwnd,cls,cls.Capacity);return cls.ToString();}
 public static bool SetText(IntPtr hwnd,string text){IntPtr result;return SetTextMessage(hwnd,0xC,IntPtr.Zero,text,2,3000,out result)!=IntPtr.Zero&&result!=IntPtr.Zero;}
 public static string GetText(IntPtr hwnd){var b=new StringBuilder(8192);IntPtr result;return GetTextMessage(hwnd,0xD,(IntPtr)b.Capacity,b,2,3000,out result)!=IntPtr.Zero?b.ToString():null;}
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode)] public static extern uint GetPrivateProfileInt(string section,string key,int fallback,string file);
 public static bool Move(IntPtr hwnd,int x,int y){return PostMessage(hwnd,0x200,IntPtr.Zero,(IntPtr)((y<<16)|(x&65535)));}
 [DllImport("user32.dll")] private static extern void keybd_event(byte vk,byte scan,uint flags,UIntPtr extra);
 [DllImport("user32.dll")] private static extern uint MapVirtualKeyW(uint code,uint mapType);
 [StructLayout(LayoutKind.Sequential)] private struct GuiThreadInfo {
   public uint Size,Flags;public IntPtr Active,Focus,Capture,MenuOwner,MoveSize,Caret;public RECT CaretRect;
 }
 [DllImport("user32.dll")] private static extern bool GetGUIThreadInfo(uint thread,ref GuiThreadInfo info);
 [DllImport("user32.dll",EntryPoint="SendMessageTimeoutW",ExactSpelling=true)] private static extern IntPtr SendValueMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp,uint flags,uint timeout,out IntPtr result);
 public static bool HasKeyboardFocus(IntPtr hwnd){
   uint pid;uint thread=GetWindowThreadProcessId(hwnd,out pid);
   var info=new GuiThreadInfo{Size=(uint)Marshal.SizeOf(typeof(GuiThreadInfo))};
   return thread!=0&&GetGUIThreadInfo(thread,ref info)&&info.Focus==hwnd&&GetForegroundWindow()==info.Active;
 }
 public static bool UsesTsf(IntPtr hwnd){IntPtr result;return WindowClass(hwnd)=="RICHEDIT50W" && SendValueMessage(hwnd,0x0400+205,IntPtr.Zero,IntPtr.Zero,2,3000,out result)!=IntPtr.Zero && (result.ToInt64() & 0x00010000)!=0;}
 public static int Selection(IntPtr hwnd){
   IntPtr result;
   if(SendValueMessage(hwnd,0xB0,IntPtr.Zero,IntPtr.Zero,2,3000,out result)==IntPtr.Zero)return -1;
   return unchecked((int)result.ToInt64());
 }
 public static bool PhysicalKey(IntPtr hwnd,byte key){
   if(!HasKeyboardFocus(hwnd))return false;
   byte scan=(byte)MapVirtualKeyW(key,0);
   uint flags=(key>=0x21&&key<=0x28)||key==0x2D||key==0x2E?1u:0u;
   keybd_event(key,scan,flags,UIntPtr.Zero);keybd_event(key,scan,flags|2u,UIntPtr.Zero);
   return true;
 }
 [DllImport("user32.dll")] public static extern bool RegisterHotKey(IntPtr hwnd,int id,uint mods,uint vk);
 [DllImport("user32.dll")] public static extern bool UnregisterHotKey(IntPtr hwnd,int id);
 public static void OpenHotkey(){keybd_event(0x11,0,0,UIntPtr.Zero);keybd_event(0,0x29,8,UIntPtr.Zero);keybd_event(0,0x29,10,UIntPtr.Zero);keybd_event(0x11,0,2,UIntPtr.Zero);}
 public static bool Click(IntPtr hwnd,int x,int y){var lp=(IntPtr)((y<<16)|(x&65535));return PostMessage(hwnd,0x201,(IntPtr)1,lp)&&PostMessage(hwnd,0x202,IntPtr.Zero,lp);}
 public static bool DragHeight(IntPtr hwnd,int x,int startY,int delta){var first=(IntPtr)(((startY&65535)<<16)|(x&65535));var move=(IntPtr)((((startY+delta)&65535)<<16)|(x&65535));return PostMessage(hwnd,0x201,(IntPtr)1,first)&&PostMessage(hwnd,0x200,(IntPtr)1,move)&&PostMessage(hwnd,0x202,IntPtr.Zero,first);}
 public static bool Wheel(IntPtr hwnd,int delta,bool horizontal){return PostMessage(hwnd,horizontal?0x20Eu:0x20Au,(IntPtr)((delta&65535L)<<16),IntPtr.Zero);}
 public static bool Key(IntPtr hwnd,int key){return PostMessage(hwnd,0x100,(IntPtr)key,IntPtr.Zero)&&PostMessage(hwnd,0x101,(IntPtr)key,IntPtr.Zero);}

 [StructLayout(LayoutKind.Sequential)] public struct RECT {public int Left,Top,Right,Bottom;}
 [DllImport("dwmapi.dll")] private static extern int DwmGetWindowAttribute(IntPtr hwnd,uint attribute,out uint value,uint size);
 public static int PopupBackdrop(IntPtr hwnd){uint value;return DwmGetWindowAttribute(hwnd,38,out value,4)==0?(int)value:-1;}
 public static IntPtr FindPrompt(uint processId,IntPtr owner) {
   IntPtr result=IntPtr.Zero;EnumWindows((hwnd,arg)=>{uint pid;GetWindowThreadProcessId(hwnd,out pid);
    if(pid==processId&&IsWindowVisible(hwnd)&&GetWindow(hwnd,4)==owner&&GetProp(hwnd,"Daste.PromptButtons")!=IntPtr.Zero){result=hwnd;return false;}return true;},IntPtr.Zero);return result;
 }
 public static int TrackbarPosition(IntPtr slider){
   IntPtr result;return SendValueMessage(slider,0x400,IntPtr.Zero,IntPtr.Zero,2,3000,out result)!=IntPtr.Zero?result.ToInt32():-1;
 }
 public static bool SetTrackbar(IntPtr dialog,int id,int value){
   var slider=GetDlgItem(dialog,id);IntPtr result;
   return slider!=IntPtr.Zero&&IsWindowEnabled(slider)&&SendValueMessage(slider,0x405,(IntPtr)1,(IntPtr)value,2,3000,out result)!=IntPtr.Zero&&PostMessage(dialog,0x114,(IntPtr)5,slider);
 }
 public static IntPtr FindTuningDialog(uint processId,IntPtr owner){
   IntPtr result=IntPtr.Zero;EnumWindows((hwnd,arg)=>{uint pid;GetWindowThreadProcessId(hwnd,out pid);
    if(pid==processId&&IsWindowVisible(hwnd)&&GetWindow(hwnd,4)==owner&&GetDlgItem(hwnd,134)!=IntPtr.Zero){result=hwnd;return false;}return true;},IntPtr.Zero);return result;
 }
 public static IntPtr FindNameDialog(uint processId,IntPtr owner) {
   IntPtr result=IntPtr.Zero;EnumWindows((hwnd,arg)=>{uint pid;GetWindowThreadProcessId(hwnd,out pid);if(pid!=processId||!IsWindowVisible(hwnd)||GetWindow(hwnd,4)!=owner)return true;
    if(GetDlgItem(hwnd,2301)!=IntPtr.Zero){result=hwnd;return false;}return true;},IntPtr.Zero);return result;
 }
 [DllImport("user32.dll")] private static extern IntPtr GetWindow(IntPtr hwnd,uint cmd);
 [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr hwnd);
 public static IntPtr FindMenu(uint processId){IntPtr result=IntPtr.Zero;EnumWindows((hwnd,arg)=>{uint pid;GetWindowThreadProcessId(hwnd,out pid);if(pid!=processId||!IsWindowVisible(hwnd))return true;if(WindowClass(hwnd)=="DasteModernMenu"){result=hwnd;return false;}return true;},IntPtr.Zero);return result;}
 public static IntPtr FindOptions(uint processId) {
   IntPtr result=IntPtr.Zero;
   EnumWindows((hwnd,arg)=>{uint pid;GetWindowThreadProcessId(hwnd,out pid);if(pid!=processId||!IsWindowVisible(hwnd)||WindowClass(hwnd)!="#32770")return true;
     if(GetText(hwnd)=="\u8bbe\u7f6e"){result=hwnd;return false;}return true;},IntPtr.Zero);return result;
 }
 public static IntPtr GeneralPage(IntPtr hwnd){
   IntPtr result=IntPtr.Zero;EnumChildWindows(hwnd,(child,arg)=>{if(IsWindowVisible(child)&&GetDlgItem(child,2175)!=IntPtr.Zero&&GetDlgItem(child,2004)!=IntPtr.Zero){result=child;return false;}return true;},IntPtr.Zero);return result;
 }
 public static IntPtr Find(uint processId) {
   IntPtr result=IntPtr.Zero;
   EnumWindows((hwnd,arg)=>{uint pid;GetWindowThreadProcessId(hwnd,out pid);if(pid!=processId)return true;
    var cls=new StringBuilder(256);GetClassName(hwnd,cls,cls.Capacity);
    if(cls.ToString()=="DasteEmbeddedHistory"&&IsWindowVisible(hwnd)){result=hwnd;return false;}return true;},IntPtr.Zero);
   return result;
 }
}
'@
$env:DASTE_NATIVE_PANEL='1'
$env:DASTE_OPEN_ON_START='1'
$env:DASTE_DEBUG_SESSION='1'
$proc=$null
function Start-Panel {
 $script:proc=Start-Process (Join-Path $dir 'Daste.exe') -WorkingDirectory $dir -PassThru
 $end=[DateTime]::UtcNow.AddSeconds(60)
 while([DateTime]::UtcNow -lt $end){
   $script:proc.Refresh()
   if($script:proc.HasExited){throw 'Application exited before visible window'}
   $hwnd=[DasteCapture]::Find([uint32]$script:proc.Id)
   if($hwnd -ne [IntPtr]::Zero){[void][DasteCapture]::SetWindowPos($hwnd,[IntPtr](-1),0,0,0,0,0x13);Start-Sleep -Milliseconds 1200;return $hwnd}
   Start-Sleep -Milliseconds 250
 }
 throw 'No visible native window'
}
function Await-State([scriptblock]$Check,[string]$Label){
 $end=[DateTime]::UtcNow.AddSeconds(15)
 while([DateTime]::UtcNow -lt $end){
   if($script:pumpEditor){[System.Windows.Forms.Application]::DoEvents()}
   if (& $Check) { Write-Host "PASS: $Label"; return }
   if($script:proc){$script:proc.Refresh();if($script:proc.HasExited){throw "Process exited: $Label"}}
   Start-Sleep -Milliseconds 100
 }
 if($script:proc -and -not $script:proc.HasExited){
   $diagnostic=[DasteCapture]::Find([uint32]$script:proc.Id)
   if($diagnostic -ne [IntPtr]::Zero){
     foreach($property in @('Daste.UiConfigState','Daste.UiRevision','Daste.CardGap','Daste.CardRadius','Daste.RenderRows','Daste.PageGeneration','Daste.SelectedCard','Daste.MaterialPath','Daste.ReadingMode','Daste.PreviewEdit','Daste.PreviewEditing')){
       Write-Host ("Diagnostic {0}={1}" -f $property,[DasteCapture]::GetProp($diagnostic,$property).ToInt64())
     }
   }
 }
 throw "Interaction not verified: $Label"
}
function Rows([IntPtr]$hwnd,[int]$count,[string]$label){
 Await-State { [DasteCapture]::GetProp($hwnd,'Daste.RenderRows').ToInt64() -eq ($count+1) } $label
}
function Send-Key([IntPtr]$hwnd,[int]$key){
 if(-not [DasteCapture]::Key($hwnd,$key)){throw 'Could not post window key'}
}
function Click-Dip([IntPtr]$hwnd,[double]$x,[double]$y){
 $scale=[DasteCapture]::GetDpiForWindow($hwnd)/96.0
 if(-not [DasteCapture]::Click($hwnd,[int]($x*$scale),[int]($y*$scale))){throw 'Could not post window click'}
}
function Get-SettingsWidth([IntPtr]$hwnd){
 $size=New-Object DasteCapture+RECT
 if(-not [DasteCapture]::GetClientRect($hwnd,[ref]$size)){throw 'Settings window missing'}
 return $size.Right*96.0/[DasteCapture]::GetDpiForWindow($hwnd)
}
function Click-Setting([IntPtr]$hwnd,[int]$index){
 $width=Get-SettingsWidth $hwnd
 $edge=16
 $usable=$width-2*$edge
 $sidebar=$width -ge 930 -and $usable -ge 820
 $left=if($sidebar){$edge+180}else{$edge}
 $space=if($sidebar){$usable-180}else{$usable}
 $step=($space-16)/2
 $top=if($width -lt 930){142}else{77}
 $rowHeight=if($width -lt 930){48}else{58}
 $sz=New-Object DasteCapture+RECT
 [void][DasteCapture]::GetClientRect($hwnd,[ref]$sz)
 $height=$sz.Bottom*96.0/[DasteCapture]::GetDpiForWindow($hwnd)
 $rowHeight=[math]::Min($rowHeight,[math]::Max(24,($height-$top-30)/4))
 Click-Dip $hwnd ($left+($index%2)*($step+16)+$step/2) ($top+[math]::Floor($index/2)*($rowHeight+5)+$rowHeight/2)
}
function Click-SettingsTab([IntPtr]$hwnd,[int]$index){
 $width=Get-SettingsWidth $hwnd
 $edge=16
 $usable=$width-2*$edge
 if($width -ge 930 -and $usable -ge 820){Click-Dip $hwnd ($edge+80) (96+$index*46)}
 else{$step=$usable/4;$top=if($width -lt 930){142}else{105};Click-Dip $hwnd ($edge+$index*$step+($step-6)/2) ($top-31)}
}
function Apply-Range([IntPtr]$hwnd,[int]$value,[bool]$verifyScale=$false){
 Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Range editor opens'
 $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
 $edit=[DasteCapture]::GetDlgItem($dialog,2301)
 $slider=[DasteCapture]::GetDlgItem($dialog,2303)
 if($slider -eq [IntPtr]::Zero -or [DasteCapture]::GetProp($slider,'Daste.CustomSlider').ToInt64() -ne 1){throw 'Missing shared range slider'}
 $previous=[DasteCapture]::GetText($edit)
 if(-not [DasteCapture]::SetTrackbar($dialog,2303,$value)){throw 'Cannot move shared slider'}
 Await-State { [DasteCapture]::GetText($edit) -eq [string]$value } 'Slider updates editable number'
 if($verifyScale){
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.UiScale').ToInt64() -eq $value } 'Scale is painted live before Apply'
   if([DasteCapture]::GetPrivateProfileInt('Daste','DasteUiScale',100,(Join-Path $dir 'Daste.Settings')) -ne [int]$previous){throw 'Preview changed persistent scale before Apply'}
   $hint=[DasteCapture]::GetText([DasteCapture]::GetDlgItem($dialog,2302))
   if($hint -cne ('80 '+[char]0x2013+' 125 %')){throw 'Range hint Unicode is corrupted'}
   $frame=New-Object DasteCapture+RECT;$close=New-Object DasteCapture+RECT
   if(-not [DasteCapture]::GetWindowRect($dialog,[ref]$frame) -or -not [DasteCapture]::GetWindowRect([DasteCapture]::GetDlgItem($dialog,2389),[ref]$close)){throw 'Cannot read close button geometry'}
   if([math]::Abs(($close.Top-$frame.Top)-($frame.Right-$close.Right)) -gt 1){throw 'Close button is not equally inset from top and right'}
 }
 if(-not [DasteCapture]::SetText($edit,$previous)){throw 'Cannot restore range input'}
 Await-State { [DasteCapture]::TrackbarPosition($slider) -eq [int]$previous } 'Numeric input updates slider'
 if(-not [DasteCapture]::SetText($edit,[string]$value)){throw 'Cannot set range input'}
 Await-State { [DasteCapture]::TrackbarPosition($slider) -eq $value } 'Precise number and slider agree before Apply'
 if(-not [DasteCapture]::PostMessage($dialog,0x111,[IntPtr]1,[IntPtr]::Zero)){throw 'Cannot apply range'}
 Await-State { -not [DasteCapture]::IsWindow($dialog) } 'Range applied and dialog closed'
}
function Write-UiSnapshot([string]$file,[string]$content){
 $temp=$file+'.tmp'
 [IO.File]::WriteAllText($temp,$content,[Text.UTF8Encoding]::new($false))
 [IO.File]::Move($temp,$file,$true)
}
function Assert-RedundantSize([IntPtr]$hwnd,[string]$label){
 Rows $hwnd 48 "$label history ready"
 $size=New-Object DasteCapture+RECT
 if(-not [DasteCapture]::GetClientRect($hwnd,[ref]$size) -or $size.Right -le 0 -or $size.Bottom -le 0){throw 'Cannot inspect native render size'}
 $oldResize=[DasteCapture]::GetProp($hwnd,'Daste.ResizeCalls').ToInt64()
 $oldSkip=[DasteCapture]::GetProp($hwnd,'Daste.ResizeSkipped').ToInt64()
 $oldDpi=[DasteCapture]::GetProp($hwnd,'Daste.DpiCalls').ToInt64()
 $oldDpiSkip=[DasteCapture]::GetProp($hwnd,'Daste.DpiSkipped').ToInt64()
 $oldGeneration=[DasteCapture]::GetProp($hwnd,'Daste.RenderGeneration').ToInt64()
 $oldPaint=[DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64()
 if($oldResize -lt 1 -or $oldSkip -lt 1 -or $oldDpi -lt 1 -or $oldDpiSkip -lt 1 -or $oldGeneration -lt 1){throw 'Missing render lifetime counters'}
 $packed=[IntPtr](([long]$size.Bottom -shl 16) -bor ([long]$size.Right -band 65535))
 for($i=0;$i -lt 5;$i++){
   if(-not [DasteCapture]::PostMessage($hwnd,0x5,[IntPtr]::Zero,$packed)){throw 'Cannot post same-size WM_SIZE'}
 }
 if(-not [DasteCapture]::InvalidateRect($hwnd,[IntPtr]::Zero,$false)){throw 'Cannot request fresh paint'}
 Await-State { [DasteCapture]::GetProp($hwnd,'Daste.ResizeSkipped').ToInt64() -ge ($oldSkip+5) -and [DasteCapture]::GetProp($hwnd,'Daste.DpiSkipped').ToInt64() -gt $oldDpiSkip -and [DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64() -gt $oldPaint -and [DasteCapture]::GetProp($hwnd,'Daste.RenderRows').ToInt64() -eq 49 } "$label five same-size events and unchanged DPI skip redundant target work"
 if([DasteCapture]::GetProp($hwnd,'Daste.ResizeCalls').ToInt64() -ne $oldResize -or [DasteCapture]::GetProp($hwnd,'Daste.DpiCalls').ToInt64() -ne $oldDpi -or [DasteCapture]::GetProp($hwnd,'Daste.RenderGeneration').ToInt64() -ne $oldGeneration){throw "$label redundant event recreated or changed target"}
 Write-Host ("PASS: {0} retained target generation {1}; skipped five buffer resizes and unchanged DPI setters" -f $label,$oldGeneration)
}
function Verify-Panel([IntPtr]$hwnd){
 Rows $hwnd 48 '48 real history cards on first page'
 if($VerifyVisual){
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64() -gt 0 -and [DasteCapture]::GetProp($hwnd,'Daste.HeaderLayoutCount').ToInt64() -gt 1 } 'Real panel exposes paint timing and bounded title cache'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.ColdFirstPresentUs').ToInt64() -gt 0 -and [DasteCapture]::GetProp($hwnd,'Daste.PageQueryUs').ToInt64() -gt 0 -and [DasteCapture]::GetProp($hwnd,'Daste.BodyLayoutCount').ToInt64() -gt 1 } 'Cold first present, page latency and card body cache measured'
   $oldBodyHits=[DasteCapture]::GetProp($hwnd,'Daste.BodyLayoutHits').ToInt64()
   $oldHits=[DasteCapture]::GetProp($hwnd,'Daste.HeaderLayoutHits').ToInt64()
   $oldMisses=[DasteCapture]::GetProp($hwnd,'Daste.HeaderLayoutMisses').ToInt64()
   $paintCount=[DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64()
   if(-not [DasteCapture]::InvalidateRect($hwnd,[IntPtr]::Zero,$false)){throw 'Cannot request actual panel redraw'}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64() -gt $paintCount -and [DasteCapture]::GetProp($hwnd,'Daste.HeaderLayoutHits').ToInt64() -gt $oldHits } 'Repeated panel paint reuses title layouts'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.BodyLayoutHits').ToInt64() -gt $oldBodyHits } 'Actual repaint reuses card summary layout'
   Assert-RedundantSize $hwnd 'Solid renderer'
   $bodyCount=[DasteCapture]::GetProp($hwnd,'Daste.BodyLayoutCount').ToInt64()-1
   if($bodyCount -lt 1 -or $bodyCount -gt 64){throw 'Summary layout cache exceeds bound'}
   $bitmapBytes=[DasteCapture]::GetProp($hwnd,'Daste.BitmapCacheBytes').ToInt64()-1
   if($bitmapBytes -lt 0 -or $bitmapBytes -gt 4MB){throw 'Bitmap cache exceeds fixture budget'}
   Write-Host ("Performance detail: cold first present {0} us, DB page {1} us, body cache {2}/64, bitmap payload {3} bytes, GDI {4}, USER {5}" -f [DasteCapture]::GetProp($hwnd,'Daste.ColdFirstPresentUs').ToInt64(),[DasteCapture]::GetProp($hwnd,'Daste.PageQueryUs').ToInt64(),$bodyCount,$bitmapBytes,([DasteCapture]::GetProp($hwnd,'Daste.GdiObjects').ToInt64()-1),([DasteCapture]::GetProp($hwnd,'Daste.UserObjects').ToInt64()-1))
   $cacheCount=[DasteCapture]::GetProp($hwnd,'Daste.HeaderLayoutCount').ToInt64()-1
   $newMisses=[DasteCapture]::GetProp($hwnd,'Daste.HeaderLayoutMisses').ToInt64()
   if($cacheCount -lt 1 -or $cacheCount -gt 128){throw 'Title layout cache exceeds bounded capacity'}
   Write-Host ("Performance baseline: paint last {0} us, peak {1} us, header hits +{2}, misses +{3}, cache {4}/128" -f [DasteCapture]::GetProp($hwnd,'Daste.PaintLastUs').ToInt64(),[DasteCapture]::GetProp($hwnd,'Daste.PaintPeakUs').ToInt64(),([DasteCapture]::GetProp($hwnd,'Daste.HeaderLayoutHits').ToInt64()-$oldHits),($newMisses-$oldMisses),$cacheCount)

   $config=Join-Path $dir 'ui/Daste.ui.json'
   if(-not (Test-Path $config -PathType Leaf)){throw 'Release missing live UI configuration'}
   $original=Get-Content $config -Raw
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.UiConfigState').ToInt64() -eq 2 -and [DasteCapture]::GetProp($hwnd,'Daste.CardGap').ToInt64() -eq 12 -and [DasteCapture]::GetProp($hwnd,'Daste.CardRadius').ToInt64() -eq 14 } 'Bundled visual config applied on startup'
   $before=[DasteCapture]::GetProp($hwnd,'Daste.UiRevision').ToInt64()
   Write-UiSnapshot $config '{"version":1,"card.gap":24,"card.radius":20,"card.inset":28,"light.bg":"#ece6df","font.label":11,"motion.scrollMs":280}'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.UiConfigState').ToInt64() -eq 2 -and [DasteCapture]::GetProp($hwnd,'Daste.UiRevision').ToInt64() -gt $before -and [DasteCapture]::GetProp($hwnd,'Daste.CardGap').ToInt64() -eq 24 -and [DasteCapture]::GetProp($hwnd,'Daste.CardRadius').ToInt64() -eq 20 } 'Live JSON changes actual rendered geometry without restarting'
   Rows $hwnd 48 'Hot reload retains current history'
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-hot-reload.png')}
   $valid=[DasteCapture]::GetProp($hwnd,'Daste.UiRevision').ToInt64()
   Write-UiSnapshot $config '{"card.gap":999}'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.UiConfigState').ToInt64() -eq 3 -and [DasteCapture]::GetProp($hwnd,'Daste.UiRevision').ToInt64() -eq $valid -and [DasteCapture]::GetProp($hwnd,'Daste.CardGap').ToInt64() -eq 24 } 'Malformed or out-of-range update retains last good render'
   Write-UiSnapshot $config '{}'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.UiConfigState').ToInt64() -eq 2 -and [DasteCapture]::GetProp($hwnd,'Daste.UiRevision').ToInt64() -gt $valid -and [DasteCapture]::GetProp($hwnd,'Daste.CardGap').ToInt64() -eq 12 -and [DasteCapture]::GetProp($hwnd,'Daste.CardRadius').ToInt64() -eq 14 } 'Empty JSON resets default visual metrics live'
   Write-UiSnapshot $config $original
   Rows $hwnd 48 'Restore bundled style retains history'
 }
 Send-Key $hwnd 0x22
 Rows $hwnd 12 'Next page contains remaining 12 cards'
 Send-Key $hwnd 0x21
 Rows $hwnd 48 'Previous page returns 48 cards'
 if($VerifyVisual){
   Send-Key $hwnd 0x24
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 1 } 'Home selects first card'
   if(-not [DasteCapture]::Wheel($hwnd,-60,$false)){throw 'Cannot post partial wheel'}
   Start-Sleep -Milliseconds 180
   if([DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -ne 1){throw 'Half notch moved a full card'}
   if(-not [DasteCapture]::Wheel($hwnd,-60,$false)){throw 'Cannot post second partial wheel'}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 2 } 'Two half notches select exactly one card'
   if(-not [DasteCapture]::Wheel($hwnd,240,$true)){throw 'Cannot post horizontal wheel'}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 4 } 'Horizontal multi-notch wheel selects two cards'
   Send-Key $hwnd 0x24
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.ScrollSettled').ToInt64() -eq 1 } 'Wheel fixture returns to first card and settled viewport'
 }
 $search=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
 if($search -eq [IntPtr]::Zero){throw 'Native search edit not found'}
 if([DasteCapture]::Visible($search) -or -not [DasteCapture]::SearchSurfaceEmpty($search) -or [DasteCapture]::OutsidePanel($search,$hwnd)){throw 'Collapsed search must be hidden and clipped but retain its actual input coordinates'}
 Write-Host 'PASS: collapsed search has no visible native surface and retains on-panel HWND coordinates'
 if(-not [DasteCapture]::SetText($search,'Meeting notes')){throw 'Native search failed'}
 Rows $hwnd 1 'Search narrows to one actual stored record'
 if($VerifyVisual){
   Send-Key $hwnd 0x2E
   Await-State { [DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Modern deletion confirmation opens'
   $confirmation=[DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd)
   if([DasteCapture]::GetProp($confirmation,'Daste.PromptDefault').ToInt64() -ne 7 -or [DasteCapture]::GetProp($confirmation,'Daste.PromptButtons').ToInt64() -ne 2 -or [DasteCapture]::GetDlgItem($confirmation,6) -eq [IntPtr]::Zero -or [DasteCapture]::GetDlgItem($confirmation,7) -eq [IntPtr]::Zero){throw 'Deletion prompt did not preserve safe No default and both actions'}
   if([DasteCapture]::GetProp($confirmation,'Daste.PopupBackdrop') -ne [IntPtr]::Zero){throw 'Solid profile unexpectedly enabled confirmation material'}
   Assert-PromptInk $confirmation
   if($CaptureVariants){Save-ModalScreen $confirmation (Join-Path (Split-Path -Parent $Output) 'native-confirm-delete.png')}
   if(-not [DasteCapture]::PostMessage($confirmation,0x111,[IntPtr]2,[IntPtr]::Zero)){throw 'Could not cancel deletion'}
   Await-State { -not [DasteCapture]::IsWindow($confirmation) -and [DasteCapture]::IsWindowEnabled($hwnd) } 'Cancel restores history panel'
   if(-not [DasteCapture]::SetText($search,'')){throw 'Could not refresh after cancelled deletion'}
   Rows $hwnd 48 'Cancelled deletion preserves full history'
   if(-not [DasteCapture]::SetText($search,'Meeting notes')){throw 'Could not requery cancelled deletion'}
   Rows $hwnd 1 'Cancelled deletion preserves selected record in database'
 }
 Send-Key $hwnd 0x20
 Await-State {
   $edit=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit')
   $edit -ne [IntPtr]::Zero -and [DasteCapture]::Visible($edit) -and -not [DasteCapture]::SearchSurfaceEmpty($edit) -and -not [DasteCapture]::OutsidePanel($edit,$hwnd) -and
    [DasteCapture]::GetText($edit) -like 'Meeting notes*Review the experiment and export figures.'
 } 'Space displays original stored Unicode text'
 if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-preview.png')}
 Send-Key $hwnd 0x1B
 Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq [IntPtr]::Zero -and [DasteCapture]::SearchAvailable($hwnd,$search) } 'Escape returns to history'
 if(-not [DasteCapture]::SetText($search,'')){throw 'Could not clear search'}
 Rows $hwnd 48 'Cleared search restores first page'
 $r=New-Object DasteCapture+RECT
 if(-not [DasteCapture]::GetClientRect($hwnd,[ref]$r)){throw 'Missing client size'}
 $w=$r.Right*96.0/[DasteCapture]::GetDpiForWindow($hwnd)
 if($w -lt 930){
   $step=($w-32)/5
   $favX=16+2*$step+($step-4)/2
   $settingsX=16+4*$step+($step-4)/2
   $toolbarY=69
 }else{$favX=379;$settingsX=595;$toolbarY=30}
 Click-Dip $hwnd $favX $toolbarY
 Rows $hwnd 1 'Favorites uses real protected record filter'
 Click-Dip $hwnd $favX $toolbarY
 Rows $hwnd 48 'Favorites toggle restores history'
 Click-Dip $hwnd $settingsX $toolbarY
 Await-State { -not [DasteCapture]::SearchAvailable($hwnd,$search) -and -not [DasteCapture]::Visible($search) -and [DasteCapture]::SearchSurfaceEmpty($search) } 'Settings hides native search with no child paint region'
 if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-settings.png')}
 Send-Key $hwnd 0x1B
 Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) } 'Settings Escape returns to history'
 if($VerifyBoards){
   if($w -lt 930){$boardsX=16+$step+($step-4)/2;$historyX=16+($step-4)/2}else{$boardsX=271;$historyX=163}
   Click-Dip $hwnd $boardsX $toolbarY
   Await-State { -not [DasteCapture]::SearchAvailable($hwnd,$search) -and -not [DasteCapture]::Visible($search) } 'Native Pinboards browser opened'
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-pinboards.png')}
   $columns=if($w -ge 1150){5}elseif($w -ge 850){4}elseif($w -ge 610){3}else{2}
   $tileStep=($w-32)/$columns
   $boardTop=if($w -lt 930){142}else{103}
   $boardRow= (386-$boardTop-52)/2
   Click-Dip $hwnd (16+$tileStep+($tileStep-10)/2) ($boardTop+($boardRow-10)/2)
   Send-Key $hwnd 0x0D
   Rows $hwnd 1 'Research pinboard contains exactly its assigned record'
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) } 'Opening a pinboard restores search'
   Click-Dip $hwnd $boardsX $toolbarY
   Await-State { -not [DasteCapture]::SearchAvailable($hwnd,$search) -and -not [DasteCapture]::Visible($search) } 'Pinboards reopened'
   $col=2%$columns;$row=[math]::Floor(2/$columns)
   Click-Dip $hwnd (16+$col*$tileStep+($tileStep-10)/2) ($boardTop+$row*$boardRow+($boardRow-10)/2)
   Send-Key $hwnd 0x0D
   Rows $hwnd 0 'Empty pinboard contains no records'
   Click-Dip $hwnd $historyX $toolbarY
   Rows $hwnd 48 'History restores all records'
 }
 if($VerifySettings){
   $profile=Join-Path $dir 'Daste.Settings'
   Click-Dip $hwnd $settingsX $toolbarY
   Await-State { -not [DasteCapture]::SearchAvailable($hwnd,$search) -and -not [DasteCapture]::Visible($search) } 'Settings reopened for preference changes'
   $settingEdge=[math]::Max(16,($w-1800)/2)
   $tileStep=($w-2*$settingEdge)/2
   Click-SettingsTab $hwnd 3
   Click-Setting $hwnd 5
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-update-center.png')}
   Send-Key $hwnd 0x1B
   Click-SettingsTab $hwnd 0
   $themeBefore=[DasteCapture]::GetProp($hwnd,'Daste.ThemeDark').ToInt64()
   Click-Setting $hwnd 0
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.ThemeDark').ToInt64() -ne $themeBefore } 'Theme selection updates the live palette'
   Click-Setting $hwnd 0
   Click-Setting $hwnd 0
   Click-Setting $hwnd 3
   Await-State { [DasteCapture]::FindMenu([uint32]$script:proc.Id) -ne [IntPtr]::Zero } 'Material picker opened'
   $menu=[DasteCapture]::FindMenu([uint32]$script:proc.Id)
   Send-Key $menu 0x24
   if($CaptureVariants){Save-Window $menu (Join-Path (Split-Path -Parent $Output) 'native-material-menu.png') 180}
   # Select the real Liquid Glass row with a client-area click. The custom
   # popup runs its own GetMessage loop; posting synthetic key messages can
   # race focus/capture changes on hosted Windows runners.
   $menuDpi=[DasteCapture]::GetDpiForWindow($menu)
   $menuPad=[math]::Max(1,[int][math]::Round(6*$menuDpi/96.0))
   $menuRow=[math]::Max(1,[int][math]::Round(32*$menuDpi/96.0))
   $glassRowY=$menuPad+(6*$menuRow)+[math]::Max(1,[int][math]::Round(16*$menuDpi/96.0))
   $glassRowX=[math]::Max(12,[int][math]::Round(40*$menuDpi/96.0))
   if(-not [DasteCapture]::Click($menu,$glassRowX,$glassRowY)){throw 'Could not click Liquid Glass menu row'}
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DasteMaterialMode',0,$profile) -eq 6 } 'Liquid Glass selected on visible panel'
   Await-State { [DasteCapture]::Visible($hwnd) -and [DasteCapture]::GetProp($hwnd,'Daste.PresentedPreference').ToInt64() -eq 7 } 'Liquid Glass request painted on the existing HWND'
   if([DasteCapture]::GetProp($hwnd,'Daste.PresentedMaterial').ToInt64() -eq 7){
     if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-liquid-glass.png') 180}
     if([Environment]::OSVersion.Version.Build -ge 22000 -and [DasteCapture]::GetProp($hwnd,'Daste.LensActive').ToInt64() -ne 1){
       $stage=[DasteCapture]::GetProp($hwnd,'Daste.LensStage').ToInt64()
       $code=[DasteCapture]::GetProp($hwnd,'Daste.LensError').ToInt64()
       throw ('Live glass visual failed at stage {0}, HRESULT 0x{1:X8}' -f $stage,$code)
     }
     Await-State { [DasteCapture]::PanelPixel($hwnd) -ne [uint32]::MaxValue } 'Settings background visible at the sample point'
     $previousPixel=[DasteCapture]::PanelPixel($hwnd)
     if($script:glassBackdrop){
       if($CaptureVariants){Save-DesktopWindow $hwnd (Join-Path (Split-Path -Parent $Output) 'native-liquid-glass-desktop.png')}
       Assert-LiveGlassBackdrop $hwnd
     }
     Click-Setting $hwnd 7
     Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Live glass opacity dialog opened'
     $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
     if([Environment]::OSVersion.Version.Build -ge 22621){
       if([DasteCapture]::GetProp($dialog,'Daste.PopupBackdrop').ToInt64() -ne 8 -or [DasteCapture]::GetProp($dialog,'Daste.LiveBlurValue').ToInt64() -ne 27){throw 'Glass-enabled input editor must use shared persistent glass'}
       Start-Sleep -Milliseconds 250
       Assert-ControlInk $dialog 2300 $false
       $inline=[DasteCapture]::GetDlgItem($dialog,2301)
       if([DasteCapture]::GetProp($inline,'Daste.InlineEdit').ToInt64() -ne 1 -or -not [DasteCapture]::InputEdgesRemoved($inline)){throw 'Native input still uses legacy frame'}
       Await-State { [DasteCapture]::HasKeyboardFocus($inline) } 'Text input is immediately editable'
       if(-not [DasteCapture]::SetText($inline,'20')){throw 'Cannot edit inline opacity'}
       if(-not [DasteCapture]::PhysicalKey($inline,0x09)){throw 'Cannot tab out of inline text input'}
       Await-State { -not [DasteCapture]::HasKeyboardFocus($inline) } 'Text field enters transparent idle state'
       [void][DasteCapture]::SetWindowPos($dialog,[IntPtr](-1),100,100,0,0,0x11)
       $samples=@()
       $margins=@()
       $references=@()
       $cornerSamples=@()
       $cornerRadius=[DasteCapture]::GetProp($dialog,'Daste.PopupSmoothRadius').ToInt64()
       if($cornerRadius -le 0){throw 'Input dialog did not use the compositor rounded contour'}
       # A fixed sleep on the first color can accept the old striped desktop
       # as a baseline (both adjacent pixels may still agree on old content).
       # Verify the source and all three live samples, including the first
       # transition, together. Keep the original acceptance thresholds.
       [DasteCapture]::FlushDesktop()
       $priorMargin=[DasteCapture]::DialogMarginPixel($dialog)
       $priorReference=[DasteCapture]::InlineNumberReferencePixel($dialog,2301)
       $priorSample=[DasteCapture]::InlineNumberBlankPixel($dialog,2301)
       if(@($priorMargin,$priorReference,$priorSample) -contains [uint32]::MaxValue){throw 'Cannot sample initial popup material'}
       $outsideX=$script:glassBackdropBounds.Left+8
       $outsideY=$script:glassBackdropBounds.Top+8
       foreach($color in @([System.Drawing.Color]::FromArgb(210,35,30),[System.Drawing.Color]::FromArgb(20,185,235),[System.Drawing.Color]::FromArgb(245,20,145))){
         $g=[System.Drawing.Graphics]::FromImage($script:glassBackdropBitmap)
         try{$g.Clear($color)}finally{$g.Dispose()}
         $script:glassBackdrop.Invalidate();$script:glassBackdrop.Update()
         [System.Windows.Forms.Application]::DoEvents()
         $expected=([uint32]$color.R) -bor (([uint32]$color.G) -shl 8) -bor (([uint32]$color.B) -shl 16)
         Await-State {
           [System.Windows.Forms.Application]::DoEvents()
           [DasteCapture]::FlushDesktop()
           $d=[DasteCapture]::ColorDistance($expected,[DasteCapture]::ScreenPixel($outsideX,$outsideY))
           $d -ge 0 -and $d -le 8
         } 'Requested backdrop color is visible on desktop'
         # Require consecutive coherent observations, rather than sampling
         # each region at a different compositor frame. Do not force repaint
         # of the application, relax thresholds, or skip a failed assertion.
         $stable=0
         $deadline=[DateTime]::UtcNow.AddSeconds(15)
         $margin=$reference=$sample=[uint32]::MaxValue
         $dm=$dr=$ds=$agreement=-1
         while([DateTime]::UtcNow -lt $deadline){
           [System.Windows.Forms.Application]::DoEvents()
           [DasteCapture]::FlushDesktop()
           $margin=[DasteCapture]::DialogMarginPixel($dialog)
           $reference=[DasteCapture]::InlineNumberReferencePixel($dialog,2301)
           $sample=[DasteCapture]::InlineNumberBlankPixel($dialog,2301)
           $dm=[DasteCapture]::ColorDistance($priorMargin,$margin)
           $dr=[DasteCapture]::ColorDistance($priorReference,$reference)
           $ds=[DasteCapture]::ColorDistance($priorSample,$sample)
           $agreement=[DasteCapture]::ColorDistance($reference,$sample)
           $source=[DasteCapture]::ColorDistance($expected,[DasteCapture]::ScreenPixel($outsideX,$outsideY))
           if($dm -ge 18 -and $dr -ge 12 -and $ds -ge 12 -and $agreement -ge 0 -and $agreement -le 24 -and $source -ge 0 -and $source -le 8){$stable++}else{$stable=0}
           if($stable -ge 3){break}
           $script:proc.Refresh();if($script:proc.HasExited){throw 'Process exited while checking live popup material'}
           Start-Sleep -Milliseconds 100
         }
         Write-Host ("Backdrop RGB({0},{1},{2}): previous margin 0x{3:X6}, adjacent 0x{4:X6}, input 0x{5:X6}; actual 0x{6:X6}/0x{7:X6}/0x{8:X6}; changes {9}/{10}/{11}, agreement {12}, stable {13}" -f $color.R,$color.G,$color.B,$priorMargin,$priorReference,$priorSample,$margin,$reference,$sample,$dm,$dr,$ds,$agreement,$stable)
         if($stable -lt 3){throw 'Interaction not verified: coherent live numeric material transition'}
         Write-Host 'PASS: New desktop color reaches popup material, adjacent numeric material and idle numeric background'
         Write-Host 'PASS: Idle numeric field matches neighboring live material'
         $margins+= $margin
         $references+= $reference
         $samples+= $sample
         $priorMargin=$margin;$priorReference=$reference;$priorSample=$sample
         $cornerSamples+= [DasteCapture]::SmoothCornerCoverage($dialog,[int]$cornerRadius)
         Write-Host ("Idle input pixel 0x{0:X6}, adjacent 0x{1:X6}, popup margin 0x{2:X6}" -f $sample,$reference,$margin)
       }
       Write-Host "Desktop corner fractional coverage samples: $($cornerSamples -join ', ')"
       if(($cornerSamples | Measure-Object -Maximum).Maximum -lt 2){throw 'Popup corner has no measurable antialiased transition on either contrasting backdrop'}
       Write-Host 'PASS: real popup corner has fractional edge coverage without leaked tip pixels'
       $rangeSlider=[DasteCapture]::GetDlgItem($dialog,2303)
       $applyButton=[DasteCapture]::GetDlgItem($dialog,1)
       $cancelButton=[DasteCapture]::GetDlgItem($dialog,2)
       $closeButton=[DasteCapture]::GetDlgItem($dialog,2389)
       Await-State { [DasteCapture]::GetProp($rangeSlider,'Daste.SmoothControl').ToInt64() -eq 1 -and [DasteCapture]::GetProp($applyButton,'Daste.SmoothControl').ToInt64() -eq 1 -and [DasteCapture]::GetProp($cancelButton,'Daste.SmoothControl').ToInt64() -eq 1 -and [DasteCapture]::GetProp($closeButton,'Daste.SmoothControl').ToInt64() -eq 1 } 'Slider and all three buttons use composition shapes'
       if($samples[0] -eq [uint32]::MaxValue -or $samples[1] -eq [uint32]::MaxValue){throw 'Cannot sample idle text field'}
       $distance=0
       foreach($shift in @(0,8,16)){$distance+=[math]::Abs([int](($samples[0] -shr $shift)-band 255)-[int](($samples[1] -shr $shift)-band 255))}
       if($distance -lt 12){throw 'Text input still has an opaque idle rectangle'}
       Assert-ControlInk $dialog 2301 $false
       Write-Host 'PASS: native text field idle pixels follow live backdrop and text is visible'
       Assert-ControlInk $dialog 1 $true
       Assert-ControlInk $dialog 2 $true
       if($CaptureVariants){Save-DesktopWindow $dialog (Join-Path (Split-Path -Parent $Output) 'native-input-material-desktop.png')}
       Write-Host 'PASS: real input editor labels and actions remain readable over glass-enabled owner'
     }
     [void][DasteCapture]::SetText([DasteCapture]::GetDlgItem($dialog,2301),'100')
     [void][DasteCapture]::PostMessage($dialog,0x111,[IntPtr]1,[IntPtr]::Zero)
     Await-State { [DasteCapture]::Visible($hwnd) -and [DasteCapture]::GetProp($hwnd,'Daste.PresentedOpacity').ToInt64() -eq 101 } 'Opaque glass frame presented without reopening settings'
     Await-State { $pixel=[DasteCapture]::PanelPixel($hwnd);$pixel -ne [uint32]::MaxValue -and $pixel -ne $previousPixel } 'Visible background pixel changes before closing settings'
     Click-SettingsTab $hwnd 0
   }
   Click-Setting $hwnd 3
   Await-State { [DasteCapture]::FindMenu([uint32]$script:proc.Id) -ne [IntPtr]::Zero } 'Material picker reopened'
   $menu=[DasteCapture]::FindMenu([uint32]$script:proc.Id)
   Send-Key $menu 0x24
   Send-Key $menu 0x0D
   Await-State { [DasteCapture]::Visible($hwnd) -and [DasteCapture]::GetPrivateProfileInt('Daste','DasteAcrylic',1,$profile) -eq 0 -and [DasteCapture]::GetProp($hwnd,'Daste.PresentedMaterial').ToInt64() -eq 1 } 'Solid frame presented in same settings window'
   Click-Setting $hwnd 6
   Await-State { [DasteCapture]::FindMenu([uint32]$script:proc.Id) -ne [IntPtr]::Zero } 'Accent color menu opens after click'
   $accentMenu=[DasteCapture]::FindMenu([uint32]$script:proc.Id)
   if($accentMenu -eq [IntPtr]::Zero){throw 'Accent color menu disappeared before keyboard input'}
   Send-Key $accentMenu 0x28
   Send-Key $accentMenu 0x28
   Send-Key $accentMenu 0x0D
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DasteAccentColor',99,$profile) -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.AccentIndex').ToInt64() -eq 1 } 'Accent color choice is applied and persisted'
   Click-Setting $hwnd 6
   Await-State { [DasteCapture]::FindMenu([uint32]$script:proc.Id) -ne [IntPtr]::Zero } 'Accent color menu reopens after click'
   $accentMenu=[DasteCapture]::FindMenu([uint32]$script:proc.Id)
   if($accentMenu -eq [IntPtr]::Zero){throw 'Accent color menu disappeared before Escape'}
   Send-Key $accentMenu 0x1B
   Click-Setting $hwnd 1
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DasteLanguage',99,$profile) -eq 0 } 'Fresh-profile Chinese default switches to English and persists'
   Click-Setting $hwnd 1
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DasteLanguage',99,$profile) -eq 1 } 'Chinese preference actually persisted'
   Click-Setting $hwnd 5
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DasteCacheMiB',99,$profile) -eq 8 } 'Thumbnail cache budget persisted'
   Click-Setting $hwnd 4;Apply-Range $hwnd 100
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelWidth',99,$profile) -eq 100 } 'Full work-area width preference persisted'
   Send-Key $hwnd 0x0D;Apply-Range $hwnd 72
   Await-State {
     $sz=New-Object DasteCapture+RECT
     [DasteCapture]::GetClientRect($hwnd,[ref]$sz) -and $sz.Right -lt ($r.Right*0.85) -and
      [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelWidth',99,$profile) -eq 72
   } 'Width preference changes actual window geometry'
   Send-Key $hwnd 0x0D;Apply-Range $hwnd 84
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelWidth',99,$profile) -eq 84 } 'Keyboard changes width to 84 percent'
   Send-Key $hwnd 0x0D;Apply-Range $hwnd 96
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelWidth',99,$profile) -eq 96 } 'Keyboard restores original width'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) } 'Settings exit restores native search'
   if(-not [DasteCapture]::SetText($search,'Synthetic file preview')){throw 'Could not search file fixture'}
   Rows $hwnd 1 'File fixture found in actual history'
   Send-Key $hwnd 0x20
   Await-State {
      $edit=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit')
      $edit -ne [IntPtr]::Zero -and [DasteCapture]::Visible($edit) -and -not [DasteCapture]::SearchSurfaceEmpty($edit) -and -not [DasteCapture]::OutsidePanel($edit,$hwnd) -and
       [DasteCapture]::GetText($edit) -like '*C:\DasteFixture\example.txt*C:\DasteFixture\report.pdf*'
   } 'CF_HDROP preview displays both stored paths'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) } 'File preview returns to history'
   if(-not [DasteCapture]::SetText($search,'')){throw 'Could not clear file query'}
   Rows $hwnd 48 'File preview leaves full history available'
 }
 if($VerifyLayout){
   $profile=Join-Path $dir 'Daste.Settings'
   Click-Dip $hwnd $settingsX $toolbarY
   Await-State { -not [DasteCapture]::SearchAvailable($hwnd,$search) -and -not [DasteCapture]::Visible($search) } 'Settings reopened for layout changes'
   $settingEdge=[math]::Max(16,($w-1800)/2)
   $tabStep=($w-2*$settingEdge)/4
   Click-SettingsTab $hwnd 1
   $tileStep=($w-2*$settingEdge)/2
   $left=$settingEdge+($tileStep-8)/2
   $right=$settingEdge+$tileStep+($tileStep-8)/2
   Click-Setting $hwnd 0
   Await-State {
     $sz=New-Object DasteCapture+RECT
     [DasteCapture]::GetClientRect($hwnd,[ref]$sz) -and $sz.Bottom -gt ($r.Bottom*1.08) -and
       [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelHeight',99,$profile) -eq 440
   } '440 DIP height changes real window geometry'
   Send-Key $hwnd 0x0D
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelHeight',99,$profile) -eq 500 } '500 DIP height persisted'
   Click-Setting $hwnd 1;Apply-Range $hwnd 268
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DasteCardWidth',99,$profile) -eq 268 } 'Wide cards persisted'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) -and [DasteCapture]::GetProp($hwnd,'Daste.CardWidth').ToInt64() -eq 268 } 'Wide cards rendered in actual history'
   $expected=[math]::Max(1,[math]::Floor(($w-32+12)/280))
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.VisibleCards').ToInt64() -eq $expected } 'Rendered card capacity matches wide geometry'
   Click-Dip $hwnd $settingsX $toolbarY
   Await-State { -not [DasteCapture]::SearchAvailable($hwnd,$search) -and -not [DasteCapture]::Visible($search) } 'Layout settings reopened'
   Click-SettingsTab $hwnd 1
   Click-Setting $hwnd 1;Apply-Range $hwnd 184
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DasteCardWidth',99,$profile) -eq 184 } 'Compact cards persisted'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) -and [DasteCapture]::GetProp($hwnd,'Daste.CardWidth').ToInt64() -eq 184 } 'Compact cards rendered in actual history'
   $expected=[math]::Max(1,[math]::Floor(($w-32+12)/196))
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.VisibleCards').ToInt64() -eq $expected } 'Rendered card capacity matches compact geometry'
   Click-Dip $hwnd $settingsX $toolbarY
   Await-State { -not [DasteCapture]::SearchAvailable($hwnd,$search) -and -not [DasteCapture]::Visible($search) } 'Layout reset settings reopened'
   Click-SettingsTab $hwnd 0
   Click-Setting $hwnd 7
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Custom opacity dialog opens'
   $opacityDialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if([DasteCapture]::GetProp($opacityDialog,'Daste.PopupBackdrop') -ne [IntPtr]::Zero){throw 'Solid profile unexpectedly enabled input material'}
   $opacityEdit=[DasteCapture]::GetDlgItem($opacityDialog,2301)
   if(-not [DasteCapture]::SetText($opacityEdit,'63')){throw 'Cannot enter custom opacity'}
   if(-not [DasteCapture]::PostMessage($opacityDialog,0x111,[IntPtr]1,[IntPtr]::Zero)){throw 'Cannot apply opacity'}
   Await-State { -not [DasteCapture]::IsWindow($opacityDialog) -and [DasteCapture]::GetPrivateProfileInt('Daste','DasteAcrylicTint',99,$profile) -eq 63 } 'Arbitrary opacity 63 percent persists'
   Click-SettingsTab $hwnd 1
   Click-Setting $hwnd 2
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelHeight',99,$profile) -eq 0 -and [DasteCapture]::GetPrivateProfileInt('Daste','DasteCardWidth',99,$profile) -eq 220 } 'Reset restores automatic height and default card width'
   Click-Setting $hwnd 0
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelHeight',99,$profile) -eq 360 } 'Fixed 360 DIP remains selectable'
   Send-Key $hwnd 0x0D
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelHeight',99,$profile) -eq 386 } 'Restore explicit fixture height'
   # The independent scale setting changes actual paint DPI, then returns to baseline.
   Click-Setting $hwnd 3;Apply-Range $hwnd 110 $true
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.UiScale').ToInt64() -eq 110 } 'Application scale changes to 110 percent'
   foreach($scaleValue in @(115,125,80,90,100)){Send-Key $hwnd 0x0D;Apply-Range $hwnd $scaleValue;Await-State { [DasteCapture]::GetProp($hwnd,'Daste.UiScale').ToInt64() -eq $scaleValue } 'Scale range edits and persists'}
   # Cancel restores the live view without saving the temporary value.
   Send-Key $hwnd 0x0D
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Scale preview cancel dialog opens'
   $scaleDialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if(-not [DasteCapture]::SetTrackbar($scaleDialog,2303,117)){throw 'Cannot preview temporary scale'}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.UiScale').ToInt64() -eq 117 } 'Temporary scale visibly applied'
   if(-not [DasteCapture]::PostMessage($scaleDialog,0x111,[IntPtr]2,[IntPtr]::Zero)){throw 'Cannot cancel scale preview'}
   Await-State { -not [DasteCapture]::IsWindow($scaleDialog) -and [DasteCapture]::GetProp($hwnd,'Daste.UiScale').ToInt64() -eq 100 -and [DasteCapture]::GetPrivateProfileInt('Daste','DasteUiScale',99,$profile) -eq 100 } 'Cancel restores painted and saved scale'
   # Reset now selects full work-area width; restore the original fixture width before later geometry tests.
   Click-SettingsTab $hwnd 0
   Click-Setting $hwnd 4;Apply-Range $hwnd 72
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelWidth',99,$profile) -eq 72 } 'Reset full width changes to 72'
   Send-Key $hwnd 0x0D;Apply-Range $hwnd 84
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelWidth',99,$profile) -eq 84 } 'Width range changes to 84'
   Send-Key $hwnd 0x0D;Apply-Range $hwnd 96
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelWidth',99,$profile) -eq 96 } 'Restore fixture width 96'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) -and [DasteCapture]::GetProp($hwnd,'Daste.CardWidth').ToInt64() -eq 220 } 'Default card layout rendered'
   Rows $hwnd 48 'Layout changes retain current history'
   # Message-driven top-edge drag; same path as real pointer events, no host cursor movement.
   $resizeBeforeDrag=[DasteCapture]::GetProp($hwnd,'Daste.ResizeCalls').ToInt64()
   $scale=[DasteCapture]::GetDpiForWindow($hwnd)/96.0
   if(-not [DasteCapture]::DragHeight($hwnd,[int]($r.Right/2),[int](5*$scale),-[int](40*$scale))){throw 'Could not post height drag'}
   Await-State {
     $sz=New-Object DasteCapture+RECT
     [DasteCapture]::GetClientRect($hwnd,[ref]$sz) -and $sz.Bottom -gt ($r.Bottom+20*$scale) -and
     [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelHeight',99,$profile) -eq 426
   } 'Top-edge drag changes and persists actual panel height'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.ResizeCalls').ToInt64() -gt $resizeBeforeDrag -and [DasteCapture]::GetProp($hwnd,'Daste.RenderRows').ToInt64() -eq 49 } 'Actual height change still resizes live render target'
   if(-not [DasteCapture]::DragHeight($hwnd,[int]($r.Right/2),[int](5*$scale),[int](40*$scale))){throw 'Could not restore height by drag'}
   Await-State {
     $sz=New-Object DasteCapture+RECT
     [DasteCapture]::GetClientRect($hwnd,[ref]$sz) -and $sz.Bottom -eq $r.Bottom -and
     [DasteCapture]::GetPrivateProfileInt('Daste','DastePanelHeight',99,$profile) -eq 386
   } 'Top-edge drag restores height without losing history'
 }
 if($VerifyVisual){
   # Test the compact search trigger, its expansion and actual D2D clear-query hit region.
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) -and [DasteCapture]::GetProp($hwnd,'Daste.SearchWidth').ToInt64() -le 92 -and -not [DasteCapture]::Visible($search) } 'Collapsed search draws only the Daste entry, not the native child'
   $toolbarFont=[DasteCapture]::GetProp($hwnd,'Daste.ToolbarFontDip').ToInt64()
   $searchFont=[DasteCapture]::GetProp($hwnd,'Daste.SearchFontPx').ToInt64()
   $scalePercent=[DasteCapture]::GetProp($hwnd,'Daste.UiScale').ToInt64()
   $effectiveDpi=[math]::Round([DasteCapture]::GetDpiForWindow($hwnd)*$scalePercent/100.0,[MidpointRounding]::AwayFromZero)
   $expectedFont=[math]::Round($toolbarFont*$effectiveDpi/96.0,[MidpointRounding]::AwayFromZero)
   if($toolbarFont -lt 11 -or $toolbarFont -gt 14 -or $searchFont -ne $expectedFont -or [DasteCapture]::GetProp($hwnd,'Daste.SearchFontWeight').ToInt64() -ne 600){throw "Toolbar/search font mismatch: toolbar=$toolbarFont DIP, search=$searchFont px, expected=$expectedFont px"}
   Write-Host 'PASS: native search font matches DirectWrite toolbar size and semibold weight'
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-search-collapsed-clean.png')}
   if(-not [DasteCapture]::SearchIsolated($hwnd,$search)){throw 'Search host is not an isolated owned surface'}
   function Search-Samples([IntPtr]$edit){
     $rect=New-Object DasteCapture+RECT
     if(-not [DasteCapture]::GetWindowRect($edit,[ref]$rect)){throw 'Cannot locate search for pixel comparison'}
     $width=$rect.Right-$rect.Left
     $sampleTop=[int]($rect.Top+2)
     $sampleBottom=[int]($rect.Bottom-3)
     foreach($fraction in @(.15,.35,.55,.75)){
       $x=[int]($rect.Left+[int]($width*$fraction))
       foreach($y in @($sampleTop,$sampleBottom)){
         $color=[DasteCapture]::ScreenPixel($x,$y)
         if($color -eq [uint32]::MaxValue){throw 'Search pixel capture failed'}
         $color
       }
     }
   }
   function Search-PixelsMatch([uint32[]]$before,[uint32[]]$after,[int]$tolerance=12){
     if($before.Count -ne 8 -or $after.Count -ne 8){throw "Expected eight screen samples, got $($before.Count) and $($after.Count)"}
     for($j=0;$j -lt $before.Count;$j++){
       foreach($shift in @(0,8,16)){
         if([math]::Abs([int](($before[$j] -shr $shift)-band 255)-[int](($after[$j] -shr $shift)-band 255)) -gt $tolerance){return $false}
       }
     }
     return $true
   }
   $collapsedRect=New-Object DasteCapture+RECT
   [void][DasteCapture]::GetWindowRect($search,[ref]$collapsedRect)
   $beforeSearch=@(Search-Samples $search)
   Click-Dip $hwnd ($w-55) 30
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SearchWidth').ToInt64() -gt 125 } 'Click expands native search surface'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SearchFocused').ToInt64() -eq 1 } 'Expanded search has keyboard focus'
   Await-State { [DasteCapture]::Visible($search) -and -not [DasteCapture]::SearchSurfaceEmpty($search) -and -not [DasteCapture]::OutsidePanel($search,$hwnd) } 'Expanded search uses real native edit surface'
   if([DasteCapture]::GetProp($hwnd,'Daste.SearchTransparency').ToInt64() -eq 1){if(-not [DasteCapture]::SearchKeyed([DasteCapture]::GetProp($hwnd,'Daste.SearchHost'),[uint32]([DasteCapture]::GetProp($hwnd,'Daste.SearchKey').ToInt64()-1))){throw 'Search transparency mode reported without a native color key'}}else{if([DasteCapture]::GetProp($hwnd,'Daste.SearchTransparency').ToInt64() -ne 2){throw 'No valid search surface mode'}}
   try{Await-State { Search-PixelsMatch $beforeSearch @(Search-Samples $search) } 'Expanded blank search background matches the panel pixels'}catch{Write-Host ('Search background samples: before={0}; expanded={1}' -f ($beforeSearch -join ','),(@(Search-Samples $search) -join ','));throw}
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-search-expanded-clean.png')}
   $expandedRect=New-Object DasteCapture+RECT
   [void][DasteCapture]::GetWindowRect($search,[ref]$expandedRect)
   if($expandedRect.Left -ne $collapsedRect.Left -or $expandedRect.Top -ne $collapsedRect.Top){throw 'Search HWND moved when acquiring focus'}
   if(-not [DasteCapture]::UsesTsf($search)){throw 'Expected native RichEdit with TSF enabled'}
   if(-not [DasteCapture]::OwnedTextGeometry($hwnd,[DasteCapture]::GetProp($hwnd,'Daste.SearchHost'),$search,100)){throw 'Shared search surface owner or geometry mismatch'}
   Write-Host 'PASS: RichEdit TSF active and shared input host retains position before and after focus'
   if(-not [DasteCapture]::SetText($search,'')){throw 'Cannot clear search before typing'}
   if(-not [DasteCapture]::IsWindowUnicode($search)){throw 'Search control is not Unicode'}
   function Assert-SearchText([string]$expected,[string]$label){
     try{Await-State { [DasteCapture]::GetText($search) -ceq $expected } $label}
     catch{
       $actual=[DasteCapture]::GetText($search)
       $actualCodes=if($null -ne $actual){($actual.ToCharArray() | ForEach-Object { 'U+{0:X4}' -f [int]$_ }) -join ' '}else{'<null>'}
       $expectedCodes=($expected.ToCharArray() | ForEach-Object { 'U+{0:X4}' -f [int]$_ }) -join ' '
       Write-Host "Search input diagnostic: expected [$expectedCodes], actual [$actualCodes]"
       throw
     }
   }
   if(-not [DasteCapture]::TypeText($search,'abc123')){throw 'Cannot post ASCII characters'}
   Assert-SearchText 'abc123' 'Rapid ASCII typing preserves character order'
   $suffix=[string][char]0x4E2D+[char]0x6587
   if(-not [DasteCapture]::TypeText($search,$suffix)){throw 'Cannot post Unicode characters'}
   $typed='abc123'+$suffix
   Assert-SearchText $typed 'Rapid mixed Unicode characters remain in input order'
   Send-Key $search 0x24
   if(-not [DasteCapture]::TypeText($search,'Z')){throw 'Cannot insert at beginning'}
   Assert-SearchText ('Z'+$typed) 'Native caret inserts at beginning without jumping to end'
   # RichEdit handles Backspace as a key command rather than an isolated
   # WM_CHAR(8). Validate actual deletion with a real keyboard down/up pair.
   Send-Key $search 0x27
   Await-State { [DasteCapture]::Selection($search) -eq 0x00020002 } 'Right arrow moves caret exactly one position'
   # Keep the existing text and verify foreground input; do not reset it
   # before testing the deletion operation.
   if(-not [DasteCapture]::HasKeyboardFocus($search)){
     if(-not [DasteCapture]::ActivateForeground($hwnd)){throw 'Cannot activate Daste for real keyboard test'}
     Click-Dip $hwnd ($w-55) 30
   }
   Await-State { [DasteCapture]::HasKeyboardFocus($search) } 'Search has actual foreground keyboard focus'
   if(-not [DasteCapture]::PhysicalKey($search,0x24)){throw 'Cannot send physical Home key'}
   Await-State { [DasteCapture]::Selection($search) -eq 0 } 'Physical Home positions caret at beginning'
   for($i=1;$i -le 2;$i++){
     if(-not [DasteCapture]::PhysicalKey($search,0x27)){throw 'Cannot send physical Right key'}
     $expectedSelection=$i*65537
     Await-State { [DasteCapture]::Selection($search) -eq $expectedSelection } "Physical Right moves caret to $i"
   }
   if(-not [DasteCapture]::PhysicalKey($search,0x08)){throw 'Cannot send physical Backspace key'}
   Assert-SearchText ('Zbc123'+$suffix) 'Physical Backspace deletes exactly one character'
   Await-State { [DasteCapture]::Selection($search) -eq 0x00010001 } 'Physical Backspace leaves caret at expected position'
   if(-not [DasteCapture]::PhysicalKey($search,0x2E)){throw 'Cannot send physical Delete key'}
   Assert-SearchText ('Zc123'+$suffix) 'Physical Delete removes only the following character'
   Await-State { [DasteCapture]::Selection($search) -eq 0x00010001 } 'Physical Delete preserves caret position'
   if(-not [DasteCapture]::PhysicalKey($search,0x23)){throw 'Cannot send physical End key'}
   $expectedEnd=('Zc123'+$suffix).Length*65537
   Await-State { [DasteCapture]::Selection($search) -eq $expectedEnd } 'Physical End moves to end of mixed Unicode text'
   if(-not [DasteCapture]::PhysicalKey($search,0x08)){throw 'Cannot delete final Chinese character'}
   Assert-SearchText ('Zc123'+[char]0x4E2D) 'Physical Backspace removes one Chinese character'
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-search-typing.png')}

   # Test live results while the native editor still owns focus, including
   # a deliberately outstanding composition-start message.
   if(-not [DasteCapture]::SetText($search,'')){throw 'Cannot reset live search'}
   Rows $hwnd 48 'Clearing focused search restores full history'
   if(-not [DasteCapture]::TypeText($search,'Meeting notes')){throw 'Cannot type focused search'}
   Assert-SearchText 'Meeting notes' 'Focused typing changes actual editor text'
   Rows $hwnd 1 'Live search updates while editor is focused'
   if(-not [DasteCapture]::SetText($search,'')){throw 'Cannot reset composition fixture'}
   Rows $hwnd 48 'Focused clearing restores history before composition'
   if(-not [DasteCapture]::SearchCompositionNotice($hwnd,$search,$true)){throw 'Cannot start composition fixture'}
   # A fabricated IME start can consume raw WM_CHAR without a real IME
   # context. Set the actual editor text to isolate the search-state gate.
   if(-not [DasteCapture]::SetText($search,'Meeting notes')){throw 'Cannot set composition fixture text'}
   Assert-SearchText 'Meeting notes' 'Composition fixture exposes actual editor text'
   Rows $hwnd 1 'Live search updates during outstanding composition state'
   Await-State { [DasteCapture]::HasKeyboardFocus($search) -and [DasteCapture]::GetProp($hwnd,'Daste.SearchFocused').ToInt64() -eq 1 } 'Live results retain editor focus'
   if(-not [DasteCapture]::SearchCompositionNotice($hwnd,$search,$false)){throw 'Cannot end composition fixture'}
   if(-not [DasteCapture]::PhysicalKey($search,0x0D)){throw 'Cannot send search Enter'}
   Rows $hwnd 1 'Enter submits focused query without pasting'
   Await-State { [DasteCapture]::Visible($hwnd) -and [DasteCapture]::HasKeyboardFocus($search) -and [DasteCapture]::GetText($search) -ceq 'Meeting notes' } 'Search Enter keeps editor open and text unchanged'
   if(-not [DasteCapture]::SetText($search,'? type:image "meeting notes"')){throw 'Cannot set advanced type query'}
   Rows $hwnd 0 'Advanced query intersects content type and phrase'
   if(-not [DasteCapture]::SetText($search,'? is:favorite type:text "MEETING NOTES"')){throw 'Cannot set advanced favorite query'}
   Rows $hwnd 1 'Advanced case-insensitive phrase and favorite query'
   Await-State { [DasteCapture]::HasKeyboardFocus($search) } 'Advanced search retains native editor focus'
   if(-not [DasteCapture]::SetText($search,'Meeting notes')){throw 'Cannot seed visual query'}
   Rows $hwnd 1 'Literal query before visual filter'
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AE,[IntPtr]1,[IntPtr]0)){throw 'Cannot invoke visual favorite filter'}
   Await-State { [DasteCapture]::GetText($search) -ceq '? "Meeting notes" is:favorite' } 'Visual filter builds actual native query'
   Rows $hwnd 1 'Visual filter queries actual favorite record'
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AE,[IntPtr]2,[IntPtr]0)){throw 'Cannot invoke visual pinned filter'}
   Rows $hwnd 0 'Visual pinned filter intersects favorite query'
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AE,[IntPtr]5,[IntPtr]0)){throw 'Cannot clear visual filters'}
   Rows $hwnd 1 'Clearing visual filters preserves search phrase'
   if(-not [DasteCapture]::SetText($search,'Daste fixture nonexistent query 82639')){throw 'Could not set empty-state query'}
   Rows $hwnd 0 'No-match search renders actual empty state'
   Click-Dip $hwnd ([int]($w/2)) 55
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SearchWidth').ToInt64() -le 92 } 'Outside click removes search focus and collapses the field'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SearchFocused').ToInt64() -eq 0 -and -not [DasteCapture]::Visible($search) -and -not [DasteCapture]::Visible([DasteCapture]::GetProp($hwnd,'Daste.SearchHost')) -and [DasteCapture]::SearchSurfaceEmpty($search) } 'Collapsed search has no focus ring or native surface'
   try{Await-State { Search-PixelsMatch $beforeSearch @(Search-Samples $search) } 'Collapsed search leaves no residual rectangular pixels'}catch{Write-Host ('Search background samples: before={0}; collapsed={1}' -f ($beforeSearch -join ','),(@(Search-Samples $search) -join ','));throw}
   Await-State { [DasteCapture]::GetText($search) -eq 'Daste fixture nonexistent query 82639' } 'Collapsed search preserves its query'
   Click-Dip $hwnd ($w-55) 30
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SearchWidth').ToInt64() -gt 125 } 'Collapsed search reopens and regains focus'
   Click-Dip $hwnd ($w-27) 30
   Await-State { [DasteCapture]::GetText($search) -eq '' } 'Search clear icon clears native EDIT'
   Rows $hwnd 48 'Clear icon restores actual history'
 }
 if($VerifyVisual){
   $filterX=if($w -lt 930){16+3*$step+($step-4)/2}else{487}
   Click-Dip $hwnd $filterX $toolbarY
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.MenuPainted').ToInt64() -eq 1 } 'Native filter popup actually owner-drawn'
   $menuWindow=[DasteCapture]::FindMenu([uint32]$script:proc.Id)
   if($menuWindow -ne [IntPtr]::Zero -and $CaptureVariants){
     Send-Key $menuWindow 0x28
     Start-Sleep -Milliseconds 150
     Save-Window $menuWindow (Join-Path (Split-Path -Parent $Output) 'native-menu.png') 180
     Send-Key $menuWindow 0x1B
     Await-State { -not [DasteCapture]::IsWindow($menuWindow) } 'Custom menu Escape destroys actual popup'
   }
   if(-not [DasteCapture]::PostMessage($hwnd,0x1F,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Cannot cancel menu'}
   Start-Sleep -Milliseconds 250
   if(-not [DasteCapture]::SetText($search,'Meeting notes')){throw 'Search unresponsive after cancel'}
   Rows $hwnd 1 'Menu cancellation preserves responsive history'
   if(-not [DasteCapture]::SetText($search,'')){throw 'Cannot restore full history'}
   Rows $hwnd 48 'Cancelled menu did not mutate history'
 }
 if($VerifyVisual -and $VerifyBoards){
   Click-Dip $hwnd $boardsX $toolbarY
   Await-State { -not [DasteCapture]::SearchAvailable($hwnd,$search) -and -not [DasteCapture]::Visible($search) } 'Pinboards opens before naming dialog'
   $boardToolbarStep=[math]::Min(110,($w-32)/5)
   Click-Dip $hwnd (16+1.5*$boardToolbarStep-3) $(if($w -lt 930){118}else{79})
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Native naming dialog opened'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   $name=[DasteCapture]::GetDlgItem($dialog,2301)
   $ok=[DasteCapture]::GetDlgItem($dialog,1)
   if($name -eq [IntPtr]::Zero -or $ok -eq [IntPtr]::Zero){throw 'Missing native naming controls'}
   Await-State { -not [DasteCapture]::IsWindowEnabled($ok) } 'Empty group name disables Create'
   if(-not [DasteCapture]::SetText($name,'  Daste fixture cancel  ')){throw 'Cannot type name'}
   Await-State { [DasteCapture]::IsWindowEnabled($ok) } 'Nonempty group name enables Create'
   if(-not [DasteCapture]::PostMessage($dialog,0x111,[IntPtr]2,[IntPtr]::Zero)){throw 'Cannot cancel naming dialog'}
   Await-State { -not [DasteCapture]::IsWindow($dialog) } 'Native naming dialog cancelled'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) } 'Naming cancellation returns to history'
   Rows $hwnd 48 'Cancelled naming dialog retains original history'
 }
 if($VerifyVisual -and $CaptureVariants){
   if(-not [DasteCapture]::SetText($search,'Synthetic HTML reading preview')){throw 'Could not search HTML fixture'}
   Rows $hwnd 1 'HTML-only record found'
   Send-Key $hwnd 0x20
   Await-State {
     $edit=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit')
     if($edit -eq [IntPtr]::Zero -or -not [DasteCapture]::Visible($edit) -or [DasteCapture]::SearchSurfaceEmpty($edit) -or [DasteCapture]::OutsidePanel($edit,$hwnd)){return $false}
     $text=[DasteCapture]::GetText($edit)
     $text -like '*Research notes*First & second*Next line*- List item*' -and $text -notlike '*<h2>*'
   } 'HTML-only preview shows readable text without markup'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) } 'HTML preview returns to history'
   if(-not [DasteCapture]::SetText($search,'')){throw 'Could not restore history after HTML'}
   Rows $hwnd 48 'HTML preview preserves full history'
   if(-not [DasteCapture]::SetText($search,'def average(')){throw 'Could not search code fixture'}
   Rows $hwnd 1 'Code reading fixture found'
   Send-Key $hwnd 0x20
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -ne [IntPtr]::Zero } 'Original code preview opens'
   $originalCode=[DasteCapture]::GetText([DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit'))
   if($originalCode -notlike 'def average(*return sum(values)*'){throw 'Code preview opened a stale or unexpected record'}
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AD,[IntPtr]12,[IntPtr]0)){throw 'Cannot open code reading view'}
   Await-State { $e=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit');[DasteCapture]::GetProp($hwnd,'Daste.ReadingMode').ToInt64() -eq 12 -and [DasteCapture]::WindowClass($e) -eq 'RICHEDIT50W' -and [DasteCapture]::GetText($e) -like '*return sum(values)*' } 'Native highlighted code reading view'
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AD,[IntPtr]11,[IntPtr]0)){throw 'Cannot open Markdown reading view'}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.ReadingMode').ToInt64() -eq 11 } 'Markdown reading mode switches native control'
   Send-Key $hwnd 0x71
   Await-State { $e=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit');[DasteCapture]::GetProp($hwnd,'Daste.ReadingMode') -eq [IntPtr]::Zero -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewEditing').ToInt64() -eq 1 -and [DasteCapture]::GetText($e) -ceq $originalCode } 'Editing restores exact original text rather than rendered content'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::SearchAvailable($hwnd,$search) -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq [IntPtr]::Zero } 'Reading view returns without mutation'
   # Both queries return one record. Row count alone cannot distinguish
   # the old code result from the new RTF result during search debounce.
   $codeGeneration=[DasteCapture]::GetProp($hwnd,'Daste.PageGeneration').ToInt64()
   if($codeGeneration -le 0){throw 'Missing committed code query generation'}
   if(-not [DasteCapture]::SetText($search,'Synthetic RTF document preview')){throw 'Could not search RTF fixture'}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PageGeneration').ToInt64() -gt $codeGeneration -and [DasteCapture]::GetProp($hwnd,'Daste.RenderRows').ToInt64() -eq 2 } 'New RTF query committed, not previous one-row code result'
   Rows $hwnd 1 'RTF and Unicode record found'
   Send-Key $hwnd 0x20
   Await-State {
     $edit=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit')
     if($edit -eq [IntPtr]::Zero -or -not [DasteCapture]::Visible($edit) -or [DasteCapture]::SearchSurfaceEmpty($edit) -or [DasteCapture]::OutsidePanel($edit,$hwnd)){return $false}
     $text=[DasteCapture]::GetText($edit)
     ([DasteCapture]::WindowClass($edit) -eq 'RICHEDIT50W') -and ($text -like '*Styled heading*Original color*Plain paragraph*') -and ($text -notlike '*Plain fallback sentinel*')
   } 'Visible RichEdit extracts RTF text instead of Unicode fallback'
   $richHost=[DasteCapture]::GetProp($hwnd,'Daste.PreviewHost')
   $richKey=[DasteCapture]::GetProp($hwnd,'Daste.PreviewKey').ToInt64()-1
   if($richHost -eq [IntPtr]::Zero -or $richKey -lt 0 -or -not [DasteCapture]::SearchKeyed($richHost,[uint32]$richKey)){throw 'RichEdit preview does not expose its real transparent key'}
   Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-rtf.png')
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq [IntPtr]::Zero -and [DasteCapture]::SearchAvailable($hwnd,$search) } 'RTF preview returns to history'
   if(-not [DasteCapture]::SetText($search,'')){throw 'Could not restore history after RTF'}
   Rows $hwnd 48 'RTF preview preserves full history'
 }
 Write-Host 'Interaction checks complete; this is message-driven native HWND testing, not physical input or paste acceptance.'
}
# Custom native modal controls can paint correctly on the actual desktop
# while PrintWindow omits their composited foreground. Capture the exact
# visible modal rectangle; retain the nonblank color threshold and the
# separate actual-screen body/button ink assertions at the call site.
function Save-ModalScreen([IntPtr]$hwnd,[string]$destination){
 $rect=New-Object DasteCapture+RECT
 if(-not [DasteCapture]::Visible($hwnd) -or [DasteCapture]::GetForegroundWindow() -ne $hwnd -or -not [DasteCapture]::GetWindowRect($hwnd,[ref]$rect)){throw 'Cannot capture actual foreground modal'}
 $width=$rect.Right-$rect.Left;$height=$rect.Bottom-$rect.Top
 if($width -lt 300 -or $height -lt 100){throw 'Unexpected modal capture size'}
 $screen=[System.Windows.Forms.SystemInformation]::VirtualScreen
 if($rect.Left -lt $screen.Left -or $rect.Top -lt $screen.Top -or $rect.Right -gt $screen.Right -or $rect.Bottom -gt $screen.Bottom){throw 'Modal capture extends outside desktop'}
 $bitmap=[System.Drawing.Bitmap]::new($width,$height)
 $graphics=[System.Drawing.Graphics]::FromImage($bitmap)
 try{
   $graphics.CopyFromScreen($rect.Left,$rect.Top,0,0,$bitmap.Size)
   $colors=[System.Collections.Generic.HashSet[int]]::new()
   # Sample densely because a minimalist confirmation contains sparse text
   # and no native caption gradient. The required color count is unchanged.
   for($y=0;$y -lt $height -and $colors.Count -lt 16;$y++){for($x=0;$x -lt $width -and $colors.Count -lt 16;$x++){[void]$colors.Add($bitmap.GetPixel($x,$y).ToArgb())}}
   if($colors.Count -lt 16){throw "Blank or insufficiently varied actual modal capture ($destination); not publishing a fake screenshot"}
   New-Item -ItemType Directory -Force (Split-Path -Parent $destination) | Out-Null
   $bitmap.Save([IO.Path]::GetFullPath($destination),[System.Drawing.Imaging.ImageFormat]::Png)
   Write-Host "Captured actual foreground modal from composed desktop: ${width}x${height}"
 }finally{$graphics.Dispose();$bitmap.Dispose()}
}
function Save-Window([IntPtr]$hwnd,[string]$destination,[int]$minimumWidth=300){
 $rect=New-Object DasteCapture+RECT
 if(-not [DasteCapture]::GetClientRect($hwnd,[ref]$rect) -or $rect.Right -lt $minimumWidth -or $rect.Bottom -lt 100){throw 'Unexpected window size'}
 # Capture the exact process window using PrintWindow, not a full-screen capture.
 $bitmap=[System.Drawing.Bitmap]::new($rect.Right,$rect.Bottom)
 $graphics=[System.Drawing.Graphics]::FromImage($bitmap)
 try {
   $isMenu=[DasteCapture]::WindowClass($hwnd) -eq 'DasteModernMenu'
   $flags=if($isMenu){@(1,3)}else{@(3)}
   $valid=$false
   foreach($flag in $flags){
     $graphics.Clear([System.Drawing.Color]::Black)
     $dc=$graphics.GetHdc()
     try { $captured=[DasteCapture]::PrintWindow($hwnd,$dc,[uint32]$flag) } finally { $graphics.ReleaseHdc($dc) }
     if(-not $captured){continue}
     $colors=[System.Collections.Generic.HashSet[int]]::new()
     $step=if($isMenu){2}else{8}
     for($y=$step;$y -lt $bitmap.Height;$y+=$step){for($x=$step;$x -lt $bitmap.Width;$x+=$step){[void]$colors.Add($bitmap.GetPixel($x,$y).ToArgb())}}
     if($colors.Count -ge 16){$valid=$true;break}
     Write-Host "Capture retry: $([DasteCapture]::WindowClass($hwnd)); flags=$flag; distinct sampled colors=$($colors.Count)"
   }
   if(-not $valid){throw "Blank or insufficiently varied capture ($destination); not publishing a fake screenshot"}
   $parent=Split-Path -Parent $destination
   New-Item -ItemType Directory -Force $parent | Out-Null
   $bitmap.Save([IO.Path]::GetFullPath($destination),[System.Drawing.Imaging.ImageFormat]::Png)
   Write-Host "Captured actual Daste window: $($bitmap.Width)x$($bitmap.Height); synthetic data only; visual review still required."
 }finally{$graphics.Dispose();$bitmap.Dispose()}
}
# Read actual desktop pixels, not PrintWindow, WM_DRAWITEM counts or HWND
# existence. Exclude the rounded button edge so the central glyph is tested.
function Assert-ControlInk([IntPtr]$dialog,[int]$id,[bool]$button){
 $child=[DasteCapture]::GetDlgItem($dialog,$id)
 if($child -eq [IntPtr]::Zero -or -not [DasteCapture]::Visible($child) -or [string]::IsNullOrWhiteSpace([DasteCapture]::GetText($child))){throw "Missing visible text control $id"}
 $r=New-Object DasteCapture+RECT
 if(-not [DasteCapture]::GetWindowRect($child,[ref]$r)){throw "Cannot locate control $id"}
 $width=$r.Right-$r.Left;$height=$r.Bottom-$r.Top
 $mx=if($button){[int]($width*.15)}else{0}
 $my=if($button){[int]($height*.22)}else{0}
 $width-=$mx*2;$height-=$my*2
 if($width -lt 8 -or $height -lt 8){throw "Control $id is clipped"}
 $bitmap=[System.Drawing.Bitmap]::new($width,$height)
 $graphics=[System.Drawing.Graphics]::FromImage($bitmap)
 try{
   $graphics.CopyFromScreen(($r.Left+$mx),($r.Top+$my),0,0,$bitmap.Size)
   $hist=[int[]]::new(256)
   for($y=0;$y -lt $height;$y++){for($x=0;$x -lt $width;$x++){
     $c=$bitmap.GetPixel($x,$y);$l=[int](.2126*$c.R+.7152*$c.G+.0722*$c.B);$hist[$l]++
   }}
   $dominant=0;for($i=1;$i -lt 256;$i++){if($hist[$i] -gt $hist[$dominant]){$dominant=$i}}
   $ink=0;for($i=0;$i -lt 256;$i++){if([math]::Abs($i-$dominant) -ge 45){$ink+=$hist[$i]}}
   if($ink -lt 6){throw "Actual desktop control $id has no readable foreground ink (contrast pixels=$ink)"}
   Write-Host "PASS: actual screen text ink on control $id ($ink contrasting pixels)"
 }finally{$graphics.Dispose();$bitmap.Dispose()}
}
function Assert-PromptInk([IntPtr]$dialog){
 Start-Sleep -Milliseconds 250
 Assert-ControlInk $dialog 2390 $false
 Assert-ControlInk $dialog 6 $true
 Assert-ControlInk $dialog 7 $true
}
function Start-GlassBackdropFixture {
 Add-Type -AssemblyName System.Windows.Forms
 $bounds=[System.Windows.Forms.Screen]::PrimaryScreen.Bounds
 $bitmap=[System.Drawing.Bitmap]::new($bounds.Width,$bounds.Height)
 $graphics=[System.Drawing.Graphics]::FromImage($bitmap)
 try {
   $graphics.Clear([System.Drawing.Color]::FromArgb(245,20,145))
   $colors=@(
     [System.Drawing.Color]::FromArgb(245,20,145),
     [System.Drawing.Color]::FromArgb(20,185,235),
     [System.Drawing.Color]::FromArgb(245,190,25),
     [System.Drawing.Color]::FromArgb(75,70,225)
   )
   $stripe=[math]::Max(240,[int]($bounds.Width/4))
   for($x=0;$x -lt $bounds.Width;$x+=$stripe){
     $brush=[System.Drawing.SolidBrush]::new($colors[[int](($x/$stripe)%$colors.Count)])
     try{$graphics.FillRectangle($brush,$x,0,[math]::Min($stripe,$bounds.Width-$x),$bounds.Height)}finally{$brush.Dispose()}
   }
   # High-contrast horizontal markers make live sampling/refraction visible.
   $graphics.FillRectangle([System.Drawing.Brushes]::White,0,[int]($bounds.Height*.34),$bounds.Width,[int]($bounds.Height*.035))
   $graphics.FillRectangle([System.Drawing.Brushes]::Black,0,[int]($bounds.Height*.68),$bounds.Width,[int]($bounds.Height*.035))
 } finally {$graphics.Dispose()}
 $form=New-Object System.Windows.Forms.Form
 $form.FormBorderStyle=[System.Windows.Forms.FormBorderStyle]::None
 $form.StartPosition=[System.Windows.Forms.FormStartPosition]::Manual
 $form.Bounds=$bounds
 $form.ShowInTaskbar=$false
 $form.TopMost=$true
 $form.BackgroundImage=$bitmap
 $form.BackgroundImageLayout=[System.Windows.Forms.ImageLayout]::Stretch
 $form.Text='Daste Liquid Glass Backdrop Fixture'
 $form.Show()
 [System.Windows.Forms.Application]::DoEvents()
 $script:glassBackdrop=$form
 $script:glassBackdropBitmap=$bitmap
 $script:glassBackdropBounds=$bounds
}
function Save-DesktopWindow([IntPtr]$hwnd,[string]$destination){
 $rect=New-Object DasteCapture+RECT
 if(-not [DasteCapture]::GetWindowRect($hwnd,[ref]$rect)){throw 'Cannot locate glass window for desktop capture'}
 $left=[math]::Max($script:glassBackdropBounds.Left,$rect.Left-80)
 $top=[math]::Max($script:glassBackdropBounds.Top,$rect.Top-80)
 $right=[math]::Min($script:glassBackdropBounds.Right,$rect.Right+80)
 $bottom=[math]::Min($script:glassBackdropBounds.Bottom,$rect.Bottom+80)
 $bitmap=[System.Drawing.Bitmap]::new($right-$left,$bottom-$top)
 $graphics=[System.Drawing.Graphics]::FromImage($bitmap)
 try {
   $graphics.CopyFromScreen($left,$top,0,0,$bitmap.Size)
   $parent=Split-Path -Parent $destination
   New-Item -ItemType Directory -Force $parent | Out-Null
   $bitmap.Save([IO.Path]::GetFullPath($destination),[System.Drawing.Imaging.ImageFormat]::Png)
   Write-Host "Captured live desktop composition: $($bitmap.Width)x$($bitmap.Height)"
 } finally {$graphics.Dispose();$bitmap.Dispose()}
}
function Assert-LiveGlassBackdrop([IntPtr]$hwnd){
 $rect=New-Object DasteCapture+RECT
 if(-not [DasteCapture]::GetWindowRect($hwnd,[ref]$rect)){throw 'Cannot locate glass window'}
 $sx=$rect.Left+30;$sy=$rect.Top+64
 $bx=$sx-$script:glassBackdropBounds.Left;$by=$sy-$script:glassBackdropBounds.Top
 if($bx -lt 0 -or $by -lt 0 -or $bx -ge $script:glassBackdropBitmap.Width -or $by -ge $script:glassBackdropBitmap.Height){throw 'Glass sample point is outside the backdrop fixture'}
 $expected=$script:glassBackdropBitmap.GetPixel($bx,$by)
 $opacity=[DasteCapture]::GetProp($hwnd,'Daste.PresentedOpacity').ToInt64()
 $alphaComposition=[DasteCapture]::GetProp($hwnd,'Daste.LensAlphaComposition').ToInt64()
 $alphaEnabled=[DasteCapture]::GetProp($hwnd,'Daste.LensAlphaEnabled').ToInt64()
 $bufferAlpha=[DasteCapture]::GetProp($hwnd,'Daste.LensBackbufferAlpha').ToInt64()
 $bufferBgra=[DasteCapture]::GetProp($hwnd,'Daste.LensBackbufferBGRA').ToInt64()
 Write-Host ("Liquid Glass alpha diagnostics: opacity marker {0}, DwmEnableBlurBehindWindow HRESULT 0x{1:X8}, enabled {2}, swapchain BGRA 0x{3:X8}, buffer alpha {4}" -f $opacity,$alphaComposition,$alphaEnabled,$bufferBgra,$bufferAlpha)
 if($alphaComposition -ne 0 -or $alphaEnabled -ne 1){throw "DWM per-pixel alpha composition was not enabled (HRESULT 0x$('{0:X8}' -f $alphaComposition))"}
 if($opacity -ne 21){throw "Expected 20% glass tint (marker 21), got $opacity"}
 $pixel=[DasteCapture]::PanelPixel($hwnd)
 if($pixel -eq [uint32]::MaxValue){throw 'Glass sample point is not owned by the Daste window'}
 $actualR=[int]($pixel -band 255);$actualG=[int](($pixel -shr 8)-band 255);$actualB=[int](($pixel -shr 16)-band 255)
 $expectedR=[int]$expected.R;$expectedG=[int]$expected.G;$expectedB=[int]$expected.B
 $outsideX=if($rect.Right+8 -lt $script:glassBackdropBounds.Right){$rect.Right+8}else{$rect.Left-8}
 $outsideY=$sy
 $outsideExpected=$script:glassBackdropBitmap.GetPixel($outsideX-$script:glassBackdropBounds.Left,$outsideY-$script:glassBackdropBounds.Top)
 $outsidePixel=[DasteCapture]::ScreenPixel($outsideX,$outsideY)
 $outsideR=[int]($outsidePixel -band 255);$outsideG=[int](($outsidePixel -shr 8)-band 255);$outsideB=[int](($outsidePixel -shr 16)-band 255)
 $outsideDistance=[math]::Sqrt([math]::Pow($outsideR-$outsideExpected.R,2)+[math]::Pow($outsideG-$outsideExpected.G,2)+[math]::Pow($outsideB-$outsideExpected.B,2))
 Write-Host ("Backdrop fixture outside panel: expected RGB({0},{1},{2}), actual RGB({3},{4},{5}), distance {6:N1}" -f $outsideExpected.R,$outsideExpected.G,$outsideExpected.B,$outsideR,$outsideG,$outsideB,$outsideDistance)
 $distance=[math]::Sqrt([math]::Pow($actualR-$expectedR,2)+[math]::Pow($actualG-$expectedG,2)+[math]::Pow($actualB-$expectedB,2))
 # The sample is taken with a 20% D2D tint, so a strong magenta/cyan/yellow
 # component must remain visible through the host backdrop rather than a flat fill.
 $dominant=($expectedR -gt $expectedG+50 -and $expectedB -gt $expectedG+30 -and $actualR -gt $actualG+8 -and $actualB -gt $actualG+8) -or
           ($expectedG -gt $expectedR+50 -and $expectedB -gt $expectedR+30 -and $actualG -gt $actualR+8 -and $actualB -gt $actualR+8) -or
           ($expectedR -gt $expectedB+50 -and $expectedG -gt $expectedB+30 -and $actualR -gt $actualB+8 -and $actualG -gt $actualB+8)
 if(-not $dominant -or $distance -gt 230){
   throw ("Host backdrop did not show the known desktop pattern; expected RGB({0},{1},{2}), actual RGB({3},{4},{5}), distance {6:N1}" -f $expectedR,$expectedG,$expectedB,$actualR,$actualG,$actualB,$distance)
 }
 Write-Host ("PASS: Live Liquid Glass samples the known desktop backdrop; expected RGB({0},{1},{2}), actual RGB({3},{4},{5})" -f $expectedR,$expectedG,$expectedB,$actualR,$actualG,$actualB)
}
function Stop-Panel {
 if($script:proc){$script:proc.Refresh();if(-not $script:proc.HasExited){Stop-Process -Id $script:proc.Id -Force;$script:proc.WaitForExit()};$script:proc=$null}
}
try {
 Start-GlassBackdropFixture
 $null=Start-Panel
 Stop-Panel
 if($CaptureVariants -and $VerifyBoards){python "$PSScriptRoot/seed-ui-fixture.py" $dir 54 boards visual}elseif($VerifyBoards){python "$PSScriptRoot/seed-ui-fixture.py" $dir 54 boards}elseif($VerifyInteractions){python "$PSScriptRoot/seed-ui-fixture.py" $dir 54}else{python "$PSScriptRoot/seed-ui-fixture.py" $dir}
 if($LASTEXITCODE){throw 'Synthetic fixture failed'}
  $hwnd=Start-Panel
 if($VerifyInteractions -or $VerifyBoards){Verify-Panel $hwnd}
 Save-Window $hwnd $Output
 if($CaptureVariants){
   $parent=Split-Path -Parent $Output
   $search=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
   if(-not [DasteCapture]::SetText($search,'Daste fixture nonexistent query 82639')){throw 'Cannot create empty screenshot'}
   Rows $hwnd 0 'Empty-state screenshot rendered'
   Save-Window $hwnd (Join-Path $parent 'native-empty.png')
   if(-not [DasteCapture]::SetText($search,'')){throw 'Cannot restore history'}
   Rows $hwnd 48 'History restored before dark theme'
   # Change only disposable INI while process is stopped, then start the same executable.
   Stop-Panel
   $profile=Join-Path $dir 'Daste.Settings'
   $content=Get-Content $profile -Raw
   if($content -notmatch '(?m)^DasteAppearance=1\s*$'){throw 'Unexpected appearance setting'}
   $content=$content -replace '(?m)^DasteAppearance=1(?=\r?$)','DasteAppearance=2'
   Set-Content $profile $content -Encoding Unicode -NoNewline
   $hwnd=Start-Panel
   Rows $hwnd 48 'Dark-theme screenshot rendered'
   Save-Window $hwnd (Join-Path $parent 'native-dark.png')
   # Test actual composition eligibility without altering host registry or system theme.
   Stop-Panel
   $content=Get-Content $profile -Raw
   $content=$content -replace '(?m)^DasteAcrylic=\d+(?=\r?$)','DasteAcrylic=1'
   $content=$content -replace '(?m)^DasteAnimations=\d+(?=\r?$)','DasteAnimations=1'
   Set-Content $profile $content -Encoding Unicode -NoNewline
   $hwnd=Start-Panel
   Rows $hwnd 48 'Material-enabled profile renders real history'
   $material=[DasteCapture]::GetProp($hwnd,'Daste.MaterialPath').ToInt64()
   if($material -notin @(1,2)){throw 'No confirmed renderer material path'}
   Assert-RedundantSize $hwnd 'Material-enabled renderer'
   $evidence=[ordered]@{commit=$env:GITHUB_SHA;materialPath=if($material -eq 2){'DWM composition'}else{'solid fallback'};capture='not attempted';backdropBlur='NOT VERIFIED';dpi=[DasteCapture]::GetDpiForWindow($hwnd)}
   if($material -eq 2){
     try{
       Save-Window $hwnd (Join-Path $parent 'native-acrylic-window.png')
       $evidence.capture='window-only PrintWindow; backdrop fidelity not established'
     }catch{
       $evidence.capture='unsupported composition window capture'
       Write-Warning 'Actual composition active, but PrintWindow evidence unavailable'
     }
   }else{
     Save-Window $hwnd (Join-Path $parent 'native-material-fallback.png')
     $evidence.capture='solid fallback window'
   }
   $evidence | ConvertTo-Json | Set-Content (Join-Path $parent 'material-path.json') -Encoding UTF8
   if([Environment]::OSVersion.Version.Build -ge 22621 -and $material -eq 2){
     Send-Key $hwnd 0x2E
     Await-State { [DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Material-enabled confirmation opens'
     $confirmation=[DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd)
     if([DasteCapture]::GetProp($confirmation,'Daste.PopupBackdrop').ToInt64() -ne 8 -or [DasteCapture]::GetProp($confirmation,'Daste.LiveBlurValue').ToInt64() -ne 27){throw 'Material-enabled confirmation must use shared persistent glass'}
     [void][DasteCapture]::ActivateForeground($confirmation)
     Await-State { [DasteCapture]::GetForegroundWindow() -eq $confirmation } 'Material-enabled confirmation is actually focused'
     Assert-PromptInk $confirmation
     Save-DesktopWindow $confirmation (Join-Path $parent 'native-confirm-material-desktop.png')
     $focusFixture=New-Object System.Windows.Forms.Form
     $focusFixture.Text='Daste inactive prompt readability fixture'
     $focusFixture.StartPosition='Manual';$focusFixture.Left=0;$focusFixture.Top=0;$focusFixture.Width=160;$focusFixture.Height=80
     try{
       $focusFixture.Show();$focusFixture.Activate()
       [void][DasteCapture]::ActivateForeground($focusFixture.Handle)
       [System.Windows.Forms.Application]::DoEvents()
       Await-State { [DasteCapture]::GetForegroundWindow() -eq $focusFixture.Handle } 'External window actually takes focus from confirmation'
       if(-not [DasteCapture]::Visible($confirmation) -or -not [DasteCapture]::Visible($hwnd)){throw 'Modal and parent must remain visible during external activation'}
       Assert-PromptInk $confirmation
       Save-DesktopWindow $confirmation (Join-Path $parent 'native-confirm-material-inactive.png')
     }finally{$focusFixture.Dispose()}
     [void][DasteCapture]::ActivateForeground($confirmation)
     Await-State { [DasteCapture]::GetForegroundWindow() -eq $confirmation } 'Confirmation regains actual focus'
     if(-not [DasteCapture]::PhysicalClickControl([DasteCapture]::GetDlgItem($confirmation,7))){throw 'Actual visible No button cannot be clicked'}
     Await-State { -not [DasteCapture]::IsWindow($confirmation) -and [DasteCapture]::IsWindowEnabled($hwnd) } 'Physical No button safely cancels shared confirmation'
     Rows $hwnd 48 'Material confirmation preserves history'
   }
   # Exercise actual animated-preference navigation, through the Daste motion setting.
   Send-Key $hwnd 0x23
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 48 -and [DasteCapture]::GetProp($hwnd,'Daste.ScrollSettled').ToInt64() -eq 1 } 'End reaches last card'
   Send-Key $hwnd 0x25
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 47 -and [DasteCapture]::GetProp($hwnd,'Daste.ScrollSettled').ToInt64() -eq 1 } 'Animated-preference navigation settles on target'
   Send-Key $hwnd 0x24
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.ScrollSettled').ToInt64() -eq 1 } 'Animated-preference Home restores viewport'
 }
 if($VerifyLiveClipboard){
   # A real synthetic clipboard write in a disposable GitHub Windows profile.
   # All screenshot variants were captured before enabling clipboard capture.
   Stop-Panel
   $profile=Join-Path $dir 'Daste.Settings'
   $content=Get-Content $profile -Raw
   $content=$content -replace '(?m)^ConnectedToClipboard=\d+(?=\r?$)','ConnectedToClipboard=1'
   $content=$content -replace '(?m)^DasteAnimations=\d+(?=\r?$)','DasteAnimations=0'
   $content=$content -replace '(?m)^DasteAcrylic=\d+(?=\r?$)','DasteAcrylic=0'
   Set-Content $profile $content -Encoding Unicode -NoNewline
   $hwnd=Start-Panel
   $search=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
   $token='Daste-live-fixture-'+[Guid]::NewGuid().ToString('N')
   if(-not [DasteCapture]::SetText($search,$token)){throw 'Cannot search live fixture'}
   Rows $hwnd 0 'Synthetic live record is absent before copy'
   # Supply real registered Win32 formats alongside CF_UNICODETEXT.
   # A foreign runner window owns these writes; all payloads are synthetic.
   Add-Type -AssemblyName System.Windows.Forms
   $privateOwner=New-Object System.Windows.Forms.Form
   try{
     $privateHandle=$privateOwner.Handle
     foreach($case in @(
       @{format='ExcludeClipboardContentFromMonitorProcessing';bytes=[byte[]]@(1,0,0,0);suffix='exclude'},
       @{format='CanIncludeInClipboardHistory';bytes=[byte[]]@(0,0,0,0);suffix='deny'},
       @{format='CanIncludeInClipboardHistory';bytes=[byte[]]@(0);suffix='invalid'}
     )){
       $secret=$token+'-private-'+$case.suffix
       if(-not [DasteCapture]::SetText($search,$secret)){throw 'Cannot search synthetic private marker'}
       Rows $hwnd 0 'Private synthetic payload absent before copy'
       if(-not [DasteCapture]::WritePrivateClipboard($privateHandle,$secret,$case.format,$case.bytes)){throw 'Cannot write real private clipboard marker'}
       Start-Sleep -Milliseconds 1800
       Rows $hwnd 0 ('Privacy marker blocks clipboard capture: '+$case.suffix)
     }
   }finally{$privateOwner.Dispose()}
   if(-not [DasteCapture]::SetText($search,$token)){throw 'Cannot restore ordinary live query'}
   Rows $hwnd 0 'All private variants remain absent'
   $before=[DasteCapture]::GetProp($hwnd,'Daste.HistoryCommit').ToInt64()
   Set-Clipboard -Value $token
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.HistoryCommit').ToInt64() -gt $before } 'Actual Ditto copy batch committed while panel stayed open'
   Rows $hwnd 1 'Live search displays newly saved clip without reopening panel'
   Send-Key $hwnd 0x20
   Await-State {
      $edit=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit')
      $edit -ne [IntPtr]::Zero -and [DasteCapture]::Visible($edit) -and -not [DasteCapture]::SearchSurfaceEmpty($edit) -and -not [DasteCapture]::OutsidePanel($edit,$hwnd) -and [DasteCapture]::GetText($edit) -eq $token
   } 'Actual new clipboard payload available in same window'
   $previewSurface=[DasteCapture]::GetProp($hwnd,'Daste.PreviewHost')
   if($previewSurface -eq [IntPtr]::Zero -or [DasteCapture]::GetProp($hwnd,'Daste.PreviewTransparency').ToInt64() -ne 1){throw 'Preview must use isolated transparent text host'}
   Write-Host 'PASS: preview uses isolated transparent host rather than panel GDI backing'
   $edit=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit')
   if(-not [DasteCapture]::OwnedTextGeometry($hwnd,$previewSurface,$edit,101)){throw 'Shared preview surface owner or geometry mismatch'}
   $panelRect=New-Object DasteCapture+RECT
   $editRect=New-Object DasteCapture+RECT
   if(-not [DasteCapture]::GetWindowRect($hwnd,[ref]$panelRect) -or -not [DasteCapture]::GetWindowRect($edit,[ref]$editRect)){throw 'Cannot inspect original preview geometry'}
   if(-not [DasteCapture]::SetWindowPos($hwnd,[IntPtr]::Zero,$panelRect.Left,($panelRect.Top-4),0,0,0x15)){throw 'Cannot move panel with native preview'}
   Await-State {
     $r=New-Object DasteCapture+RECT
     [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq $edit -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewHost') -eq $previewSurface -and [DasteCapture]::OwnedTextGeometry($hwnd,$previewSurface,$edit,101) -and [DasteCapture]::GetWindowRect($edit,[ref]$r) -and $r.Top -eq ($editRect.Top-4)
   } 'Owned preview follows panel movement without editor recreation'
   if(-not [DasteCapture]::SetWindowPos($hwnd,[IntPtr]::Zero,$panelRect.Left,$panelRect.Top,0,0,0x15)){throw 'Cannot restore panel after preview move'}
   Await-State {
     $r=New-Object DasteCapture+RECT
     [DasteCapture]::GetWindowRect($edit,[ref]$r) -and $r.Top -eq $editRect.Top -and [DasteCapture]::GetText($edit) -eq $token
   } 'Preview movement preserves the native text payload'
   if(-not [DasteCapture]::PostMessage($edit,0xB1,[IntPtr]0,[IntPtr]5)){throw 'Cannot select preview text'}
   Await-State { [DasteCapture]::Selection($edit) -eq (5 -shl 16) } 'Preview supports real partial selection'
   $previewSize=New-Object DasteCapture+RECT
   [void][DasteCapture]::GetClientRect($hwnd,[ref]$previewSize)
   $previewWidth=$previewSize.Right*96.0/[DasteCapture]::GetDpiForWindow($hwnd)
   Click-Dip $hwnd ($previewWidth-20) 50
   Start-Sleep -Milliseconds 180
   if([DasteCapture]::GetProp($hwnd,'Daste.PreviewEditing').ToInt64() -ne 0 -or [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -ne $edit){throw 'Blank preview header incorrectly activates a command'}
   Write-Host 'PASS: blank header does not activate adjacent preview command'
   Send-Key $hwnd 0x71
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewEditing').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewTransparency').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq $edit -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewHost') -eq $previewSurface } 'F2 opens native editing without recreating the shared surface or adding a background plate'
   if(-not [DasteCapture]::SetText($edit,'prefix Ab12 suffix')){throw 'Cannot enter local transformation fixture'}
   if(-not [DasteCapture]::PostMessage($edit,0xB1,[IntPtr]7,[IntPtr]11)){throw 'Cannot select synthetic secret'}
   Await-State { [DasteCapture]::Selection($edit) -eq (7 -bor (11 -shl 16)) } 'Select only the synthetic sensitive digits and letters'
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AD,[IntPtr]8,[IntPtr]0)){throw 'Cannot request local digit mask'}
   Await-State { [DasteCapture]::GetText($edit) -ceq 'prefix Ab** suffix' } 'Digit masking changes only selected native text'
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AD,[IntPtr]6,[IntPtr]0)){throw 'Cannot request local uppercase'}
   Await-State { [DasteCapture]::GetText($edit) -ceq 'prefix AB** suffix' } 'Uppercase retains transformed selection and surrounding text'
   $json='{"a":[1,true],"s":"a b"}'
   if(-not [DasteCapture]::SetText($edit,$json)){throw 'Cannot enter JSON fixture'}
   if(-not [DasteCapture]::PostMessage($edit,0xB1,[IntPtr]0,[IntPtr]$json.Length)){throw 'Cannot select JSON'}
   Await-State { [DasteCapture]::Selection($edit) -eq ($json.Length -shl 16) } 'Select native JSON fixture'
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AD,[IntPtr]9,[IntPtr]0)){throw 'Cannot format native JSON'}
   $formatted=("{"+[Environment]::NewLine+'  "a": ['+[Environment]::NewLine+'    1,'+[Environment]::NewLine+'    true'+[Environment]::NewLine+'  ],'+[Environment]::NewLine+'  "s": "a b"'+[Environment]::NewLine+"}")
   Await-State { [DasteCapture]::GetText($edit) -ceq $formatted } 'Actual native JSON formatter preserves values and adds indentation'
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AD,[IntPtr]10,[IntPtr]0)){throw 'Cannot minify native JSON'}
   Await-State { [DasteCapture]::GetText($edit) -ceq $json } 'Actual native JSON minifier round trips original tokens'
   if(-not [DasteCapture]::SetText($edit,($token+'-edited'))){throw 'Cannot edit selected preview'}
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AD,[IntPtr]2,[IntPtr]0)){throw 'Cannot save as new clip'}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewSavedId').ToInt64() -gt 0 -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq [IntPtr]::Zero } 'Edited text saved as a new clip'
   Rows $hwnd 2 'Original and edited clips coexist'
   # Isolate the new mutation test from later fixed-size pin/pagination tests.
   $editedId=[DasteCapture]::GetProp($hwnd,'Daste.PreviewSavedId').ToInt64()
   if(-not [DasteCapture]::SetText($search,($token+'-edited'))){throw 'Cannot find new record for overwrite test'}
   Rows $hwnd 1 'New edited clip selected independently'
   Send-Key $hwnd 0x20
   Await-State { $e=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit');$e -ne [IntPtr]::Zero -and [DasteCapture]::GetText($e) -eq ($token+'-edited') } 'Reopen saved text'
   Click-Dip $hwnd ($previewWidth-55) 28
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewCanOverwrite').ToInt64() -eq 1 } 'Visible edit button permits overwrite of complete revision'
   $edit=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit')
   if(-not [DasteCapture]::SetText($edit,($token+'-overwritten'))){throw 'Cannot change edit draft'}
   function Preview-Fault([string]$mode){
     & python "$PSScriptRoot/seed-ui-fixture.py" $dir --preview-failure $editedId $token $mode
     if($LASTEXITCODE -ne 0){throw "Synthetic preview failure fixture failed: $mode"}
   }
   function Assert-FailedOverwrite([int]$kind){
     if(-not [DasteCapture]::PostMessage($hwnd,0x80AD,[IntPtr]3,[IntPtr]0)){throw 'Cannot request failing overwrite'}
     Await-State { [DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Failing overwrite asks confirmation'
     $dialog=[DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd)
     if(-not [DasteCapture]::PostMessage($dialog,0x111,[IntPtr]6,[IntPtr]::Zero)){throw 'Cannot confirm failing overwrite'}
     Await-State {
       $p=[DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd)
       $p -ne [IntPtr]::Zero -and [DasteCapture]::GetDlgItem($p,1) -ne [IntPtr]::Zero -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewSaveFailed').ToInt64() -eq $kind
     } 'Real failing transaction reports retained draft'
     $dialog=[DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd)
     if(-not [DasteCapture]::PostMessage($dialog,0x111,[IntPtr]1,[IntPtr]::Zero)){throw 'Cannot dismiss save error'}
     Await-State { [DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd) -eq [IntPtr]::Zero -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq $edit -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewEditing').ToInt64() -eq 1 -and [DasteCapture]::GetText($edit) -eq ($token+'-overwritten') } 'Failure leaves native draft intact'
   }
   Preview-Fault 'arm-rollback'
   Assert-FailedOverwrite 1
   Preview-Fault 'verify-rollback'
   if([DasteCapture]::GetProp($hwnd,'Daste.PreviewCanOverwrite').ToInt64() -ne 1){throw 'Retry disabled after rolled back transaction'}
   Preview-Fault 'conflict'
   Assert-FailedOverwrite 2
   if([DasteCapture]::GetProp($hwnd,'Daste.PreviewCanOverwrite').ToInt64() -ne 0){throw 'Stale revision remains overwriteable'}
   Preview-Fault 'restore-conflict'
   # The failed draft was proven intact; explicitly discard only this synthetic
   # draft, reopen its verified source and exercise the successful transaction.
   if(-not [DasteCapture]::PostMessage($edit,0xB9,[IntPtr]0,[IntPtr]0)){throw 'Cannot clear synthetic modified marker'}
   Send-Key $edit 0x1B
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq [IntPtr]::Zero } 'Close synthetic draft after verified failures'
   Rows $hwnd 1 'Source still visible after conflict and rollback'
   Send-Key $hwnd 0x20
   Await-State { $e=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit');$e -ne [IntPtr]::Zero -and [DasteCapture]::GetText($e) -eq ($token+'-edited') } 'Original payload reloads after failed transactions'
   Send-Key $hwnd 0x71
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewCanOverwrite').ToInt64() -eq 1 } 'Fresh revision permits overwrite'
   $edit=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit')
   if(-not [DasteCapture]::SetText($edit,($token+'-overwritten'))){throw 'Cannot change verified draft'}
   if(-not [DasteCapture]::PostMessage($hwnd,0x80AD,[IntPtr]3,[IntPtr]0)){throw 'Cannot request overwrite'}
   Await-State { [DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Overwrite confirms protected backup'
   $confirm=[DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd)
   if(-not [DasteCapture]::PostMessage($confirm,0x111,[IntPtr]6,[IntPtr]::Zero)){throw 'Cannot confirm overwrite'}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewBackupId').ToInt64() -gt 0 -and [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq [IntPtr]::Zero } 'Overwrite and recovery copy commit atomically'
   if([DasteCapture]::GetProp($hwnd,'Daste.PreviewSavedId').ToInt64() -ne $editedId){throw 'Overwrite changed original record identity'}
   $backupId=[DasteCapture]::GetProp($hwnd,'Daste.PreviewBackupId').ToInt64()
   # Real copy after parking: prove the persisted commit does not arm a
   # refresh or paint, then prove the new record is available on wake.
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.RenderRows').ToInt64() -gt 0 } 'Preview save result settles before parked capture'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::IsWindow($hwnd) -and -not [DasteCapture]::Visible($hwnd) } 'Live clipboard panel parked'
   $beforeCommit=[DasteCapture]::GetProp($hwnd,'Daste.HistoryCommit').ToInt64()
   $beforeArms=[DasteCapture]::GetProp($hwnd,'Daste.HistoryRefreshArms').ToInt64()
   $beforeGeneration=[DasteCapture]::GetProp($hwnd,'Daste.PageGeneration').ToInt64()
   $beforePaint=[DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64()
   $hiddenToken=$token+'-hidden'
   Set-Clipboard -Value $hiddenToken
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.HistoryCommit').ToInt64() -gt $beforeCommit } 'Real clipboard commit while native panel hidden'
   Start-Sleep -Milliseconds 500
   if([DasteCapture]::Visible($hwnd) -or [DasteCapture]::GetProp($hwnd,'Daste.HistoryRefreshArms').ToInt64() -ne $beforeArms -or [DasteCapture]::GetProp($hwnd,'Daste.PageGeneration').ToInt64() -ne $beforeGeneration -or [DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64() -ne $beforePaint){throw 'Hidden capture unexpectedly scheduled history work or rendered'}
   Write-Host 'PASS: hidden clipboard commit schedules zero history timers, queries or frames'
   [DasteCapture]::OpenHotkey()
   Await-State { [DasteCapture]::Find([uint32]$script:proc.Id) -eq $hwnd -and [DasteCapture]::Visible($hwnd) -and [DasteCapture]::GetProp($hwnd,'Daste.PageGeneration').ToInt64() -gt $beforeGeneration -and [DasteCapture]::GetProp($hwnd,'Daste.RenderRows').ToInt64() -gt 0 } 'Same HWND reloads history after hidden capture'
   $search=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
   if(-not [DasteCapture]::SetText($search,$hiddenToken)){throw 'Cannot search hidden capture'}
   Rows $hwnd 1 'Hidden capture is available after wake'
   Send-Key $hwnd 0x20
   Await-State { $e=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit');$e -ne [IntPtr]::Zero -and [DasteCapture]::GetText($e) -eq $hiddenToken } 'Original hidden capture payload verified'
   Stop-Panel
   & python "$PSScriptRoot/seed-ui-fixture.py" $dir --cleanup-preview-edit $editedId $token $backupId
   if($LASTEXITCODE -ne 0){throw 'Cannot verify and clean up isolated preview edit fixture'}
 }
 if($VerifyCoreChinese){
   Stop-Panel
   $profile=Join-Path $dir 'Daste.Settings'
   $content=Get-Content $profile -Raw
   # This fixture verifies the inactive-retention editing path. Portable
   # Ditto defaults CheckForMaxEntries to true when absent, which would
   # intentionally open a separate destructive-operation confirmation.
   # Set explicit disposable-profile preconditions, not production defaults.
   $content=$content -replace '(?m)^(CheckForMaxEntries|CheckForExpiredEntries|DisableExpireClipsConfig|MaxEntries)=[^\r\n]*\r?\n',''
   $content=$content -replace '(?m)^\[Daste\](?=\r?$)',("[Daste]" + "`r`nCheckForMaxEntries=0`r`nCheckForExpiredEntries=0`r`nDisableExpireClipsConfig=0`r`nMaxEntries=100")
   $content=$content -replace '(?m)^DasteLanguage=\d+(?=\r?$)','DasteLanguage=1'
   $content=$content -replace '(?m)^ConnectedToClipboard=\d+(?=\r?$)','ConnectedToClipboard=0'
   $content=$content -replace '(?m)^DasteAnimations=\d+(?=\r?$)','DasteAnimations=0'
   $content=$content -replace '(?m)^DasteAcrylic=\d+(?=\r?$)','DasteAcrylic=0'
   Set-Content $profile $content -Encoding Unicode -NoNewline
   $hwnd=Start-Panel
   Rows $hwnd 48 'Chinese history renders with retained records'
   $size=New-Object DasteCapture+RECT
   [void][DasteCapture]::GetClientRect($hwnd,[ref]$size)
   $w=$size.Right*96.0/[DasteCapture]::GetDpiForWindow($hwnd)
   $search=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
   if($w -lt 930){$step=($w-32)/5;Click-Dip $hwnd (16+4*$step+($step-4)/2) 69}else{Click-Dip $hwnd 595 30}
   Await-State { -not [DasteCapture]::SearchAvailable($hwnd,$search) -and -not [DasteCapture]::Visible($search) } 'Chinese native settings opens'
   $edge=[math]::Max(16,($w-1800)/2)
   $tabStep=($w-2*$edge)/4
   Click-SettingsTab $hwnd 2
   Click-Setting $hwnd 1
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Native Chinese retention editor opens'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if([DasteCapture]::GetPrivateProfileInt('Daste','CheckForMaxEntries',1,$profile) -ne 0 -or [DasteCapture]::GetPrivateProfileInt('Daste','MaxEntries',0,$profile) -ne 100){throw 'Retention fixture preconditions not loaded'}
   $edit=[DasteCapture]::GetDlgItem($dialog,2301)
   if([DasteCapture]::GetText($edit) -ne '100'){throw 'Retention editor did not load the current value'}
   if(-not [DasteCapture]::SetText($edit,'1234')){throw 'Cannot enter retention value'}
   if(-not [DasteCapture]::PostMessage($dialog,0x111,[IntPtr]1,[IntPtr]::Zero)){throw 'Cannot apply retention value'}
   Await-State { -not [DasteCapture]::IsWindow($dialog) -and [DasteCapture]::Visible($hwnd) -and [DasteCapture]::IsWindowEnabled($hwnd) } 'Native retention editor closes and settings remain interactive'
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','MaxEntries',0,$profile) -eq 1234 } 'Exact retention value persisted'
   Click-Setting $hwnd 1
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Retention editor reopens'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if([DasteCapture]::GetText([DasteCapture]::GetDlgItem($dialog,2301)) -ne '1234'){throw 'Retention editor did not reload saved value'}
   if(-not [DasteCapture]::PostMessage($dialog,0x111,[IntPtr]2,[IntPtr]::Zero)){throw 'Cannot close retention editor'}
   Await-State { -not [DasteCapture]::IsWindow($dialog) -and [DasteCapture]::Visible($hwnd) } 'Native retention editor cancelled without leaving settings'
   if([DasteCapture]::FindOptions([uint32]$script:proc.Id) -ne [IntPtr]::Zero){throw 'Unexpected legacy options window'}
   Write-Host 'PASS: native Chinese retention editor without legacy settings window'
   Click-Setting $hwnd 6
   Await-State { [DasteCapture]::Visible($hwnd) -and [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 5 } 'Native capture page opens'
   Click-Setting $hwnd 3
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Maximum clip size editor opens'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if(-not [DasteCapture]::SetText([DasteCapture]::GetDlgItem($dialog,2301),'1048576')){throw 'Cannot set clip size'}
   if(-not [DasteCapture]::PostMessage($dialog,0x111,[IntPtr]1,[IntPtr]::Zero)){throw 'Cannot save clip size'}
   Await-State { -not [DasteCapture]::IsWindow($dialog) -and [DasteCapture]::Visible($hwnd) } 'Clip size applied'
   Click-Setting $hwnd 3
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Clip size reopens'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if([DasteCapture]::GetText([DasteCapture]::GetDlgItem($dialog,2301)) -ne '1048576'){throw 'Clip size did not persist'}
   [void][DasteCapture]::PostMessage($dialog,0x111,[IntPtr]2,[IntPtr]::Zero)
   Await-State { -not [DasteCapture]::IsWindow($dialog) } 'Clip size editor closed'
   Click-SettingsTab $hwnd 1
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 6 } 'Native paste page opens'
   Click-SettingsTab $hwnd 2
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 7 } 'Native shortcuts page opens'
   Click-Setting $hwnd 3
   Await-State { [DasteCapture]::FindHotkeyDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Native shortcut editor opens'
   $shortcutDialog=[DasteCapture]::FindHotkeyDialog([uint32]$script:proc.Id,$hwnd)
   $shortcutInput=[DasteCapture]::GetDlgItem($shortcutDialog,2310)
   if([DasteCapture]::GetProp($shortcutInput,'Daste.InlineEdit').ToInt64() -ne 1 -or -not [DasteCapture]::InputEdgesRemoved($shortcutInput)){throw 'Shortcut editor uses legacy input edges'}
   Await-State { [DasteCapture]::HasKeyboardFocus($shortcutInput) } 'Native shortcut editor owns keyboard focus'
   if(-not [DasteCapture]::PhysicalKey($shortcutInput,0x78)){throw 'Cannot enter shortcut F9'}
   # Cancel, never alter the user's or fixture's registered shortcut.
   [void][DasteCapture]::PostMessage($shortcutDialog,0x111,[IntPtr]2,[IntPtr]::Zero)
   Await-State { -not [DasteCapture]::IsWindow($shortcutDialog) } 'Native shortcut editor cancels safely'
   Click-SettingsTab $hwnd 3
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 8 } 'Native statistics page opens'
   Click-Setting $hwnd 7
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 4 } 'Return to basic settings'
   Click-Setting $hwnd 7
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 5 } 'More settings opens'
   Click-Setting $hwnd 6
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 9 } 'Advanced engine page opens'
   Click-Setting $hwnd 5
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Engine delay editor opens'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if(-not [DasteCapture]::SetText([DasteCapture]::GetDlgItem($dialog,2301),'321')){throw 'Cannot enter copy delay'}
   [void][DasteCapture]::PostMessage($dialog,0x111,[IntPtr]1,[IntPtr]::Zero)
   Await-State { -not [DasteCapture]::IsWindow($dialog) } 'Engine delay editor closes'
   Click-Setting $hwnd 5
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Engine delay editor reopens'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if([DasteCapture]::GetText([DasteCapture]::GetDlgItem($dialog,2301)) -ne '321'){throw 'Engine delay did not persist'}
   [void][DasteCapture]::PostMessage($dialog,0x111,[IntPtr]2,[IntPtr]::Zero)
   Await-State { -not [DasteCapture]::IsWindow($dialog) } 'Engine delay editor cancelled'
   Click-SettingsTab $hwnd 1
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 10 } 'Network page opens without enabling network'
   Click-SettingsTab $hwnd 2
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 11 } 'Filters page opens'
   Click-SettingsTab $hwnd 3
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 12 } 'Tools page opens'
   Click-Setting $hwnd 7
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 13 } 'Native scripts page opens'
   # Exercise mouse entry before keyboard entry so a routing regression
   # is distinguishable from a rendering failure.
   if($w -lt 930){$step=($w-32)/5;Click-Dip $hwnd (16+4*$step+($step-4)/2) 69}else{Click-Dip $hwnd 595 30}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndexPainted').ToInt64() -eq 1 } 'Mouse opens and paints all settings categories'
   if($w -lt 930){$step=($w-32)/5;Click-Dip $hwnd (16+4*$step+($step-4)/2) 69}else{Click-Dip $hwnd 595 30}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 0 } 'Mouse closes category index'
   Send-Key $hwnd 0x75
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsF6Dispatched').ToInt64() -eq 1 } 'F6 reaches Daste rather than legacy accelerator'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndexPainted').ToInt64() -eq 1 } 'All settings categories index opens'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 0 -and [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 13 } 'Category index cancels without changing page'
   Send-Key $hwnd 0x75
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 1 } 'Category index reopens'
   Send-Key $hwnd 0x27
   Send-Key $hwnd 0x0D
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 0 -and [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 14 } 'Keyboard selects network details directly'
   Send-Key $hwnd 0x75
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 1 } 'Category index opens from another page'
   $sz=New-Object DasteCapture+RECT
   [void][DasteCapture]::GetClientRect($hwnd,[ref]$sz)
   $dpi=[DasteCapture]::GetDpiForWindow($hwnd)
   $cw=($sz.Right*96.0/$dpi-32-24)/4
   $categoryTop=if($sz.Right*96.0/$dpi -lt 930){104}else{77}
   $ch=($sz.Bottom*96.0/$dpi-$categoryTop-20-32)/5
   Click-Dip $hwnd (16+$cw/2) ($categoryTop+3*($ch+8)+$ch/2)
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 0 -and [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 13 } 'Mouse selects scripts directly from index'
   Send-Key $hwnd 0x75
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 1 } 'Open category index for secure sync'
   Send-Key $hwnd 0x23
   Send-Key $hwnd 0x0D
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 19 -and [DasteCapture]::GetProp($hwnd,'Daste.DisplayProbe').ToInt64() -eq 1 } 'Display diagnostics page opens'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.HdrRequested').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.HdrOutput').ToInt64() -eq 1 } 'HDR experiment off by default'
   Click-Setting $hwnd 6
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.HdrRequested').ToInt64() -eq 2 -and [DasteCapture]::GetProp($hwnd,'Daste.HdrOutput').ToInt64() -eq 1 } 'HDR request preserves SDR on existing glass mode'
   Click-Setting $hwnd 6
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.HdrRequested').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.HdrOutput').ToInt64() -eq 1 } 'HDR opt out restores default'
   $oldGeneration=[DasteCapture]::GetProp($hwnd,'Daste.RenderGeneration').ToInt64()
   if($oldGeneration -le 0){throw 'Missing actual render target generation'}
   [void][DasteCapture]::PostMessage($hwnd,0x031A,[IntPtr]::Zero,[IntPtr]::Zero)
   Await-State { [DasteCapture]::IsWindow($hwnd) -and [DasteCapture]::GetProp($hwnd,'Daste.RenderGeneration').ToInt64() -gt $oldGeneration -and [DasteCapture]::GetProp($hwnd,'Daste.FrameRecovery').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 19 } 'Theme notification rebuilds actual renderer on same panel and clears recovery'
   Send-Key $hwnd 0x75
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 1 } 'Category index after display diagnostics'
   Send-Key $hwnd 0x23
   Send-Key $hwnd 0x25
   Send-Key $hwnd 0x25
   Send-Key $hwnd 0x0D
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 17 } 'Secure sync setup page opens'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SyncIdentityReady').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.SyncDeviceIdLength').ToInt64() -eq 32 -and [DasteCapture]::GetProp($hwnd,'Daste.SyncCertificatePinLength').ToInt64() -eq 64 } 'Persistent local device identity loaded from dedicated sidecar'
   if([DasteCapture]::GetProp($hwnd,'Daste.SyncEnabledState').ToInt64() -ne 1 -or [DasteCapture]::GetProp($hwnd,'Daste.ReceiveClipboardState').ToInt64() -ne 1){throw 'Sync and receive-to-clipboard must default to off'}
   Click-Setting $hwnd 1
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Persistent local device name editor opens'
   $nameDialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if(-not [DasteCapture]::SetText([DasteCapture]::GetDlgItem($nameDialog,2301),'CI Workstation')){throw 'Could not edit persistent local device name'}
   [void][DasteCapture]::PostMessage($nameDialog,0x111,[IntPtr]1,[IntPtr]::Zero)
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SyncIdentityReady').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.SyncDisplayNameLength').ToInt64() -eq 14 } 'Local device name saved to sidecar'
   Click-Setting $hwnd 2
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 18 } 'Device draft page opens'
   Click-Setting $hwnd 1
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Native device draft name dialog opens'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   [void][DasteCapture]::PostMessage($dialog,0x111,[IntPtr]2,[IntPtr]::Zero)
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -eq [IntPtr]::Zero } 'Cancel device draft without pairing'
   Send-Key $hwnd 0x75
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsIndex').ToInt64() -eq 1 } 'Return from device setup'
   Click-Dip $hwnd (16+$cw/2) ($categoryTop+3*($ch+8)+$ch/2)
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 13 } 'Return to scripts after sync setup'
   Click-Setting $hwnd 2
   Await-State { [DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Add copy script opens native name editor'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   if(-not [DasteCapture]::SetText([DasteCapture]::GetDlgItem($dialog,2301),'CI disabled script')){throw 'Cannot name script'}
   [void][DasteCapture]::PostMessage($dialog,0x111,[IntPtr]1,[IntPtr]::Zero)
   Await-State { $next=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd); $next -ne [IntPtr]::Zero -and [DasteCapture]::GetText($next) -eq ([string][char]0x811A+[char]0x672C+[char]0x4EE3+[char]0x7801) } 'Native multiline script source editor opens'
   $dialog=[DasteCapture]::FindNameDialog([uint32]$script:proc.Id,$hwnd)
   $multiline=[DasteCapture]::GetDlgItem($dialog,2301)
   if([DasteCapture]::GetProp($multiline,'Daste.InlineEdit').ToInt64() -ne 1 -or -not [DasteCapture]::InputEdgesRemoved($multiline)){throw 'Multiline input uses legacy frame'}
   $scriptText="fixture line one`r`nfixture line two"
   if(-not [DasteCapture]::SetText($multiline,$scriptText) -or [DasteCapture]::GetText($multiline) -ne $scriptText){throw 'Native multiline input failed'}
   [void][DasteCapture]::PostMessage($dialog,0x111,[IntPtr]2,[IntPtr]::Zero)
   Await-State { -not [DasteCapture]::IsWindow($dialog) -and [DasteCapture]::Visible($hwnd) -and [DasteCapture]::IsWindowEnabled($hwnd) } 'Script creation cancelled without executing or saving'
   Click-SettingsTab $hwnd 1
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 14 } 'Network details opens'
   Click-SettingsTab $hwnd 2
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 15 } 'Shortcut behavior opens'
   Click-SettingsTab $hwnd 3
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 16 } 'Panel behavior opens'
   Click-Setting $hwnd 7
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 9 } 'Details return to advanced settings'
   if([DasteCapture]::FindOptions([uint32]$script:proc.Id) -ne [IntPtr]::Zero){throw 'Unexpected legacy options window after advanced navigation'}
 }
 if($CaptureVariants -and $VerifySettings){
   # Mandatory visual acceptance for the persistent material, not a warning.
   Stop-Panel
   $profile=Join-Path $dir 'Daste.Settings'
   $persistentOriginalProfile=Get-Content $profile -Raw
   $trial=$persistentOriginalProfile -replace '(?m)^DasteAcrylic=\d+(?=\r?$)','DasteAcrylic=1'
   $trial=$trial -replace '(?m)^DasteAcrylicTint=\d+(?=\r?$)','DasteAcrylicTint=20'
   if($trial -match '(?m)^DasteMaterialMode=\d+'){$trial=$trial -replace '(?m)^DasteMaterialMode=\d+(?=\r?$)','DasteMaterialMode=8'}
   else{$trial=$trial -replace '(?m)^DasteAcrylic=1(?=\r?$)',"DasteAcrylic=1`r`nDasteMaterialMode=8"}
   $trial=$trial -replace '(?m)^DasteAppearance=\d+(?=\r?$)','DasteAppearance=1'
   $report=[ordered]@{backend='not verified';focusedPixel=-1;inactivePixel=-1;refocusedPixel=-1;popup='not verified'}
   function Measure-PersistentPixel([IntPtr]$window,[bool]$modal=$false){
     $bitmap=$script:glassBackdropBitmap
     $bounds=$script:glassBackdropBounds
     $colors=@([System.Drawing.Color]::FromArgb(245,20,145),[System.Drawing.Color]::FromArgb(20,185,235),[System.Drawing.Color]::FromArgb(245,20,145))
     $generation=[DasteCapture]::GetProp($window,'Daste.LiveGlassGeneration')
     $hostWindow=[DasteCapture]::GetProp($window,'Daste.LiveGlassHost')
     if($generation -eq [IntPtr]::Zero -or -not [DasteCapture]::Visible($hostWindow)){throw 'Missing visible live host before color measurement'}
     $foreground=[DasteCapture]::GetForegroundWindow()
     $previous=[uint32]::MaxValue
     $minDistance=[int]::MaxValue
     foreach($color in $colors){
       $g=[System.Drawing.Graphics]::FromImage($bitmap)
       try{$g.Clear($color)}finally{$g.Dispose()}
       $script:glassBackdrop.Invalidate();$script:glassBackdrop.Update()
       [System.Windows.Forms.Application]::DoEvents()
       $expected=([uint32]$color.R) -bor (([uint32]$color.G) -shl 8) -bor (([uint32]$color.B) -shl 16)
       # The external test window covers the upper left; the dialog can cover
       # the middle. Sample several upper/right exposed source locations.
       $points=@(
         @(($bounds.Right-12),($bounds.Top+12)),
         @(($bounds.Right-12),($bounds.Top+[int]($bounds.Height/4))),
         @(($bounds.Left+[int]($bounds.Width*.75)),($bounds.Top+12))
       )
       $stable=0;$deadline=[DateTime]::UtcNow.AddSeconds(15)
       $sample=[uint32]::MaxValue;$last=[uint32]::MaxValue;$distance=-1;$sourceDistance=999
       while([DateTime]::UtcNow -lt $deadline){
         [System.Windows.Forms.Application]::DoEvents()
         [DasteCapture]::FlushDesktop()
         $script:proc.Refresh();if($script:proc.HasExited){throw 'Process exited during persistent material measurement'}
         if([DasteCapture]::GetForegroundWindow() -ne $foreground){throw 'Foreground changed during persistent material measurement'}
         if([DasteCapture]::GetProp($window,'Daste.LiveGlassGeneration') -ne $generation -or [DasteCapture]::GetProp($window,'Daste.LiveGlassHost') -ne $hostWindow -or -not [DasteCapture]::Visible($hostWindow)){throw 'Persistent material host disappeared or was rebuilt during measurement'}
         $sourceDistance=999
         foreach($point in $points){
           $d=[DasteCapture]::ColorDistance($expected,[DasteCapture]::ScreenPixel([int]$point[0],[int]$point[1]))
           if($d -ge 0){$sourceDistance=[math]::Min($sourceDistance,$d)}
         }
         $sample=if($modal){[DasteCapture]::DialogMarginPixel($window)}else{[DasteCapture]::PanelPixel($window)}
         $distance=if($previous -eq [uint32]::MaxValue){0}else{[DasteCapture]::ColorDistance($previous,$sample)}
         $settled=[DasteCapture]::ColorDistance($last,$sample)
         $valid=$sourceDistance -le 8 -and $sample -ne [uint32]::MaxValue -and ($previous -eq [uint32]::MaxValue -or $distance -ge 18)
         if($valid){if($settled -ge 0 -and $settled -le 8){$stable++}else{$stable=1}}else{$stable=0}
         $last=$sample
         if($stable -ge 3){break}
         Start-Sleep -Milliseconds 100
       }
       Write-Host ("Persistent color sample hwnd={0} modal={1} foreground={2} host={3} sourceDistance={4} old=0x{5:X8} new=0x{6:X8} change={7} consecutive={8}" -f $window,$modal,$foreground,$hostWindow,$sourceDistance,$previous,$sample,$distance,$stable)
       if($stable -lt 3){throw 'Persistent material failed coherent live desktop color response (unchanged threshold 18)'}
       if($previous -ne [uint32]::MaxValue){$minDistance=[math]::Min($minDistance,$distance)}
       $previous=$sample
     }
     return $minDistance
   }
   try{
     Set-Content $profile $trial -Encoding Unicode -NoNewline
     $hwnd=Start-Panel
     Rows $hwnd 48 'Persistent live material preserves history'
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.LiveBlurAmount').ToInt64() -eq 26 -and [DasteCapture]::GetProp($hwnd,'Daste.PresentedMaterial').ToInt64() -eq 9 } 'Actual Gaussian composition graph presents'
     $generation=[DasteCapture]::GetProp($hwnd,'Daste.LiveGlassGeneration')
     $hostWindow=[DasteCapture]::GetProp($hwnd,'Daste.LiveGlassHost')
     if($generation -eq [IntPtr]::Zero -or -not [DasteCapture]::Visible($hostWindow)){throw 'Missing visible live compositor host'}
     $radius=[DasteCapture]::GetProp($hwnd,'Daste.PanelContourRadius').ToInt64()
     $expectedRadius=[int][math]::Floor(8*[DasteCapture]::GetDpiForWindow($hwnd)/96.0+.5)
     if($radius -ne $expectedRadius){throw "Main panel contour must remain compact: actual $radius expected $expectedRadius"}
     $aa=[DasteCapture]::GetProp($hwnd,'Daste.PanelCornerAA').ToInt64()-1
     $tip=[DasteCapture]::GetProp($hwnd,'Daste.PanelCornerTipAlpha').ToInt64()-1
     if($aa -lt 2 -or $tip -ne 0){throw "Main panel foreground corners not antialiased/transparent: partial $aa max tip alpha $tip"}
     $report.panelContour="radius $radius px, $aa fractional alpha samples, zero tip alpha"
     Write-Host "PASS: main panel actual swapchain corner coverage ($($report.panelContour))"
     # Move-only changes must synchronize immediately, without mouse input,
      # repaint requests, waits, or rebuilding either compositor.
      $initialPanelBounds=New-Object DasteCapture+RECT
      if(-not [DasteCapture]::GetWindowRect($hwnd,[ref]$initialPanelBounds)){throw 'Cannot read initial panel bounds'}
      try{
        foreach($dy in @(17,9,3,0)){
          if(-not [DasteCapture]::SetWindowPos($hwnd,[IntPtr]::Zero,$initialPanelBounds.Left,($initialPanelBounds.Top+$dy),0,0,0x15)){throw 'Cannot move persistent panel'}
          $front=New-Object DasteCapture+RECT;$back=New-Object DasteCapture+RECT
          if(-not [DasteCapture]::GetWindowRect($hwnd,[ref]$front) -or -not [DasteCapture]::GetWindowRect($hostWindow,[ref]$back)){throw 'Cannot read glass geometry'}
          if($front.Left -ne $back.Left -or $front.Top -ne $back.Top -or $front.Right -ne $back.Right -or $front.Bottom -ne $back.Bottom){throw "Persistent glass lags move-only frame (offset $dy)"}
          if([DasteCapture]::GetProp($hwnd,'Daste.LiveGlassGeneration') -ne $generation){throw 'Move recreated persistent glass'}
        }
      }finally{[void][DasteCapture]::SetWindowPos($hwnd,[IntPtr]::Zero,$initialPanelBounds.Left,$initialPanelBounds.Top,0,0,0x15)}
      $report.moveGeometry='all four bounds match without repaint or mouse input'
      $report.backend='Gaussian effect graph and real composition host'
     [void][DasteCapture]::ActivateForeground($hwnd)
     Await-State { [DasteCapture]::GetForegroundWindow() -eq $hwnd } 'Persistent panel actually focused'
     $report.focusedPixel=Measure-PersistentPixel $hwnd
     if($report.focusedPixel -lt 18){throw "Focused live material does not expose real desktop colors: $($report.focusedPixel)"}
     Save-DesktopWindow $hwnd (Join-Path $parent 'native-persistent-acrylic-focused.png')
     Send-Key $hwnd 0x2E
     Await-State { [DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Persistent confirmation opened'
     $dialog=[DasteCapture]::FindPrompt([uint32]$script:proc.Id,$hwnd)
     [void][DasteCapture]::ActivateForeground($dialog)
     Await-State { [DasteCapture]::GetForegroundWindow() -eq $dialog } 'Parent loses focus to actual confirmation'
     if([DasteCapture]::GetProp($dialog,'Daste.PopupBackdrop').ToInt64() -ne 8 -or [DasteCapture]::GetProp($dialog,'Daste.LiveBlurValue').ToInt64() -ne 27){throw 'Modal must use keyed native foreground over the live glass host'}
     $popupGeneration=[DasteCapture]::GetProp($dialog,'Daste.LiveGlassGeneration')
     Assert-PromptInk $dialog
     $report.popup='persistent glass and actual body/action ink verified'
     # Position the real modal above the bottom panel over the known synthetic
     # desktop. The margin sample must respond to changing backdrop colors,
     # while actual control text must stay visible.
     [void][DasteCapture]::SetWindowPos($dialog,[IntPtr](-1),100,100,0,0,0x11)
     Start-Sleep -Milliseconds 300
     $report.popupFocusedPixel=Measure-PersistentPixel $dialog $true
     if($report.popupFocusedPixel -lt 18){throw 'Focused popup background is not real live glass'}
     Assert-PromptInk $dialog
     $report.inactivePixel=Measure-PersistentPixel $hwnd
     if($report.inactivePixel -lt 18){throw "Unfocused live material does not expose real desktop colors: $($report.inactivePixel)"}
     if([DasteCapture]::GetProp($hwnd,'Daste.LiveGlassGeneration') -ne $generation -or [DasteCapture]::GetProp($hwnd,'Daste.LiveGlassHost') -ne $hostWindow){throw 'Focus transfer recreated live compositor'}
     Save-DesktopWindow $hwnd (Join-Path $parent 'native-persistent-acrylic-inactive.png')
     # Verify a real external foreground transition while both Daste HWNDs
     # stay visible due to the modal owner contract. No forced Daste focus.
     $external=New-Object System.Windows.Forms.Form
     $external.Text='Daste persistent material focus fixture'
     $external.StartPosition='Manual';$external.Left=0;$external.Top=0;$external.Width=160;$external.Height=80
     try{
       $external.Show();$external.Activate()
       [void][DasteCapture]::ActivateForeground($external.Handle)
       [System.Windows.Forms.Application]::DoEvents()
       Await-State { [DasteCapture]::GetForegroundWindow() -eq $external.Handle } 'External app owns foreground'
       $report.parentExternalPixel=Measure-PersistentPixel $hwnd
       if($report.parentExternalPixel -lt 18){throw 'Parent loses desktop response when external app gets focus'}
       if([DasteCapture]::GetProp($hwnd,'Daste.LiveGlassGeneration') -ne $generation -or [DasteCapture]::GetProp($hwnd,'Daste.LiveGlassHost') -ne $hostWindow){throw 'External activation recreated parent glass'}
       if([DasteCapture]::GetForegroundWindow() -ne $external.Handle){throw 'External foreground lost during parent measurement'}
       $report.popupInactivePixel=Measure-PersistentPixel $dialog $true
       if($report.popupInactivePixel -lt 18){throw 'Unfocused popup background is not real live glass'}
       Assert-PromptInk $dialog
       if([DasteCapture]::GetProp($dialog,'Daste.LiveGlassGeneration') -ne $popupGeneration -or -not [DasteCapture]::Visible([DasteCapture]::GetProp($dialog,'Daste.LiveGlassHost'))){throw 'Popup glass disappeared or was rebuilt on external activation'}
       Save-DesktopWindow $dialog (Join-Path $parent 'native-persistent-popup-inactive.png')
     }finally{$external.Dispose()}
     [void][DasteCapture]::ActivateForeground($dialog)
     Await-State { [DasteCapture]::GetForegroundWindow() -eq $dialog } 'Persistent confirmation regains focus'
     if(-not [DasteCapture]::PhysicalClickControl([DasteCapture]::GetDlgItem($dialog,7))){throw 'Actual persistent-material No button is not clickable'}
     Await-State { -not [DasteCapture]::IsWindow($dialog) -and [DasteCapture]::IsWindowEnabled($hwnd) } 'Physical No cancels safely over live glass'
     [void][DasteCapture]::ActivateForeground($hwnd)
     Await-State { [DasteCapture]::GetForegroundWindow() -eq $hwnd } 'Panel regains actual focus'
     $report.refocusedPixel=Measure-PersistentPixel $hwnd
     if($report.refocusedPixel -lt 18 -or [DasteCapture]::GetProp($hwnd,'Daste.LiveGlassGeneration') -ne $generation){throw 'Refocus lost live material or rebuilt compositor'}
     Rows $hwnd 48 'Persistent material trial preserves history'
     $previewSearch=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
     if(-not [DasteCapture]::SetText($previewSearch,'Synthetic RTF document preview')){throw 'Cannot find transparent rich preview fixture'}
     Rows $hwnd 1 'Persistent glass RTF fixture found'
     Send-Key $hwnd 0x20
     Await-State { $p=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit');$p -ne [IntPtr]::Zero -and [DasteCapture]::Visible($p) -and [DasteCapture]::WindowClass($p) -eq 'RICHEDIT50W' } 'Actual RichEdit opens above persistent material'
     $p=[DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit')
     $ph=[DasteCapture]::GetProp($hwnd,'Daste.PreviewHost')
     $pk=[DasteCapture]::GetProp($hwnd,'Daste.PreviewKey').ToInt64()-1
     if($pk -lt 0 -or -not [DasteCapture]::SearchKeyed($ph,[uint32]$pk)){throw 'Rich preview host key invalid'}
     $previewSamples=@()
     foreach($color in @([System.Drawing.Color]::FromArgb(245,20,145),[System.Drawing.Color]::FromArgb(20,185,235))){
       $g=[System.Drawing.Graphics]::FromImage($script:glassBackdropBitmap)
       try{$g.Clear($color)}finally{$g.Dispose()}
       $script:glassBackdrop.Invalidate();$script:glassBackdrop.Update();[System.Windows.Forms.Application]::DoEvents();[DasteCapture]::FlushDesktop()
       if($previewSamples.Count){Await-State { [DasteCapture]::FlushDesktop();[DasteCapture]::ColorDistance($previewSamples[0],[DasteCapture]::PreviewBlankPixel($p)) -ge 18 } 'Rich preview blank pixels follow desktop color'}
       else{Start-Sleep -Milliseconds 400}
       $previewSamples+= [DasteCapture]::PreviewBlankPixel($p)
     }
     if([DasteCapture]::ColorDistance($previewSamples[0],$previewSamples[1]) -lt 18){throw 'Rich preview still contains a solid backing plate'}
     Send-Key $hwnd 0x71
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewEditing').ToInt64() -eq 1 } 'Enter rich editing over live material'
     $g=[System.Drawing.Graphics]::FromImage($script:glassBackdropBitmap)
     try{$g.Clear([System.Drawing.Color]::FromArgb(245,20,145))}finally{$g.Dispose()}
     $script:glassBackdrop.Invalidate();$script:glassBackdrop.Update();[System.Windows.Forms.Application]::DoEvents()
     Await-State { [DasteCapture]::FlushDesktop();[DasteCapture]::ColorDistance($previewSamples[1],[DasteCapture]::PreviewBlankPixel($p)) -ge 18 } 'Rich editing blank pixels remain live glass'
     Save-DesktopWindow $hwnd (Join-Path $parent 'native-persistent-preview-edit.png')
     Send-Key $hwnd 0x1B
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PreviewEdit') -eq [IntPtr]::Zero } 'Exit unchanged rich editor'
     if(-not [DasteCapture]::SetText($previewSearch,'')){throw 'Cannot restore history after transparent preview'}
     Rows $hwnd 48 'Transparent preview preserves history'
     Write-Host 'PASS: real background response in focused, inactive, externally inactive and refocused states without rebuilding compositor'
     $size=New-Object DasteCapture+RECT
     [void][DasteCapture]::GetClientRect($hwnd,[ref]$size)
     $dpi=[DasteCapture]::GetDpiForWindow($hwnd);$w=$size.Right*96.0/$dpi
     $settingsX=if($w -lt 930){16+4*($w-32)/5+(($w-32)/5-4)/2}else{595}
     $toolbarY=if($w -lt 930){69}else{30}
     Click-Dip $hwnd $settingsX $toolbarY
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 1 } 'Appearance settings open'
     Click-Setting $hwnd 3
     Await-State { [DasteCapture]::FindMenu([uint32]$script:proc.Id) -ne [IntPtr]::Zero } 'Material picker opens for live tuning'
     $picker=[DasteCapture]::FindMenu([uint32]$script:proc.Id)
     # Last three enabled rows are parameters, custom color, theme color.
     Send-Key $picker 0x23
     Send-Key $picker 0x26
     Send-Key $picker 0x26
     Send-Key $picker 0x0D
     Await-State { [DasteCapture]::FindTuningDialog([uint32]$script:proc.Id,$hwnd) -ne [IntPtr]::Zero } 'Five live parameter sliders open'
     $tuner=[DasteCapture]::FindTuningDialog([uint32]$script:proc.Id,$hwnd)
     $tunerGeneration=[DasteCapture]::GetProp($tuner,'Daste.LiveGlassGeneration')
     foreach($id in 120..124){
       $field=[DasteCapture]::GetDlgItem($tuner,$id)
       if([DasteCapture]::GetProp($field,'Daste.InlineNumber').ToInt64() -ne 1 -or [DasteCapture]::HasKeyboardFocus($field)){throw "Numeric field $id uses legacy plate or starts selected"}
     }
     $applyButton=[DasteCapture]::GetDlgItem($tuner,1)
     Await-State { [DasteCapture]::HasKeyboardFocus($applyButton) } 'Initial focus stays on Apply instead of auto-selected numeric value'
     if([DasteCapture]::GetProp($tuner,'Daste.DialogCustomHeader').ToInt64() -ne 1){throw 'Missing integrated dialog header'}
     foreach($id in 130..134){if([DasteCapture]::GetProp([DasteCapture]::GetDlgItem($tuner,$id),'Daste.CustomSlider').ToInt64() -ne 1){throw "Slider $id uses legacy appearance"}}
     [void][DasteCapture]::SetWindowPos($tuner,[IntPtr](-1),100,100,0,0,0x11)
     Start-Sleep -Milliseconds 300
     # The screenshot regression was solid label/track plates. Measure the
     # actual screen blank pixels inside these controls under two backgrounds.
     $samples=@()
     foreach($color in @([System.Drawing.Color]::FromArgb(245,20,145),[System.Drawing.Color]::FromArgb(20,185,235))){
       $g=[System.Drawing.Graphics]::FromImage($script:glassBackdropBitmap)
       try{$g.Clear($color)}finally{$g.Dispose()}
       $script:glassBackdrop.Invalidate();$script:glassBackdrop.Update()
       [System.Windows.Forms.Application]::DoEvents();Start-Sleep -Milliseconds 400
       $samples+= ,@([DasteCapture]::ControlBlankPixel($tuner,110,$false),[DasteCapture]::ControlBlankPixel($tuner,130,$true),[DasteCapture]::InlineNumberBlankPixel($tuner,120))
     }
     for($i=0;$i -lt 3;$i++){
       if($samples[0][$i] -eq [uint32]::MaxValue -or $samples[1][$i] -eq [uint32]::MaxValue){throw "Cannot sample actual control $i"}
       $distance=0
       foreach($shift in @(0,8,16)){$distance+=[math]::Abs([int](($samples[0][$i] -shr $shift)-band 255)-[int](($samples[1][$i] -shr $shift)-band 255))}
       if($distance -lt 12){throw "Control $i still paints an opaque rectangular background"}
     }
     Assert-ControlInk $tuner 120 $false
     Write-Host 'PASS: actual label, slider and inline numeric backgrounds follow the live desktop; numeric text remains visible'
     foreach($change in @(@(130,42,'Daste.LiveBlurValue',43),@(131,33,'Daste.LiveTintValue',34),@(132,25,'Daste.LiveOverlayValue',26),@(133,72,'Daste.LiveSaturationValue',73),@(134,120,'Daste.LiveBrightnessValue',121))){
       if(-not [DasteCapture]::SetTrackbar($tuner,[int]$change[0],[int]$change[1])){throw "Live slider is not enabled: $($change[0])"}
       Await-State { [DasteCapture]::GetProp($hwnd,[string]$change[2]).ToInt64() -eq [int]$change[3] -and [DasteCapture]::GetProp($tuner,[string]$change[2]).ToInt64() -eq [int]$change[3] } "Live effect updates both panel and parameter popup: $($change[2])"
     }
     if([DasteCapture]::GetProp($hwnd,'Daste.LiveGlassGeneration') -ne $generation -or [DasteCapture]::GetProp($tuner,'Daste.LiveGlassGeneration') -ne $tunerGeneration){throw 'Sliders rebuilt a live scene'}
     $numeric=[DasteCapture]::GetDlgItem($tuner,120)
     if(-not [DasteCapture]::PhysicalKey($applyButton,0x09)){throw 'Cannot navigate to numeric field using physical Tab'}
     Await-State { [DasteCapture]::HasKeyboardFocus($numeric) } 'Native numeric field remains keyboard accessible'
     if(-not [DasteCapture]::SetText($numeric,'43')){throw 'Live numeric input unavailable'}
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.LiveBlurValue').ToInt64() -eq 44 -and [DasteCapture]::GetProp($tuner,'Daste.LiveBlurValue').ToInt64() -eq 44 } 'Direct numeric entry updates live material'
     if(-not [DasteCapture]::SetText($numeric,'42')){throw 'Cannot restore fixture blur value'}
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.LiveBlurValue').ToInt64() -eq 43 } 'Direct numeric entry restores fixture blur value'
     if(-not [DasteCapture]::PhysicalKey($numeric,0x09)){throw 'Cannot leave numeric field using physical Tab'}
     Await-State { -not [DasteCapture]::HasKeyboardFocus($numeric) } 'Numeric edit returns to transparent idle state'
     Assert-ControlInk $tuner 120 $false
     Assert-ControlInk $tuner 1 $true
     Assert-ControlInk $tuner 2 $true
     Save-DesktopWindow $tuner (Join-Path $parent 'native-persistent-parameters.png')
     if(-not [DasteCapture]::PhysicalClickControl([DasteCapture]::GetDlgItem($tuner,1))){throw 'Live Apply button unavailable'}
     Await-State { -not [DasteCapture]::IsWindow($tuner) -and [DasteCapture]::GetPrivateProfileInt('Daste','DasteLiveBlur',99,$profile) -eq 42 -and [DasteCapture]::GetPrivateProfileInt('Daste','DasteLiveSaturation',99,$profile) -eq 72 -and [DasteCapture]::GetPrivateProfileInt('Daste','DasteLiveBrightness',99,$profile) -eq 120 } 'Live settings persisted'
     Stop-Panel
     $hwnd=Start-Panel
     Rows $hwnd 48 'Live tuning restart preserves history'
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.LiveBlurValue').ToInt64() -eq 43 -and [DasteCapture]::GetProp($hwnd,'Daste.LiveTintValue').ToInt64() -eq 34 -and [DasteCapture]::GetProp($hwnd,'Daste.LiveSaturationValue').ToInt64() -eq 73 -and [DasteCapture]::GetProp($hwnd,'Daste.LiveBrightnessValue').ToInt64() -eq 121 } 'Live tuning reloads after restart'
   }finally{
     $report | ConvertTo-Json | Set-Content (Join-Path $parent 'persistent-acrylic-evidence.json') -Encoding UTF8
     Write-Host ("Persistent Acrylic evidence: "+($report | ConvertTo-Json -Compress))
     Stop-Panel
     if($persistentOriginalProfile -isnot [string]){throw 'Persistent fixture profile backup must remain text'}
     Set-Content $profile $persistentOriginalProfile -Encoding Unicode -NoNewline
     if((Get-Content $profile -Raw) -cne $persistentOriginalProfile){throw 'Persistent fixture failed to restore original profile'}
   }
 }
 # The full-screen topmost color fixture is only for the material tests.
 # Remove it before exercising real foreground activation and paste targets.
 if($script:glassBackdrop){$script:glassBackdrop.Close();$script:glassBackdrop.Dispose();$script:glassBackdrop=$null}
 if($script:glassBackdropBitmap){$script:glassBackdropBitmap.Dispose();$script:glassBackdropBitmap=$null}
 if($VerifyFocusDismiss){
   Stop-Panel
   $hwnd=Start-Panel
   Rows $hwnd 48 'Native panel opened before focus-loss test'
   [void][DasteCapture]::SetForegroundWindow($hwnd)
   Await-State { [DasteCapture]::GetForegroundWindow() -eq $hwnd } 'Daste is actual foreground window'
   Add-Type -AssemblyName System.Windows.Forms
   $external=New-Object System.Windows.Forms.Form
   $external.Text='Daste focus fixture - external app'
   $external.Width=320
   $external.Height=120
   try {
     $external.Show()
     $external.Activate()
     [void][DasteCapture]::ActivateForeground($external.Handle)
     [System.Windows.Forms.Application]::DoEvents()
     Await-State { [DasteCapture]::GetForegroundWindow() -eq $external.Handle } 'Independent process owns actual foreground'
     Await-State { -not [DasteCapture]::IsWindow($hwnd) -or -not [DasteCapture]::Visible($hwnd) } 'Daste dismisses on real external activation'
   } finally { $external.Dispose() }
 }
 if($VerifyPinned){
   Stop-Panel
   $profile=Join-Path $dir 'Daste.Settings'
   $content=Get-Content $profile -Raw
   $content=$content -replace '(?m)^ConnectedToClipboard=\d+(?=\r?$)','ConnectedToClipboard=0'
   $content=$content -replace '(?m)^DasteAnimations=\d+(?=\r?$)','DasteAnimations=0'
   $content=$content -replace '(?m)^DasteAcrylic=\d+(?=\r?$)','DasteAcrylic=0'
   Set-Content $profile $content -Encoding Unicode -NoNewline
   $total=[int](& python "$PSScriptRoot/seed-ui-fixture.py" $dir --pin-existing)
   if($LASTEXITCODE -ne 0){throw 'Cannot seed real sticky record'}
   $hwnd=Start-Panel
   Rows $hwnd 49 '48 ordinary records plus one independent pinned clip'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 2 } 'Initial selection skips the older pinned card'
   $pin=[DasteCapture]::GetProp($hwnd,'Daste.FirstPinnedId').ToInt64()
   $x=[DasteCapture]::GetProp($hwnd,'Daste.FirstPinnedX').ToInt64()
   if($pin -le 0 -or $x -le 0 -or [DasteCapture]::GetProp($hwnd,'Daste.PinnedCount').ToInt64() -ne 2){throw 'Fixed pin is absent from rendered layer'}
   $first=[DasteCapture]::GetProp($hwnd,'Daste.OrdinaryFirst').ToInt64()
   Send-Key $hwnd 0x23
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 49 -and [DasteCapture]::GetProp($hwnd,'Daste.OrdinaryFirst').ToInt64() -gt $first -and [DasteCapture]::GetProp($hwnd,'Daste.ScrollSettled').ToInt64() -eq 1 } 'Ordinary scroll reaches end independently'
   $selectedColumn=[DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64()-[DasteCapture]::GetProp($hwnd,'Daste.OrdinaryFirst').ToInt64()
   if([DasteCapture]::GetProp($hwnd,'Daste.FirstPinnedId').ToInt64() -ne $pin -or [DasteCapture]::GetProp($hwnd,'Daste.FirstPinnedX').ToInt64() -ne $x){throw 'Pin moved during ordinary scrolling'}
   Send-Key $hwnd 0x22
   Rows $hwnd ($total-48) 'Next page retains one pin outside ordinary pagination'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64()-[DasteCapture]::GetProp($hwnd,'Daste.OrdinaryFirst').ToInt64() -eq $selectedColumn } 'Next page keeps selection in the same visible column'
   if([DasteCapture]::GetProp($hwnd,'Daste.FirstPinnedId').ToInt64() -ne $pin -or [DasteCapture]::GetProp($hwnd,'Daste.FirstPinnedX').ToInt64() -ne $x){throw 'Pin moved during page change'}
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-pinned-page2.png')}
   Send-Key $hwnd 0x21
   Rows $hwnd 49 'Previous page restores ordinary records plus identical pin'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 49 -and [DasteCapture]::GetProp($hwnd,'Daste.ScrollSettled').ToInt64() -eq 1 } 'Previous page restores the trailing viewport and selected column'
   if([DasteCapture]::GetProp($hwnd,'Daste.FirstPinnedId').ToInt64() -ne $pin){throw 'Pin changed on previous page'}
   Write-Host 'PASS: real sticky record remains in fixed independent layer across scroll and pages'
   $scale=[DasteCapture]::GetDpiForWindow($hwnd)/96.0
   $size=New-Object DasteCapture+RECT
   [void][DasteCapture]::GetClientRect($hwnd,[ref]$size)
   $top=if($size.Right/$scale -lt 930){104}else{66}
   $right=($x-1)+[DasteCapture]::GetProp($hwnd,'Daste.CardWidth').ToInt64()
   if(-not [DasteCapture]::Move($hwnd,[int](($right-41)*$scale),[int](($top+16)*$scale))){throw 'Cannot hover favorite button'}
   Click-Dip $hwnd ($right-41) ($top+16)
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.QuickFavoriteId').ToInt64() -eq $pin } 'Favorite quick button modifies the pinned clip without triggering paste'
   Start-Sleep -Milliseconds 650
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-action-icons.png')}
   Click-Dip $hwnd ($right-17) ($top+16)
   Rows $hwnd 48 'Pin quick button removes the independent pin'
   $search=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
   if(-not [DasteCapture]::SetText($search,'Design notes')){throw 'Cannot find previously pinned clip'}
   Rows $hwnd 1 'Previously pinned clip remains in ordinary history'
   Start-Sleep -Milliseconds 650
   Click-Dip $hwnd ($right-17) ($top+16)
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.FirstPinnedId').ToInt64() -eq $pin } 'Pin button restores the fixed layer'
   if(-not [DasteCapture]::SetText($search,'')){throw 'Cannot restore full history'}
   Rows $hwnd 49 'Quick actions preserve ordinary pagination'
 }
 if($VerifyRealPaste){
   Stop-Panel
   Add-Type -AssemblyName System.Windows.Forms
   $external=New-Object System.Windows.Forms.Form
   $external.Text='Daste real paste fixture'
   $external.Width=460;$external.Height=200
   $input=New-Object System.Windows.Forms.TextBox
   $input.Multiline=$true;$input.Dock='Fill';$input.Text='BEFORE|AFTER'
   $external.Controls.Add($input)
   try{
     $external.Show();$external.Activate();$input.Focus();$input.SelectionStart=7;$input.SelectionLength=0
     [void][DasteCapture]::SetForegroundWindow($external.Handle)
     [System.Windows.Forms.Application]::DoEvents()
     if([DasteCapture]::GetForegroundWindow() -ne $external.Handle -or -not $input.Focused){throw 'Cannot establish external original caret'}
     if(-not [DasteCapture]::RegisterHotKey($external.Handle,73,2,0xC0)){throw 'Cannot establish competing Ctrl+grave owner'}
     $hwnd=Start-Panel
     Rows $hwnd 49 'Pinned fixture panel opened from external text input'
     if([DasteCapture]::GetProp($hwnd,'Daste.BoundRoot') -ne $external.Handle -or [DasteCapture]::GetProp($hwnd,'Daste.BoundFocus') -ne $input.Handle){throw 'Original external focus was not captured'}
     $search=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
     if(-not [DasteCapture]::SetText($search,'Hello from Daste')){throw 'Cannot search paste fixture'}
     Rows $hwnd 1 'Unique real paste record'
     $dpi=[DasteCapture]::GetDpiForWindow($hwnd)/96.0
     if(-not [DasteCapture]::DoubleClick($hwnd,[int](70*$dpi),[int](130*$dpi))){throw 'Cannot double-click paste fixture'}
     $end=[DateTime]::UtcNow.AddSeconds(12)
     do{[System.Windows.Forms.Application]::DoEvents();Start-Sleep -Milliseconds 50}while($input.Text -notlike 'BEFORE|Hello from Daste*AFTER' -and [DateTime]::UtcNow -lt $end)
     if($input.Text -notlike 'BEFORE|Hello from Daste*Clipboard history, organized at a glance.AFTER'){throw 'Actual external caret paste failed'}
     if([DasteCapture]::IsWindow($hwnd) -and [DasteCapture]::Visible($hwnd)){throw 'Panel stayed visible after paste'}
     Write-Host 'PASS: actual external text input receives selected clip at original caret after double-click'
     # Same running process, real global hotkey from a focused foreign control.
     $input.Text='SECOND|replaceTAIL';$external.Activate();$input.Focus();$input.Select(7,7);$script:pumpEditor=$true
     [void][DasteCapture]::SetForegroundWindow($external.Handle)
     [System.Windows.Forms.Application]::DoEvents()
     if([DasteCapture]::GetForegroundWindow() -ne $external.Handle -or -not $input.Focused){throw 'Cannot establish second original caret'}
     $oldPanel=$hwnd
     [DasteCapture]::OpenHotkey()
     Await-State { [DasteCapture]::Find([uint32]$script:proc.Id) -ne [IntPtr]::Zero } 'Real global hotkey opens panel in running process'
     $hwnd=[DasteCapture]::Find([uint32]$script:proc.Id)
     if($hwnd -ne $oldPanel){throw 'Native panel was recreated instead of reused'}
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.WindowReused').ToInt64() -eq 1 } 'Global hotkey reuses the hidden native panel'
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.WarmFirstPresentUs').ToInt64() -gt 0 } 'Warm first present measured after real hotkey'
     Write-Host ("Performance detail: warm first present {0} us" -f [DasteCapture]::GetProp($hwnd,'Daste.WarmFirstPresentUs').ToInt64())
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.HotkeyRegistered').ToInt64() -eq 0 -and [DasteCapture]::GetProp($hwnd,'Daste.HotkeyBound').ToInt64() -eq 1 } 'Default Ctrl+grave activates while the external editor owns its virtual registration'
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.ActivationForeground').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.ActivationSearchFocus').ToInt64() -eq 0 } 'Hotkey activates panel without forcing search focus'
     Rows $hwnd 49 'Global-hotkey history loaded'
     if([DasteCapture]::GetProp($hwnd,'Daste.BoundRoot') -ne $external.Handle -or [DasteCapture]::GetProp($hwnd,'Daste.BoundFocus') -ne $input.Handle){throw 'Hotkey did not retain original target'}
     $search=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
     if(-not [DasteCapture]::SetText($search,'Hello from Daste')){throw 'Cannot search second paste fixture'}
     Rows $hwnd 1 'Second unique paste record'
     # Simulate an editor changing its selection after Daste takes focus.
     $input.Select(0,0)
     if(-not [DasteCapture]::ClickTwice($hwnd,[int](70*$dpi),[int](130*$dpi))){throw 'Cannot send mouse input to the result card'}
     $end=[DateTime]::UtcNow.AddSeconds(12)
     do{[System.Windows.Forms.Application]::DoEvents();Start-Sleep -Milliseconds 50}while($input.Text -notlike 'SECOND|Hello from Daste*TAIL' -and [DateTime]::UtcNow -lt $end)
     if($input.Text -notlike 'SECOND|Hello from Daste*Clipboard history, organized at a glance.TAIL'){throw 'Real hotkey original caret paste failed'}
     Write-Host 'PASS: running Daste opens from real global hotkey and pastes into original caret'
     Await-State { -not [DasteCapture]::Visible($hwnd) } 'Panel parked after second paste'
     # Real repeated hotkey/escape cycles against the same foreign target.
     # No forced window destruction or test-only rendering path.
     $baselineGdi=0;$baselineUser=0;$baselineHandles=0;$baselinePrivate=0L
     for($cycle=0;$cycle -lt 10;$cycle++){
       $external.Activate();$input.Focus();[void][DasteCapture]::ActivateForeground($external.Handle)
       [System.Windows.Forms.Application]::DoEvents()
       Await-State { [DasteCapture]::GetForegroundWindow() -eq $external.Handle } "Endurance external foreground $cycle"
       $beforePaint=[DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64()
       [DasteCapture]::OpenHotkey()
       Await-State { [DasteCapture]::Find([uint32]$script:proc.Id) -eq $hwnd -and [DasteCapture]::Visible($hwnd) -and [DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64() -gt $beforePaint -and [DasteCapture]::GetProp($hwnd,'Daste.RenderRows').ToInt64() -eq 50 } "Endurance reused panel with real history $cycle"
       if([DasteCapture]::GetProp($hwnd,'Daste.ActivationSearchFocus').ToInt64() -ne 0){throw 'Endurance hotkey unexpectedly focuses search'}
       $script:proc.Refresh()
       $gdi=[DasteCapture]::GetProp($hwnd,'Daste.GdiObjects').ToInt64()-1
       $user=[DasteCapture]::GetProp($hwnd,'Daste.UserObjects').ToInt64()-1
       $handles=$script:proc.HandleCount;$private=$script:proc.PrivateMemorySize64
       if($gdi -le 0 -or $user -le 0 -or $handles -le 0){throw 'Missing resource measurements'}
       if($cycle -eq 2){$baselineGdi=$gdi;$baselineUser=$user;$baselineHandles=$handles;$baselinePrivate=$private}
       if($cycle -gt 2 -and ($gdi -gt $baselineGdi+16 -or $user -gt $baselineUser+16 -or $handles -gt $baselineHandles+64)){throw "Endurance resource growth: GDI=$gdi USER=$user handles=$handles"}
       Write-Host ("Endurance cycle {0}: GDI={1} USER={2} handles={3} privateBytes={4} baselinePrivate={5}" -f $cycle,$gdi,$user,$handles,$private,$baselinePrivate)
       Send-Key $hwnd 0x1B
       Await-State { [DasteCapture]::IsWindow($hwnd) -and -not [DasteCapture]::Visible($hwnd) } "Endurance parked same HWND $cycle"
     }
     $beforeTrim=[DasteCapture]::GetProp($hwnd,'Daste.IdleCacheTrims').ToInt64()
     $beforeSearch=[DasteCapture]::GetProp($hwnd,'Daste.SearchSubmissions').ToInt64()
     $search=[DasteCapture]::GetProp($hwnd,'Daste.SearchEdit')
     if(-not [DasteCapture]::SetText($search,'hidden search must not submit')){throw 'Cannot set hidden fixture edit'}
     Await-State { [DasteCapture]::GetProp($hwnd,'Daste.IdleCacheTrims').ToInt64() -gt $beforeTrim -and [DasteCapture]::GetProp($hwnd,'Daste.HeaderLayoutCount').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.BodyLayoutCount').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.BitmapCacheBytes').ToInt64() -eq 1 } 'Hidden idle releases actual disposable render caches'
     if([DasteCapture]::GetProp($hwnd,'Daste.SearchSubmissions').ToInt64() -ne $beforeSearch){throw 'Hidden editor submitted a background search'}
     $external.Activate();$input.Focus();[void][DasteCapture]::ActivateForeground($external.Handle)
     [System.Windows.Forms.Application]::DoEvents()
     $beforePaint=[DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64()
     [DasteCapture]::OpenHotkey()
     Await-State { [DasteCapture]::Find([uint32]$script:proc.Id) -eq $hwnd -and [DasteCapture]::Visible($hwnd) -and [DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64() -gt $beforePaint -and [DasteCapture]::GetProp($hwnd,'Daste.RenderRows').ToInt64() -eq 50 -and [DasteCapture]::GetProp($hwnd,'Daste.HeaderLayoutCount').ToInt64() -gt 1 } 'Same panel restores default history and rebuilds caches after idle trim'
     Send-Key $hwnd 0x1B
     Await-State { -not [DasteCapture]::Visible($hwnd) } 'Endurance final park'
   }finally{[void][DasteCapture]::UnregisterHotKey($external.Handle,73);$script:pumpEditor=$false;$external.Dispose()}
 }
 if($VerifyPinned){
   Stop-Panel
   $profile=Join-Path $dir 'Daste.Settings'
   $content=Get-Content $profile -Raw
   $content=$content -replace '(?m)^DasteAnimations=\d+(?=\r?$)','DasteAnimations=1'
   Set-Content $profile $content -Encoding Unicode -NoNewline
   & python "$PSScriptRoot/seed-ui-fixture.py" $dir --pin-second
   if($LASTEXITCODE -ne 0){throw 'Cannot seed second real pin'}
   $hwnd=Start-Panel
   Rows $hwnd 50 'Two real fixed pins coexist with 48 ordinary records'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PinnedVisible').ToInt64() -eq 3 -and [DasteCapture]::GetProp($hwnd,'Daste.PinnedMotion').ToInt64() -eq 1 } 'Two visible pins settle in compact stack'
   [void][DasteCapture]::PostMessage($hwnd,0x2A3,[IntPtr]::Zero,[IntPtr]::Zero)
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PinnedFront').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.PinnedMotion').ToInt64() -eq 1 } 'Default first pin opens'
   $width=[DasteCapture]::GetProp($hwnd,'Daste.CardWidth').ToInt64()
   $span=[DasteCapture]::GetProp($hwnd,'Daste.PinnedSpan').ToInt64()
   $secondWidth=[DasteCapture]::GetProp($hwnd,'Daste.PinnedSecondWidth').ToInt64()-1
   $secondX=[DasteCapture]::GetProp($hwnd,'Daste.PinnedSecondX').ToInt64()-1
   $exposedX=[DasteCapture]::GetProp($hwnd,'Daste.PinnedSecondExposedX').ToInt64()-1
   $exposedWidth=[DasteCapture]::GetProp($hwnd,'Daste.PinnedSecondExposedWidth').ToInt64()-1
   if($span -ge 2*$width -or $secondWidth -ge $width -or $secondWidth -lt .85*$width -or $exposedWidth -le 0 -or $exposedWidth -ge $secondWidth -or $secondX -ge (16+$width)){throw 'Two-pin stack must contain full-sized, genuinely overlapping projected cards'}
   Write-Host "PASS: actual card overlap and exposed strip (full=$secondWidth, exposed=$exposedWidth)"
   $scale=[DasteCapture]::GetDpiForWindow($hwnd)/96.0
   $size=New-Object DasteCapture+RECT
   [void][DasteCapture]::GetClientRect($hwnd,[ref]$size)
   $top=if($size.Right/$scale -lt 930){104}else{66}
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-pinned-stack-rest.png')}
   $hoverX=$exposedX+$exposedWidth/2
   if(-not [DasteCapture]::Move($hwnd,[int]($hoverX*$scale),[int](($top+90)*$scale))){throw 'Cannot hover compact second pin'}
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PinnedFront').ToInt64() -eq 2 -and [DasteCapture]::GetProp($hwnd,'Daste.PinnedMotion').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.PinnedSecondWidth').ToInt64() -eq ($width+1) } 'Second pin unfolds to full width'
   if([DasteCapture]::GetProp($hwnd,'Daste.PinnedSpan').ToInt64() -ne $span){throw 'Pin animation changed ordinary viewport boundary'}
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-pinned-stack-hover.png')}
   [void][DasteCapture]::PostMessage($hwnd,0x2A3,[IntPtr]::Zero,[IntPtr]::Zero)
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PinnedFront').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.PinnedMotion').ToInt64() -eq 1 } 'Unselected pin returns to compact state on leave'
   [void][DasteCapture]::Move($hwnd,[int]($hoverX*$scale),[int](($top+90)*$scale))
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PinnedFront').ToInt64() -eq 2 -and [DasteCapture]::GetProp($hwnd,'Daste.PinnedMotion').ToInt64() -eq 1 } 'Second pin unfolds again'
   Click-Dip $hwnd $hoverX ($top+90)
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 2 } 'Expanded pin click selects the actual second record'
   Send-Key $hwnd 0x23
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SelectedCard').ToInt64() -eq 50 -and [DasteCapture]::GetProp($hwnd,'Daste.ScrollSettled').ToInt64() -eq 1 } 'Ordinary scroll remains independent with two pins'
   if([DasteCapture]::GetProp($hwnd,'Daste.PinnedSpan').ToInt64() -ne $span){throw 'Ordinary scrolling changed fixed stack width'}
   Write-Host 'PASS: real overlapping pin stack, front layer hit, hover, leave, click and independent scrolling'
   # Use the real Layout settings switch, then verify the full-width geometry
   # and persisted value across a restart with the same disposable profile.
   $panelW=$size.Right/$scale
   $settingsX=if($panelW -lt 930){16+4*($panelW-32)/5+(($panelW-32)/5-4)/2}else{595}
   $toolbarY=if($panelW -lt 930){69}else{30}
   Click-Dip $hwnd $settingsX $toolbarY
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 1 } 'Appearance settings opens from pinned history'
   Click-SettingsTab $hwnd 1
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 2 } 'Layout settings opens'
   # Drawing method: the panel changes device while open and keeps presenting.
   foreach($method in @(@{key=0x23;value=1},@{key=0x24;value=0})){
     $painted=[DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64()
     Click-Setting $hwnd 6
     Await-State { [DasteCapture]::FindMenu([uint32]$script:proc.Id) -ne [IntPtr]::Zero } 'Drawing method menu opens'
     $methodMenu=[DasteCapture]::FindMenu([uint32]$script:proc.Id)
     Send-Key $methodMenu $method.key
     Send-Key $methodMenu 0x0D
     Await-State { [DasteCapture]::Visible($hwnd) -and [DasteCapture]::GetPrivateProfileInt('Daste','DasteRenderDevice',0,$profile) -eq $method.value -and [DasteCapture]::GetProp($hwnd,'Daste.PaintCount').ToInt64() -gt $painted -and [DasteCapture]::GetProp($hwnd,'Daste.RenderDevice').ToInt64() -gt 0 } "Drawing method $($method.value) is saved and painted"
     if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) "native-drawing-method-$($method.value).png")}
   }
   Click-Setting $hwnd 5
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePinnedStack',99,$profile) -eq 0 } 'Layout switch saves classic tiles'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PinnedStyle').ToInt64() -eq 1 -and [DasteCapture]::GetProp($hwnd,'Daste.PinnedSecondWidth').ToInt64() -eq ($width+1) } 'Classic tiles render live at full width'
   $gap=[DasteCapture]::GetProp($hwnd,'Daste.CardGap').ToInt64()
   if([DasteCapture]::GetProp($hwnd,'Daste.PinnedSpan').ToInt64() -ne (2*$width+$gap+1)){throw 'Classic tiles do not have original nonoverlapping width'}
   if($CaptureVariants){Save-Window $hwnd (Join-Path (Split-Path -Parent $Output) 'native-pinned-classic.png')}
   Stop-Panel
   $hwnd=Start-Panel
   Rows $hwnd 50 'Both pins retained after restart'
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PinnedStyle').ToInt64() -eq 1 } 'Classic style survives restart'
   Click-Dip $hwnd $settingsX $toolbarY
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 1 } 'Settings opens after restart'
   Click-SettingsTab $hwnd 1
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.SettingsPage').ToInt64() -eq 2 } 'Layout opens after restart'
   Click-Setting $hwnd 5
   Await-State { [DasteCapture]::GetPrivateProfileInt('Daste','DastePinnedStack',99,$profile) -eq 1 } 'Layout switch restores depth stack'
   Send-Key $hwnd 0x1B
   Await-State { [DasteCapture]::GetProp($hwnd,'Daste.PinnedStyle').ToInt64() -eq 2 -and [DasteCapture]::GetProp($hwnd,'Daste.PinnedSpan').ToInt64() -eq $span } 'Depth stack restores without restart'
 }
}finally{
 Stop-Panel
 if($script:glassBackdrop){$script:glassBackdrop.Close();$script:glassBackdrop.Dispose();$script:glassBackdrop=$null}
 if($script:glassBackdropBitmap){$script:glassBackdropBitmap.Dispose();$script:glassBackdropBitmap=$null}
 Remove-Item Env:DASTE_NATIVE_PANEL -ErrorAction SilentlyContinue
 Remove-Item Env:DASTE_OPEN_ON_START -ErrorAction SilentlyContinue
 Remove-Item Env:DASTE_DEBUG_SESSION -ErrorAction SilentlyContinue
}
