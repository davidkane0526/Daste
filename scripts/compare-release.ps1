# 对比 Daste 隐藏一分钟后的内存和再次打开的速度：不释放(off)、释放画面和绘图设备(surface)、连玻璃一起释放(all)。
# 用随包附带的示例历史，在临时目录里跑，不碰你自己的历史、设置和剪贴板。
[CmdletBinding()]
param([string]$Executable='',[string]$SampleProfile='',[string]$Output='',[string[]]$Modes=@('off','surface','all'),[string]$Shots='',[int]$Material=-1,[int]$Stress=0)
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=[Text.Encoding]::UTF8
$here=Split-Path -Parent $MyInvocation.MyCommand.Path
if(-not $Executable){$Executable=Join-Path $here 'app\Daste.exe'}
if(-not $SampleProfile){$SampleProfile=Join-Path $here 'sample-profile'}
if(-not $Output){$Output=Join-Path $here '对比结果.txt'}
$exe=(Resolve-Path -LiteralPath $Executable).Path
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
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr RemovePropW(IntPtr hwnd,string name);
 [DllImport("dwmapi.dll")] static extern int DwmGetWindowAttribute(IntPtr h,int a,out int v,int n);
 public static bool Cloaked(IntPtr h){int v;return DwmGetWindowAttribute(h,14,out v,4)==0&&v!=0;}
 [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
 public static string Foreground(){IntPtr h=GetForegroundWindow();return h==IntPtr.Zero?"none":One(h).Trim();}
 [DllImport("user32.dll")] static extern short GetAsyncKeyState(int k);
 public static string KeysDown(){string o="";foreach(int k in new[]{0x10,0x11,0x12,0x5B,0x5C,0xC0})if(GetAsyncKeyState(k)<0)o+=k.ToString("X")+" ";return o==""?"none":o;}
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
 public static void Material(string target,int mode){
  IntPtr db;if(sqlite3_open16(target,out db)!=0)throw new Exception("open failed");
  string q="INSERT OR REPLACE INTO native_settings(key,kind,number,value) VALUES('DasteMaterialMode',0,"+(mode==0?3:mode)+",NULL),('DasteAcrylic',0,"+(mode==0?0:1)+",NULL);";
  try{if(sqlite3_exec(db,System.Text.Encoding.UTF8.GetBytes(q+"\0"),IntPtr.Zero,IntPtr.Zero,IntPtr.Zero)!=0)throw new Exception(Marshal.PtrToStringUni(sqlite3_errmsg16(db)));}finally{sqlite3_close(db);}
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
$names=@{off='不释放（现在的版本）';surface='释放画面和绘图设备';all='连玻璃一起释放'}
function Mib($v){[Math]::Round($v/1MB,1)}
$work=Join-Path ([IO.Path]::GetTempPath()) ('DasteCompare-'+[Guid]::NewGuid().ToString('N'))
$profileDir=Join-Path $work 'Profile';$local=Join-Path $work 'Local'
New-Item -ItemType Directory -Force $local|Out-Null
function Start-Daste([string]$mode,[string]$extra){
 $si=New-Object Diagnostics.ProcessStartInfo
 $run=$exe
 $si.FileName=$run;$si.WorkingDirectory=Split-Path $run;$si.UseShellExecute=$false
 $si.EnvironmentVariables['LOCALAPPDATA']=$local
 $si.EnvironmentVariables['DASTE_IDLE_RELEASE']=$mode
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
 $app=Start-Daste 'off' ' --fresh --local-formats --allow daste-compare-none.exe'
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
function Open-Panel($app,[IntPtr]$panel){
 # Returns how long the panel took to reach the screen, in ms.
 foreach($n in 'Daste.FirstRevealUs','Daste.WarmFirstPresentUs'){[void][RenderCompare]::RemovePropW($panel,$n)}
 $clock=[Diagnostics.Stopwatch]::StartNew();[RenderCompare]::Hotkey()
 while($clock.ElapsedMilliseconds -lt 4000){
  if([RenderCompare]::IsWindowVisible($panel) -and [RenderCompare]::Prop($panel,'Daste.WarmFirstPresentUs') -and -not [RenderCompare]::Cloaked($panel)){
   $us=[RenderCompare]::Prop($panel,'Daste.FirstRevealUs');if(-not $us){$us=[RenderCompare]::Prop($panel,'Daste.WarmFirstPresentUs')}
   return [Math]::Round($us/1000.0,0)
  }
  [Threading.Thread]::Sleep(1)
 }
 Write-Host ([RenderCompare]::Describe([uint32]$app.Id));throw 'Panel did not reopen'
}
function Hide-Panel([IntPtr]$panel){
 [void][RenderCompare]::Key($panel,0x1B);$end=[DateTime]::UtcNow.AddSeconds(5)
 while([RenderCompare]::IsWindowVisible($panel)){if([DateTime]::UtcNow -gt $end){throw 'Panel did not hide'};Start-Sleep -Milliseconds 50}
}
function Private-Mib($app){$app.Refresh();if($app.HasExited){throw "Daste exited, code $($app.ExitCode)"};Mib $app.PrivateMemorySize64}
# Test runner only: hide and reopen many times, with different pauses in between.
function Test-Reopen{
 $app=Start-Daste 'surface' '';$missed=0;$late=New-Object Collections.Generic.List[double]
 try{
  $panel=[IntPtr]::Zero;$end=[DateTime]::UtcNow.AddSeconds(40);$next=[DateTime]::UtcNow.AddSeconds(5)
  while($panel -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $end){
   if([DateTime]::UtcNow -gt $next){[RenderCompare]::Hotkey();$next=[DateTime]::UtcNow.AddSeconds(4)}
   Start-Sleep -Milliseconds 100;$panel=[RenderCompare]::Window([uint32]$app.Id,'DasteEmbeddedHistory',$true)
  }
  if($panel -eq [IntPtr]::Zero){throw 'Panel did not appear'}
  $pauses=700,0,50,120,300,1500
  for($i=1;$i -le $Stress;$i++){
   if([RenderCompare]::IsWindowVisible($panel)){Hide-Panel $panel}
   $pause=$pauses[$i % $pauses.Count];Start-Sleep -Milliseconds $pause
   $clock=[Diagnostics.Stopwatch]::StartNew();[RenderCompare]::Hotkey()
   while(-not [RenderCompare]::IsWindowVisible($panel) -and $clock.ElapsedMilliseconds -lt 2000){[Threading.Thread]::Sleep(1)}
   if([RenderCompare]::IsWindowVisible($panel)){$late.Add($clock.ElapsedMilliseconds);Start-Sleep -Milliseconds 350
    if(-not [RenderCompare]::IsWindowVisible($panel)){$missed++;Write-Host "Reopen $i after $pause ms: shown, then hidden again"}
   }else{$missed++;Write-Host "Reopen $i after $pause ms: MISSED; foreground $([RenderCompare]::Foreground()); keys down $([RenderCompare]::KeysDown())"
    [RenderCompare]::Hotkey();Start-Sleep -Milliseconds 800;Write-Host "   second press: visible $([RenderCompare]::IsWindowVisible($panel))"}
   $app.Refresh();if($app.HasExited){throw "Daste exited, code $($app.ExitCode)"}
  }
 }finally{Stop-Daste $app}
 $o=@($late|Sort-Object);Write-Host "Reopened $($late.Count) of $Stress, problems $missed, median $($o[[int]($o.Count/2)]) ms, slowest $($o[-1]) ms"
}
# Test runner only: the panel must look the same after a minute hidden as before.
function Get-Panel([IntPtr]$panel,[string]$name){
 Start-Sleep -Milliseconds 1500
 $r=New-Object RenderCompare+RECT;[void][RenderCompare]::GetWindowRect($panel,[ref]$r)
 $i=New-Object Drawing.Bitmap ($r.Right-$r.Left),($r.Bottom-$r.Top);$g=[Drawing.Graphics]::FromImage($i);$g.CopyFromScreen($r.Left,$r.Top,0,0,$i.Size);$g.Dispose()
 New-Item -ItemType Directory -Force $Shots|Out-Null;$i.Save((Join-Path $Shots "$name.png"));return $i
}
function Compare-Panel($a,$b){
 if($a.Size -ne $b.Size){throw 'Panel changed size'}
 $n=0;$off=0;$sum=0;for($x=2;$x -lt $a.Width;$x+=4){for($y=2;$y -lt $a.Height;$y+=4){$p=$a.GetPixel($x,$y);$q=$b.GetPixel($x,$y);$d=[Math]::Max([Math]::Abs($p.R-$q.R),[Math]::Max([Math]::Abs($p.G-$q.G),[Math]::Abs($p.B-$q.B)));$n++;$sum+=$d;if($d -gt 12){$off++}}}
 return "mean difference $([Math]::Round($sum/$n,2)) of 255, $([Math]::Round(100.0*$off/$n,2))% of points clearly different"
}
function Test-Looks{
 Add-Type -AssemblyName System.Windows.Forms,System.Drawing
 $app=Start-Daste 'surface' ''
 try{
  $panel=[IntPtr]::Zero;$end=[DateTime]::UtcNow.AddSeconds(40);$next=[DateTime]::UtcNow.AddSeconds(5)
  while($panel -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $end){
   if([DateTime]::UtcNow -gt $next){[RenderCompare]::Hotkey();$next=[DateTime]::UtcNow.AddSeconds(4)}
   Start-Sleep -Milliseconds 200;$panel=[RenderCompare]::Window([uint32]$app.Id,'DasteEmbeddedHistory',$true)
  }
  if($panel -eq [IntPtr]::Zero){throw 'Panel did not appear'}
  Start-Sleep -Seconds 3
  Hide-Panel $panel;Start-Sleep -Milliseconds 700;[void](Open-Panel $app $panel)
  $a=Get-Panel $panel "material$Material-before";$backend=[RenderCompare]::Prop($panel,'Daste.MaterialBackend')
  Hide-Panel $panel;Start-Sleep -Milliseconds 700;[void](Open-Panel $app $panel);$b=Get-Panel $panel "material$Material-quick"
  Hide-Panel $panel;Start-Sleep -Seconds 14;$m0=Private-Mib $app;Start-Sleep -Seconds 52;$m1=Private-Mib $app
  if([RenderCompare]::Prop($panel,'Daste.IdleReleases') -ne 1){throw 'Nothing was given back'}
  $late=Open-Panel $app $panel;$c=Get-Panel $panel "material$Material-after"
  Write-Host "Material $Material backend $backend -> $([RenderCompare]::Prop($panel,'Daste.MaterialBackend')): hidden $m0 -> $m1 MB, reopened in $late ms"
  Write-Host "Same session, reopened at once: $(Compare-Panel $a $b)"
  Write-Host "Reopened after a minute:        $(Compare-Panel $a $c)"
 }finally{Stop-Daste $app}
}
function Measure-Mode([string]$mode,[int]$round){
 $app=Start-Daste $mode ''
 try{
  $panel=[IntPtr]::Zero;$start='-';$end=[DateTime]::UtcNow.AddSeconds(60);$next=[DateTime]::UtcNow.AddSeconds(5)
  while([DateTime]::UtcNow -lt $end){
   $app.Refresh();if($app.HasExited){throw "Daste exited early, code $($app.ExitCode)"}
   $panel=[RenderCompare]::Window([uint32]$app.Id,'DasteEmbeddedHistory',$true)
   if($panel -ne [IntPtr]::Zero -and [RenderCompare]::Prop($panel,'Daste.RenderRows') -gt 1){break}
   if($panel -eq [IntPtr]::Zero -and [DateTime]::UtcNow -gt $next){if($start -eq '-'){$start=Private-Mib $app};[RenderCompare]::Hotkey();$next=[DateTime]::UtcNow.AddSeconds(4)}
   Start-Sleep -Milliseconds 100
  }
  if($panel -eq [IntPtr]::Zero){Write-Host ([RenderCompare]::Describe([uint32]$app.Id));throw 'Panel did not appear'}
  Start-Sleep -Seconds 3
  if(-not [RenderCompare]::IsWindowVisible($panel)){[RenderCompare]::Hotkey();Start-Sleep -Seconds 2}
  $r=New-Object RenderCompare+RECT;[void][RenderCompare]::GetClientRect($panel,[ref]$r)
  for($i=0;$i -lt 20;$i++){$d=-120;if($i -ge 10){$d=120};[void][RenderCompare]::Wheel($panel,$d);Start-Sleep -Milliseconds 60}
  Start-Sleep -Seconds 1;$shown=Private-Mib $app
  # Reopened at once: nothing was given back yet.
  $quick=@();foreach($k in 1..3){Hide-Panel $panel;Start-Sleep -Milliseconds 700;$quick+=Open-Panel $app $panel;Start-Sleep -Milliseconds 900}
  Hide-Panel $panel;Start-Sleep -Seconds 14;$hidden=Private-Mib $app
  Start-Sleep -Seconds 52;$minute=Private-Mib $app;$threads=$app.Threads.Count;$handles=$app.HandleCount
  $late=Open-Panel $app $panel;Start-Sleep -Seconds 2;$again=Private-Mib $app
  if($Shots){Add-Type -AssemblyName System.Windows.Forms,System.Drawing;New-Item -ItemType Directory -Force $Shots|Out-Null;$b=[Windows.Forms.Screen]::PrimaryScreen.Bounds;$im=New-Object Drawing.Bitmap $b.Width,$b.Height;$g=[Drawing.Graphics]::FromImage($im);$g.CopyFromScreen(0,0,0,0,$im.Size);$im.Save((Join-Path $Shots "reopened-$mode.png"));$g.Dispose()
   $colors=@{};for($x=[int]($b.Width*.15);$x -lt $b.Width*.85;$x+=7){for($y=$b.Height-200;$y -lt $b.Height-60;$y+=7){$colors[$im.GetPixel($x,$y).ToArgb()]=1}};$im.Dispose();Write-Host "Reopened panel shows $($colors.Count) colours, rows $([RenderCompare]::Prop($panel,'Daste.RenderRows')), material $([RenderCompare]::Prop($panel,'Daste.MaterialBackend'))"}
  Hide-Panel $panel;Start-Sleep -Milliseconds 700;$quick2=Open-Panel $app $panel
  $modules=@($app.Modules|ForEach-Object{$_.ModuleName}|Where-Object{$_ -match '^(nvwgf2um|nvldumd|igd|igc|ati|amdxx|amdxc|amdihk|d3d10warp|vm3dum|d3dref)'}|Sort-Object -Unique)
  $released=[RenderCompare]::Prop($panel,'Daste.IdleReleases')
  if(($mode -eq 'off') -ne ($released -eq 0)){throw "Unexpected release count $released in $mode"}
  return [pscustomobject]@{'做法'=$names[$mode];'面板'="$($r.Right)x$($r.Bottom)";'没打开过时MB'=$start;'显示时MB'=$shown;'隐藏14秒MB'=$hidden;'隐藏66秒MB'=$minute;'再打开后MB'=$again;'马上再打开ms'=($quick -join ' / ');'隐藏一分钟后再打开ms'=$late;'之后马上再打开ms'=$quick2;'线程'=$threads;'句柄'=$handles;'图形模块'=($modules -join ' ')}
 }finally{Stop-Daste $app}
}
try{
Write-Host '正在准备示例历史……';New-SampleProfile
if($Stress){Test-Reopen;return}
if($Material -ge 0){[RenderCompare]::Material((Join-Path $profileDir 'History.db'),$Material);Test-Looks;return}
$rows=@();$i=0
foreach($m in $Modes){$i++;Write-Host "第 $i/$($Modes.Count) 轮：$($names[$m])，约 1 分半，请别动鼠标键盘……";$rows+=Measure-Mode $m $i}
}finally{Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
$gpu=(Get-CimInstance Win32_VideoController|ForEach-Object Name) -join ' / '
$hz=(Get-CimInstance Win32_VideoController|Where-Object CurrentRefreshRate|ForEach-Object CurrentRefreshRate) -join ' / '
$text=("显卡：{0}`r`n处理器：{1}`r`n系统：{2}`r`n屏幕刷新率：$hz Hz`r`n`r`n" -f $gpu,(Get-CimInstance Win32_Processor|Select-Object -First 1 -ExpandProperty Name),[Environment]::OSVersion.Version)+(($rows|Format-List|Out-String -Width 200).Trim())+"`r`n"
[IO.File]::WriteAllText($Output,$text,(New-Object Text.UTF8Encoding $true))
Write-Host $text
Write-Host "结果已保存：$Output"
