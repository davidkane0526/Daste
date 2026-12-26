# Disposable GitHub Actions Windows runner ONLY. Measures the memory of one
# extracted Daste build against a fresh profile and synthetic clipboard data.
# Publishes synthetic text and images to the runner's own empty clipboard.
# No pairing, network sync, registry changes outside the optional gflags
# image option for Daste.exe, or uploads from inside this script.
[CmdletBinding()]
param(
 [Parameter(Mandatory)][string]$Executable,
 [Parameter(Mandatory)][string]$Label,
 [Parameter(Mandatory)][string]$Output,
 [string]$Symbols='',
 [switch]$StackTraces,
 [ValidateRange(0,200)][int]$Texts=60,
 [ValidateRange(0,64)][int]$Images=16,
 [ValidateRange(10,900)][int]$IdleSeconds=330
)
$ErrorActionPreference='Stop'
if(-not $env:GITHUB_ACTIONS -or -not $env:RUNNER_TEMP){throw 'GitHub Actions disposable runner only'}
$exe=(Resolve-Path -LiteralPath $Executable).Path
if((Split-Path $exe -Leaf) -ne 'Daste.exe'){throw 'Expected an extracted Daste.exe'}
if(Get-Process -Name Daste -ErrorAction SilentlyContinue){throw 'Another Daste process exists'}
New-Item -ItemType Directory -Force $Output | Out-Null
$Output=(Resolve-Path -LiteralPath $Output).Path
$python=(Get-Command python -CommandType Application|Select-Object -First 1).Source
if(-not ('DasteMemoryFixture' -as [type])){
 Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class DasteMemoryFixture {
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr CreateWindowExW(uint s,string c,string n,uint f,int x,int y,int w,int h,IntPtr parent,IntPtr menu,IntPtr instance,IntPtr p);
 [DllImport("user32.dll")] public static extern bool DestroyWindow(IntPtr h);
 [DllImport("user32.dll")] static extern bool OpenClipboard(IntPtr h);
 [DllImport("user32.dll")] static extern bool CloseClipboard();
 [DllImport("user32.dll")] static extern bool EmptyClipboard();
 [DllImport("user32.dll")] static extern IntPtr SetClipboardData(uint format,IntPtr memory);
 [DllImport("kernel32.dll")] static extern IntPtr GlobalAlloc(uint flags,UIntPtr bytes);
 [DllImport("kernel32.dll")] static extern IntPtr GlobalLock(IntPtr memory);
 [DllImport("kernel32.dll")] static extern bool GlobalUnlock(IntPtr memory);
 [DllImport("kernel32.dll")] static extern IntPtr GlobalFree(IntPtr memory);
 [DllImport("kernel32.dll")] static extern void Sleep(uint milliseconds);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowExW(IntPtr root,IntPtr after,string name,string title);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h,uint msg,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr hwnd,string name);
 [DllImport("user32.dll")] static extern void keybd_event(byte vk,byte scan,uint flags,UIntPtr extra);
 [DllImport("user32.dll")] public static extern uint GetGuiResources(IntPtr process,uint kind);
 [StructLayout(LayoutKind.Sequential)] public struct Counters {
  public uint cb,PageFaultCount; public UIntPtr PeakWorkingSetSize,WorkingSetSize,QuotaPeakPagedPoolUsage,QuotaPagedPoolUsage,QuotaPeakNonPagedPoolUsage,QuotaNonPagedPoolUsage,PagefileUsage,PeakPagefileUsage,PrivateUsage;
 }
 [DllImport("psapi.dll")] static extern bool GetProcessMemoryInfo(IntPtr process,out Counters counters,uint size);
 [StructLayout(LayoutKind.Sequential)] struct Region { public IntPtr BaseAddress,AllocationBase; public uint AllocationProtect; public ushort PartitionId; public UIntPtr RegionSize; public uint State,Protect,Type; }
 [DllImport("kernel32.dll")] static extern UIntPtr VirtualQueryEx(IntPtr process,IntPtr address,out Region region,UIntPtr length);
 public static Counters Memory(IntPtr process){Counters c;c.cb=(uint)Marshal.SizeOf(typeof(Counters));if(!GetProcessMemoryInfo(process,out c,c.cb))throw new Exception("GetProcessMemoryInfo failed");return c;}
 // Committed bytes by region type; private regions split by size so direct
 // large allocations (decoded pixels, buffers) separate from heap segments.
 public static long[] Regions(IntPtr process){
  long priv=0,mapped=0,image=0,privLarge=0,privLargeCount=0;
  long address=0;Region r;
  while(VirtualQueryEx(process,new IntPtr(address),out r,(UIntPtr)Marshal.SizeOf(typeof(Region)))!=UIntPtr.Zero){
   long size=(long)r.RegionSize.ToUInt64();
   if(r.State==0x1000){
    if(r.Type==0x20000){priv+=size;if(size>=1024*1024){privLarge+=size;privLargeCount++;}}
    else if(r.Type==0x40000)mapped+=size;else if(r.Type==0x1000000)image+=size;
   }
   long next=r.BaseAddress.ToInt64()+size;if(next<=address)break;address=next;
  }
  return new long[]{priv,mapped,image,privLarge,privLargeCount};
 }
 public static string LargeRegions(IntPtr process){
  var list=new System.Collections.Generic.List<string>();long address=0;Region r;
  while(VirtualQueryEx(process,new IntPtr(address),out r,(UIntPtr)Marshal.SizeOf(typeof(Region)))!=UIntPtr.Zero){
   long size=(long)r.RegionSize.ToUInt64();
   if(r.State==0x1000&&r.Type==0x20000&&size>=1024*1024)list.Add(string.Format("{0:F2}@{1:X}",size/1048576.0,r.AllocationBase.ToInt64()));
   long next=r.BaseAddress.ToInt64()+size;if(next<=address)break;address=next;
  }
  return string.Join(" ",list);
 }
 public static IntPtr Window(uint pid,string name,bool visible){
  IntPtr h=IntPtr.Zero;
  while((h=FindWindowExW(IntPtr.Zero,h,name,null))!=IntPtr.Zero){
   uint owner;if(GetWindowThreadProcessId(h,out owner)==0||owner!=pid)continue;
   if(visible&&!IsWindowVisible(h))continue;return h;
  }
  return IntPtr.Zero;
 }
 public static void Hotkey(){keybd_event(0x11,0,0,UIntPtr.Zero);keybd_event(0,0x29,8,UIntPtr.Zero);keybd_event(0,0x29,10,UIntPtr.Zero);keybd_event(0x11,0,2,UIntPtr.Zero);}
 public static bool Key(IntPtr h,int vk){return PostMessageW(h,0x100,(IntPtr)vk,(IntPtr)1)&&PostMessageW(h,0x101,(IntPtr)vk,(IntPtr)unchecked((int)0xc0000001));}
 public static bool Wheel(IntPtr h,int delta){return PostMessageW(h,0x20A,(IntPtr)((delta&65535L)<<16),IntPtr.Zero);}
 public static IntPtr MakeOwner(){return CreateWindowExW(0,"STATIC","Daste memory fixture owner",0,0,0,0,0,new IntPtr(-3),IntPtr.Zero,IntPtr.Zero,IntPtr.Zero);}
 static void Put(IntPtr owner,uint format,byte[] data){
  IntPtr memory=GlobalAlloc(2,(UIntPtr)data.Length);
  if(memory==IntPtr.Zero)throw new Exception("Allocation failed");
  try{
   IntPtr block=GlobalLock(memory);if(block==IntPtr.Zero)throw new Exception("Memory unavailable");
   try{Marshal.Copy(data,0,block,data.Length);}finally{GlobalUnlock(memory);}
   for(int attempt=0;;attempt++){
    if(OpenClipboard(owner))break;
    if(attempt>40)throw new Exception("Clipboard busy");
    Sleep(50);
   }
   try{if(!EmptyClipboard()||SetClipboardData(format,memory)==IntPtr.Zero)throw new Exception("Fixture publish failed");memory=IntPtr.Zero;}
   finally{CloseClipboard();}
  }finally{if(memory!=IntPtr.Zero)GlobalFree(memory);}
 }
 public static void Text(IntPtr owner,string value){Put(owner,13,Encoding.Unicode.GetBytes(value+"\0"));}
 // Bottom-up 32-bit DIB with a gradient and noise, like a real screenshot:
 // PNG storage stays large, so decode and preview costs are realistic.
 public static void Image(IntPtr owner,int width,int height,int seed){
  var random=new Random(seed);
  int stride=width*4;var dib=new byte[40+stride*height];
  BitConverter.GetBytes(40).CopyTo(dib,0);BitConverter.GetBytes(width).CopyTo(dib,4);BitConverter.GetBytes(height).CopyTo(dib,8);
  BitConverter.GetBytes((short)1).CopyTo(dib,12);BitConverter.GetBytes((short)32).CopyTo(dib,14);BitConverter.GetBytes(stride*height).CopyTo(dib,20);
  for(int y=0;y<height;y++){int row=40+y*stride;for(int x=0;x<width;x++){int i=row+x*4;int n=random.Next(24);
   dib[i]=(byte)((x*255/width+seed*37+n)&255);dib[i+1]=(byte)((y*255/height+n)&255);dib[i+2]=(byte)(((x+y)*7/8+seed*11)&255);dib[i+3]=255;}}
  Put(owner,8,dib);
 }
}
'@
}
$countRows=@'
import pathlib, sqlite3, sys
path=pathlib.Path(sys.argv[1])
if not path.exists(): print(0); raise SystemExit
with sqlite3.connect(path.resolve().as_uri()+"?mode=ro",uri=True,timeout=2) as db:
    print(db.execute("select count(*) from clips where is_group=0").fetchone()[0])
