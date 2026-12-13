param([int]$Current,[int]$Target,[int]$ParentId,[UInt64]$HostHandle,[int]$Chinese=0,[switch]$Embedded,[switch]$SelfTest,[switch]$CleanupResolved)
$ErrorActionPreference='Stop'
function ProgressLine([int]$Phase,[long]$Done=0,[long]$Total=0){try{[Console]::WriteLine("P $Phase $Done $Total")}catch{}}
function Parse-Checksum([string]$Text,[string]$Name){
 $lines=@($Text.Trim() -split "\r?\n")
 if($lines.Count -ne 1 -or $lines[0] -notmatch ('^([a-fA-F0-9]{64})  '+[regex]::Escape($Name)+'$')){throw 'Malformed standalone checksum'}
 return $Matches[1].ToLowerInvariant()
}
function Assert-Ordinary([string]$Path){
 $item=Get-Item -LiteralPath $Path -Force
 if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw "Reparse point refused: $Path"}
}
$root=[IO.Path]::GetFullPath($PSScriptRoot)
$exe=Join-Path $root 'Daste.exe'
$work=$null;$shutdown=$false;$backup=$null;$installStarted=$false;$restored=$false
$managed=@('Daste.exe','Daste-version.txt','DasteUpdate.ps1','source-commit.txt','LICENSE.txt','READ-FIRST.md','AcrylicRuntime')
# Old portable updater retained every completed transaction. Only prune
# resolved GUID workspaces with a recognized journal and managed files.
function Get-PlainTree([string]$Directory){
 Assert-Ordinary $Directory
 foreach($item in @(Get-ChildItem -LiteralPath $Directory -Force)){
  Assert-Ordinary $item.FullName
  $item
  if($item.PSIsContainer){Get-PlainTree $item.FullName}
 }
}
function Test-LegacyManaged([string]$Name){
 if($Name -notmatch '^[A-Za-z0-9 _.\-/()]+$' -or $Name -match '(^|/)\.{1,2}(/|$)|//|[ .](/|$)'){return $false}
 foreach($part in $Name.Split('/')){if($part -match '^(?i:CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(?:\.|$)'){return $false}}
 if($Name -match '^[^/]+\.(exe|dll|manifest|pdb)$'){return $true}
 if($Name -in @('DasteUpdate.ps1','Start-Daste.cmd','Start-Daste-preview.cmd','READ-FIRST.md','LICENSE-Ditto.txt','source-commit.txt','exe-sha256.txt','Daste-native-version.txt','ui/Daste.ui.json','ui/README.md','ui/REMOTE-UPDATE.md')){return $true}
 if($Name -match '^AcrylicRuntime/(?:[^/]+/)*[^/]+\.(dll|exe|pri|winmd|manifest|json|xml|png|jpg|jpeg|bmp|ico|txt|md|dat|bin|xaml|xbf|mui|res|config|onnx|msix|cat|lic|license|html|css|js|ttf|otf|wav|map|pem|p7x|appx)$'){return $true}
 return $Name -match '^(Language|Themes|Addins)/[^/]+\.(xml|dll|png|ico|bmp|txt)$'
}
function Clear-ResolvedLegacy([string]$Root){
 Assert-Ordinary $Root
 foreach($dir in @(Get-ChildItem -LiteralPath $Root -Directory -Force -Filter '.daste-update-*')){
  if($dir.Name -notmatch '^\.daste-update-[a-f0-9]{32}$'){continue}
  try{
   Assert-Ordinary $dir.FullName
   $prefix=$dir.FullName.TrimEnd('\')+'\'
   $intent=Join-Path $dir.FullName 'intent.json'
   $committed=Join-Path $dir.FullName 'committed';$rolled=Join-Path $dir.FullName 'rolled-back'
   $hasCommitted=Test-Path -LiteralPath $committed -PathType Leaf;$hasRolled=Test-Path -LiteralPath $rolled -PathType Leaf
   if($hasCommitted -eq $hasRolled -or -not(Test-Path -LiteralPath $intent -PathType Leaf)){continue}
   Assert-Ordinary $intent
   if((Get-Item -LiteralPath $intent).Length -gt 4194304){continue}
   $marker=if($hasCommitted){$committed}else{$rolled}
   Assert-Ordinary $marker
   if((Get-Item -LiteralPath $marker).Length -gt 128){continue}
   $value=[IO.File]::ReadAllText($marker).Trim()
   if(($hasCommitted -and $value -notmatch '^DASTE-NATIVE [0-9]{1,4}$') -or ($hasRolled -and $value -ne 'restored')){continue}
   $raw=[IO.File]::ReadAllText($intent)
   if(-not $raw.TrimStart().StartsWith('[')){continue}
   $decoded=ConvertFrom-Json -InputObject $raw;$plan=@($decoded)
   if($plan.Count -lt 1 -or $plan.Count -gt 10000){continue}
   $names=New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
   $files=New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
   foreach($item in $plan){
    if($item.name -isnot [string] -or -not(Test-LegacyManaged $item.name) -or $item.old -isnot [string] -or $item.old -notmatch '^(?:[a-f0-9]{64})?$' -or $item.new -isnot [string] -or $item.new -notmatch '^[a-f0-9]{64}$' -or -not $names.Add($item.name)){throw 'Invalid legacy journal'}
    [void]$files.Add('stage/'+$item.name)
    if($item.old){$suffix=if($item.name -match '\.exe$'){'.rollback'}else{''};[void]$files.Add('backup/'+$item.name+$suffix)}
   }
   if(-not $names.Contains('Daste.exe') -or -not $names.Contains('Daste-native-version.txt')){continue}
   foreach($item in @(Get-PlainTree $dir.FullName)){
    $relative=$item.FullName.Substring($prefix.Length).Replace('\','/')
    if($item.PSIsContainer){if($relative -notmatch '^(stage|backup)(/|$)'){throw 'Unexpected legacy directory'};continue}
    if($files.Contains($relative) -or $relative -in @('intent.json','committed','rolled-back','Recover-DasteUpdate.ps1','SHA256SUMS.txt') -or $relative -match '^Daste-v0\.1\.0-alpha\.[0-9]{1,4}-(win|installed-update)-x64\.zip$'){continue}
    throw "Unrecognized legacy recovery file: $relative"
   }
   Remove-Item -LiteralPath $dir.FullName -Recurse -Force -ErrorAction Stop
  }catch{Write-Verbose ("Retained "+$dir.Name+": "+$_.Exception.Message)}
 }
}
function Invoke-ResolvedCleanup {
 $mutex=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate');$locked=$false
 try{
  try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
  if($locked){Clear-ResolvedLegacy $root}
 }finally{if($locked){$mutex.ReleaseMutex()};$mutex.Dispose()}
}
function Restore-Managed {
 foreach($name in $managed){
   $to=Join-Path $root $name;$from=Join-Path $backup $name
   if(Test-Path -LiteralPath $to){Assert-Ordinary $to;Remove-Item -LiteralPath $to -Recurse -Force}
   if(Test-Path -LiteralPath $from){Copy-Item -LiteralPath $from -Destination $to -Recurse -Force}
 }
}
if($CleanupResolved){
 try{
  Assert-Ordinary $root
  if(-not(Test-Path -LiteralPath $exe -PathType Leaf) -or -not(Test-Path -LiteralPath (Join-Path $root 'Daste-version.txt') -PathType Leaf)){exit 0}
  Assert-Ordinary $exe;Assert-Ordinary (Join-Path $root 'Daste-version.txt')
  if((Get-Content -LiteralPath (Join-Path $root 'Daste-version.txt') -Raw).Trim() -notmatch '^DASTE-STANDALONE [0-9]{1,4}$'){exit 0}
  Invoke-ResolvedCleanup
 }catch{}
 exit 0
}
if($SelfTest){
 $h='a'*64;$name='Daste-alpha168-setup-x64.exe'
 if((Parse-Checksum "$h  $name" $name) -ne $h){throw 'Checksum parser failed'}
 $bad=$false;try{Parse-Checksum "$h  Daste.exe" $name}catch{$bad=$true};if(-not $bad){throw 'Foreign checksum accepted'}
 $fixture=Join-Path ([IO.Path]::GetTempPath()) ('native-rollback-test-'+[Guid]::NewGuid().ToString('N'))
 try{
  $root=Join-Path $fixture 'app';$backup=Join-Path $fixture 'backup'
  New-Item -ItemType Directory -Path $root,$backup -Force | Out-Null
  Set-Content (Join-Path $backup 'Daste.exe') 'old-executable'
  Set-Content (Join-Path $backup 'Daste-version.txt') 'DASTE-STANDALONE 167'
  New-Item -ItemType Directory -Path (Join-Path $backup 'AcrylicRuntime') | Out-Null
  Set-Content (Join-Path $backup 'AcrylicRuntime/fixture.dll') 'old-runtime'
  Set-Content (Join-Path $root 'Daste.exe') 'failed-update'
  Set-Content (Join-Path $root 'History.db') 'user-data'
  $before=(Get-FileHash (Join-Path $root 'History.db')).Hash
  Restore-Managed
  $journal=@(@{name='Daste.exe';old=('a'*64);new=('b'*64)},@{name='Daste-native-version.txt';old=('a'*64);new=('b'*64)}) | ConvertTo-Json -Compress
  $resolved=@();$retained=@()
  foreach($kind in @('committed','rolled-back','pending','foreign')){
   $dir=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
   New-Item -ItemType Directory -Path (Join-Path $dir 'backup'),(Join-Path $dir 'stage') -Force | Out-Null
   Set-Content -LiteralPath (Join-Path $dir 'intent.json') -Value $journal
   Set-Content -LiteralPath (Join-Path $dir 'backup/Daste.exe.rollback') -Value 'old'
   if($kind -eq 'committed' -or $kind -eq 'foreign'){Set-Content -LiteralPath (Join-Path $dir 'committed') 'DASTE-NATIVE 180'}
   if($kind -eq 'rolled-back'){Set-Content -LiteralPath (Join-Path $dir 'rolled-back') 'restored'}
   if($kind -eq 'foreign'){Set-Content -LiteralPath (Join-Path $dir 'backup/History.db') 'do not delete'}
   if($kind -in @('committed','rolled-back')){$resolved+=$dir}else{$retained+=$dir}
  }
  Clear-ResolvedLegacy $root
  foreach($dir in $resolved){if(Test-Path -LiteralPath $dir){throw 'Resolved workspace retained'}}
  foreach($dir in $retained){if(-not(Test-Path -LiteralPath $dir)){throw 'Unresolved or foreign workspace removed'}}
  if((Get-Content (Join-Path $root 'Daste.exe') -Raw).Trim() -ne 'old-executable' -or
     (Get-Content (Join-Path $root 'AcrylicRuntime/fixture.dll') -Raw).Trim() -ne 'old-runtime' -or
     (Get-FileHash (Join-Path $root 'History.db')).Hash -ne $before){throw 'Rollback preservation failed'}
 }finally{Remove-Item -LiteralPath $fixture -Recurse -Force -ErrorAction SilentlyContinue}
 exit 0
}
try{
 if(-not $Embedded -or $Current -lt 186 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0 -or -not $HostHandle){throw 'Invalid standalone update request'}
 Assert-Ordinary $root;Assert-Ordinary $exe
 if((Get-Content -LiteralPath (Join-Path $root 'Daste-version.txt') -Raw).Trim() -ne "DASTE-STANDALONE $Current"){throw 'Current version marker mismatch'}
 if(-not(Test-Path -LiteralPath (Join-Path $root 'Daste-installed.txt') -PathType Leaf) -or -not(Test-Path -LiteralPath (Join-Path $root 'unins000.exe') -PathType Leaf)){throw 'Automatic updates require the standalone installer; portable archives update manually'}
 if((Get-Content -LiteralPath (Join-Path $root 'Daste-installed.txt') -Raw).Trim() -ne 'DASTE-STANDALONE-INSTALLED 1'){throw 'Wrong installation identity'}
 if(Test-Path (Join-Path $root 'History.db')){throw 'History directory cannot be updated'}
 if((Test-Path (Join-Path $root 'Daste-native-version.txt')) -or (Test-Path (Join-Path $root 'Ditto.exe'))){throw 'Legacy installation cannot be updated'}
 foreach($item in Get-ChildItem -LiteralPath $root -Recurse -Force){if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Installation contains a reparse point'}}
 $parent=[Diagnostics.Process]::GetProcessById($ParentId)
 if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Wrong parent executable'}
 Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class DasteClose {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
}
'@
 $hwnd=[IntPtr]([Int64]$HostHandle);[uint32]$owner=0
 if(-not [DasteClose]::GetWindowThreadProcessId($hwnd,[ref]$owner) -or $owner -ne $ParentId){throw 'Wrong host window'}
 $work=Join-Path ([IO.Path]::GetTempPath()) ('DasteUpdate-'+[Guid]::NewGuid().ToString('N'))
 New-Item -ItemType Directory -Path $work | Out-Null
 $name="Daste-alpha$Target-setup-x64.exe"
 $base="https://github.com/davidkane0526/Daste/releases/download/v0.1.0-alpha.$Target"
 $setup=Join-Path $work $name;$sum=Join-Path $work ($name+'.sha256')
 ProgressLine 1
 Invoke-WebRequest -UseBasicParsing -Uri "$base/$name.sha256" -OutFile $sum -TimeoutSec 30
 if((Get-Item $sum).Length -gt 256){throw 'Oversized checksum'}
 $expected=Parse-Checksum (Get-Content $sum -Raw) $name
 # Streaming bounded download; no execution before full digest verification.
 Add-Type -AssemblyName System.Net.Http
 $http=New-Object Net.Http.HttpClient
 $http.Timeout=[TimeSpan]::FromMinutes(10)
 try{
  $response=$http.GetAsync("$base/$name",[Net.Http.HttpCompletionOption]::ResponseHeadersRead).GetAwaiter().GetResult()
  try{
   $response.EnsureSuccessStatusCode() | Out-Null
   $total=[long]$response.Content.Headers.ContentLength
   if($total -lt 0 -or $total -gt 536870912){throw 'Invalid update size'}
   $input=$response.Content.ReadAsStreamAsync().GetAwaiter().GetResult()
   $output=[IO.File]::Open($setup,[IO.FileMode]::CreateNew)
   try{$buffer=New-Object byte[] 65536;[long]$done=0;$last=0;while(($n=$input.Read($buffer,0,$buffer.Length)) -gt 0){$done+=$n;if($done -gt 536870912){throw 'Update exceeds cap'};$output.Write($buffer,0,$n);if($done-$last -ge 1048576){ProgressLine 2 $done $total;$last=$done}};if($total -and $done -ne $total){throw 'Incomplete download'}}finally{$output.Dispose();$input.Dispose()}
  }finally{$response.Dispose()}
 }finally{$http.Dispose()}
 ProgressLine 3
 if((Get-FileHash -LiteralPath $setup -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Update checksum mismatch'}
 $backup=Join-Path $work 'backup';New-Item -ItemType Directory -Path $backup | Out-Null
 foreach($name in $managed){$from=Join-Path $root $name;if(Test-Path -LiteralPath $from){Copy-Item -LiteralPath $from -Destination (Join-Path $backup $name) -Recurse -Force}}
 ProgressLine 4
 if(-not [DasteClose]::PostMessage($hwnd,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Could not close application'}
 if(-not $parent.WaitForExit(30000)){throw 'Daste did not exit; update cancelled without replacing files'}
 $shutdown=$true
 $installStarted=$true
 $p=Start-Process -FilePath $setup -ArgumentList @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/SP-',('/DIR="'+$root+'"'),('/LOG="'+(Join-Path $work 'setup.log')+'"')) -PassThru
 if(-not $p.WaitForExit(300000)){& taskkill.exe /PID $p.Id /T /F | Out-Null;throw 'Installer timeout'}
 if($p.ExitCode){throw "Installer failed: $($p.ExitCode)"}
 if((Get-Content (Join-Path $root 'Daste-version.txt') -Raw).Trim() -ne "DASTE-STANDALONE $Target"){throw 'Installed version mismatch'}
 $smoke=Start-Process -FilePath $exe -ArgumentList '--self-test-acrylic' -PassThru
 if(-not $smoke.WaitForExit(90000)){Stop-Process -Id $smoke.Id -Force;throw 'Updated app smoke timeout'}
 if($smoke.ExitCode){throw "Updated app smoke failed: $($smoke.ExitCode)"}
 Start-Process -FilePath $exe -ArgumentList '--fresh' | Out-Null
 ProgressLine 6
 Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
 try{Invoke-ResolvedCleanup}catch{}
 Remove-Item -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Force -ErrorAction SilentlyContinue
 exit 0
}catch{
 $message=$_.Exception.Message
 if($shutdown){
  try{if($installStarted){Restore-Managed;$restored=$true};Start-Process -FilePath $exe -ArgumentList '--fresh' | Out-Null}catch{$message+="; recovery failed: "+$_.Exception.Message}
 }
 if($work){
  if(!$installStarted -or $restored){
   Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
   if(Test-Path -LiteralPath $work){$message+="; temporary files could not be removed: $work"}
  }else{$message+="; unresolved recovery files: $work"}
 }
 try{Set-Content -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Value $message -Encoding UTF8}catch{}
 Write-Output ('E '+[Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($message)))
 ProgressLine 5
 exit 1
}
