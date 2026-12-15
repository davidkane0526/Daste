[CmdletBinding()]
param(
  [switch]$WithoutAcrylic,[switch]$WithAcrylic,
  [switch]$BuildOnly,[switch]$SkipTests,
  [ValidateSet('Debug','RelWithDebInfo','Release')][string]$Config,
  [ValidateSet('VisualStudio','Ninja')][string]$Generator,
  [ValidateRange(0,256)][int]$Jobs=0,
  [ValidatePattern('^[A-Za-z0-9_]+$')][string]$Target='Daste',
  [string]$TestRegex,
  [switch]$Sccache,[switch]$Pch,[switch]$ProfileCompile,
  [switch]$RefreshDependencies,[switch]$RebuildAcrylic
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
function Invoke-Checked([string]$Exe,[string[]]$Arguments) {
  $timer=[Diagnostics.Stopwatch]::StartNew()
  & $Exe @Arguments
  $code=$LASTEXITCODE
  Write-Host ('{0}: {1:N2}s' -f $Exe,$timer.Elapsed.TotalSeconds)
  if($code -ne 0){throw "$Exe failed: $code"}
}
if($WithoutAcrylic -and $WithAcrylic){throw 'Choose one acrylic option'}
$dev=$BuildOnly -or $SkipTests -or $Target -ne 'Daste' -or [bool]$TestRegex -or ($Config -and $Config -ne 'Release')
$ninjaReady=($env:VSCMD_ARG_TGT_ARCH -eq 'x64' -and (Get-Command ninja -ErrorAction SilentlyContinue) -and (Get-Command cl -ErrorAction SilentlyContinue))
if(!$Generator){
  $Generator=if($Sccache -or ($dev -and $ninjaReady)){'Ninja'}else{'VisualStudio'}
}
if($dev -and $Target -eq 'Daste' -and $Generator -eq 'Ninja' -and !$Sccache -and !$ProfileCompile -and !$PSBoundParameters.ContainsKey('Pch')){$Pch=$true}
if($Sccache -and $Generator -ne 'Ninja'){throw 'sccache requires Ninja in this script'}
if($Sccache -and $Pch){throw 'Benchmark PCH and sccache separately'}
if(!$Config){$Config=if($dev){'Debug'}else{'Release'}}
if($SkipTests -and ($Target -ne 'Daste' -or $TestRegex)){throw 'SkipTests is for the application build only'}
if($TestRegex -and $Target -eq 'Daste'){throw 'Specify the test executable with -Target when using -TestRegex'}
if($Jobs -eq 0){
  # A large MSVC translation unit can consume several GiB. Leave headroom
  # on low-memory and small hosted machines instead of blindly using all cores.
  $Jobs=[Math]::Max(1,[Environment]::ProcessorCount)
  try{
    $ram=[double](Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
    if($ram -gt 0){$Jobs=[Math]::Max(1,[Math]::Min($Jobs,[int][Math]::Floor(($ram/1GB-2)/2)))}
  }catch{$Jobs=[Math]::Min($Jobs,4)}
}
Push-Location $root
try{
  if(!$env:VCPKG_INSTALLATION_ROOT){throw 'Set VCPKG_INSTALLATION_ROOT to your vcpkg installation.'}
  $toolchain=Join-Path $env:VCPKG_INSTALLATION_ROOT 'scripts/buildsystems/vcpkg.cmake'
  $vcpkg=Join-Path $env:VCPKG_INSTALLATION_ROOT 'vcpkg.exe'
  if(!(Test-Path -LiteralPath $toolchain -PathType Leaf)){throw 'Missing vcpkg toolchain'}
  $sqlite=Join-Path $env:VCPKG_INSTALLATION_ROOT 'installed/x64-windows-static'
  if($RefreshDependencies -or !(Test-Path -LiteralPath (Join-Path $sqlite 'include/sqlite3.h')) -or
    !(Test-Path -LiteralPath (Join-Path $sqlite 'lib/sqlite3.lib')) -or
    !(Test-Path -LiteralPath (Join-Path $sqlite 'debug/lib/sqlite3.lib'))){
    Invoke-Checked $vcpkg @('install','sqlite3:x64-windows-static')
  }else{Write-Host 'Reusing installed x64-windows-static SQLite'}
  $mode=if($Target -ne 'Daste'){'tests'}elseif($dev){'dev'}else{'native'}
  $suffix=if($Generator -eq 'Ninja'){'-ninja'}else{''}
  if($Sccache){$suffix+='-cache'}
  if($Pch){$suffix+='-pch'}
  $out=Join-Path $root "build/standalone-$mode$suffix"
  $runtime=''
  # For development, skip rebuilding the unrelated SDK bridge unless asked.
  # The normal verified package still builds and bundles acrylic by default.
  if(!$WithoutAcrylic -and ($WithAcrylic -or !$dev)){
    $runtime=Join-Path $root 'build/standalone-acrylic'
    & (Join-Path $PSScriptRoot 'build-native-acrylic.ps1') -Output $runtime -Incremental:($dev -and !$RebuildAcrylic)
  }
  $argsCmake=@('-S','.','-B',$out)
  if($Generator -eq 'Ninja'){
    if(!(Get-Command ninja -ErrorAction SilentlyContinue) -or !(Get-Command cl -ErrorAction SilentlyContinue)){
      throw 'Run from x64 Visual Studio Developer PowerShell with Ninja on PATH'
    }
    if($env:VSCMD_ARG_TGT_ARCH -ne 'x64'){throw 'Ninja requires an x64 Visual Studio developer environment'}
    $argsCmake+=@('-G','Ninja Multi-Config')
  }else{$argsCmake+=@('-A','x64')}
  $testMatrix=$Target -ne 'Daste'
  $nativeOnly=if($testMatrix){'OFF'}else{'ON'}
  $testing=if($testMatrix -or !$dev){'ON'}else{'OFF'}
  $argsCmake+=@("-DCMAKE_TOOLCHAIN_FILE=$toolchain",'-DVCPKG_TARGET_TRIPLET=x64-windows-static',
    '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>',"-DDASTE_NATIVE_ONLY=$nativeOnly","-DBUILD_TESTING=$testing","-DDASTE_TEST_MATRIX_ONLY=$([int][bool]$testMatrix)",
    "-DDASTE_NATIVE_ACRYLIC_RUNTIME=$runtime","-DDASTE_ENABLE_PCH=$([int][bool]($Pch -and !$testMatrix))",
    "-DDASTE_ENABLE_TEST_PCH=$([int][bool]($Pch -and $testMatrix))", "-DDASTE_MSVC_COMPILE_JOBS=$([Math]::Min($Jobs,2))",
    "-DDASTE_PROFILE_COMPILE=$([int][bool]$ProfileCompile)")
  if($Sccache){
    $cache=(Get-Command sccache -ErrorAction Stop).Source
    $argsCmake+=@("-DCMAKE_C_COMPILER_LAUNCHER=$cache","-DCMAKE_CXX_COMPILER_LAUNCHER=$cache",
      '-DCMAKE_POLICY_DEFAULT_CMP0141=NEW','-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded')
  }
  Write-Host "Build $Target | $Config | $Generator | $Jobs jobs | $out"
  Invoke-Checked cmake $argsCmake
  Invoke-Checked cmake @('--build',$out,'--config',$Config,'--target',$Target,'--parallel',"$Jobs")
  if($TestRegex){Invoke-Checked ctest @('--test-dir',$out,'-C',$Config,'-R',$TestRegex,'--output-on-failure','--no-tests=error')}
  if($Sccache){Invoke-Checked sccache @('--show-stats')}
  if($dev){Write-Host "Development build: $out/$Config (not a verified release)";return}
  Invoke-Checked ctest @('--test-dir',$out,'-C','Release','--output-on-failure','--no-tests=error')
  $package=Join-Path $out 'package'
  if(Test-Path $package){throw "Package already exists; remove the old output explicitly: $package"}
  Invoke-Checked cmake @('--install',$out,'--config','Release','--prefix',$package,'--component','Native')
  Set-Content -LiteralPath (Join-Path $package 'Daste-version.txt') -Value 'DASTE-STANDALONE 200' -Encoding ascii
  $sha=(& git rev-parse HEAD).Trim()
  if($LASTEXITCODE -ne 0){throw 'Source commit unavailable'}
  Set-Content -LiteralPath (Join-Path $package 'source-commit.txt') -Value $sha -Encoding ascii
  $zip=Join-Path $out 'Daste-alpha200-win-x64.zip'
  if(Test-Path $zip){throw "Refusing to overwrite $zip"}
  Compress-Archive -Path (Join-Path $package '*') -DestinationPath $zip
  Get-FileHash -Algorithm SHA256 -LiteralPath $zip | Format-List
  Write-Host "Verified native portable package: $zip"
}finally{Pop-Location}
