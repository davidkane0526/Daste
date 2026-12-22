param([int]$Current,[int]$Target,[int]$ParentId,[UInt64]$HostHandle,[int]$Chinese=0,[switch]$Embedded,[switch]$SelfTest,[switch]$CleanupResolved,[switch]$RecoverPending,[switch]$PackageManifest)
$ErrorActionPreference='Stop'
# A parent running PowerShell 7 can put incompatible modules ahead of
# Windows PowerShell's built-ins. Prefer the current engine's own modules.
if($PSVersionTable.PSEdition -eq 'Desktop'){
 $env:PSModulePath=[IO.Path]::Combine($PSHOME,'Modules')+';'+$env:PSModulePath
}
function ProgressLine([int]$Phase,[long]$Done=0,[long]$Total=0){try{[Console]::WriteLine("P $Phase $Done $Total")}catch{}}
function Parse-Checksum([string]$Text,[string]$Name){
 $lines=@($Text.Trim() -split "\r?\n")
 if($lines.Count -ne 1 -or $lines[0] -notmatch ('^([a-fA-F0-9]{64})  '+[regex]::Escape($Name)+'$')){throw 'Malformed standalone checksum'}
 return $Matches[1].ToLowerInvariant()
}
function Assert-Ordinary([string]$Path){
 if([IO.File]::GetAttributes($Path) -band [IO.FileAttributes]::ReparsePoint){throw "Reparse point refused: $Path"}
}
$root=[IO.Path]::GetFullPath($PSScriptRoot)
$exe=Join-Path $root 'Daste.exe'

