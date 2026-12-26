# 对比 Daste 的内存和滚动开销：显卡(gpu)、优化前的软件渲染(old) 和 优化后的软件渲染(auto)。
# 用随包附带的示例历史，在临时目录里跑，不碰你自己的历史、设置和剪贴板。
[CmdletBinding()]
param([string]$Executable='',[string]$SampleProfile='',[string]$Output='',[string[]]$Modes=@('gpu','old','auto','gpu','old','auto'),[int]$WheelSteps=90,[string]$CheckSetting='')
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=[Text.Encoding]::UTF8
$here=Split-Path -Parent $MyInvocation.MyCommand.Path
if(-not $Executable){$Executable=Join-Path $here 'app\Daste.exe'}
if(-not $SampleProfile){$SampleProfile=Join-Path $here 'sample-profile'}
if(-not $Output){$Output=Join-Path $here '对比结果.txt'}
$exe=(Resolve-Path -LiteralPath $Executable).Path
$oldExe=Join-Path $here 'app-old\Daste.exe'
while(Get-Process -Name Daste -ErrorAction SilentlyContinue){
 if($env:GITHUB_ACTIONS){throw 'Another Daste process exists'}
 Write-Host '请先从托盘图标退出正在运行的 Daste，然后按回车继续。' -ForegroundColor Yellow
 [void](Read-Host)
}
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class RenderCompare {
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowExW(IntPtr root,IntPtr after,string name,string title);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h,uint msg,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr GetPropW(IntPtr hwnd,string name);
 [StructLayout(LayoutKind.Sequential)] public struct RECT {public int Left,Top,Right,Bottom;}
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
 public static long Prop(IntPtr h,string n){return GetPropW(h,n).ToInt64();}
 public static IntPtr Window(uint pid,string name,bool visible){
  IntPtr h=IntPtr.Zero;
  while((h=FindWindowExW(IntPtr.Zero,h,name,null))!=IntPtr.Zero){
   uint owner;if(GetWindowThreadProcessId(h,out owner)==0||owner!=pid)continue;
   if(visible&&!IsWindowVisible(h))continue;return h;
  }
  return IntPtr.Zero;
 }
 [DllImport("user32.dll")] static extern void keybd_event(byte vk,byte scan,uint flags,UIntPtr extra);
 // Ctrl+`: Daste's default hotkey. Opening it this way gives the panel the focus it needs to stay open.
 public static void Hotkey(){keybd_event(0x11,0,0,UIntPtr.Zero);keybd_event(0,0x29,8,UIntPtr.Zero);keybd_event(0,0x29,10,UIntPtr.Zero);keybd_event(0x11,0,2,UIntPtr.Zero);}
 public static bool Key(IntPtr h,int vk){return PostMessageW(h,0x100,(IntPtr)vk,(IntPtr)1)&&PostMessageW(h,0x101,(IntPtr)vk,(IntPtr)unchecked((int)0xc0000001));}
 // Windows' own SQLite. Fills the throwaway profile with the sample clips.
 [DllImport("winsqlite3.dll",CharSet=CharSet.Unicode)] static extern int sqlite3_open16(string file,out IntPtr db);
 [DllImport("winsqlite3.dll")] static extern int sqlite3_exec(IntPtr db,byte[] sql,IntPtr cb,IntPtr arg,IntPtr err);
 [DllImport("winsqlite3.dll")] static extern int sqlite3_close(IntPtr db);
 [DllImport("winsqlite3.dll")] static extern IntPtr sqlite3_errmsg16(IntPtr db);
 public static bool GpuSaved(string target){
  IntPtr db;if(sqlite3_open16(target,out db)!=0)return false;
  string q="CREATE TEMP TABLE c(n CHECK(n=1));INSERT INTO c SELECT count(*) FROM main.native_settings WHERE key='DasteRenderDevice' AND number=1;";
  try{return sqlite3_exec(db,System.Text.Encoding.UTF8.GetBytes(q+"\0"),IntPtr.Zero,IntPtr.Zero,IntPtr.Zero)==0;}finally{sqlite3_close(db);}
 }
 public static void Fill(string target,string sample){
  IntPtr db;if(sqlite3_open16(target,out db)!=0)throw new Exception("open failed");
  try{
   string q="ATTACH DATABASE '"+sample.Replace("'","''")+"' AS s;BEGIN;INSERT INTO main.clips SELECT * FROM s.clips;INSERT INTO main.imported_formats SELECT * FROM s.imported_formats;COMMIT;DETACH DATABASE s;";
   if(sqlite3_exec(db,System.Text.Encoding.UTF8.GetBytes(q+"\0"),IntPtr.Zero,IntPtr.Zero,IntPtr.Zero)!=0)throw new Exception(Marshal.PtrToStringUni(sqlite3_errmsg16(db)));
  }finally{sqlite3_close(db);}
 }
 delegate bool EnumProc(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc p,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,EnumProc p,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassNameW(IntPtr h,System.Text.StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowTextW(IntPtr h,System.Text.StringBuilder s,int n);
 static string One(IntPtr h){var c=new System.Text.StringBuilder(128);var t=new System.Text.StringBuilder(600);GetClassNameW(h,c,128);GetWindowTextW(h,t,600);return c+" | "+(IsWindowVisible(h)?"visible":"hidden")+" | "+t+"\n";}
 public static string Describe(uint pid){
  var o=new System.Text.StringBuilder();
  EnumWindows(delegate(IntPtr h,IntPtr l){uint p;GetWindowThreadProcessId(h,out p);if(p!=pid)return true;o.Append(One(h));if(IsWindowVisible(h))EnumChildWindows(h,delegate(IntPtr c,IntPtr m){o.Append("   "+One(c));return true;},IntPtr.Zero);return true;},IntPtr.Zero);
  return o.ToString();
 }
 public static void Click(IntPtr h,double x,double y){double k=GetDpiForWindow(h)/96.0;IntPtr p=(IntPtr)(((int)(y*k)<<16)|((int)(x*k)&65535));PostMessageW(h,0x200,IntPtr.Zero,p);PostMessageW(h,0x201,(IntPtr)1,p);PostMessageW(h,0x202,IntPtr.Zero,p);}
 public static bool Wheel(IntPtr h,int delta){return PostMessageW(h,0x20A,(IntPtr)((delta&65535L)<<16),IntPtr.Zero);}
}
'@
$names=@{gpu='显卡';old='软件（优化前）';auto='软件（优化后）';warp='强制软件'}
function Mib($v){[Math]::Round($v/1MB,1)}
$work=Join-Path ([IO.Path]::GetTempPath()) ('DasteCompare-'+[Guid]::NewGuid().ToString('N'))
$profileDir=Join-Path $work 'Profile';$local=Join-Path $work 'Local'
New-Item -ItemType Directory -Force $local|Out-Null
function Start-Daste([string]$mode,[string]$extra){
 $si=New-Object Diagnostics.ProcessStartInfo
 $run=$exe;if($mode -eq 'old'){$run=(Resolve-Path -LiteralPath $oldExe).Path;$mode='auto'}
 $si.FileName=$run;$si.WorkingDirectory=Split-Path $run;$si.UseShellExecute=$false
 $si.EnvironmentVariables['LOCALAPPDATA']=$local
 $si.EnvironmentVariables['DASTE_RENDER_DEVICE']=$mode
 $si.Arguments='--profile-dir "'+$profileDir+'" --no-consent-prompt'+$extra
 return [Diagnostics.Process]::Start($si)
}
function Stop-Daste($app){
 if($app.HasExited){return}
 $owner=[RenderCompare]::Window([uint32]$app.Id,'Daste.NativePanel.Owner.1',$false)
 if($owner -ne [IntPtr]::Zero){[void][RenderCompare]::PostMessageW($owner,0x10,[IntPtr]::Zero,[IntPtr]::Zero)}
 if(-not $app.WaitForExit(15000)){Stop-Process -Id $app.Id -Force;[void]$app.WaitForExit(5000)}
}
function New-SampleProfile{
 # Capture is limited to a program that does not exist, so the clipboard is left alone.
 $app=Start-Daste 'auto' ' --fresh --local-formats --allow daste-compare-none.exe'
 try{
  $end=[DateTime]::UtcNow.AddSeconds(60)
  while([RenderCompare]::Window([uint32]$app.Id,'Daste.NativePanel.Owner.1',$false) -eq [IntPtr]::Zero){
   if($app.HasExited -or [DateTime]::UtcNow -gt $end){Write-Host ([RenderCompare]::Describe([uint32]$app.Id));throw 'Fresh profile did not start'}
   Start-Sleep -Milliseconds 100
  }
  Start-Sleep -Seconds 3
 }finally{Stop-Daste $app}
 [RenderCompare]::Fill((Join-Path $profileDir 'History.db'),(Resolve-Path -LiteralPath (Join-Path $SampleProfile 'History.db')).Path)
}
# Test runner only: use the real settings page to change the drawing method.
function Test-Setting([string]$folder){
 Add-Type -AssemblyName System.Windows.Forms,System.Drawing
 New-Item -ItemType Directory -Force $folder|Out-Null
 function Shot([string]$name){Start-Sleep -Milliseconds 900;$b=[Windows.Forms.Screen]::PrimaryScreen.Bounds;$i=New-Object Drawing.Bitmap $b.Width,$b.Height;$g=[Drawing.Graphics]::FromImage($i);$g.CopyFromScreen(0,0,0,0,$i.Size);$i.Save((Join-Path $folder "$name.png"));$g.Dispose();$i.Dispose()}
 $app=Start-Daste '' ''
 try{
  $panel=[IntPtr]::Zero;$end=[DateTime]::UtcNow.AddSeconds(40);$next=[DateTime]::UtcNow.AddSeconds(5)
  while($panel -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $end){
   if([DateTime]::UtcNow -gt $next){[RenderCompare]::Hotkey();$next=[DateTime]::UtcNow.AddSeconds(4)}
   Start-Sleep -Milliseconds 200;$panel=[RenderCompare]::Window([uint32]$app.Id,'DasteEmbeddedHistory',$true)
  }
  if($panel -eq [IntPtr]::Zero){throw 'Panel did not appear'}
  Start-Sleep -Seconds 3
  $r=New-Object RenderCompare+RECT;[void][RenderCompare]::GetClientRect($panel,[ref]$r);$k=[RenderCompare]::GetDpiForWindow($panel)/96.0;$w=$r.Right/$k;$h=$r.Bottom/$k
  Write-Host "Panel $w x $h DIP"
  [RenderCompare]::Click($panel,595,30);Start-Sleep -Seconds 1
  if([RenderCompare]::Prop($panel,'Daste.SettingsPage') -ne 1){Shot 'failed';throw 'Settings did not open'}
  $tab=[Math]::Min(46,[Math]::Max(28,($h-125)/4));[RenderCompare]::Click($panel,96,77+$tab+($tab-8)/2);Start-Sleep -Seconds 1
  if([RenderCompare]::Prop($panel,'Daste.SettingsPage') -ne 2){Shot 'failed';throw 'Layout page did not open'}
  $row=[Math]::Min(58,[Math]::Max(24,($h-77-20-15)/4));Shot 'layout-before'
  Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
  $names2=@([Windows.Automation.AutomationElement]::FromHandle($panel).FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition)|ForEach-Object{$_.Current.Name})
  Write-Host "Settings read aloud: $($names2 -join ' | ')"
  foreach($pick in @(@(0x23,'gpu'),@(0x24,'automatic'),@(0x23,'gpu-again'))){
   $before=[RenderCompare]::Prop($panel,'Daste.PaintCount')
   [RenderCompare]::Click($panel,196+($w-228)/4,77+3*($row+5)+$row/2);Start-Sleep -Seconds 1
   Shot "menu-$($pick[1])"
   $menu=[RenderCompare]::Window([uint32]$app.Id,'DasteModernMenu',$true)
   if($menu -eq [IntPtr]::Zero){Write-Host ([RenderCompare]::Describe([uint32]$app.Id));throw 'Menu did not open'}
   [void][RenderCompare]::Key($menu,$pick[0]);[void][RenderCompare]::Key($menu,0x0D);Shot "after-$($pick[1])"
   $app.Refresh();if($app.HasExited){throw 'Daste exited'}
   $after=[RenderCompare]::Prop($panel,'Daste.PaintCount');Write-Host "$($pick[1]): painted $before -> $after, device $([RenderCompare]::Prop($panel,'Daste.RenderDevice'))"
   if($after -le $before -or -not [RenderCompare]::IsWindowVisible($panel)){throw 'Panel stopped painting'}
  }
 }finally{Stop-Daste $app}
 if(-not [RenderCompare]::GpuSaved((Join-Path $profileDir 'History.db'))){throw 'Choice was not saved'}
 Write-Host 'Saved: graphics card'
}
function Measure-Mode([string]$mode,[int]$round){
 $app=Start-Daste $mode ''
 try{
  $panel=[IntPtr]::Zero;$end=[DateTime]::UtcNow.AddSeconds(60);$next=[DateTime]::UtcNow.AddSeconds(5)
  while([DateTime]::UtcNow -lt $end){
   $app.Refresh();if($app.HasExited){throw "Daste exited early, code $($app.ExitCode)"}
   $panel=[RenderCompare]::Window([uint32]$app.Id,'DasteEmbeddedHistory',$true)
   if($panel -ne [IntPtr]::Zero -and [RenderCompare]::Prop($panel,'Daste.RenderRows') -gt 1){break}
   if($panel -eq [IntPtr]::Zero -and [DateTime]::UtcNow -gt $next){[RenderCompare]::Hotkey();$next=[DateTime]::UtcNow.AddSeconds(4)}
   Start-Sleep -Milliseconds 100
  }
  if($panel -eq [IntPtr]::Zero){Write-Host ([RenderCompare]::Describe([uint32]$app.Id));Get-ChildItem $local -Recurse -Filter *.log|ForEach-Object{Get-Content $_.FullName -Tail 40}|Out-Host;throw 'Panel did not appear'}
  Start-Sleep -Seconds 3
  if(-not [RenderCompare]::IsWindowVisible($panel)){[RenderCompare]::Hotkey()}
  Start-Sleep -Seconds 3
  $visibleBefore=[RenderCompare]::IsWindowVisible($panel)
  $app.Refresh();$shown=$app.PrivateMemorySize64
  $r=New-Object RenderCompare+RECT;[void][RenderCompare]::GetClientRect($panel,[ref]$r)
  $size="$($r.Right)x$($r.Bottom)";$device=[RenderCompare]::Prop($panel,'Daste.RenderDevice');$hdr=[RenderCompare]::Prop($panel,'Daste.HdrOutput') -eq 2
  $paint0=[RenderCompare]::Prop($panel,'Daste.PaintCount');$cpu0=$app.TotalProcessorTime.TotalMilliseconds
  $clock=[Diagnostics.Stopwatch]::StartNew();$costs=New-Object Collections.Generic.List[double];$seen=$paint0
  for($i=0;$i -lt $WheelSteps;$i++){
   $delta=-120;if([int][Math]::Floor($i/15)%2){$delta=120}
   [void][RenderCompare]::Wheel($panel,$delta)
   $until=$clock.ElapsedMilliseconds+50
   while($clock.ElapsedMilliseconds -lt $until){
    $n=[RenderCompare]::Prop($panel,'Daste.PaintCount')
    if($n -ne $seen){$seen=$n;$costs.Add([RenderCompare]::Prop($panel,'Daste.PaintLastUs')/1000.0)}
    [Threading.Thread]::Sleep(1)
   }
  }
  $wall=$clock.ElapsedMilliseconds;Start-Sleep -Milliseconds 800
  $app.Refresh();$cpu=$app.TotalProcessorTime.TotalMilliseconds-$cpu0
  $paints=[RenderCompare]::Prop($panel,'Daste.PaintCount')-$paint0;$frameCost=[RenderCompare]::Prop($panel,'Daste.FrameCostUs')/1000.0
  $sorted=@($costs|Sort-Object);$median=0;$p95=0
  if($sorted.Count){$median=$sorted[[int][Math]::Floor(($sorted.Count-1)*.5)];$p95=$sorted[[int][Math]::Floor(($sorted.Count-1)*.95)]}
  $modules=@($app.Modules|ForEach-Object{$_.ModuleName}|Where-Object{$_ -match '^(nvwgf2um|nvldumd|igd|igc|ati|amdxx|amdxc|amdihk|d3d10warp|vm3dum|d3dref)'}|Sort-Object -Unique)
  $scrolled=$app.PrivateMemorySize64
  $visibleAfter=[RenderCompare]::IsWindowVisible($panel)
  if($visibleAfter){[void][RenderCompare]::Key($panel,0x1B)}
  Start-Sleep -Seconds 20
  $app.Refresh();$hidden=$app.PrivateMemorySize64
  $visible=[RenderCompare]::IsWindowVisible($panel)
  return [pscustomobject]@{'画法'=$names[$mode];'实际'=$(if($device -eq 2){'软件'}elseif($device -eq 1){'显卡'}else{'未知'});HDR=$hdr;'面板'=$size;'滚动时可见'=($visibleBefore -and $visibleAfter);'显示时MB'=(Mib $shown);'滚动后MB'=(Mib $scrolled);'隐藏后MB'=(Mib $hidden);'已隐藏'=(-not $visible)
   '帧数'=$paints;'每帧中位ms'=[Math]::Round($median,1);'每帧95%ms'=[Math]::Round($p95,1);'每帧处理器ms'=$(if($frameCost){[Math]::Round($frameCost,1)}else{'-'});'滚动CPU占单核%'=[Math]::Round(100*$cpu/$wall,0);'图形模块'=($modules -join ' ')}
 }finally{Stop-Daste $app}
}
try{
Write-Host '正在准备示例历史……';New-SampleProfile
if($CheckSetting){Test-Setting $CheckSetting;return}
$rows=@();$i=0
foreach($m in $Modes){$i++;Write-Host "第 $i/$($Modes.Count) 轮：$($names[$m])，约 35 秒，请别动鼠标键盘……";$rows+=Measure-Mode $m $i}
}finally{Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
$gpu=(Get-CimInstance Win32_VideoController|ForEach-Object Name) -join ' / '
$hz=(Get-CimInstance Win32_VideoController|Where-Object CurrentRefreshRate|ForEach-Object CurrentRefreshRate) -join ' / '
$text=("显卡：{0}`r`n处理器：{1}`r`n系统：{2}`r`n屏幕刷新率：$hz Hz`r`n`r`n" -f $gpu,(Get-CimInstance Win32_Processor|Select-Object -First 1 -ExpandProperty Name),[Environment]::OSVersion.Version)+(($rows|Format-List|Out-String -Width 200).Trim())+"`r`n"
[IO.File]::WriteAllText($Output,$text,(New-Object Text.UTF8Encoding $true))
Write-Host $text
Write-Host "结果已保存：$Output"
