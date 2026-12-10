[CmdletBinding()]
param([switch]$WithoutAcrylic,[switch]$WithAcrylic)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
function Invoke-Checked([string]$Exe,[string[]]$Arguments) {
  & $Exe @Arguments
  if ($LASTEXITCODE -ne 0) { throw "$Exe failed: $LASTEXITCODE" }
}
Push-Location $root
try {
  if (-not $env:VCPKG_INSTALLATION_ROOT) { throw 'Set VCPKG_INSTALLATION_ROOT to your vcpkg installation.' }
  $toolchain = Join-Path $env:VCPKG_INSTALLATION_ROOT 'scripts/buildsystems/vcpkg.cmake'
  Invoke-Checked (Join-Path $env:VCPKG_INSTALLATION_ROOT 'vcpkg.exe') @('install','sqlite3:x64-windows-static')
  $out = Join-Path $root 'build/standalone-native'
  $runtime = ''
  if (-not $WithoutAcrylic) {
    $runtime = Join-Path $root 'build/standalone-acrylic'
    & (Join-Path $PSScriptRoot 'build-native-acrylic.ps1') -Output $runtime
  }
  Invoke-Checked cmake @('-S','.','-B',$out,'-A','x64',"-DCMAKE_TOOLCHAIN_FILE=$toolchain",'-DVCPKG_TARGET_TRIPLET=x64-windows-static','-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded','-DDASTE_NATIVE_ONLY=ON','-DBUILD_TESTING=ON',"-DDASTE_NATIVE_ACRYLIC_RUNTIME=$runtime")
  Invoke-Checked cmake @('--build',$out,'--config','Release','--parallel','4')
  Invoke-Checked ctest @('--test-dir',$out,'-C','Release','--output-on-failure','--no-tests=error')
  $package = Join-Path $out 'package'
  if (Test-Path $package) { throw "Package already exists; remove the old output explicitly: $package" }
  Invoke-Checked cmake @('--install',$out,'--config','Release','--prefix',$package,'--component','Native')
  Set-Content -LiteralPath (Join-Path $package 'DasteNative-version.txt') -Value 'DASTE-STANDALONE 168' -Encoding ascii
  $sha = (& git rev-parse HEAD).Trim()
  if ($LASTEXITCODE -ne 0) { throw 'Source commit unavailable' }
  Set-Content -LiteralPath (Join-Path $package 'source-commit.txt') -Value $sha -Encoding ascii
  $zip = Join-Path $out 'DasteNative-alpha168-win-x64.zip'
  if (Test-Path $zip) { throw "Refusing to overwrite $zip" }
  Compress-Archive -Path (Join-Path $package '*') -DestinationPath $zip
  Get-FileHash -Algorithm SHA256 -LiteralPath $zip | Format-List
  Write-Host "Verified native portable package: $zip"
} finally { Pop-Location }
