# Disposable, unlocked Windows VM ONLY. Publishes synthetic text to that
# desktop's empty clipboard. No network, pairing, registry changes or uploads.
[CmdletBinding()]
param(
 [Parameter(Mandatory)][string]$Executable,
 [Parameter(Mandatory)][switch]$DisposableDesktop,
 [switch]$ClipboardSharingOff,
 [ValidateRange(1,10080)][int]$Minutes=4320,
 [ValidateRange(5,60)][int]$PeriodSeconds=30
)
$ErrorActionPreference='Stop'
if(-not $DisposableDesktop -or $env:DASTE_DISPOSABLE_DESKTOP -ne '1' -or $env:OS -ne 'Windows_NT'){throw 'Requires an explicitly disposable Windows desktop'}
# Apply the same disposable-guest guard as the Office harness before
# creating a window, touching the clipboard or running an executable.
$DisposableVM = [bool]$DisposableDesktop
if (-not $ClipboardSharingOff) { throw 'Confirm clipboard isolation with -ClipboardSharingOff' }
. (Join-Path $PSScriptRoot 'OfficeAcceptanceGuard.ps1')
Assert-DisposableDesktop (Get-DesktopFacts)
$exe=(Resolve-Path -LiteralPath $Executable).Path
if((Split-Path $exe -Leaf) -ne 'Daste.exe' -or -not (Test-Path -LiteralPath $exe -PathType Leaf)){throw 'Expected an extracted Daste.exe'}
if(Get-Process -Name Daste,Ditto,DasteNative,DasteNativeCandidate -ErrorAction SilentlyContinue){throw 'Another clipboard host exists'}
foreach($folder in 'Daste','DasteNative'){
 if(Test-Path -LiteralPath (Join-Path $env:LOCALAPPDATA $folder)){throw 'Use a clean disposable Windows account, not an existing profile'}
}
$python=(Get-Command python -CommandType Application|Select-Object -First 1).Source
& $python -I -c 'import sqlite3,sys; sys.exit(0 if sys.version_info >= (3,9) else 1)'
if($LASTEXITCODE){throw 'Python 3.9+ with SQLite required'}
if(-not ('DasteHostSoak' -as [type])){
 Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class DasteHostSoak {
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr CreateWindowExW(uint s,string c,string n,uint f,int x,int y,int w,int h,IntPtr parent,IntPtr menu,IntPtr instance,IntPtr p);
 [DllImport("user32.dll")] public static extern bool DestroyWindow(IntPtr h);
 [DllImport("user32.dll")] static extern bool OpenClipboard(IntPtr h);
 [DllImport("user32.dll")] static extern bool CloseClipboard();
 [DllImport("user32.dll")] static extern bool EmptyClipboard();
 [DllImport("user32.dll")] static extern IntPtr SetClipboardData(uint format,IntPtr memory);
 [DllImport("user32.dll")] static extern IntPtr GetClipboardOwner();
 [DllImport("user32.dll")] static extern uint GetClipboardSequenceNumber();
 [DllImport("user32.dll")] static extern int CountClipboardFormats();
 [DllImport("kernel32.dll")] static extern IntPtr GlobalAlloc(uint flags,UIntPtr bytes);
 [DllImport("kernel32.dll")] static extern IntPtr GlobalLock(IntPtr memory);
 [DllImport("kernel32.dll")] static extern bool GlobalUnlock(IntPtr memory);
 [DllImport("kernel32.dll")] static extern IntPtr GlobalFree(IntPtr memory);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowExW(IntPtr root,IntPtr after,string name,string title);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr h,uint msg,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetGuiResources(IntPtr process,uint kind);
 public static bool HasWindow(uint pid,string name,bool visible,bool close){
  IntPtr h=IntPtr.Zero;
  while((h=FindWindowExW(IntPtr.Zero,h,name,null))!=IntPtr.Zero){
   uint owner;
   if(GetWindowThreadProcessId(h,out owner)==0||owner!=pid||(visible&&!IsWindowVisible(h)))continue;
   return !close||PostMessageW(h,0x10,IntPtr.Zero,IntPtr.Zero);
  }
  return false;
 }
 public static IntPtr MakeOwner(){
  return CreateWindowExW(0,"STATIC","Daste synthetic owner",0,0,0,0,0,new IntPtr(-3),IntPtr.Zero,IntPtr.Zero,IntPtr.Zero);
 }
 // Check for an empty desktop before starting, then verify ownership under
 // the same clipboard lock used to write. Never inspect another app's data.
 public static uint CheckEmpty(IntPtr hwnd){
  if(hwnd==IntPtr.Zero||!OpenClipboard(hwnd))throw new Exception("Clipboard unavailable");
  try{
   if(CountClipboardFormats()!=0)throw new Exception("Refusing a nonempty clipboard");
   return GetClipboardSequenceNumber();
  }finally{CloseClipboard();}
 }
 public static uint Publish(IntPtr hwnd,string marker,uint expected,bool first){
  byte[] data=System.Text.Encoding.Unicode.GetBytes(marker+"\0");
  IntPtr memory=GlobalAlloc(2,(UIntPtr)data.Length);
  if(memory==IntPtr.Zero)throw new Exception("Allocation failed");
  try{
   IntPtr block=GlobalLock(memory);
   if(block==IntPtr.Zero)throw new Exception("Memory unavailable");
   try{Marshal.Copy(data,0,block,data.Length);}finally{GlobalUnlock(memory);}
   if(!OpenClipboard(hwnd))throw new Exception("Clipboard busy");
   try{
    if(GetClipboardSequenceNumber()!=expected||(first?CountClipboardFormats()!=0:GetClipboardOwner()!=hwnd))throw new Exception("Clipboard changed externally; not overwritten");
    if(!EmptyClipboard()||SetClipboardData(13,memory)==IntPtr.Zero)throw new Exception("Fixture publish failed");
    memory=IntPtr.Zero;
   }finally{CloseClipboard();}
  }finally{if(memory!=IntPtr.Zero)GlobalFree(memory);}
  return GetClipboardSequenceNumber();
 }
}
'@
}
$verify=@'
import pathlib, sqlite3, sys, time
path, number, owner = pathlib.Path(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
deadline = time.monotonic()+8
with sqlite3.connect(path.resolve().as_uri()+"?mode=ro",uri=True,timeout=2) as db:
    if db.execute("pragma application_id").fetchone() != (1145131860,):
        raise SystemExit("Not the disposable Daste database")
    while True:
        rows, matches = db.execute("select count(*),sum(id=? and title=? and source=?) from clips",
            (number,"Daste soak %08d"%number,owner)).fetchone()
        if rows == number and matches == 1:
            break
        if rows >= number or time.monotonic() > deadline:
            raise SystemExit("Missing, extra, out-of-order or wrongly attributed fixture")
        time.sleep(.05)
'@
$work=Join-Path ([IO.Path]::GetTempPath()) ('DasteSoak-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
$profileDir=Join-Path $work 'Profile'
$local=Join-Path $work 'Local'
New-Item -ItemType Directory -Path $local|Out-Null
$report=Join-Path $work 'host-soak.jsonl'
Write-Host "Local evidence: $report"
function Record([hashtable]$row){
 $row.utc=[DateTime]::UtcNow.ToString('o')
 $row|ConvertTo-Json -Compress | Add-Content -LiteralPath $report -Encoding UTF8
}
$me=[Diagnostics.Process]::GetCurrentProcess()
$ownerName=($me.ProcessName+'.exe').ToLowerInvariant()
if($ownerName -notin 'pwsh.exe','powershell.exe'){throw 'Use a dedicated PowerShell process'}
$owner=[DasteHostSoak]::MakeOwner()
$app=$null;$n=0
try{
 $sequence=[DasteHostSoak]::CheckEmpty($owner)
 Record @{event='start';sha256=(Get-FileHash -LiteralPath $exe).Hash;minutes=$Minutes;period_seconds=$PeriodSeconds}
 $si=[Diagnostics.ProcessStartInfo]::new()
 $si.FileName=$exe;$si.WorkingDirectory=Split-Path $exe;$si.UseShellExecute=$false
 $si.EnvironmentVariables['LOCALAPPDATA']=$local
 $si.Arguments='--profile-dir "'+$profileDir+'" --fresh --basic-formats --allow '+$ownerName+' --no-consent-prompt'
 $app=[Diagnostics.Process]::Start($si)
 $deadline=[DateTime]::UtcNow.AddSeconds(45)
 while(-not [DasteHostSoak]::HasWindow($app.Id,'DasteEmbeddedHistory',$true,$true)){
  if($app.HasExited -or [DateTime]::UtcNow -gt $deadline){throw 'Panel unavailable at startup'}
  Start-Sleep -Milliseconds 200
 }
 Start-Sleep -Seconds 2
 $clock=[Diagnostics.Stopwatch]::StartNew();$last=[DateTime]::UtcNow
 while($true){
  $gap=([DateTime]::UtcNow-$last).TotalSeconds;$last=[DateTime]::UtcNow
  if($gap -gt ($PeriodSeconds+20) -or $gap -lt 0){throw 'Sampling gap; uninterrupted run not proven'}
  if($app.HasExited -or -not [DasteHostSoak]::HasWindow($app.Id,'Daste.NativeHost.Message.1',$false,$false)){throw 'Host exited or shell lost'}
  if([DasteHostSoak]::HasWindow($app.Id,'DasteEmbeddedHistory',$true,$false)){throw 'Panel unexpectedly visible'}
  $n++;$sequence=[DasteHostSoak]::Publish($owner,('Daste soak {0:D8}' -f $n),$sequence,($n -eq 1))
  $verify | & $python -I - (Join-Path $profileDir 'History.db') $n ('win32:'+$ownerName)
  if($LASTEXITCODE){throw "Persistence check failed at $n"}
  $app.Refresh()
  Record @{event='sample';elapsed_ms=$clock.ElapsedMilliseconds;copies=$n;pid=$app.Id;private_bytes=$app.PrivateMemorySize64;handles=$app.HandleCount;threads=$app.Threads.Count;gdi=[DasteHostSoak]::GetGuiResources($app.Handle,0);user=[DasteHostSoak]::GetGuiResources($app.Handle,1)}
  if($clock.Elapsed.TotalMinutes -ge $Minutes){break}
  Start-Sleep -Seconds $PeriodSeconds
 }
 if(-not [DasteHostSoak]::HasWindow($app.Id,'Daste.NativePanel.Owner.1',$false,$true) -or -not $app.WaitForExit(20000) -or $app.ExitCode -ne 0){throw 'Orderly owner exit failed'}
 Record @{event='completed';elapsed_ms=$clock.ElapsedMilliseconds;copies=$n}
}catch{
 Record @{event='failed';copies=$n}
 throw
}finally{
 if($app -and -not $app.HasExited){[void][DasteHostSoak]::HasWindow($app.Id,'Daste.NativePanel.Owner.1',$false,$true)}
 if($owner -ne [IntPtr]::Zero){[void][DasteHostSoak]::DestroyWindow($owner)}
}
