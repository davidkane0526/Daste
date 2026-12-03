$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$pin = 'a80fd3536bc407cac8cce43b5682022282ace983'
$checkout = Join-Path $root 'build/daste-upstream'
function Invoke-Checked([string]$Exe,[string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed: $LASTEXITCODE" }
}
Push-Location $root
try {
    Invoke-Checked git @('submodule','update','--init','--recursive','vendor/Ditto')
    if (Test-Path $checkout) { throw 'Staging checkout exists; remove the worktree explicitly or use a clean clone.' }
    New-Item -ItemType Directory -Force (Join-Path $root 'build') | Out-Null
    Invoke-Checked git @('-C','vendor/Ditto','worktree','add','--detach',$checkout,$pin)
    Invoke-Checked python @('scripts/stage_daste.py',$checkout)
    Push-Location $checkout
    try {
        Invoke-Checked nuget.exe @('restore','CP_Main_10.sln','-NonInteractive')
        Invoke-Checked msbuild.exe @('CP_Main_10.sln','/m','/t:Build','/p:Configuration=Release','/p:Platform=x64')
    } finally { Pop-Location }
    # Keep Windows App SDK dependencies out of the legacy MFC solution.
    $bridgeProject = Join-Path $root 'DK/UI/Renderer/NativeAcrylicBridge/DasteAcrylicBridge.vcxproj'
    $bridgeOut = Join-Path $root 'build/acrylic-bridge'
    New-Item -ItemType Directory -Force $bridgeOut | Out-Null
    Invoke-Checked msbuild.exe @($bridgeProject,'/restore','/t:Build','/p:Configuration=Release','/p:Platform=x64',"/p:OutDir=$bridgeOut/")
    $exe = @(Get-ChildItem $checkout -Recurse -File -Filter Daste.exe | Where-Object { $_.FullName -match 'Release' })
    if ($exe.Count -ne 1) { throw 'Expected one integrated Release Daste executable' }
    $dll = Join-Path $bridgeOut 'DasteAcrylicBridge.dll'
    $bootstrap = Join-Path $bridgeOut 'Microsoft.WindowsAppRuntime.Bootstrap.dll'
    if (-not (Test-Path $bootstrap)) {
        $packageRoot = if ($env:NUGET_PACKAGES) { $env:NUGET_PACKAGES } else { Join-Path $env:USERPROFILE '.nuget/packages' }
        $bootstrapFile = Get-ChildItem (Join-Path $packageRoot 'microsoft.windowsappsdk.foundation') -Recurse -File -Filter 'Microsoft.WindowsAppRuntime.Bootstrap.dll' | Where-Object { $_.FullName -match '[\\/]win-x64[\\/]' } | Sort-Object FullName -Descending | Select-Object -First 1
        if ($bootstrapFile) { $bootstrap = $bootstrapFile.FullName }
    }
    if (-not (Test-Path $dll) -or -not (Test-Path $bootstrap)) { throw 'Acrylic SDK bridge or bootstrap DLL missing' }
    Copy-Item $dll,$bootstrap $exe[0].DirectoryName -Force
} finally { Pop-Location }
