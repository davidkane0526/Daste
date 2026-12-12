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
# Build a tiny x64 native runtime probe with the same bootstrap API used by Daste.
$vswhere = Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Microsoft Visual Studio/Installer/vswhere.exe'
$msbuild = & $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild unavailable for runtime probe' }
$probeDir = Join-Path $root 'build/runtime-probe'
New-Item -ItemType Directory -Force $probeDir | Out-Null
& $msbuild (Join-Path $root 'installer/RuntimeProbe.vcxproj') '/t:Build' '/p:Configuration=Release' '/p:Platform=x64' "/p:OutDir=$probeDir/" "/p:IntDir=$probeDir/obj/"
$probe = Join-Path $probeDir 'DasteRuntimeProbe.exe'
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $probe -PathType Leaf)) { throw 'Runtime probe build failed' }
$runtimeHash = (Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash.ToLowerInvariant()
foreach ($kind in @('online','offline')) {
    $defines = @("/DAppVersion=0.1.0-alpha.$Version","/DPayload=$staging","/DRuntimeInstaller=$installer","/DRuntimeHash=$runtimeHash","/DRuntimeProbe=$probe","/DOutput=$Output")
    if ($kind -eq 'offline') { $defines += '/DOfflineSetup=1' }
    & $compiler @defines (Join-Path $root 'installer/DittoReference.iss')
    $name = if ($kind -eq 'offline') { "Daste-$tag-setup-offline-x64.exe" } else { "Daste-$tag-setup-x64.exe" }
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $Output $name))) { throw "$kind setup compilation failed" }
}
