param([Parameter(Mandatory=$true)][string]$Payload,[Parameter(Mandatory=$true)][string]$Output,[switch]$Verify)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$Payload=(Resolve-Path -LiteralPath $Payload).Path
New-Item -ItemType Directory -Force $Output | Out-Null
$Output=(Resolve-Path -LiteralPath $Output).Path
$marker=(Get-Content (Join-Path $Payload 'DasteNative-version.txt') -Raw).Trim()
if($marker -ne 'DASTE-STANDALONE 167'){throw 'Wrong native package version'}
$source=(Get-Content (Join-Path $Payload 'source-commit.txt') -Raw).Trim()
if($source -ne (& git -C $root rev-parse HEAD).Trim()){throw 'Native package source mismatch'}
$exe=Join-Path $Payload 'DasteNativeCandidate.exe'
& python (Join-Path $root 'scripts/verify_native_pe_imports.py') $exe
if($LASTEXITCODE){throw 'Independent PE check failed'}
$compiler=Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Inno Setup 6/ISCC.exe'
if(-not (Test-Path $compiler)){throw 'Install Inno Setup 6 before packaging'}
$setup=Join-Path $Output 'DasteNative-alpha167-setup-x64.exe'
if(Test-Path $setup){throw 'Refusing to overwrite installer'}
& $compiler "/DPayload=$Payload" "/DOutput=$Output" '/DNativeVersion=167' (Join-Path $root 'installer/DasteNative.iss')
if($LASTEXITCODE -or -not (Test-Path $setup)){throw 'Native setup failed'}
if($Verify){
  if($env:GITHUB_ACTIONS -ne 'true'){throw 'Installer smoke is restricted to disposable CI'}
  $dir=Join-Path $env:RUNNER_TEMP ('daste-native-install-'+[Guid]::NewGuid().ToString('N'))
  function Run-Setup([string]$Path,[string[]]$Args){$p=Start-Process -FilePath $Path -ArgumentList $Args -PassThru -Wait;if($p.ExitCode){throw "Setup failed: $($p.ExitCode)"}}
  $args=@('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART',('/DIR="'+$dir+'"'),'/TASKS=')
  Run-Setup $setup $args
  $installed=Join-Path $dir 'DasteNativeCandidate.exe'
  if((Get-FileHash $installed).Hash -ne (Get-FileHash $exe).Hash){throw 'Installed bytes differ'}
  $smoke=Start-Process -FilePath $installed -ArgumentList '--self-test' -Wait -PassThru
  if($smoke.ExitCode){throw "Installed app smoke failed: $($smoke.ExitCode)"}
  $ui=Join-Path $dir 'ui/Daste.ui.json'
  Add-Content -LiteralPath $ui -Value ' '
  $uiHash=(Get-FileHash $ui).Hash
  Run-Setup $setup $args
  if((Get-FileHash $ui).Hash -ne $uiHash){throw 'Reinstall overwrote user UI preferences'}
  $uninstall=Join-Path $dir 'unins000.exe'
  Run-Setup $uninstall @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART')
  if((Test-Path $installed) -or -not (Test-Path $ui) -or (Get-FileHash $ui).Hash -ne $uiHash){throw 'Uninstall preservation test failed'}
}
$hash=(Get-FileHash $setup -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  DasteNative-alpha167-setup-x64.exe" | Set-Content "$setup.sha256" -Encoding ascii
