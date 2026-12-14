param([Parameter(Mandatory=$true)][string]$Output,[switch]$Incremental)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
New-Item -ItemType Directory -Force $Output | Out-Null
$Output=(Resolve-Path -LiteralPath $Output).Path
$vswhere=Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Microsoft Visual Studio/Installer/vswhere.exe'
$msbuild=& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if(-not $msbuild){throw 'MSBuild missing'}
$bridge=Join-Path $root 'DK/UI/Renderer/NativeAcrylicBridge/DasteAcrylicBridge.vcxproj'
$obj=Join-Path $root 'build/standalone-acrylic-obj'
New-Item -ItemType Directory -Force $obj | Out-Null
$target=if($Incremental){'/t:Build'}else{'/t:Rebuild'}
& $msbuild $bridge /restore $target /p:Configuration=Release /p:Platform=x64 /p:WindowsAppSDKSelfContained=true "/p:OutDir=$Output/" "/p:IntDir=$obj/"
if($LASTEXITCODE){throw 'Acrylic bridge build failed'}
foreach($required in @('DasteAcrylicBridge.dll','Microsoft.WindowsAppRuntime.dll')){
 if(-not(Test-Path (Join-Path $Output $required) -PathType Leaf)){throw "Missing private runtime $required"}
}