$managed=@('Daste.exe','Daste-version.txt','Daste-installed.txt','DasteUpdate.ps1','source-commit.txt','LICENSE.txt','READ-FIRST.md')
$work=$null;$download=$null;$shutdown=$false;$installStarted=$false;$newProcess=$null;$smoke=$null;$installer=$null
$stats=[ordered]@{schema='daste-cleanup/1';removed=0;bytes=0L;retained=0;reasons=@{}}
function Note-Retained([string]$Reason){
 $stats.retained++
 $stats.reasons[$Reason]=1+[int]$stats.reasons[$Reason]
}
function Write-New([string]$Path,[string]$Value){
 $bytes=[Text.Encoding]::UTF8.GetBytes($Value)
 $stream=[IO.File]::Open($Path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
 try{$stream.Write($bytes,0,$bytes.Length);$stream.Flush($true)}finally{$stream.Dispose()}
}
function Write-Result([string]$Name,[string]$Value){
 # Replace a directory entry, never write through an existing link.
 $path=Join-Path $root $Name
 $tmp=$path+'.'+[Guid]::NewGuid().ToString('N')
 try{
  Assert-Ordinary $root
  Write-New $tmp $Value
  if([IO.File]::Exists($path)){Assert-Ordinary $path;[IO.File]::Replace($tmp,$path,[NullString]::Value)}
  else{[IO.File]::Move($tmp,$path)}
 }catch{Write-Verbose "Unable to write $Name"}
}
function FileHash([string]$Path){
 Assert-Ordinary $Path
 $sha=[Security.Cryptography.SHA256]::Create()
 try{
  $stream=[IO.File]::OpenRead($Path)
  try{$hash=[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','')}
  finally{$stream.Dispose()}
 }finally{$sha.Dispose()}
 if($hash -notmatch '^[a-f0-9]{64}$'){throw 'Missing SHA-256'}
 return $hash.ToLowerInvariant()
}
function Read-Small([string]$Path,[long]$Limit=4194304){
 Assert-Ordinary $Path
 if([IO.FileInfo]::new($Path).Length -gt $Limit){throw 'Oversized update record'}
 return [IO.File]::ReadAllText($Path)
}
function Get-PlainTree([string]$Directory){
 Assert-Ordinary $Directory
 foreach($item in @(Get-ChildItem -LiteralPath $Directory -Force)){
  Assert-Ordinary $item.FullName
  $item
  if($item.PSIsContainer){Get-PlainTree $item.FullName}
 }
}
function Test-SafeName([string]$Name){
 if($Name -notmatch '\A[A-Za-z0-9 _.\-/()]+\z' -or $Name -match '^/|(^|/)\.{1,2}(/|$)|//|[ .](/|$)'){return $false}
 foreach($part in $Name.Split('/')){if($part -match '^(?i:CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(?:\.|$)'){return $false}}
 return $true
}
function Test-Runtime([string]$Name){
 # Packaged SDK files only. Never claim a whole directory or arbitrary JSON, certificates, profiles or backups.
 return $Name -match '\AAcrylicRuntime/(?:[^/]+\.(?:dll|pri|winmd)|RestartAgent\.exe|workloads(?:\.[a-z0-9]+)?\.json|WindowsAppRuntime\.png|NpuDetect/NPUDetect\.dll|[a-z0-9-]+/[^/]+\.mui|Microsoft\.UI\.Xaml/Assets/(?:map\.html|NoiseAsset_256X256_PNG\.png))\z'
}
function Test-LegacyManaged([string]$Name){
 if(-not(Test-SafeName $Name)){return $false}
 if($Name -match '^[^/]+\.(exe|dll|manifest|pdb)$'){return $true}
 if($Name -in @('DasteUpdate.ps1','Start-Daste.cmd','Start-Daste-preview.cmd','READ-FIRST.md','LICENSE-Ditto.txt','source-commit.txt','exe-sha256.txt','Daste-native-version.txt','ui/Daste.ui.json','ui/README.md','ui/REMOTE-UPDATE.md')){return $true}
 return (Test-Runtime $Name) -or $Name -match '^(Language|Themes|Addins)/[^/]+\.(xml|dll|png|ico|bmp|txt)$'
}
function Relative([string]$Base,$Item){
 return $Item.FullName.Substring($Base.TrimEnd('\','/').Length+1).Replace('\','/')
}
function ArchiveName([string]$Name){
 if($Name -match '\.exe$'){return $Name+'.rollback'}
 return $Name
}
function Get-ManagedFiles([string]$Root){
 Assert-Ordinary $Root
 foreach($name in $managed){
  $path=Join-Path $Root $name
  [pscustomobject]@{name=$name;hash=(FileHash $path)}
 }
 $runtime=Join-Path $Root 'AcrylicRuntime'
 if(Test-Path -LiteralPath $runtime -PathType Container){
  foreach($item in Get-PlainTree $runtime){
   if($item.PSIsContainer){continue}
   $name=Relative $Root $item
   if(-not(Test-SafeName $name) -or -not(Test-Runtime $name)){throw 'Unexpected file in private SDK; no update attempted'}
   [pscustomobject]@{name=$name;hash=(FileHash $item.FullName)}
  }
 }
}
function FileMap($Files){
 $map=@{}
 foreach($f in $Files){
  if($f.name -isnot [string] -or -not(Test-SafeName $f.name) -or ($f.name -notin $managed -and -not(Test-Runtime $f.name)) -or
     $f.hash -isnot [string] -or $f.hash -notmatch '\A[a-f0-9]{64}\z' -or $map.ContainsKey($f.name) -or $map.Count -ge 10000){throw 'Invalid updater file list'}
  $map[$f.name]=$f.hash
 }
 foreach($name in $managed){if(-not $map.ContainsKey($name)){throw "Missing required file: $name"}}
 return $map
}
function New-Payload([string]$Root,[int]$Version){
 if((Read-Small (Join-Path $Root 'Daste-version.txt') 128).Trim() -ne "DASTE-STANDALONE $Version"){throw 'Payload version mismatch'}
 $files=@(Get-ManagedFiles $Root)
 [void](FileMap $files)
 return ConvertTo-Json -InputObject @{schema='daste-payload/1';version=$Version;files=$files} -Depth 5 -Compress
}
# Packaging calls the same allowlist used at runtime. Manual installers do not emit an update journal.
if($PackageManifest){
 if($SelfTest -or $Embedded -or $RecoverPending -or $CleanupResolved){throw 'Choose one updater operation'}
 New-Payload $root $Target
 return
}
function Enter-UpdateLock([string]$Root){
 $script:mutex=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate')
 try{$script:locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$script:locked=$true}
 if(-not $locked){throw 'Another Daste update is in progress'}
 # Also exclude other Windows sessions. Keep the empty lock file; orphaned handles close on process exit.
 $path=Join-Path $Root '.daste-update.lock'
 if(Test-Path -LiteralPath $path){Assert-Ordinary $path}
 $script:lockFile=[IO.File]::Open($path,[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
 if($lockFile.Length){throw 'Unexpected update lock file'}
}
function Exit-UpdateLock {
 if($lockFile){$lockFile.Dispose()}
 if($locked){$mutex.ReleaseMutex()}
 if($mutex){$mutex.Dispose()}
}
function Enter-SetupGuard {
 $created=$false
 $guard=[Threading.Mutex]::new($false,'Global\DasteStandaloneSetup',[ref]$created)
 if(-not $created){$guard.Dispose();throw 'Installer still running; keep recovery files'}
 return $guard
}
function Assert-NoLiveHost {
 foreach($p in [Diagnostics.Process]::GetProcessesByName('Daste')){
  try{if(-not $p.HasExited -and (!$p.MainModule.FileName -or $p.MainModule.FileName -eq $exe)){throw 'Close Daste before restoring program files'}}finally{$p.Dispose()}
 }
}

function TextHash([string]$Text){
 $alg=[Security.Cryptography.SHA256]::Create()
 try{return [BitConverter]::ToString($alg.ComputeHash([Text.Encoding]::UTF8.GetBytes($Text))).Replace('-','').ToLowerInvariant()}finally{$alg.Dispose()}
}
function New-Journal([string]$Root,[string]$Work,[int]$Current,[int]$Target){
 $files=@(Get-ManagedFiles $Root)
 $old=FileMap $files
 $intent=@{schema='daste-transaction/1';id=[IO.Path]::GetFileName($Work);root=(TextHash $Root.ToUpperInvariant());current=$Current;target=$Target;files=$files}
 [void][IO.Directory]::CreateDirectory($Work)
 Write-New (Join-Path $Work 'transaction.json') (ConvertTo-Json -InputObject $intent -Depth 5 -Compress)
 # Intent precedes backup. Neither the host nor any live bytes are touched before every copy verifies.
 foreach($name in $old.Keys){
  $copy=Join-Path $Work ('backup/'+(ArchiveName $name))
  [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($copy))
  $source=[IO.File]::OpenRead((Join-Path $Root $name))
  try{
   $dest=[IO.File]::Open($copy,[IO.FileMode]::CreateNew)
   try{$source.CopyTo($dest);$dest.Flush($true)}finally{$dest.Dispose()}
  }finally{$source.Dispose()}
  if((FileHash $copy) -ne $old[$name]){throw 'Snapshot verification failed'}
 }
 [IO.File]::Copy((Join-Path $Work 'backup/DasteUpdate.ps1'),(Join-Path $Work 'Recover-DasteUpdate.ps1'))
}
function Resolution([string]$Status,$Allowed){
 return "$Status "+(TextHash ($Allowed['transaction.json']+':'+$Allowed['payload.json']+':'+$Status))
}
function Write-Resolution($Transaction,[string]$Status){
 $path=Join-Path $Transaction.work 'resolved'
 $record=Resolution $Status $Transaction.allowed
 $tmp=$path+'.'+[Guid]::NewGuid().ToString('N')
 Write-New $tmp $record
 [IO.File]::Move($tmp,$path)
}
function Read-Transaction([string]$Root,[string]$Work){
 Assert-Ordinary $Root;Assert-Ordinary $Work
 $id=[IO.Path]::GetFileName($Work)
 if($id -notmatch '\A\.daste-update-[a-f0-9]{32}\z' -or [IO.Path]::GetDirectoryName($Work) -ne $Root){throw 'Invalid update workspace'}
 $path=Join-Path $Work 'transaction.json'
 $intent=ConvertFrom-Json -InputObject (Read-Small $path)
 if($intent.schema -ne 'daste-transaction/1' -or $intent.id -ne $id -or $intent.root -ne (TextHash $Root.ToUpperInvariant()) -or
    $intent.current -lt 186 -or $intent.target -le $intent.current -or $intent.target -gt 9999){throw 'Wrong update identity'}
 $old=FileMap $intent.files
 $allowed=@{'transaction.json'=(FileHash $path);'Recover-DasteUpdate.ps1'=$old['DasteUpdate.ps1']}
 foreach($name in $old.Keys){$allowed['backup/'+(ArchiveName $name)]=$old[$name]}
 $started=Test-Path -LiteralPath (Join-Path $Work 'installing')
 if($started){
  $allowed['installing']=TextHash $allowed['transaction.json']
  if((FileHash (Join-Path $Work 'installing')) -ne $allowed['installing']){throw 'Invalid transaction seal'}
 }
 $next=@{}
 $path=Join-Path $Work 'payload.json'
 if(Test-Path -LiteralPath $path){
  $package=ConvertFrom-Json -InputObject (Read-Small $path)
  if(-not $started -or $package.schema -ne 'daste-payload/1' -or $package.version -ne $intent.target){throw 'Unexpected installer manifest'}
  $next=FileMap $package.files
  foreach($name in $next.Keys){$allowed['replaced/'+(ArchiveName $name)]=$next[$name]}
  $allowed['payload.json']=FileHash $path
 }
 $resolved=Join-Path $Work 'resolved'
 $status=if($started){'pending'}else{'preparation'}
 if(Test-Path -LiteralPath $resolved){
  $record=Read-Small $resolved 256
  $status=$record.Split(' ')[0]
  if(-not $started -or $status -notin @('committed','restored') -or ($status -eq 'committed' -and !$next.Count) -or
     $record -cne (Resolution $status $allowed)){throw 'Invalid resolution'}
  $allowed['resolved']=TextHash $record
 }
 return [pscustomobject]@{work=$Work;old=$old;next=$next;allowed=$allowed;status=$status;current=$intent.current;target=$intent.target}
}
function Assert-LiveFiles([string]$Root,$Map){
 if(!$Map.Count){throw 'Missing installer file inventory'}
 foreach($name in $Map.Keys){
  $path=ManagedPath $Root $name
  if((FileHash $path) -ne $Map[$name]){throw 'Installed file differs from its manifest'}
 }
}
function ManagedPath([string]$Base,[string]$Name){
 # Caller has already validated every name with FileMap or constructed it from fixed archive prefixes.
 Assert-Ordinary $Base
 foreach($part in $Name.Split('/')){
  $Base=[IO.Path]::Combine($Base,$part)
  if(Test-Path -LiteralPath $Base){Assert-Ordinary $Base}
 }
 return $Base
}
function Restore-Managed([string]$Root,[string]$Work){
 $tx=Read-Transaction $Root $Work
 if($tx.status -ne 'pending'){throw 'Not a pending update'}
 $changes=@()
 # Check *all* names and saved bytes before moving anything. If an older installer supplied no
 # manifest, an unexpected live file is a conflict, never permission to remove a directory.
 foreach($name in @(($tx.old.Keys+$tx.next.Keys) | Sort-Object -Unique)){
  $live=ManagedPath $Root $name
  $saved=ManagedPath $Work ('backup/'+(ArchiveName $name))
  $parked=ManagedPath $Work ('replaced/'+(ArchiveName $name))
  $old=[string]$tx.old[$name];$new=[string]$tx.next[$name]
  $actual=''
  if(Test-Path -LiteralPath $live){$actual=FileHash $live}
  if((Test-Path -LiteralPath $saved) -and (FileHash $saved) -ne $old){throw 'Rollback bytes changed'}
  if((Test-Path -LiteralPath $parked) -and (FileHash $parked) -ne $new){throw 'Parked target bytes changed'}
  if($actual -eq $old){continue}
  if($actual -and ($actual -ne $new -or (Test-Path -LiteralPath $parked))){throw 'Conflicting installed bytes; recovery retained'}
  if($old -and -not [IO.File]::Exists($saved)){throw 'Required rollback bytes are missing'}
  $changes+=[pscustomobject]@{name=$name;live=$live;saved=$saved;parked=$parked;actual=$actual;old=$old}
 }
 # Same-volume renames. Interrupted between the two moves? Replay sees the verified parked
 # target and the original still in backup. The updater never recursively removes a live file tree.
 foreach($c in $changes | Sort-Object @{Expression={if($_.name -eq 'Daste-version.txt'){2}elseif($_.name -eq 'Daste.exe'){1}else{0}}}){
  if($c.actual){
   if((FileHash $c.live) -ne $c.actual){throw 'Installed bytes changed during rollback'}
   [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($c.parked))
   [IO.File]::Move($c.live,$c.parked)
  }
  if($c.old){
   if((FileHash $c.saved) -ne $c.old){throw 'Backup changed during rollback'}
   [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($c.live))
   [IO.File]::Move($c.saved,$c.live)
  }
 }
 Assert-LiveFiles $Root $tx.old
 if((Read-Small (Join-Path $Root 'Daste-version.txt') 128).Trim() -ne "DASTE-STANDALONE $($tx.current)"){throw 'Old version was not restored'}
 Write-Resolution $tx 'restored'
}
function Restore-Offline([string]$Root,[string]$Work){
 $guard=Enter-SetupGuard
 try{
  foreach($p in @($installer,$smoke,$newProcess)){if($p -and -not $p.HasExited){throw 'Setup or the new process is still running; close it before offline recovery'}}
  Assert-NoLiveHost
  Restore-Managed $Root $Work
 }finally{$guard.Dispose()}
}

function Get-LegacyPlan([string]$Work){
 $intent=Join-Path $Work 'intent.json'
 $committed=Test-Path -LiteralPath (Join-Path $Work 'committed') -PathType Leaf
 $rolled=Test-Path -LiteralPath (Join-Path $Work 'rolled-back') -PathType Leaf
 if($committed -eq $rolled -or -not(Test-Path -LiteralPath $intent -PathType Leaf)){return}
 $marker=if($committed){'committed'}else{'rolled-back'}
 $value=(Read-Small (Join-Path $Work $marker) 128).Trim()
 if(($committed -and $value -notmatch '^DASTE-NATIVE [0-9]{1,4}$') -or ($rolled -and $value -ne 'restored')){throw 'Wrong legacy marker'}
 $raw=Read-Small $intent
 if(-not $raw.TrimStart().StartsWith('[')){throw 'Wrong legacy journal'}
 $decoded=ConvertFrom-Json -InputObject $raw;$plan=@($decoded)
 if($plan.Count -lt 1 -or $plan.Count -gt 10000){throw 'Invalid legacy plan length'}
 $files=@{'intent.json'=(FileHash $intent)}
 $files[$marker]=FileHash (Join-Path $Work $marker)
 foreach($item in $plan){
  if($item.name -isnot [string] -or -not(Test-LegacyManaged $item.name) -or $item.old -isnot [string] -or $item.old -notmatch '\A(?:[a-f0-9]{64})?\z' -or
     $item.new -isnot [string] -or $item.new -notmatch '\A[a-f0-9]{64}\z' -or $files.ContainsKey('stage/'+$item.name)){throw 'Invalid legacy journal'}
  $files['stage/'+$item.name]=$item.new
  if($item.old){
   if($item.name -eq 'ui/Daste.ui.json'){throw 'Unexpected user UI backup'}
   $files['backup/'+(ArchiveName $item.name)]=$item.old
   if($item.name -eq 'DasteUpdate.ps1'){$files['Recover-DasteUpdate.ps1']=$item.old}
  }
 }
 if(-not $files.ContainsKey('stage/Daste.exe') -or -not $files.ContainsKey('stage/Daste-native-version.txt')){throw 'Incomplete legacy journal'}
 # No evidence for stray archives or checksums: leave the entire workspace for review.
 return $files
}
function Remove-VerifiedTree([string]$Work,$Allowed){
 $dirs=@{};$items=@();$folders=@()
 foreach($file in $Allowed.Keys){
  $parent=$file
  while($parent.Contains('/')){$parent=$parent.Substring(0,$parent.LastIndexOf('/'));$dirs[$parent]=$true}
 }
 foreach($item in Get-PlainTree $Work){
  $relative=Relative $Work $item
  if($item.PSIsContainer){
   if(!$dirs.ContainsKey($relative)){throw 'foreign'}
   $folders+=$item
  }else{
   if(!$Allowed.ContainsKey($relative)){throw 'foreign'}
   if((FileHash $item.FullName) -ne $Allowed[$relative]){throw 'hash-conflict'}
   $items+=$item
  }
 }
 # Never recurse through unchecked entries. A new foreign file makes the final empty-directory
 # removal fail rather than deleting that file. Keep the journal until the copies are gone.
 foreach($item in $items | Sort-Object @{Expression={if($_.Name -in @('transaction.json','intent.json')){3}elseif($_.Name -in @('installing','payload.json','resolved','committed','rolled-back')){2}else{1}}}){
  $path=ManagedPath $Work (Relative $Work $item)
  if((FileHash $path) -ne $Allowed[(Relative $Work $item)]){throw 'hash-conflict'}
  $length=$item.Length
  [IO.File]::Delete($path)
  $stats.bytes+=$length
 }
 foreach($item in $folders | Sort-Object @{Expression={$_.FullName.Length};Descending=$true}){
  [IO.Directory]::Delete($item.FullName,$false)
 }
 [IO.Directory]::Delete($Work,$false)
 $stats.removed++
}
function Remove-ObsoleteRuntime([string]$Root,$Transaction){
 if($Transaction.status -ne 'committed'){return}
 $dirs=@{}
 foreach($name in $Transaction.old.Keys){
  if($Transaction.next.ContainsKey($name) -or -not(Test-Runtime $name)){continue}
  try{
   $live=ManagedPath $Root $name
   $parent=$name
   while($parent.Contains('/')){$parent=$parent.Substring(0,$parent.LastIndexOf('/'));if($parent){$dirs[$parent]=$true}}
   if(-not(Test-Path -LiteralPath $live -PathType Leaf)){continue}
   if((FileHash $live) -ne $Transaction.old[$name]){Note-Retained 'obsolete-hash-conflict';continue}
   $length=[IO.FileInfo]::new($live).Length
   [IO.File]::Delete($live)
   $stats.bytes+=$length
  }catch{
   $reason=$_.Exception.Message
   if($reason -match 'Reparse point'){Note-Retained 'reparse-point'}
   elseif($_.Exception.GetBaseException() -is [IO.IOException] -or $_.Exception.GetBaseException() -is [UnauthorizedAccessException]){Note-Retained 'locked-or-inaccessible'}
   else{Note-Retained 'obsolete-cleanup-error'}
  }
 }
 foreach($relDir in @($dirs.Keys | Sort-Object @{Expression={$_.Length};Descending=$true})){
  try{
   $dirPath=ManagedPath $Root $relDir
   if(-not(Test-Path -LiteralPath $dirPath -PathType Container)){continue}
   Assert-Ordinary $dirPath
   if(@(Get-ChildItem -LiteralPath $dirPath -Force).Count -eq 0){
    [IO.Directory]::Delete($dirPath,$false)
   }else{
    Note-Retained 'obsolete-dir-not-empty'
   }
  }catch{Note-Retained 'obsolete-dir-retained'}
 }
}
function Clear-Resolved([string]$Root){
 # Count remaining workspaces once, even when preflight and completion both scan.
 $stats.retained=0;$stats.reasons=@{}
 Assert-Ordinary $Root
 foreach($dir in @(Get-ChildItem -LiteralPath $Root -Directory -Force -Filter '.daste-update-*')){
  if($dir.Name -notmatch '\A\.daste-update-[a-f0-9]{32}\z'){continue}
  $standalone=$false
  try{
   Assert-Ordinary $dir.FullName
   $standalone=Test-Path -LiteralPath (Join-Path $dir.FullName 'transaction.json')
   if($standalone){
    $tx=Read-Transaction $Root $dir.FullName
    if($tx.status -eq 'pending'){Note-Retained 'pending';$dir.FullName;continue}
    if($tx.status -eq 'preparation'){Assert-LiveFiles $Root $tx.old}
    if($tx.status -eq 'committed'){Remove-ObsoleteRuntime $Root $tx}
    # A failed prune of a resolved, verified transaction is not itself an active install.
    $standalone=$false
    $allowed=$tx.allowed
   }else{
    $allowed=Get-LegacyPlan $dir.FullName
    if(!$allowed){Note-Retained 'unmarked-or-pending';continue}
   }
   Remove-VerifiedTree $dir.FullName $allowed
  }catch{
   $reason=$_.Exception.Message
   if($reason -notin @('foreign','hash-conflict')){
    if($reason -match 'Reparse point'){ $reason='reparse-point' }
    elseif($_.Exception.GetBaseException() -is [IO.IOException] -or $_.Exception.GetBaseException() -is [UnauthorizedAccessException]){$reason='locked-or-inaccessible'}
    else{$reason='invalid-record'}
   }
   Note-Retained $reason
   if($standalone){$dir.FullName}
  }
 }
}
function Clear-Download([string]$Download,[int]$Version){
 # Only paths created for this invocation. Never enumerate a shared TEMP tree looking for old copies.
 if(!$Download){return}
 try{
  Assert-Ordinary $Download
  foreach($suffix in @('.exe','.exe.sha256','.log')){
   $path=Join-Path $Download ("Daste-alpha$Version-setup-x64"+$suffix)
   if(Test-Path -LiteralPath $path){Assert-Ordinary $path;[IO.File]::Delete($path)}
  }
  [IO.Directory]::Delete($Download,$false)
 }catch{Note-Retained 'download-in-use-or-foreign'}
}
function Cleanup-Report {
 Write-Result 'DasteUpdate.last-cleanup.json' (ConvertTo-Json -InputObject $stats -Depth 4 -Compress)
}

function Invoke-UpdateSelfTest {
 function Expect-Rejection([scriptblock]$Test,[string]$Pattern){
  try{& $Test}catch{if($_.Exception.Message -match $Pattern){return};throw}
  throw "Required rejection missing: $Pattern"
 }
 function Fixture-App([string]$Path,[int]$Version){
  [void][IO.Directory]::CreateDirectory((Join-Path $Path 'AcrylicRuntime/en-us'))
  foreach($name in $managed){[IO.File]::WriteAllText((Join-Path $Path $name),"$name-$Version")}
  [IO.File]::WriteAllText((Join-Path $Path 'Daste-installed.txt'),'DASTE-STANDALONE-INSTALLED 1')
  [IO.File]::WriteAllText((Join-Path $Path 'Daste-version.txt'),"DASTE-STANDALONE $Version")
  [IO.File]::WriteAllText((Join-Path $Path 'AcrylicRuntime/fixture.dll'),"runtime-$Version")
  [IO.File]::WriteAllText((Join-Path $Path 'AcrylicRuntime/en-us/sdk.mui'),"lang-$Version")
  if($Version -eq 192){[IO.File]::WriteAllText((Join-Path $Path 'AcrylicRuntime/extra.dll'),'new-only')}
 }
 function Begin-Fixture {
  $dir=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
  New-Journal $root $dir 191 192
  Write-New (Join-Path $dir 'installing') (FileHash (Join-Path $dir 'transaction.json'))
  return $dir
 }
 $h='a'*64;$name='Daste-alpha192-setup-x64.exe'
 if((Parse-Checksum "$h  $name" $name) -ne $h){throw 'Checksum parser failed'}
 Expect-Rejection {Parse-Checksum "$h  Daste.exe" $name} 'checksum'
 Expect-Rejection {Parse-Checksum "$h  $name$([char]10)$h  $name" $name} 'checksum'
 $fixture=Join-Path ([IO.Path]::GetTempPath()) ('native-rollback-test-'+[Guid]::NewGuid().ToString('N'))
 try{
  $root=Join-Path $fixture 'app with spaces'
  Fixture-App $root 191
  $sample=Join-Path $fixture 'hash [fixture].bin'
  [IO.File]::WriteAllBytes($sample,[byte[]](97,98,99))
  if((FileHash $sample) -cne 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad'){throw 'SHA-256 self-test failed'}
  [IO.File]::Delete($sample)
  [void][IO.Directory]::CreateDirectory((Join-Path $root 'ui'))
  [void][IO.Directory]::CreateDirectory((Join-Path $root 'manual-backup'))
  $protected=@('History.db','History.db-wal','Ditto.db','Favorites.json','ui/Daste.ui.json','identity.key','peer.pem','manual-backup/Daste.exe')
  foreach($n in $protected){Write-New (Join-Path $root $n) "preserve $n"}
  Enter-UpdateLock $root
  try{
   Expect-Rejection {[IO.File]::Open((Join-Path $root '.daste-update.lock'),'Open','ReadWrite','None')} '.*'
   $guard=Enter-SetupGuard
   try{Expect-Rejection {Enter-SetupGuard} 'Installer still running'}finally{$guard.Dispose()}
  }finally{Exit-UpdateLock}
  $dl=Join-Path $fixture 'download'
  [void][IO.Directory]::CreateDirectory($dl)
  $stream=[IO.MemoryStream]::new([byte[]]@(1,2,3))
  Expect-Rejection {Copy-Download $stream (Join-Path $dl 'Daste-alpha192-setup-x64.exe') 4 10 2} 'Incomplete download'
  $stream.Position=0
  Expect-Rejection {Copy-Download $stream (Join-Path $dl 'Daste-alpha192-setup-x64.exe.sha256') 0 2 1} 'Update exceeds cap'
  $stream.Dispose()
  Clear-Download $dl 192
  if(Test-Path -LiteralPath $dl){throw 'Partial download retained'}
  foreach($case in @('pre-install','no-manifest','missing-target','installed','mid-restore','conflict','damaged-backup','locked','commit')){
   $dir=Begin-Fixture
   if($case -ne 'pre-install'){
    Fixture-App $root 192
    $payload=New-Payload $root 192
    if($case -eq 'no-manifest'){
     Expect-Rejection {Restore-Managed $root $dir} 'Conflicting installed bytes'
     if((Read-Small (Join-Path $root 'Daste.exe')) -ne 'Daste.exe-192'){throw 'Unidentified install overwritten'}
    }
    Write-New (Join-Path $dir 'payload.json') $payload
   }
   if($case -eq 'installed'){
    Write-New (Join-Path $dir 'resolved') 'committed'
    if(@(Clear-Resolved $root).Count -ne 1 -or !(Test-Path -LiteralPath (Join-Path $dir 'backup/Daste.exe.rollback'))){throw 'Unsealed resolution accepted'}
    [IO.File]::Delete((Join-Path $dir 'resolved'))
   }
   if($case -eq 'missing-target'){[IO.File]::Delete((Join-Path $root 'Daste.exe'))}
   if($case -eq 'mid-restore'){
    [void][IO.Directory]::CreateDirectory((Join-Path $dir 'replaced'))
    [IO.File]::Move((Join-Path $root 'Daste.exe'),(Join-Path $dir 'replaced/Daste.exe.rollback'))
   }
   if($case -in @('conflict','damaged-backup')){
    $path=if($case -eq 'conflict'){Join-Path $root 'Daste-version.txt'}else{Join-Path $dir 'backup/Daste.exe.rollback'}
    $original=Read-Small $path
    [IO.File]::WriteAllText($path,'tampered')
    Expect-Rejection {Restore-Managed $root $dir} 'Conflicting installed bytes|Rollback bytes changed'
    if((Read-Small (Join-Path $root 'AcrylicRuntime/fixture.dll')) -ne 'runtime-192'){throw 'Partial restore despite preflight conflict'}
    [IO.File]::WriteAllText($path,$original)
   }
   if($case -eq 'locked'){
    $held=[IO.File]::Open((Join-Path $root 'Daste.exe'),'Open','ReadWrite','None')
    try{Expect-Rejection {Restore-Managed $root $dir} '.*'}finally{$held.Dispose()}
   }
   if(@(Clear-Resolved $root).Count -ne 1 -or !(Test-Path -LiteralPath $dir)){throw 'Pending update removed'}
   if($case -eq 'commit'){
    $tx=Read-Transaction $root $dir
    Assert-LiveFiles $root $tx.next
    Write-Resolution $tx 'committed'
   }else{
    Restore-Managed $root $dir
    if((Read-Small (Join-Path $root 'Daste.exe')) -ne 'Daste.exe-191' -or (Read-Small (Join-Path $root 'AcrylicRuntime/fixture.dll')) -ne 'runtime-191' -or
       (Test-Path -LiteralPath (Join-Path $root 'AcrylicRuntime/extra.dll'))){throw 'Incomplete verified rollback'}
   }
   [void](Clear-Resolved $root)
   if(Test-Path -LiteralPath $dir){throw "Resolved copy retained: $case"}
   foreach($n in $protected){if((Read-Small (Join-Path $root $n)) -ne "preserve $n"){throw 'User data changed'}}
  }
  $resolved=@();$retained=@()
  foreach($kind in @('committed','rolled-back','pending','foreign','damaged','unmarked','contradictory')){
   $dir=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
   [void][IO.Directory]::CreateDirectory((Join-Path $dir 'backup'))
   [void][IO.Directory]::CreateDirectory((Join-Path $dir 'stage'))
   Write-New (Join-Path $dir 'backup/Daste.exe.rollback') 'old'
   $journal=@(@{name='Daste.exe';old=(TextHash 'old');new=$h},@{name='Daste-native-version.txt';old='';new=$h}) | ConvertTo-Json -Compress
   if($kind -ne 'unmarked'){Write-New (Join-Path $dir 'intent.json') $journal}
   if($kind -notin @('pending','rolled-back')){Write-New (Join-Path $dir 'committed') 'DASTE-NATIVE 158'}
   if($kind -in @('rolled-back','contradictory')){Write-New (Join-Path $dir 'rolled-back') 'restored'}
   if($kind -eq 'foreign'){Write-New (Join-Path $dir 'backup/History.db') 'keep'}
   if($kind -eq 'damaged'){[IO.File]::WriteAllText((Join-Path $dir 'backup/Daste.exe.rollback'),'modified')}
   if($kind -in @('committed','rolled-back')){$resolved+=$dir}else{$retained+=$dir}
  }
  [void](Clear-Resolved $root)
  foreach($d in $resolved){if(Test-Path -LiteralPath $d){throw 'Legacy workspace retained'}}
  foreach($d in $retained){if(!(Test-Path -LiteralPath (Join-Path $d 'backup/Daste.exe.rollback'))){throw 'Unresolved or foreign workspace removed'}}
  if(!$stats.reasons['hash-conflict'] -or !$stats.reasons['foreign'] -or $stats.bytes -le 0 -or $stats.removed -ne 11){throw 'Cleanup evidence missing'}
  Cleanup-Report;Cleanup-Report
  if((ConvertFrom-Json -InputObject (Read-Small (Join-Path $root 'DasteUpdate.last-cleanup.json'))).removed -ne 11){throw 'Missing persisted diagnostics'}
  $self=[Diagnostics.Process]::GetCurrentProcess()
  Wait-Healthy $self 192 {param($ownerId,$v) $ownerId -eq $PID -and $v -eq 192} 1000 1
  Expect-Rejection {Wait-Healthy $self 192 {$false} 1 1} 'No confirmed history frame'
  Expect-Rejection {Wait-Healthy ([pscustomobject]@{HasExited=$true}) 192 {$true} 1 1} 'exited before startup'
  # No-runtime migration & rollback self-tests (v191 -> v204, v204 -> v205)
  function Fixture-NoRuntimeApp([string]$Path,[int]$Version){
   [void][IO.Directory]::CreateDirectory($Path)
   foreach($name in $managed){[IO.File]::WriteAllText((Join-Path $Path $name),"$name-$Version")}
   [IO.File]::WriteAllText((Join-Path $Path 'Daste-installed.txt'),'DASTE-STANDALONE-INSTALLED 1')
   [IO.File]::WriteAllText((Join-Path $Path 'Daste-version.txt'),"DASTE-STANDALONE $Version")
  }
  # 1) Legacy (with AcrylicRuntime) -> New (no AcrylicRuntime), clean commit deletes verified SDK files
  $stage204=Join-Path $fixture 'stage-204'
  Fixture-NoRuntimeApp $stage204 204
  $payload204=New-Payload $stage204 204
  $migRoot=Join-Path $fixture 'migrate-clean'
  Fixture-App $migRoot 191
  $migDir=Join-Path $migRoot ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
  New-Journal $migRoot $migDir 191 204
  Write-New (Join-Path $migDir 'installing') (FileHash (Join-Path $migDir 'transaction.json'))
  Fixture-NoRuntimeApp $migRoot 204
  Write-New (Join-Path $migDir 'payload.json') $payload204
  $txMig=Read-Transaction $migRoot $migDir
  Assert-LiveFiles $migRoot $txMig.next
  Write-Resolution $txMig 'committed'
  [void](Clear-Resolved $migRoot)
  if(Test-Path -LiteralPath (Join-Path $migRoot 'AcrylicRuntime')){throw 'Clean migration did not remove empty AcrylicRuntime'}
  if((Read-Small (Join-Path $migRoot 'Daste.exe')) -ne 'Daste.exe-204'){throw 'Migrated binary mismatch'}
  # 2) Legacy -> New with foreign/user file inside AcrylicRuntime: delete verified SDK files, preserve foreign file
  $forRoot=Join-Path $fixture 'migrate-foreign'
  Fixture-App $forRoot 191
  $forDir=Join-Path $forRoot ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
  New-Journal $forRoot $forDir 191 204
  Write-New (Join-Path $forDir 'installing') (FileHash (Join-Path $forDir 'transaction.json'))
  [IO.File]::WriteAllText((Join-Path $forRoot 'AcrylicRuntime/user-note.txt'),'keep-user-file')
  Fixture-NoRuntimeApp $forRoot 204
  Write-New (Join-Path $forDir 'payload.json') $payload204
  $txFor=Read-Transaction $forRoot $forDir
  Write-Resolution $txFor 'committed'
  [void](Clear-Resolved $forRoot)
  if(Test-Path -LiteralPath (Join-Path $forRoot 'AcrylicRuntime/fixture.dll')){throw 'Old verified SDK DLL was not removed'}
  if((Read-Small (Join-Path $forRoot 'AcrylicRuntime/user-note.txt')) -ne 'keep-user-file'){throw 'Foreign file inside AcrylicRuntime was removed'}
  # 3) Legacy -> New rollback: Restore-Managed restores both Daste.exe and old AcrylicRuntime/*
  $rbRoot=Join-Path $fixture 'migrate-rollback'
  Fixture-App $rbRoot 191
  $rbDir=Join-Path $rbRoot ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
  New-Journal $rbRoot $rbDir 191 204
  Write-New (Join-Path $rbDir 'installing') (FileHash (Join-Path $rbDir 'transaction.json'))
  Fixture-NoRuntimeApp $rbRoot 204
  Write-New (Join-Path $rbDir 'payload.json') $payload204
  [IO.File]::Delete((Join-Path $rbRoot 'AcrylicRuntime/fixture.dll'))
  Restore-Managed $rbRoot $rbDir
  if((Read-Small (Join-Path $rbRoot 'AcrylicRuntime/fixture.dll')) -ne 'runtime-191' -or (Read-Small (Join-Path $rbRoot 'Daste.exe')) -ne 'Daste.exe-191'){throw 'Migration rollback failed'}
  [void](Clear-Resolved $rbRoot)
  # 4) New (no AcrylicRuntime) -> New (no AcrylicRuntime) commit & rollback
  $nRoot=Join-Path $fixture 'new-to-new'
  Fixture-NoRuntimeApp $nRoot 204
  $nDir=Join-Path $nRoot ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
  New-Journal $nRoot $nDir 204 205
  Write-New (Join-Path $nDir 'installing') (FileHash (Join-Path $nDir 'transaction.json'))
  Fixture-NoRuntimeApp $nRoot 205
  Write-New (Join-Path $nDir 'payload.json') (New-Payload $nRoot 205)
  $txNew=Read-Transaction $nRoot $nDir
  Write-Resolution $txNew 'committed'
  [void](Clear-Resolved $nRoot)
  if((Read-Small (Join-Path $nRoot 'Daste.exe')) -ne 'Daste.exe-205' -or (Test-Path -LiteralPath (Join-Path $nRoot 'AcrylicRuntime'))){throw 'New-to-new update failed'}
  Write-Host 'PASS Daste offline updater: 9 transaction cases, 7 legacy states, 4 no-runtime migration/rollback cases, protected data, lock, partial download, health and cleanup evidence'
 }finally{
  # Only the generated self-test sandbox, never a live transaction or user folder.
  if([IO.Directory]::Exists($fixture)){[IO.Directory]::Delete($fixture,$true)}
 }
}

function Copy-Download($Body,[string]$Path,[long]$Total,[long]$Limit,[int]$Phase){
 if($Total -lt 0 -or $Total -gt $Limit){throw 'Invalid update size'}
 $output=[IO.File]::Open($Path,[IO.FileMode]::CreateNew)
 try{
  $buffer=New-Object byte[] 65536
  $timer=[Diagnostics.Stopwatch]::StartNew()
  [long]$done=0;$last=0
  while($true){
   $read=$Body.ReadAsync($buffer,0,$buffer.Length)
   if(!$read.Wait(30000) -or $timer.Elapsed.TotalMinutes -gt 10){throw 'Update download timed out'}
   $n=$read.GetAwaiter().GetResult()
   if(!$n){break}
   $done+=$n
   if($done -gt $Limit){throw 'Update exceeds cap'}
   $output.Write($buffer,0,$n)
   if($done-$last -ge 1048576){ProgressLine $Phase $done $Total;$last=$done}
  }
  if(!$done -or ($Total -and $done -ne $Total)){throw 'Incomplete download'}
 }finally{$output.Dispose()}
}
function Download-Asset($Http,[string]$Url,[string]$Path,[long]$Limit,[int]$Phase){
 $response=$Http.GetAsync($Url,[Net.Http.HttpCompletionOption]::ResponseHeadersRead).GetAwaiter().GetResult()
 try{
  $response.EnsureSuccessStatusCode() | Out-Null
  $body=$response.Content.ReadAsStreamAsync().GetAwaiter().GetResult()
  try{Copy-Download $body $Path ([long]$response.Content.Headers.ContentLength) $Limit $Phase}finally{$body.Dispose()}
 }finally{$response.Dispose()}
}
function Wait-Healthy($Process,[int]$Version,[scriptblock]$Probe,[int]$TimeoutMs=45000,[int]$GraceMs=2500){
 $watch=[Diagnostics.Stopwatch]::StartNew()
 do{
  if($Process.HasExited){throw 'Updated application exited before startup was confirmed'}
  if(& $Probe $Process.Id $Version){
   if($Process.WaitForExit($GraceMs)){throw 'Updated application exited after its first frame'}
   return
  }
  Start-Sleep -Milliseconds 200
 }while($watch.ElapsedMilliseconds -lt $TimeoutMs)
 throw 'No confirmed history frame; close Daste before offline recovery'
}
if($SelfTest){
 if($Embedded -or $CleanupResolved -or $RecoverPending){throw 'Choose one updater operation'}
 Invoke-UpdateSelfTest
 exit 0
}
if(($Embedded -and ($CleanupResolved -or $RecoverPending)) -or ($CleanupResolved -and $RecoverPending)){throw 'Choose one updater operation'}
if($RecoverPending -and [IO.Path]::GetFileName($root) -match '\A\.daste-update-[a-f0-9]{32}\z'){
 Assert-Ordinary $root
 $root=[IO.Path]::GetDirectoryName($root)
 $exe=Join-Path $root 'Daste.exe'
}
$exitCode=0
try{
 Assert-Ordinary $root
 if(!$CleanupResolved -and !$RecoverPending -and !$Embedded){throw 'Missing updater operation'}
 if(!$RecoverPending){
  Assert-Ordinary $exe
  if((Read-Small (Join-Path $root 'Daste-version.txt') 128).Trim() -notmatch '^DASTE-STANDALONE [0-9]{1,4}$'){throw 'Missing standalone identity'}
 }
 Enter-UpdateLock $root
 if($CleanupResolved){[void](Clear-Resolved $root);return}
 if($RecoverPending){
  $pending=@(Clear-Resolved $root)
  if(!$pending.Count){Write-Output 'No pending standalone transaction';return}
  if($pending.Count -ne 1){throw 'Multiple or uncertain update transactions; recovery refused'}
  Restore-Offline $root $pending[0]
  [void](Clear-Resolved $root)
  Write-Output 'Original program files restored and verified. Start Daste normally.'
  return
 }
 if($Current -lt 186 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0 -or -not $HostHandle){throw 'Invalid standalone update request'}
 Assert-Ordinary $root;Assert-Ordinary $exe
 if((Read-Small (Join-Path $root 'Daste-version.txt') 128).Trim() -ne "DASTE-STANDALONE $Current"){throw 'Current version marker mismatch'}
 if(-not(Test-Path -LiteralPath (Join-Path $root 'Daste-installed.txt') -PathType Leaf) -or -not(Test-Path -LiteralPath (Join-Path $root 'unins000.exe') -PathType Leaf)){throw 'Automatic updates require the standalone installer; portable archives update manually'}
 if((Read-Small (Join-Path $root 'Daste-installed.txt') 128).Trim() -ne 'DASTE-STANDALONE-INSTALLED 1'){throw 'Wrong installation identity'}
 foreach($db in @('History.db','Ditto.db','Daste.db')){if(Test-Path -LiteralPath (Join-Path $root $db)){throw 'History directory cannot be updated'}}
 if((Test-Path -LiteralPath (Join-Path $root 'Daste-native-version.txt')) -or (Test-Path -LiteralPath (Join-Path $root 'Ditto.exe'))){throw 'Legacy installation cannot be updated'}
 foreach($name in @('ui','ui/Daste.ui.json','unins000.exe','unins000.dat')){[void](ManagedPath $root $name)}
 $parent=[Diagnostics.Process]::GetProcessById($ParentId)
 if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Wrong parent executable'}
 Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class DasteClose {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
 private delegate bool EnumProc(IntPtr h,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern IntPtr GetProp(IntPtr h,string name);
 public static bool Ready(uint pid,int version){
  bool ready=false;
  EnumWindows(delegate(IntPtr h,IntPtr arg){
   uint owner;
   if(GetWindowThreadProcessId(h,out owner)!=0 && owner==pid &&
      GetProp(h,"Daste.ProgramVersion").ToInt64()==version &&
      GetProp(h,"Daste.RenderRows").ToInt64()>0){ready=true;return false;}
   return true;
  },IntPtr.Zero);
  return ready;
 }
}
'@
 $hwnd=[IntPtr]([Int64]$HostHandle);[uint32]$owner=0
 if(-not [DasteClose]::GetWindowThreadProcessId($hwnd,[ref]$owner) -or $owner -ne $ParentId){throw 'Wrong host window'}
 if(@(Clear-Resolved $root).Count){throw 'Resolve the pending update with -RecoverPending before retrying'}
 $download=Join-Path ([IO.Path]::GetTempPath()) ('DasteUpdate-'+[Guid]::NewGuid().ToString('N'))
 New-Item -ItemType Directory -Path $download | Out-Null
 $name="Daste-alpha$Target-setup-x64.exe"
 $base="https://github.com/davidkane0526/Daste/releases/download/v0.1.0-alpha.$Target"
 $setup=Join-Path $download $name;$sum=Join-Path $download ($name+'.sha256')
 ProgressLine 1
 # ResponseHeadersRead alone does not impose a body timeout. Bound both streams.
 Add-Type -AssemblyName System.Net.Http
 $http=New-Object Net.Http.HttpClient
 $http.Timeout=[TimeSpan]::FromSeconds(30)
 try{
  Download-Asset $http "$base/$name.sha256" $sum 256 1
  $expected=Parse-Checksum (Read-Small $sum 256) $name
  Download-Asset $http "$base/$name" $setup 536870912 2
 }finally{$http.Dispose()}
 ProgressLine 3
 if((FileHash $setup) -ne $expected){throw 'Update checksum mismatch'}
 $id=[Guid]::NewGuid().ToString('N')
 $work=Join-Path $root ('.daste-update-'+$id)
 New-Journal $root $work $Current $Target
 ProgressLine 4
 if($parent.HasExited -or -not [DasteClose]::GetWindowThreadProcessId($hwnd,[ref]$owner) -or $owner -ne $ParentId -or
    -not [DasteClose]::PostMessage($hwnd,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Could not close application'}
 if(-not $parent.WaitForExit(30000)){throw 'Daste did not exit; update cancelled without replacing files'}
 $shutdown=$true
 Assert-NoLiveHost
 $tx=Read-Transaction $root $work
 Assert-LiveFiles $root $tx.old
 Write-New (Join-Path $work 'installing') $tx.allowed['transaction.json']
 $installStarted=$true
 $log=Join-Path $download "Daste-alpha$Target-setup-x64.log"
 $installer=Start-Process -FilePath $setup -ArgumentList @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/SP-',('/DIR="'+$root+'"'),('/LOG="'+$log+'"'),('/DASTEUPDATE='+$id)) -PassThru
 if(-not $installer.WaitForExit(300000)){throw 'Installer timeout; no live installer was killed'}
 if($installer.ExitCode){throw "Installer failed: $($installer.ExitCode)"}
 $tx=Read-Transaction $root $work
 if($tx.status -ne 'pending'){throw 'Unexpected transaction phase after setup'}
 Assert-LiveFiles $root $tx.next
 if((Read-Small (Join-Path $root 'Daste-version.txt') 128).Trim() -ne "DASTE-STANDALONE $Target"){throw 'Installed version mismatch'}
 $smoke=Start-Process -FilePath $exe -WorkingDirectory $root -ArgumentList '--self-test-acrylic' -PassThru
 if(-not $smoke.WaitForExit(90000)){throw 'Updated app smoke timeout; recovery retained'}
 if($smoke.ExitCode){throw "Updated app smoke failed: $($smoke.ExitCode)"}
 $newProcess=Start-Process -FilePath $exe -WorkingDirectory $root -ArgumentList '--fresh' -PassThru
 Wait-Healthy $newProcess $Target {param($ownerId,$version) [DasteClose]::Ready([uint32]$ownerId,$version)}
 Assert-LiveFiles $root $tx.next
 if($newProcess.HasExited){throw 'Updated app exited during final verification'}
 Write-Resolution $tx 'committed'
 $shutdown=$false
 ProgressLine 6
 Write-Result 'DasteUpdate.last-success.txt' ("Verified Alpha $Target; PID "+$newProcess.Id)
 try{[IO.File]::Delete((Join-Path $root 'DasteUpdate.last-error.txt'))}catch{}
}catch{
 $exitCode=1
 $message=$_.Exception.Message
 if($shutdown){
  try{
   if($installStarted){
    Restore-Offline $root $work
    $message+=' Original program files restored and verified.'
   }
   Start-Process -FilePath $exe -WorkingDirectory $root -ArgumentList '--fresh' | Out-Null
  }catch{$message+="; recovery: "+$_.Exception.Message+"; check $work"}
 }
 if($lockFile){Write-Result 'DasteUpdate.last-error.txt' $message}
 if($Embedded){
  try{[Console]::WriteLine('E '+[Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($message)))}catch{}
  ProgressLine 5
 }else{[Console]::Error.WriteLine($message)}
}finally{
 if($lockFile){
  if($work){try{[void](Clear-Resolved $root)}catch{Note-Retained 'cleanup-error'}}
  if($download){Clear-Download $download $Target}
  Cleanup-Report
 }
 Exit-UpdateLock
}
exit $exitCode
