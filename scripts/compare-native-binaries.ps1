param(
 [Parameter(Mandatory=$true)][string]$Producer,
 [Parameter(Mandatory=$true)][string]$CandidateZip,
 [Parameter(Mandatory=$true)][string]$Output
)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or -not $env:RUNNER_TEMP -or -not $env:LOCALAPPDATA){throw 'Hosted disposable CI only'}
$producerPath=(Resolve-Path -LiteralPath $Producer).Path
$candidate=(Resolve-Path -LiteralPath $CandidateZip).Path
$outputPath=[IO.Path]::GetFullPath($Output)
New-Item -ItemType Directory -Force -Path $outputPath | Out-Null
$root=Join-Path $env:RUNNER_TEMP ('daste-binary-parity-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
$profile=Join-Path $env:LOCALAPPDATA 'Daste'
if((Test-Path -LiteralPath $profile) -or (Test-Path -LiteralPath (Join-Path $env:LOCALAPPDATA 'DasteNative'))){throw 'Existing profile; refusing binary replay'}
$tag='v0.1.0-alpha.185'
$oldSha='542d34f8cc12b2f030c5ed9ce2017c9205eeca6a'
$zipName='DasteNative-alpha185-win-x64.zip'
$release=Join-Path $root 'published'
New-Item -ItemType Directory -Path $release | Out-Null
$actualTag=(& gh api "repos/$env:GITHUB_REPOSITORY/releases/tags/$tag" --jq '.target_commitish').Trim()
if($LASTEXITCODE -or $actualTag -ne $oldSha){throw "Unexpected release target $actualTag"}
& gh release download $tag -R $env:GITHUB_REPOSITORY --pattern $zipName --pattern "$zipName.sha256" --dir $release
if($LASTEXITCODE){throw 'Cannot download immutable release'}
function Expand-Verified([string]$zip,[string]$sha,[string]$kind){
 $checksum=((Get-Content -LiteralPath "$zip.sha256" -Raw).Trim() -split '\s+')[0]
 $actual=(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
 if($checksum -notmatch '^[a-fA-F0-9]{64}$' -or $actual -ne $checksum.ToLowerInvariant()){throw "$kind zip checksum mismatch"}
 $dir=Join-Path $root $kind
 Expand-Archive -LiteralPath $zip -DestinationPath $dir
 if((Get-Content -LiteralPath (Join-Path $dir 'source-commit.txt') -Raw).Trim() -ne $sha){throw "$kind embedded source mismatch"}
 $exe=Join-Path $dir $(if($kind -eq 'old'){'DasteNativeCandidate.exe'}else{'Daste.exe'})
 if(-not(Test-Path -LiteralPath $exe -PathType Leaf)){throw "$kind exe missing"}
 [ordered]@{sha=$sha;zip_sha256=$actual;exe_sha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $outputPath "$kind-package.json") -Encoding utf8
 return $exe
}
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class BinaryReplayWindow {
 private delegate bool Callback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] private static extern bool EnumWindows(Callback cb,IntPtr l);
 [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr h,string name);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
 public static uint Pid(IntPtr h){uint p;GetWindowThreadProcessId(h,out p);return p;}
 [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
 private struct NID {
  public uint cbSize;public IntPtr hWnd;public uint uID,uFlags,uCallbackMessage;public IntPtr hIcon;
  [MarshalAs(UnmanagedType.ByValTStr,SizeConst=128)] public string szTip;
  public uint dwState,dwStateMask;
  [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] public string szInfo;
  public uint uTimeout;
  [MarshalAs(UnmanagedType.ByValTStr,SizeConst=64)] public string szInfoTitle;
  public uint dwInfoFlags;public Guid guidItem;public IntPtr hBalloonIcon;
 }
 [DllImport("shell32.dll",CharSet=CharSet.Unicode,ExactSpelling=true)] private static extern bool Shell_NotifyIconW(uint message,ref NID data);
 public static bool HasTrayIcon(IntPtr window){
  var data=new NID{hWnd=window,uID=1,uFlags=4,szTip="Daste",szInfo="",szInfoTitle=""};
  data.cbSize=(uint)Marshal.SizeOf(typeof(NID));return Shell_NotifyIconW(1,ref data);
 }
 public static IntPtr Find(uint pid,string cls,bool visible){
  IntPtr result=IntPtr.Zero;
  EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);if(p!=pid || (visible&&!IsWindowVisible(h)))return true;
   var s=new StringBuilder(256);GetClassName(h,s,256);
   if(s.ToString()==cls){result=h;return false;}return true;},IntPtr.Zero);
  return result;
 }
}
'@
function Invoke-Producer([string]$argument){
 $p=Start-Process -FilePath $producerPath -ArgumentList $argument -PassThru -NoNewWindow
 if(-not $p.WaitForExit(25000)){Stop-Process -Id $p.Id -Force;throw "Producer timeout $argument"}
 if($p.ExitCode){throw "Producer $argument failed: $($p.ExitCode)"}
}
function Read-Snapshot([string]$db,[string]$file){
 & python (Join-Path $PSScriptRoot 'compare-native-binaries.py') snapshot $db $file
 if($LASTEXITCODE){throw "Snapshot failed: $file"}
}
function Test-ExplorerRestart($p,[string]$kind){
 $hostWindow=[BinaryReplayWindow]::Find([uint32]$p.Id,'Daste.NativeHost.Message.1',$false)
 if($hostWindow -eq [IntPtr]::Zero -or -not [BinaryReplayWindow]::HasTrayIcon($hostWindow)){throw "$kind tray icon missing before restart"}
 $tray=[BinaryReplayWindow]::FindWindow('Shell_TrayWnd',$null)
 if($tray -eq [IntPtr]::Zero){throw 'Explorer taskbar absent before restart'}
 $oldPid=[BinaryReplayWindow]::Pid($tray)
 $explorer=Get-Process -Id $oldPid
 if($explorer.ProcessName -ne 'explorer' -or $explorer.SessionId -ne $p.SessionId){throw 'Refusing restart outside test app session'}
 Stop-Process -Id $oldPid -Force
 if(-not $explorer.WaitForExit(15000)){throw 'Explorer failed to stop'}
 $deadline=[DateTime]::UtcNow.AddSeconds(30)
 $started=$false;$newPid=0;$recovered=$false
 while([DateTime]::UtcNow -lt $deadline){
  if($p.HasExited){throw "$kind stopped when Explorer exited"}
  $tray=[BinaryReplayWindow]::FindWindow('Shell_TrayWnd',$null)
  if($tray -ne [IntPtr]::Zero){
   $newPid=[BinaryReplayWindow]::Pid($tray)
   if($newPid -ne $oldPid -and [BinaryReplayWindow]::HasTrayIcon($hostWindow)){$recovered=$true;break}
  }elseif(-not $started){
   Start-Process -FilePath "$env:WINDIR\explorer.exe";$started=$true
  }
  Start-Sleep -Milliseconds 250
 }
 [ordered]@{old_explorer_pid=$oldPid;new_explorer_pid=$newPid;actual_restart=($newPid -ne 0 -and $newPid -ne $oldPid);tray_recovered=$recovered} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $outputPath "$kind-explorer.json") -Encoding utf8
 if(-not $recovered){throw "$kind actual Explorer tray recovery failed"}
}
function Test-DuplicateLaunch($incumbent,[string]$exe,[IntPtr]$panel){
 # Run only against the freshly staged candidate, in this disposable
 # session. Use a second physical EXE path and the normal global lease.
 $peerDir=Join-Path $root 'duplicate'
 Expand-Archive -LiteralPath $candidate -DestinationPath $peerDir
 $peerExe=Join-Path $peerDir 'Daste.exe'
 if($peerExe -eq $exe -or (Get-FileHash -LiteralPath $peerExe).Hash -ne (Get-FileHash -LiteralPath $exe).Hash){throw 'Invalid duplicate launch fixture'}
 # RenderRows is published only for a successfully drawn, loaded frame.
 # A panel already parked due to lost focus needs no close request.
 $ready=[Diagnostics.Stopwatch]::StartNew()
 while($true){
  if($incumbent.HasExited -or [BinaryReplayWindow]::Pid($panel) -ne $incumbent.Id){throw 'Initial panel owner lost'}
  if(-not [BinaryReplayWindow]::IsWindowVisible($panel)){break}
  if([BinaryReplayWindow]::GetProp($panel,'Daste.RenderRows') -ne [IntPtr]::Zero){
   if([BinaryReplayWindow]::Pid($panel) -ne $incumbent.Id -or -not [BinaryReplayWindow]::PostMessage($panel,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Panel close request failed'}
   break
  }
  if($ready.ElapsedMilliseconds -ge 15000){throw 'Visible panel never reached a loaded frame'}
  Start-Sleep -Milliseconds 100
 }
 $clock=[Diagnostics.Stopwatch]::StartNew()
 $peer=Start-Process -FilePath $peerExe -ArgumentList '--fresh' -WorkingDirectory $peerDir -PassThru
 try{
  if(-not $peer.WaitForExit(10000)){throw 'Rejected duplicate remained alive'}
  $exitMs=$clock.ElapsedMilliseconds
  if($peer.ExitCode -ne 1){throw "Unexpected duplicate exit: $($peer.ExitCode)"}
  $logs=Join-Path $env:LOCALAPPDATA 'Daste\Diagnostics'
  $peerLog=@(Get-ChildItem -LiteralPath $logs -Filter "Daste-*-$($peer.Id).log" -File)
  if($peerLog.Count -ne 1){throw 'Duplicate diagnostic missing'}
  $events=Get-Content -LiteralPath $peerLog[0].FullName -Raw
  if($events -notmatch ' launch_blocked_by_host ' -or $events -notmatch ' process_return ' -or $events -match ' (host_running|capture_worker_started|unhandled_exception|cpp_terminate) '){throw 'Duplicate did not reject cleanly'}
  # Six 500 ms scans terminate a genuinely competing host. A rejected
  # process must exit promptly; the incumbent must still own its tray.
  if($exitMs -ge 2500){throw "Duplicate exceeded host dwell budget: $exitMs ms"}
  Start-Sleep -Milliseconds 3500
  $shell=[BinaryReplayWindow]::Find([uint32]$incumbent.Id,'Daste.NativeHost.Message.1',$false)
  if($incumbent.HasExited -or $shell -eq [IntPtr]::Zero -or -not [BinaryReplayWindow]::HasTrayIcon($shell)){throw 'Incumbent stopped on duplicate launch'}
  if([BinaryReplayWindow]::Find([uint32]$incumbent.Id,'DasteEmbeddedHistory',$true) -ne [IntPtr]::Zero){throw 'Closed panel did not stay hidden'}
  [ordered]@{duplicate_exit_ms=$exitMs;duplicate_exit_code=$peer.ExitCode;incumbent_pid=$incumbent.Id;tray_alive=$true;panel_hidden=$true} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $outputPath 'candidate-duplicate.json') -Encoding utf8
 }finally{
  if(-not $peer.HasExited){$peer.Kill();$peer.WaitForExit()}
 }
}
function Start-McpProbe([string]$exe) {
 # Establish a real broker before the host. It must not take the GUI lease,
 # initialize a profile, or prevent this identical image from starting.
 $start=[Diagnostics.ProcessStartInfo]::new($exe,'--mcp-stdio')
 $start.UseShellExecute=$false
 $start.RedirectStandardInput=$true
 $start.RedirectStandardOutput=$true
 $start.RedirectStandardError=$true
 $start.StandardInputEncoding=[Text.UTF8Encoding]::new($false)
 $broker=[Diagnostics.Process]::Start($start)
 try{
  $broker.StandardInput.WriteLine('{"jsonrpc":"2.0","id":1,"method":"ping"}')
  $broker.StandardInput.Flush()
  $reply=$broker.StandardOutput.ReadLineAsync()
  if(-not $reply.Wait(7000)){throw 'MCP preflight timed out'}
  $message=$reply.Result|ConvertFrom-Json
  if($message.id -ne 1 -or $null -eq $message.result){throw 'Invalid MCP preflight'}
  return $broker
 }catch{
  if(-not $broker.HasExited){$broker.Kill();$broker.WaitForExit()}
  throw
 }
}
function Test-McpSnapshot([string]$exe,[string]$mode) {
 & python -B (Join-Path $PSScriptRoot '../tests/integration/McpStdioTest.py') $mode $exe
 if($LASTEXITCODE){throw "MCP $mode snapshot check failed"}
 [ordered]@{sha=$env:GITHUB_SHA;mode=$mode;passed=$true}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $outputPath "candidate-mcp-$mode.json") -Encoding utf8
}
function Replay([string]$exe,[string]$kind){
 $env:DASTE_CI_OLD_PROFILE=if($kind -eq 'old'){'1'}else{'0'}
 $profile=Join-Path $env:LOCALAPPDATA $(if($kind -eq 'old'){'DasteNative'}else{'Daste'})
 if(Test-Path -LiteralPath $profile){throw 'Profile already exists; refusing replay'}
 $env:DASTE_CI_BINARY_PARITY='1'
 Invoke-Producer '--ci-prepare-binary-profile'
 $db=Join-Path $profile 'History.db'
 if(-not(Test-Path -LiteralPath $db -PathType Leaf)){throw 'Prepared DB missing'}
 $p=$null;$broker=$null
 try{
  $launch=@('--fresh')
  if($kind -eq 'candidate'){
   $env:DASTE_CI_RESTORE_TRACE=Join-Path $outputPath 'candidate-restore-trace.log'
   $broker=Start-McpProbe $exe
   $launch+='--mcp-diagnostics'
  }
  $p=Start-Process -FilePath $exe -ArgumentList $launch -WorkingDirectory (Split-Path $exe) -PassThru
  $deadline=[DateTime]::UtcNow.AddSeconds(45)
  $panel=[IntPtr]::Zero
  while([DateTime]::UtcNow -lt $deadline){
   if($p.HasExited){throw "$kind exited: $($p.ExitCode)"}
   $panel=[BinaryReplayWindow]::Find([uint32]$p.Id,'DasteEmbeddedHistory',$true)
   if($panel -ne [IntPtr]::Zero){break}
   Start-Sleep -Milliseconds 150
  }
  if($panel -eq [IntPtr]::Zero){throw "$kind actual panel never appeared"}
  if($kind -eq 'candidate'){
   if($broker.HasExited){throw 'MCP broker exited during normal host startup'}
   $broker.StandardInput.Close()
   if(-not $broker.WaitForExit(5000) -or $broker.ExitCode -ne 0){throw 'MCP broker failed to stop at EOF'}
   Test-DuplicateLaunch $p $exe $panel
   Test-McpSnapshot $exe 'live'
  }
  Invoke-Producer '--ci-copy-parity'
  Invoke-Producer '--ci-copy-burst'
  Invoke-Producer '--ci-copy-public'
  Read-Snapshot $db (Join-Path $outputPath "$kind-public.json")
  Invoke-Producer '--ci-copy-alternate-icon'
  Read-Snapshot $db (Join-Path $outputPath "$kind-alternate.json")
  Invoke-Producer '--ci-copy-fallback-icon'
  Read-Snapshot $db (Join-Path $outputPath "$kind-fallback.json")
  if($p.HasExited){throw "$kind terminated during replay"}
  $env:DASTE_CI_PASTE_EXPECTED='Daste burst 03'
  $env:DASTE_CI_PASTE_READY=Join-Path $outputPath "$kind-paste-ready.txt"
  $env:DASTE_CI_PASTE_RESULT=Join-Path $outputPath "$kind-paste.txt"
  $env:DASTE_CI_PASTE_HOTKEY='1'
  try{Invoke-Producer '--ci-paste-target'}finally{
   $focus="$env:DASTE_CI_PASTE_RESULT.focus"
   if(Test-Path -LiteralPath $focus){Get-Content -LiteralPath $focus | ForEach-Object {Write-Host "$kind $_"}}
   if(Test-Path -LiteralPath $env:DASTE_CI_PASTE_RESULT){Write-Host "$kind actual pasted text: '$(Get-Content -LiteralPath $env:DASTE_CI_PASTE_RESULT -Raw)'"}
  }
  if((Get-Content -LiteralPath $env:DASTE_CI_PASTE_RESULT -Raw) -ne $env:DASTE_CI_PASTE_EXPECTED){throw "$kind actual target paste mismatch"}
  Test-ExplorerRestart $p $kind
  Invoke-Producer '--ci-copy-post-explorer'
  Read-Snapshot $db (Join-Path $outputPath "$kind-post-explorer.json")
  $after=Get-Content -LiteralPath (Join-Path $outputPath "$kind-post-explorer.json") -Raw | ConvertFrom-Json
  if(@($after.rows).Count -ne 8 -or $after.rows[-1].title -ne 'Explorer restart copy fixture'){throw "$kind lost history or did not capture after Explorer restart"}
  if($kind -eq 'candidate'){
   # Only the fresh runner fixture is modified. Bind the captured clip to
   # buffer 1, then exercise the real registered buffer hotkey and require
   # both actual edit content and restored original clipboard bytes.
   & python -c "import sqlite3,sys; c=sqlite3.connect(sys.argv[1]); i=c.execute('SELECT id FROM clips WHERE title=?',('Daste burst 03',)).fetchone()[0]; c.execute('INSERT INTO native_copy_buffers(slot,clip_id) VALUES(0,?)',(i,)); c.commit()" $db
   if($LASTEXITCODE){throw 'Buffer parity fixture setup failed'}
   $env:DASTE_CI_PASTE_READY=Join-Path $outputPath 'candidate-buffer-paste-ready.txt'
   $env:DASTE_CI_PASTE_RESULT=Join-Path $outputPath 'candidate-buffer-paste.txt'
   $env:DASTE_CI_BUFFER_RESTORE='1'
   try{Invoke-Producer '--ci-paste-target'}finally{
    Remove-Item Env:DASTE_CI_BUFFER_RESTORE -ErrorAction SilentlyContinue
    $detail="$env:DASTE_CI_PASTE_RESULT.restore-detail"
    if(Test-Path -LiteralPath $detail){Get-Content -LiteralPath $detail | ForEach-Object {Write-Host $_}}
   }
   if((Get-Content -LiteralPath "$env:DASTE_CI_PASTE_RESULT.restore" -Raw) -ne 'original text + ignore marker + custom bytes restored'){throw 'Buffer clipboard restoration failed'}
   Read-Snapshot $db (Join-Path $outputPath 'candidate-post-buffer.json')
   $afterBuffer=Get-Content -LiteralPath (Join-Path $outputPath 'candidate-post-buffer.json') -Raw | ConvertFrom-Json
   if(@($afterBuffer.rows).Count -ne 8){throw 'Buffer restore created an unexpected history entry'}
   # Five independent copy/cut/paste slots, using actual selected EDIT text,
   # registered shortcuts, original bytes and persisted ID mapping.
   foreach($slot in 0..4){
    $env:DASTE_CI_BUFFER_SLOT="$slot"
    foreach($action in @('copy','cut','paste')){
     $env:DASTE_CI_BUFFER_ACTION=$action
     $env:DASTE_CI_BUFFER_RESTORE='1'
     $env:DASTE_CI_PASTE_EXPECTED=if($action -eq 'copy'){"Daste buffer $slot copy"}else{"Daste buffer $slot cut"}
     $env:DASTE_CI_PASTE_READY=Join-Path $outputPath "buffer-$slot-$action-ready.txt"
     $env:DASTE_CI_PASTE_RESULT=Join-Path $outputPath "buffer-$slot-$action.txt"
     try{Invoke-Producer '--ci-paste-target'}finally{
      $detail="$env:DASTE_CI_PASTE_RESULT.restore-detail"
      if(Test-Path -LiteralPath $detail){Get-Content -LiteralPath $detail | ForEach-Object {Write-Host "slot=$slot action=$action $_"}}
      Remove-Item Env:DASTE_CI_BUFFER_RESTORE,Env:DASTE_CI_BUFFER_ACTION -ErrorAction SilentlyContinue
     }
     $stored=(& python -c "import sqlite3,sys; c=sqlite3.connect(sys.argv[1]); r=c.execute('SELECT c.title FROM native_copy_buffers b JOIN clips c ON c.id=b.clip_id WHERE b.slot=?',(int(sys.argv[2]),)).fetchone(); print(r[0] if r else '')" $db $slot).Trim()
     if($LASTEXITCODE -or $stored -ne $env:DASTE_CI_PASTE_EXPECTED){throw "Buffer $slot $action wrong stored text '$stored'"}
    }
   }
   Remove-Item Env:DASTE_CI_BUFFER_SLOT -ErrorAction SilentlyContinue
   Read-Snapshot $db (Join-Path $outputPath 'candidate-all-buffers.json')
   $all=Get-Content -LiteralPath (Join-Path $outputPath 'candidate-all-buffers.json') -Raw | ConvertFrom-Json
   if(@($all.rows).Count -ne 18){throw "Unexpected history count after five copy/cut/paste slots: $(@($all.rows).Count)"}
   # Reopen the same isolated profile with persisted record bindings. No
   # test-only hotkey route: these are normal global RegisterHotKey chords.
   Stop-Process -Id $p.Id -Force;$p.WaitForExit()
   & python -c "import sqlite3,sys; c=sqlite3.connect(sys.argv[1]); i=c.execute('SELECT id FROM clips WHERE title=?',('Daste burst 03',)).fetchone()[0]; g=c.execute('INSERT INTO clips(origin,title,is_group,favorite) VALUES(1,?,1,1)',('CI shortcut group',)).lastrowid; c.execute('INSERT INTO native_history_shortcuts VALUES(?,?,?,1)',(i,0,0x0679)); c.execute('INSERT INTO native_history_shortcuts VALUES(?,?,?,1)',(g,1,0x067a)); c.commit()" $db
   if($LASTEXITCODE){throw 'Record shortcut fixture setup failed'}
   $p=Start-Process -FilePath $exe -ArgumentList '--fresh' -WorkingDirectory (Split-Path $exe) -PassThru
   $deadline=[DateTime]::UtcNow.AddSeconds(45);$panel=[IntPtr]::Zero
   while([DateTime]::UtcNow -lt $deadline){
    if($p.HasExited){throw 'Candidate exited after shortcut fixture restart'}
    $panel=[BinaryReplayWindow]::Find([uint32]$p.Id,'DasteEmbeddedHistory',$true);if($panel -ne [IntPtr]::Zero){break};Start-Sleep -Milliseconds 150
   }
   if($panel -eq [IntPtr]::Zero){throw 'Candidate record shortcut panel unavailable'}
   Test-McpSnapshot $exe 'disabled'
   foreach($action in @('direct','group')){
    $env:DASTE_CI_BUFFER_ACTION=$action
    $env:DASTE_CI_PASTE_EXPECTED='Daste burst 03'
    $env:DASTE_CI_PASTE_READY=Join-Path $outputPath "record-$action-ready.txt"
    $env:DASTE_CI_PASTE_RESULT=Join-Path $outputPath "record-$action.txt"
    try{Invoke-Producer '--ci-paste-target'}finally{
     Remove-Item Env:DASTE_CI_BUFFER_ACTION -ErrorAction SilentlyContinue
     $focus="$env:DASTE_CI_PASTE_RESULT.focus";if(Test-Path -LiteralPath $focus){Get-Content -LiteralPath $focus | ForEach-Object {Write-Host "record-$action $_"}}
    }
   }
   & python -c "import sqlite3,sys; c=sqlite3.connect(sys.argv[1]); g=c.execute('SELECT id FROM clips WHERE title=? AND is_group=1',('CI shortcut group',)).fetchone()[0]; root=c.execute('SELECT count(*) FROM clips WHERE title=? AND parent_id=0',('Daste burst 03',)).fetchone()[0]; child=c.execute('SELECT count(*) FROM clips WHERE title=? AND parent_id=?',('Daste burst 03',g)).fetchone()[0]; total=c.execute('SELECT count(*) FROM clips').fetchone()[0]; print('root',root,'group',child,'total',total); assert (root,child,total)==(1,1,20)" $db
   if($LASTEXITCODE){throw 'Group capture moved existing history or inserted an extra record'}
   Read-Snapshot $db (Join-Path $outputPath 'candidate-record-shortcuts.json')
   # Repeat with identical bindings made panel-local. Real key injection
   # proves the chord is inert outside and works inside the bound panel.
   Stop-Process -Id $p.Id -Force;$p.WaitForExit()
   & python -c "import sqlite3,sys; c=sqlite3.connect(sys.argv[1]); c.execute('UPDATE native_history_shortcuts SET global_scope=0'); c.execute('UPDATE native_settings SET number=? WHERE key=?',(0x067d,'DastePrimaryHotkey')); c.execute('INSERT OR REPLACE INTO native_settings VALUES(?,0,0,NULL)',('DasteLanguage',)); c.commit()" $db
   if($LASTEXITCODE){throw 'Local record shortcut setup failed'}
   $p=Start-Process -FilePath $exe -ArgumentList '--fresh' -WorkingDirectory (Split-Path $exe) -PassThru
   $deadline=[DateTime]::UtcNow.AddSeconds(45);$panel=[IntPtr]::Zero
   while([DateTime]::UtcNow -lt $deadline){
    if($p.HasExited){throw 'Candidate exited after local shortcut fixture restart'}
    $panel=[BinaryReplayWindow]::Find([uint32]$p.Id,'DasteEmbeddedHistory',$true);if($panel -ne [IntPtr]::Zero){break};Start-Sleep -Milliseconds 150
   }
   if($panel -eq [IntPtr]::Zero){throw 'Candidate local shortcut panel unavailable'}
   $env:DASTE_CI_NATIVE_PID="$($p.Id)"
   try{
    foreach($action in @('local-direct','local-group')){
     $env:DASTE_CI_BUFFER_ACTION=$action
     $env:DASTE_CI_PASTE_EXPECTED='Daste burst 03'
     $env:DASTE_CI_PASTE_READY=Join-Path $outputPath "record-$action-ready.txt"
     $env:DASTE_CI_PASTE_RESULT=Join-Path $outputPath "record-$action.txt"
     try{Invoke-Producer '--ci-paste-target'}finally{
      Remove-Item Env:DASTE_CI_BUFFER_ACTION -ErrorAction SilentlyContinue
      $focus="$env:DASTE_CI_PASTE_RESULT.focus";if(Test-Path -LiteralPath $focus){Get-Content -LiteralPath $focus | ForEach-Object {Write-Host "record-$action $_"}}
     }
    }
   }finally{Remove-Item Env:DASTE_CI_NATIVE_PID -ErrorAction SilentlyContinue}
   & python -c "import sqlite3,sys; c=sqlite3.connect(sys.argv[1]); g=c.execute('SELECT id FROM clips WHERE title=? AND is_group=1',('CI shortcut group',)).fetchone()[0]; root=c.execute('SELECT count(*) FROM clips WHERE title=? AND parent_id=0',('Daste burst 03',)).fetchone()[0]; child=c.execute('SELECT count(*) FROM clips WHERE title=? AND parent_id=?',('Daste burst 03',g)).fetchone()[0]; total=c.execute('SELECT count(*) FROM clips').fetchone()[0]; print('local root',root,'group',child,'total',total); assert (root,child,total)==(1,2,21)" $db
   if($LASTEXITCODE){throw 'Local group shortcut did not commit exactly one additional child'}
   Read-Snapshot $db (Join-Path $outputPath 'candidate-local-shortcuts.json')
   # Same packaged process and exclusively-created runner profile. Use
   # the normal tray callback and actual menu/dialog controls, not a
   # test-only command endpoint.
   $broker=Start-McpProbe $exe
   & (Join-Path $PSScriptRoot 'test-native-tray-commands.ps1') -App $p -McpBroker $broker -Producer $producerPath -Database $db -Output $outputPath
   if(-not $p.HasExited){throw 'Tray Exit did not terminate candidate'}
   $broker.StandardInput.Close()
   if(-not $broker.WaitForExit(5000) -or $broker.ExitCode -ne 0){throw 'MCP UI broker failed to stop'}
   # The tray replay deliberately exited while sharing was live. Restart the
   # exact same binary and profile normally, not --fresh or any MCP flag.
   $p=Start-Process -FilePath $exe -WorkingDirectory (Split-Path $exe) -PassThru
   $deadline=[DateTime]::UtcNow.AddSeconds(45);$owner=[IntPtr]::Zero
   while([DateTime]::UtcNow -lt $deadline){
    if($p.HasExited){throw 'Candidate exited after MCP UI consent replay'}
    $owner=[BinaryReplayWindow]::Find([uint32]$p.Id,'Daste.NativePanel.Owner.1',$false)
    $panel=[BinaryReplayWindow]::Find([uint32]$p.Id,'DasteEmbeddedHistory',$true)
    if($owner -ne [IntPtr]::Zero -and $panel -ne [IntPtr]::Zero -and [BinaryReplayWindow]::GetProp($panel,'Daste.RenderRows') -ne [IntPtr]::Zero){break}
    Start-Sleep -Milliseconds 100
   }
   if($owner -eq [IntPtr]::Zero -or $panel -eq [IntPtr]::Zero -or [BinaryReplayWindow]::GetProp($panel,'Daste.RenderRows') -eq [IntPtr]::Zero){throw 'MCP ordinary restart failed to render'}
   Test-McpSnapshot $exe 'disabled'
   & python -B -c "import sqlite3,sys,pathlib; c=sqlite3.connect(pathlib.Path(sys.argv[1]).as_uri()+'?mode=ro',uri=True); assert not c.execute('SELECT 1 FROM native_settings WHERE lower(key) LIKE ? AND key NOT IN (?,?)',('%mcp%','DasteMcpTokenV1','DasteMcpTokenLifetimeDays')).fetchone(); t=c.execute('SELECT kind,value FROM native_settings WHERE key=?',('DasteMcpTokenV1',)).fetchone(); assert t is None or (t[0]==1 and all(x in '0123456789abcdef' for x in (t[1] or '')) and len(t[1] or '')%2==0); assert c.execute('SELECT number FROM native_settings WHERE key=?',('DasteNativeReverseMultiPaste',)).fetchone()==(1,)" $db
   if($LASTEXITCODE){throw 'Unexpected persisted MCP consent or lost profile setting'}
   if(-not [BinaryReplayWindow]::PostMessage($owner,0x10,[IntPtr]::Zero,[IntPtr]::Zero) -or -not $p.WaitForExit(15000) -or $p.ExitCode -ne 0){throw 'Normal shutdown after MCP replay failed'}
   [ordered]@{sha=$env:GITHUB_SHA;tray=$true;category=$true;default_no=$true;live=$true;same_client_revoked=$true;ordinary_restart_off=$true} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $outputPath 'candidate-mcp-settings.json') -Encoding utf8
  }
 }finally{
  if($broker -and -not $broker.HasExited){$broker.Kill();$broker.WaitForExit()}
  if($p -and -not $p.HasExited){
   Stop-Process -Id $p.Id -Force -ErrorAction Stop
   $p.WaitForExit()
  }
  Remove-Item Env:DASTE_CI_RESTORE_TRACE -ErrorAction SilentlyContinue
  $trace=Join-Path $outputPath "$kind-restore-trace.log"
  if(Test-Path -LiteralPath $trace){Get-Content -LiteralPath $trace | ForEach-Object {Write-Host $_}}
  # The helper created this directory exclusively in a fresh hosted account.
  # Move rather than delete; retain failed fixtures for the lifetime of CI.
  Move-Item -LiteralPath $profile -Destination (Join-Path $root "$kind-profile")
 }
}
try{
 $old=Expand-Verified (Join-Path $release $zipName) $oldSha 'old'
 $new=Expand-Verified $candidate $env:GITHUB_SHA 'candidate'
 $failures=@()
 foreach($baseline in @(@{exe=$old;kind='old'},@{exe=$new;kind='candidate'})){
  try{Replay $baseline.exe $baseline.kind}
  catch{
   $failure="$($baseline.kind): $($_.Exception.Message)"
   $failures+=$failure
   $failure | Set-Content -LiteralPath (Join-Path $outputPath "$($baseline.kind)-failure.txt") -Encoding utf8
   Write-Warning $failure
  }
 }
 $complete=$true
 foreach($kind in @('old','candidate')){foreach($stage in @('public','alternate','fallback')){if(-not(Test-Path -LiteralPath (Join-Path $outputPath "$kind-$stage.json"))){$complete=$false}}}
 if($complete){
  & python (Join-Path $PSScriptRoot 'compare-native-binaries.py') compare $outputPath
  if($LASTEXITCODE){$failures+='Binary comparison failed'}
 }else{$failures+='Incomplete binary snapshots'}
 if($failures.Count){throw ($failures -join [Environment]::NewLine)}
}catch{
 $_.Exception.Message | Set-Content -LiteralPath (Join-Path $outputPath 'failure.txt') -Encoding utf8
 throw
}
