param([Parameter(Mandatory=$true)][string]$NativeReference,[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or -not $env:RUNNER_TEMP){throw 'Disposable CI only'}
$root=Split-Path -Parent $PSScriptRoot
if((& git -C (Join-Path $root 'vendor/Ditto') rev-parse HEAD).Trim() -ne 'a80fd3536bc407cac8cce43b5682022282ace983'){throw 'Unexpected upstream revision'}
$producer=@(Get-ChildItem -LiteralPath $NativeReference -Recurse -File -Filter windows_clipboard_data_object_test.exe)
$reference=@(Get-ChildItem -LiteralPath $NativeReference -Recurse -File -Filter native-parity.tsv)
$upstream=@(Get-ChildItem -LiteralPath (Join-Path $root 'vendor/Ditto') -Recurse -File -Filter Ditto.exe | Where-Object {$_.FullName -match 'Release'})
if($producer.Count -ne 1 -or $reference.Count -ne 1 -or $upstream.Count -ne 1){throw 'Missing or ambiguous reference files'}
$dir=Join-Path $env:RUNNER_TEMP ('ditto-parity-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $dir | Out-Null
$proc=$null
$phase="prepare-reference"
try{
 Copy-Item (Join-Path $upstream[0].DirectoryName '*') -Destination $dir -Recurse
 if(Get-ChildItem -LiteralPath $dir -Filter '*.db'){throw 'Unexpected existing DB in reference distribution'}
 New-Item -ItemType File -Path (Join-Path $dir 'portable') | Out-Null
 $db=Join-Path $dir 'Ditto.db'
 # Ditto CheckDBExists intentionally refuses to create a missing database
 # on explicit non-C: drive paths (including the GitHub Actions D: drive).
 # A portable relative DBPath3 resolves under the isolated working directory,
 # matching upstream GetDefaultDBName and the existing legacy smoke fixture.
 @('[Ditto]','DBPath3=Ditto.db','ConnectedToClipboard=1','EnsureConnected2=0','DisableRecieve=1','AllowFriends=0','CheckForUpdates=0','ShowStartupMessage=0','CheckForMaxEntries=0','CheckForExpiredEntries=0','CopyAppInclude=*','CopyAppExclude=','SupportAllTypes=1','SaveClipDelay=0','ProcessDrawClipboardDelay=50') | Set-Content -LiteralPath (Join-Path $dir 'Ditto.Settings') -Encoding Unicode
 $phase='initialize-reference-database'
 $proc=Start-Process -FilePath (Join-Path $dir 'Ditto.exe') -WorkingDirectory $dir -PassThru
 $deadline=[DateTime]::UtcNow.AddSeconds(30)
 while(-not(Test-Path -LiteralPath $db) -and [DateTime]::UtcNow -lt $deadline){if($proc.HasExited){throw "Ditto exited: $($proc.ExitCode)"};Start-Sleep -Milliseconds 250}
 if(-not(Test-Path -LiteralPath $db)){throw 'Reference database did not initialize'}
 Write-Host "Reference database initialized: $db"
 $phase='produce-clipboard-fixture'
 Start-Sleep -Seconds 2
 $p=Start-Process -FilePath $producer[0].FullName -ArgumentList '--ci-copy-parity' -Wait -PassThru
 if($p.ExitCode){throw "Reference producer failed: $($p.ExitCode)"}
 $phase='produce-rapid-clipboard-fixture'
 $p=Start-Process -FilePath $producer[0].FullName -ArgumentList '--ci-copy-burst' -Wait -PassThru
 if($p.ExitCode){throw "Burst producer failed: $($p.ExitCode)"}
 $phase='compare-captured-bytes'
 & python (Join-Path $PSScriptRoot 'compare-ditto-parity.py') $db $reference[0].FullName $Output
 if($LASTEXITCODE){throw 'Actual Ditto/native format byte comparison failed'}
 $phase='paste-to-actual-target'
 $id=(& python -c "import sqlite3,sys; from pathlib import Path; c=sqlite3.connect(Path(sys.argv[1]).resolve().as_uri()+'?mode=ro',uri=True); print(c.execute('SELECT lID FROM Main WHERE mText=?',('Daste burst 03',)).fetchone()[0])" $db).Trim()
 if($LASTEXITCODE -or $id -notmatch '^[0-9]+
 }catch{
 $failure=$_
 Write-Warning "Reference parity failed during $phase : $failure"
 if(-not(Test-Path -LiteralPath $Output)){
  $target=[IO.Path]::GetFullPath($Output)
  New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
  $evidence=[ordered]@{passed=$false;phase=$phase;error=$failure.Exception.Message;database_exists=(Test-Path -LiteralPath (Join-Path $dir 'Ditto.db'));files=@(Get-ChildItem -LiteralPath $dir -File -Filter '*.db' | Select-Object -ExpandProperty Name)}
  $evidence | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $target -Encoding utf8
 }
 throw
}finally{
 if($proc -and -not $proc.HasExited){Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue;$proc.WaitForExit()}
 Remove-Item -LiteralPath $dir -Recurse -Force -ErrorAction SilentlyContinue
}
){throw 'Upstream target clip ID unavailable'}
 $evidenceDir=Split-Path ([IO.Path]::GetFullPath($Output))
 $env:DASTE_CI_PASTE_EXPECTED='Daste burst 03'
 $env:DASTE_CI_PASTE_READY=Join-Path $evidenceDir 'ditto-paste-ready.txt'
 $env:DASTE_CI_PASTE_RESULT=Join-Path $evidenceDir 'ditto-paste.txt'
 $env:DASTE_CI_PASTE_HOTKEY='0'
 $target=Start-Process -FilePath $producer[0].FullName -ArgumentList '--ci-paste-target' -PassThru
 try{
  $deadline=[DateTime]::UtcNow.AddSeconds(10)
  while(-not(Test-Path -LiteralPath $env:DASTE_CI_PASTE_READY) -and [DateTime]::UtcNow -lt $deadline){
   if($target.HasExited){throw "Paste target exited: $($target.ExitCode)"}
   Start-Sleep -Milliseconds 100
  }
  if(-not(Test-Path -LiteralPath $env:DASTE_CI_PASTE_READY)){throw 'Paste target not ready'}
  $paste=Start-Process -FilePath (Join-Path $dir 'Ditto.exe') -ArgumentList "/paste:$id" -WorkingDirectory $dir -PassThru
  if(-not $paste.WaitForExit(8000)){Stop-Process -Id $paste.Id -Force;throw 'Ditto paste command timed out'}
  if(-not $target.WaitForExit(15000)){throw 'Actual target paste timed out'}
  if($target.ExitCode -ne 0 -or (Get-Content -LiteralPath $env:DASTE_CI_PASTE_RESULT -Raw) -ne $env:DASTE_CI_PASTE_EXPECTED){throw 'Ditto actual target paste mismatch'}
 }finally{if(-not $target.HasExited){Stop-Process -Id $target.Id -Force;$target.WaitForExit()}}
 $evidence=Get-Content -LiteralPath $Output -Raw | ConvertFrom-Json -AsHashtable
 $evidence['actual_target_paste']=[ordered]@{expected=$env:DASTE_CI_PASTE_EXPECTED;actual=(Get-Content -LiteralPath $env:DASTE_CI_PASTE_RESULT -Raw);passed=$true}
 $evidence | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $Output -Encoding utf8
 }catch{
 $failure=$_
 Write-Warning "Reference parity failed during $phase : $failure"
 if(-not(Test-Path -LiteralPath $Output)){
  $target=[IO.Path]::GetFullPath($Output)
  New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
  $evidence=[ordered]@{passed=$false;phase=$phase;error=$failure.Exception.Message;database_exists=(Test-Path -LiteralPath (Join-Path $dir 'Ditto.db'));files=@(Get-ChildItem -LiteralPath $dir -File -Filter '*.db' | Select-Object -ExpandProperty Name)}
  $evidence | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $target -Encoding utf8
 }
 throw
}finally{
 if($proc -and -not $proc.HasExited){Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue;$proc.WaitForExit()}
 Remove-Item -LiteralPath $dir -Recurse -Force -ErrorAction SilentlyContinue
}
