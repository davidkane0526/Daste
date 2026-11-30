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
} finally { Pop-Location }