'@
$work=Join-Path $env:RUNNER_TEMP ('DasteMemory-'+$Label+'-'+[Guid]::NewGuid().ToString('N'))
$profileDir=Join-Path $work 'Profile';$local=Join-Path $work 'Local'
New-Item -ItemType Directory -Force $local | Out-Null
$samples=Join-Path $Output "$Label-samples.jsonl"
$cdb=Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Debuggers\x64\cdb.exe'
$umdh=Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Debuggers\x64\umdh.exe'
$gflags=Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Debuggers\x64\gflags.exe'
$symbolPath='srv*'+(Join-Path $env:RUNNER_TEMP 'symcache')+'*https://msdl.microsoft.com/download/symbols'
if($Symbols){$symbolPath=(Resolve-Path -LiteralPath $Symbols).Path+';'+$symbolPath}
$env:_NT_SYMBOL_PATH=$symbolPath
$app=$null
function Rows { $n=($countRows | & $python -I - (Join-Path $profileDir 'History.db'));return [int]$n }
function Panel([bool]$visible){ return [DasteMemoryFixture]::Window([uint32]$app.Id,'DasteEmbeddedHistory',$visible) }
function Wait-For([scriptblock]$check,[string]$what,[int]$seconds=30){
 $end=[DateTime]::UtcNow.AddSeconds($seconds)
 while([DateTime]::UtcNow -lt $end){
  $app.Refresh();if($app.HasExited){throw "Daste exited while waiting for: $what"}
  if(& $check){return}
  Start-Sleep -Milliseconds 100
 }
 throw "Timed out: $what"
}
function Counter([string]$path){
 try{(Get-Counter -Counter $path -ErrorAction Stop).CounterSamples|Measure-Object CookedValue -Sum|ForEach-Object Sum}catch{$null}
}
function Sample([string]$phase,[switch]$Dump,[switch]$Heap){
 $app.Refresh()
 $m=[DasteMemoryFixture]::Memory($app.Handle)
 $r=[DasteMemoryFixture]::Regions($app.Handle)
 $panel=Panel $false
 $row=[ordered]@{
  label=$Label;phase=$phase;utc=[DateTime]::UtcNow.ToString('o')
  private_mib=[Math]::Round($m.PrivateUsage.ToUInt64()/1MB,2)
  working_set_mib=[Math]::Round($m.WorkingSetSize.ToUInt64()/1MB,2)
  peak_working_set_mib=[Math]::Round($m.PeakWorkingSetSize.ToUInt64()/1MB,2)
  private_working_set_mib=$(($v=Counter "\Process($($app.ProcessName))\Working Set - Private")|ForEach-Object{if($_){[Math]::Round($_/1MB,2)}})
  committed_private_mib=[Math]::Round($r[0]/1MB,2);committed_mapped_mib=[Math]::Round($r[1]/1MB,2);committed_image_mib=[Math]::Round($r[2]/1MB,2)
  private_regions_1mib_plus_mib=[Math]::Round($r[3]/1MB,2);private_regions_1mib_plus=$r[4]
  gpu_dedicated_mib=$(($v=Counter "\GPU Process Memory(pid_$($app.Id)*)\Dedicated Usage")|ForEach-Object{if($_){[Math]::Round($_/1MB,2)}})
  gpu_shared_mib=$(($v=Counter "\GPU Process Memory(pid_$($app.Id)*)\Shared Usage")|ForEach-Object{if($_){[Math]::Round($_/1MB,2)}})
  threads=$app.Threads.Count;handles=$app.HandleCount
  gdi=[DasteMemoryFixture]::GetGuiResources($app.Handle,0);user=[DasteMemoryFixture]::GetGuiResources($app.Handle,1)
  rows=Rows
  panel_visible=[bool]([DasteMemoryFixture]::IsWindowVisible($panel))
  idle_trims=$(if($panel -ne [IntPtr]::Zero){[DasteMemoryFixture]::GetProp($panel,'Daste.IdleCacheTrims').ToInt64()}else{-1})
  bitmap_cache_bytes=$(if($panel -ne [IntPtr]::Zero){[DasteMemoryFixture]::GetProp($panel,'Daste.BitmapCacheBytes').ToInt64()-1}else{-1})
  preview_trims=$(if($panel -ne [IntPtr]::Zero){[DasteMemoryFixture]::GetProp($panel,'Daste.IdlePreviewTrims').ToInt64()}else{-1})
  renderer_discards=$(if($panel -ne [IntPtr]::Zero){[DasteMemoryFixture]::GetProp($panel,'Daste.IdleRendererDiscards').ToInt64()}else{-1})
  page_query_us=$(if($panel -ne [IntPtr]::Zero){[DasteMemoryFixture]::GetProp($panel,'Daste.PageQueryUs').ToInt64()}else{-1})
 }
 $row|ConvertTo-Json -Compress|Add-Content -LiteralPath $samples -Encoding UTF8
 Write-Host ("[{0}] {1}: large regions MiB@base: {2}" -f $Label,$phase,[DasteMemoryFixture]::LargeRegions($app.Handle))
 Write-Host ("[{0}] {1}: private={2} MiB ws={3} MiB pws={4} MiB largePrivate={5} MiB/{6} rows={7} trims={8}" -f $Label,$phase,$row.private_mib,$row.working_set_mib,$row.private_working_set_mib,$row.private_regions_1mib_plus_mib,$row.private_regions_1mib_plus,$row.rows,$row.idle_trims)
 Write-Host ("[{0}] {1}: previewTrims={2} rendererDiscards={5} pageQueryUs={3} privateRegions={4} MiB" -f $Label,$phase,$row.preview_trims,$row.page_query_us,$row.committed_private_mib,$row.renderer_discards)
 if(($Dump -or $Heap) -and (Test-Path -LiteralPath $cdb)){
  $commands=if($Heap){'!address -summary;!heap -s;q'}else{'!address -summary;q'}
  $cdbFile=Join-Path $Output "$Label-$phase-cdb.txt"
  & $cdb -pv -p $app.Id -y $symbolPath -c $commands *> $cdbFile
  # Artifacts may be unreachable to readers; keep the summaries in the job log.
  Get-Content -LiteralPath $cdbFile | Where-Object { $_ -match 'MB|KB|Heap|Usage|Type|State|Protect|^\s*[0-9a-f]{8,}' -and $_ -notmatch 'Symbol|symbol|\*\*\*' } | Select-Object -First 120 | ForEach-Object { Write-Host "[$Label] $phase cdb| $_" }
 }
 if($StackTraces -and (Test-Path -LiteralPath $umdh)){
  & $umdh "-p:$($app.Id)" "-f:$(Join-Path $Output "$Label-$phase-umdh.txt")" *> $null
  $script:umdhPhases+=$phase
 }
}
$imageOption=$false
$script:umdhPhases=@()
function Print-UmdhDiff([string]$from,[string]$to){
 $a=Join-Path $Output "$Label-$from-umdh.txt";$b=Join-Path $Output "$Label-$to-umdh.txt"
 if(-not (Test-Path -LiteralPath $a) -or -not (Test-Path -LiteralPath $b)){return}
 $diff=Join-Path $Output "$Label-diff-$from-to-$to.txt"
 & $umdh $a $b *> $diff
 Get-Content -LiteralPath $diff | Where-Object { $_.Trim() -ne '' } | Select-Object -First 700 | ForEach-Object { Write-Host "[$Label] umdh $from->$to| $_" }
}
try{
 if($StackTraces){
  if(-not (Test-Path -LiteralPath $gflags)){throw 'gflags unavailable for stack traces'}
  & $gflags /i Daste.exe +ust | Out-Host;$imageOption=$true
 }
 $owner=[DasteMemoryFixture]::MakeOwner()
 if($owner -eq [IntPtr]::Zero){throw 'Cannot create clipboard owner'}
 $me=[Diagnostics.Process]::GetCurrentProcess();$ownerName=($me.ProcessName+'.exe').ToLowerInvariant()
 $si=[Diagnostics.ProcessStartInfo]::new()
 $si.FileName=$exe;$si.WorkingDirectory=Split-Path $exe;$si.UseShellExecute=$false
 $si.EnvironmentVariables['LOCALAPPDATA']=$local
 $si.Arguments='--profile-dir "'+$profileDir+'" --fresh --local-formats --allow '+$ownerName+' --no-consent-prompt'
 $app=[Diagnostics.Process]::Start($si)
 Wait-For { [DasteMemoryFixture]::Window([uint32]$app.Id,'Daste.NativePanel.Owner.1',$false) -ne [IntPtr]::Zero } 'native owner window' 60
 Start-Sleep -Seconds 3
 $visible=Panel $true
 if($visible -ne [IntPtr]::Zero){[void][DasteMemoryFixture]::Key($visible,0x1B);Wait-For { (Panel $true) -eq [IntPtr]::Zero } 'startup panel hidden'}
 Start-Sleep -Seconds 10
 Sample 'startup-idle' -Dump
 $expected=Rows
 for($i=0;$i -lt $Texts;$i++){
  [DasteMemoryFixture]::Text($owner,("Daste memory fixture text {0:D4}`n" -f $i)+('Lorem ipsum clipboard history line. '*(4+($i%20))))
  $expected++;Wait-For { (Rows) -ge $expected } "text capture $i" 15
 }
 for($i=0;$i -lt $Images;$i++){
  $w=if($i%3 -eq 0){2560}else{1920};$h=if($i%3 -eq 0){1440}else{1080}
  [DasteMemoryFixture]::Image($owner,$w,$h,$i+1)
  $expected++;Wait-For { (Rows) -ge $expected } "image capture $i" 30
 }
 Start-Sleep -Seconds 10
 Sample 'captured-hidden' -Dump
 # Does the last image stay because the clipboard still holds it?
 [DasteMemoryFixture]::Text($owner,'Daste memory fixture small text after images')
 $expected++;Wait-For { (Rows) -ge $expected } 'text capture after images' 15
 Start-Sleep -Seconds 5
 Sample 'after-text-copy'
 [DasteMemoryFixture]::Hotkey()
 Wait-For { (Panel $true) -ne [IntPtr]::Zero } 'panel shown by hotkey'
 $panel=Panel $true
 Wait-For { [DasteMemoryFixture]::GetProp($panel,'Daste.RenderRows').ToInt64() -gt 1 } 'history rows rendered'
 Start-Sleep -Seconds 4
 Sample 'shown' -Heap
 for($i=0;$i -lt 12;$i++){[void][DasteMemoryFixture]::Wheel($panel,-120);Start-Sleep -Milliseconds 400}
 Start-Sleep -Seconds 4
 Sample 'shown-scrolled' -Dump
 [void][DasteMemoryFixture]::Key($panel,0x1B)
 Wait-For { (Panel $true) -eq [IntPtr]::Zero } 'panel hidden'
 Start-Sleep -Seconds 15
 Sample 'hidden-15s' -Dump
 Start-Sleep -Seconds 45
 Sample 'hidden-60s'
 if($IdleSeconds -gt 60){Start-Sleep -Seconds ($IdleSeconds-60)}
 Sample ("hidden-{0}s" -f [Math]::Max(60,$IdleSeconds)) -Heap
 for($cycle=0;$cycle -lt 6;$cycle++){
  $hidden=Panel $false
  $paints=[DasteMemoryFixture]::GetProp($hidden,'Daste.PaintCount').ToInt64()
  $clock=[Diagnostics.Stopwatch]::StartNew()
  [DasteMemoryFixture]::Hotkey()
  Wait-For { $p=Panel $true;$p -ne [IntPtr]::Zero -and [DasteMemoryFixture]::GetProp($p,'Daste.PaintCount').ToInt64() -gt $paints -and [DasteMemoryFixture]::GetProp($p,'Daste.RenderRows').ToInt64() -gt 1 } "cycle $cycle shown"
  $clock.Stop()
  Write-Host ("[{0}] reopen cycle {1}: {2} ms to painted rows (rendererDiscards={3})" -f $Label,$cycle,$clock.ElapsedMilliseconds,[DasteMemoryFixture]::GetProp((Panel $true),'Daste.IdleRendererDiscards').ToInt64())
  Start-Sleep -Seconds 2
  [void][DasteMemoryFixture]::Key((Panel $true),0x1B);Wait-For { (Panel $true) -eq [IntPtr]::Zero } "cycle $cycle hidden"
  Start-Sleep -Seconds 2
 }
 Sample 'after-6-cycles'
 Start-Sleep -Seconds 15
 Sample 'after-cycles-hidden-15s' -Dump
 # Leave an image preview open, then park the panel with the hotkey toggle.
 [DasteMemoryFixture]::Hotkey();Wait-For { (Panel $true) -ne [IntPtr]::Zero } 'preview panel shown'
 $panel=Panel $true
 Start-Sleep -Seconds 2
 [void][DasteMemoryFixture]::Key($panel,0x20)
 Start-Sleep -Seconds 4
 Sample 'preview-open'
 [DasteMemoryFixture]::Hotkey()
 $end=[DateTime]::UtcNow.AddSeconds(8);while([DateTime]::UtcNow -lt $end -and (Panel $true) -ne [IntPtr]::Zero){Start-Sleep -Milliseconds 100}
 if((Panel $true) -eq [IntPtr]::Zero){
  Start-Sleep -Seconds 15
  Sample 'preview-parked-15s'
  Start-Sleep -Seconds 50
  Sample 'preview-parked-65s'
  [DasteMemoryFixture]::Hotkey();Wait-For { (Panel $true) -ne [IntPtr]::Zero } 'reopen after long idle'
  Start-Sleep -Seconds 3
  Sample 'reopened-after-idle'
 }else{Write-Host "[$Label] hotkey toggle did not park the panel; preview park phases skipped"}
 $ownerWindow=[DasteMemoryFixture]::Window([uint32]$app.Id,'Daste.NativePanel.Owner.1',$false)
 [void][DasteMemoryFixture]::PostMessageW($ownerWindow,0x10,[IntPtr]::Zero,[IntPtr]::Zero)
 if(-not $app.WaitForExit(20000)){throw 'Daste did not exit'}
 Write-Host "[$Label] exit code $($app.ExitCode)"
 if($env:KEEP_PROFILE){Copy-Item -LiteralPath $profileDir -Destination $env:KEEP_PROFILE -Recurse -Force;Get-ChildItem -LiteralPath $env:KEEP_PROFILE -Recurse|ForEach-Object{Write-Host ("sample profile: {0} {1}" -f $_.FullName,$_.Length)}}
 if($StackTraces){
  Print-UmdhDiff 'startup-idle' 'captured-hidden'
  Print-UmdhDiff 'startup-idle' 'hidden-200s'
  Print-UmdhDiff 'startup-idle' 'after-cycles-hidden-15s'
 }
}finally{
 if($app -and -not $app.HasExited){Stop-Process -Id $app.Id -Force;$app.WaitForExit()}
 if($imageOption){& $gflags /i Daste.exe -ust | Out-Host}
 if($owner -and $owner -ne [IntPtr]::Zero){[void][DasteMemoryFixture]::DestroyWindow($owner)}
 $logs=Join-Path $local 'Daste'
 if(Test-Path -LiteralPath $logs){Get-ChildItem -LiteralPath $logs -Recurse -Filter *.log -ErrorAction SilentlyContinue|Copy-Item -Destination $Output -ErrorAction SilentlyContinue}
}
