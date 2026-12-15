[CmdletBinding()]
param(
 [ValidateRange(1,10)][int]$Repeats=3,
 [ValidateRange(1,64)][int]$Jobs=4,
 [ValidateSet('Debug','RelWithDebInfo','Release')][string]$Config='Release',
 [string]$Output,
 [switch]$IncludeSccache,
 [switch]$IncludeTestMatrix,
 [switch]$MeasureIncremental
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
if(!$env:VCPKG_INSTALLATION_ROOT){throw 'Set VCPKG_INSTALLATION_ROOT'}
if($env:VSCMD_ARG_TGT_ARCH -ne 'x64' -or !(Get-Command cl -ErrorAction SilentlyContinue) -or !(Get-Command ninja -ErrorAction SilentlyContinue)){throw 'Use x64 Visual Studio Developer PowerShell with Ninja'}
if(!$Output){$Output=Join-Path $root ('build/benchmark-'+[Guid]::NewGuid().ToString('N'))}
if(Test-Path $Output){throw 'Use a fresh benchmark directory'}
$null=New-Item -ItemType Directory -Path $Output
$Output=(Resolve-Path -LiteralPath $Output).Path
$toolchain=Join-Path $env:VCPKG_INSTALLATION_ROOT 'scripts/buildsystems/vcpkg.cmake'
$src=(& git -C $root rev-parse HEAD).Trim();if($LASTEXITCODE){throw 'Source SHA unavailable'}
$dirty=@(& git -C $root status --porcelain --untracked-files=no);if($LASTEXITCODE -or $dirty.Count){throw 'Benchmark requires clean tracked sources'}
$cache=$null
if($IncludeSccache){$cache=(Get-Command sccache -ErrorAction Stop).Source}
$rows=[Collections.Generic.List[object]]::new()
function Measure-Stage([string]$Variant,[int]$Trial,[string]$Stage,[string]$Exe,[string[]]$Arguments){
 $watch=[Diagnostics.Stopwatch]::StartNew()
 & $Exe @Arguments
 $code=$LASTEXITCODE
 $watch.Stop()
 $rows.Add([pscustomobject]@{source=$src;variant=$Variant;trial=$Trial;stage=$Stage;seconds=[Math]::Round($watch.Elapsed.TotalSeconds,3);exit_code=$code;config=$Config;jobs=$Jobs})
 $rows | Export-Csv -LiteralPath (Join-Path $Output 'timings.csv') -NoTypeInformation
 Write-Host "$Variant / $Trial / $Stage : $($watch.Elapsed.TotalSeconds) s"
 if($code){throw "$Exe failed: $code"}
}
$variants=@(
 @{name='vs';generator=@('-A','x64');pch=$false;cache=$false},
 @{name='ninja';generator=@('-G','Ninja Multi-Config');pch=$false;cache=$false},
 @{name='ninja-pch';generator=@('-G','Ninja Multi-Config');pch=$true;cache=$false}
)
if($IncludeSccache){$variants+=@{name='ninja-sccache';generator=@('-G','Ninja Multi-Config');pch=$false;cache=$true}}
for($trial=1;$trial -le $Repeats;$trial++){
 foreach($variant in $variants){
  $name=$variant.name
  $dir=Join-Path $Output "$name-$trial"
  $arguments=@('-S',$root,'-B',$dir)+$variant.generator+@("-DCMAKE_TOOLCHAIN_FILE=$toolchain",'-DVCPKG_TARGET_TRIPLET=x64-windows-static','-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>','-DDASTE_NATIVE_ONLY=ON','-DBUILD_TESTING=OFF',"-DDASTE_ENABLE_PCH=$([int]$variant.pch)","-DDASTE_MSVC_COMPILE_JOBS=$([Math]::Min($Jobs,2))")
  if($variant.cache){
   $arguments+=@("-DCMAKE_CXX_COMPILER_LAUNCHER=$cache","-DCMAKE_C_COMPILER_LAUNCHER=$cache",'-DCMAKE_POLICY_DEFAULT_CMP0141=NEW','-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded')
   & $cache --show-stats | Out-File (Join-Path $Output "$name-before-$trial.txt")
  }
  Measure-Stage $name $trial 'configure' cmake $arguments
  $build=@('--build',$dir,'--config',$Config,'--target','Daste','--parallel',"$Jobs")
  Measure-Stage $name $trial 'fresh-tree-build' cmake $build
  Measure-Stage $name $trial 'warm-noop' cmake $build
  if($MeasureIncremental){
   # Invalidate one dependency at a time without changing source bytes.
   # Restore the timestamps even if compilation fails.
   foreach($file in @('DK/UI/Localization.cpp','DK/App/NativePanelMain.cpp','DK/App/EmbeddedHistory/McpSettings.cpp','DK/App/EmbeddedHistory/WindowProc.h','DK/App/EmbeddedPanelApi.h')){
    $item=Get-Item -LiteralPath (Join-Path $root $file)
    $stamp=$item.LastWriteTimeUtc
    try{
     $item.LastWriteTimeUtc=[DateTime]::UtcNow
     Measure-Stage $name $trial ('touch:'+ $file) cmake $build
    }finally{$item.LastWriteTimeUtc=$stamp}
   }
  }
  if($variant.cache){
   # This is a genuine compiler invocation, not an up-to-date no-op.
   Measure-Stage $name $trial 'warm-cache-recompile' cmake ($build+@('--clean-first'))
   & $cache --show-stats | Out-File (Join-Path $Output "$name-after-$trial.txt")
   if($LASTEXITCODE){throw 'sccache statistics failed'}
  }
 }
 if($IncludeTestMatrix){
  foreach($enabled in @($false,$true)){
   $name=if($enabled){'matrix-ninja-pch'}else{'matrix-ninja'}
   $dir=Join-Path $Output "$name-$trial"
   $arguments=@('-S',$root,'-B',$dir,'-G','Ninja Multi-Config',"-DCMAKE_TOOLCHAIN_FILE=$toolchain",'-DVCPKG_TARGET_TRIPLET=x64-windows-static','-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>','-DDASTE_NATIVE_ONLY=OFF','-DDASTE_TEST_MATRIX_ONLY=ON','-DBUILD_TESTING=ON',"-DDASTE_ENABLE_TEST_PCH=$([int]$enabled)")
   Measure-Stage $name $trial 'configure' cmake $arguments
   Measure-Stage $name $trial 'fresh-tree-build' cmake @('--build',$dir,'--config',$Config,'--parallel',"$Jobs")
   Measure-Stage $name $trial 'ctest' ctest @('--test-dir',$dir,'-C',$Config,'--output-on-failure','--no-tests=error')
  }
 }
}
Write-Host "Benchmark results: $Output"
