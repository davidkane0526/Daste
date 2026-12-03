param([Parameter(Mandatory=$true)][string]$Payload,[Parameter(Mandatory=$true)][string]$Output,[Parameter(Mandatory=$true)][int]$Version)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$Payload=(Resolve-Path -LiteralPath $Payload).Path
$Output=(Resolve-Path -LiteralPath $Output).Path
$tag="v0.1.0-alpha.$Version"
$runtime=Join-Path $Payload 'AcrylicRuntime'
foreach($file in @('DasteAcrylicBridge.dll','Microsoft.WindowsAppRuntime.dll')){
    if(-not (Test-Path -LiteralPath (Join-Path $runtime $file) -PathType Leaf)){throw "Portable runtime incomplete: $file"}
}
$staging=Join-Path $root 'build/installed-payload'
if(Test-Path $staging){throw 'Installed staging directory must be clean'}
New-Item -ItemType Directory -Path $staging | Out-Null
Get-ChildItem -LiteralPath $Payload -Force | Where-Object Name -ne 'AcrylicRuntime' | Copy-Item -Destination $staging -Recurse -Force
Set-Content -LiteralPath (Join-Path $staging 'Daste-installed.txt') -Value 'DASTE-INSTALLED 1' -Encoding ascii
$zip=Join-Path $Output "Daste-$tag-installed-update-x64.zip"
Push-Location $staging
try{
    & 7z a -tzip $zip '.\*'
    if($LASTEXITCODE -ne 0){throw 'Installed update archive failed'}
    & 7z t $zip
    if($LASTEXITCODE -ne 0){throw 'Installed update archive verification failed'}
}finally{Pop-Location}
$installer=Join-Path $root 'build/WindowsAppRuntimeInstall-x64.exe'
Invoke-WebRequest -Uri 'https://aka.ms/windowsappsdk/1.8/1.8.260921001/windowsappruntimeinstall-x64.exe' -OutFile $installer
$signature=Get-AuthenticodeSignature -LiteralPath $installer
if($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch '(^|,\s*)O=Microsoft Corporation(,|$)'){throw 'Microsoft runtime installer signature verification failed'}
$compiler=Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Inno Setup 6/ISCC.exe'
if(-not (Test-Path $compiler)){
    & choco install innosetup --version=6.4.3 -y --no-progress
    if($LASTEXITCODE -ne 0){throw 'Inno Setup installation failed'}
}
if(-not (Test-Path $compiler)){throw 'Inno Setup compiler not found'}
& $compiler "/DAppVersion=0.1.0-alpha.$Version" "/DPayload=$staging" "/DRuntimeInstaller=$installer" "/DOutput=$Output" (Join-Path $root 'installer/Daste.iss')
if($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $Output "Daste-$tag-setup-x64.exe"))){throw 'Setup compilation failed'}
