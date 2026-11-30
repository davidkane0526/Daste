$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$pin = 'a80fd3536bc407cac8cce43b5682022282ace983'
function Invoke-Checked([string]$Exe, [string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed: $LASTEXITCODE" }
}
Push-Location $root
try {
    Invoke-Checked git @('submodule','update','--init','--recursive','vendor/Ditto')
    $actual = (& git -C vendor/Ditto rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $actual -ne $pin) { throw 'Unexpected Ditto revision' }
    $dirty = & git -C vendor/Ditto status --porcelain
    if ($LASTEXITCODE -ne 0 -or $dirty) { throw 'Ditto working tree is not clean' }
    Get-Command nuget.exe, msbuild.exe -ErrorAction Stop | Out-Null
    Push-Location vendor/Ditto
    try {
        Invoke-Checked nuget.exe @('restore','CP_Main_10.sln','-NonInteractive')
        Invoke-Checked msbuild.exe @('CP_Main_10.sln','/m','/t:Build','/p:Configuration=Release','/p:Platform=x64')
    } finally { Pop-Location }
} finally { Pop-Location }
