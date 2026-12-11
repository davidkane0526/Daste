param(
 [Parameter(Mandatory=$true)][string]$Producer,
 [Parameter(Mandatory=$true)][string]$CandidateZip,
 [Parameter(Mandatory=$true)][string]$Output
)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or -not $env:RUNNER_TEMP -or -not $env:LOCALAPPDATA){throw 'Hosted disposable CI only'}
$producerPath=(Resolve-Path -LiteralPath $Producer).Path
$candidate=(Resolve-Path -LiteralPath $CandidateZip).Path
$outputPath=[IO.Path]::GetFullPath($Output)
New-Item -ItemType Directory -Force -Path $outputPath | Out-Null
$root=Join-Path $env:RUNNER_TEMP ('daste-binary-parity-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
$profile=Join-Path $env:LOCALAPPDATA 'DasteNative'
if(Test-Path -LiteralPath $profile){throw 'Existing DasteNative profile; refusing binary replay'}
$tag='v0.1.0-alpha.185'
$oldSha='542d34f8cc12b2f030c5ed9ce2017c9205eeca6a'
$zipName='DasteNative-alpha185-win-x64.zip'
$release=Join-Path $root 'published'
New-Item -ItemType Directory -Path $release | Out-Null
$actualTag=(& gh api "repos/$env:GITHUB_REPOSITORY/releases/tags/$tag" --jq '.target_commitish').Trim()
if($LASTEXITCODE -or $actualTag -ne $oldSha){throw "Unexpected release target $actualTag"}
& gh release download $tag -R $env:GITHUB_REPOSITORY --pattern $zipName --pattern "$zipName.sha256" --dir $release
if($LASTEXITCODE){throw 'Cannot download immutable release'}
function Expand-Verified([string]$zip,[string]$sha,[string]$kind){
 $checksum=((Get-Content -LiteralPath "$zip.sha256" -Raw).Trim() -split '\s+')[0]
 $actual=(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
 if($checksum -notmatch '^[a-fA-F0-9]{64}$' -or $actual -ne $checksum.ToLowerInvariant()){throw "$kind zip checksum mismatch"}
 $dir=Join-Path $root $kind
 Expand-Archive -LiteralPath $zip -DestinationPath $dir
 if((Get-Content -LiteralPath (Join-Path $dir 'source-commit.txt') -Raw).Trim() -ne $sha){throw "$kind embedded source mismatch"}
 $exe=Join-Path $dir 'DasteNativeCandidate.exe'
 if(-not(Test-Path -LiteralPath $exe -PathType Leaf)){throw "$kind exe missing"}
 [ordered]@{sha=$sha;zip_sha256=$actual;exe_sha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $outputPath "$kind-package.json") -Encoding utf8
 return $exe
}
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class BinaryReplayWindow {
 private delegate bool Callback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] private static extern bool EnumWindows(Callback cb,IntPtr l);
 [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 public static IntPtr Find(uint pid,string cls,bool visible){
  IntPtr result=IntPtr.Zero;
  EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);if(p!=pid || (visible&&!IsWindowVisible(h)))return true;
   var s=new StringBuilder(256);GetClassName(h,s,256);
   if(s.ToString()==cls){result=h;return false;}return true;},IntPtr.Zero);
  return result;
 }
}
'@
function Invoke-Producer([string]$argument){
 $p=Start-Process -FilePath $producerPath -ArgumentList $argument -PassThru
 if(-not $p.WaitForExit(15000)){Stop-Process -Id $p.Id -Force;throw "Producer timeout $argument"}
 if($p.ExitCode){throw "Producer $argument failed: $($p.ExitCode)"}
}
function Read-Snapshot([string]$db,[string]$file){
 & python (Join-Path $PSScriptRoot 'compare-native-binaries.py') snapshot $db $file
 if($LASTEXITCODE){throw "Snapshot failed: $file"}
}
function Replay([string]$exe,[string]$kind){
 if(Test-Path -LiteralPath $profile){throw 'Profile already exists; refusing replay'}
 $env:DASTE_CI_BINARY_PARITY='1'
 Invoke-Producer '--ci-prepare-binary-profile'
 $db=Join-Path $profile 'History.db'
 if(-not(Test-Path -LiteralPath $db -PathType Leaf)){throw 'Prepared DB missing'}
 $p=$null
 try{
  $p=Start-Process -FilePath $exe -ArgumentList '--fresh' -WorkingDirectory (Split-Path $exe) -PassThru
  $deadline=[DateTime]::UtcNow.AddSeconds(45)
  $panel=[IntPtr]::Zero
  while([DateTime]::UtcNow -lt $deadline){
   if($p.HasExited){throw "$kind exited: $($p.ExitCode)"}
   $panel=[BinaryReplayWindow]::Find([uint32]$p.Id,'DasteEmbeddedHistory',$true)
   if($panel -ne [IntPtr]::Zero){break}
   Start-Sleep -Milliseconds 150
  }
  if($panel -eq [IntPtr]::Zero){throw "$kind actual panel never appeared"}
  Invoke-Producer '--ci-copy-parity'
  Invoke-Producer '--ci-copy-burst'
  Invoke-Producer '--ci-copy-public'
  Read-Snapshot $db (Join-Path $outputPath "$kind-public.json")
  Invoke-Producer '--ci-copy-alternate-icon'
  Read-Snapshot $db (Join-Path $outputPath "$kind-alternate.json")
  Invoke-Producer '--ci-copy-fallback-icon'
  Read-Snapshot $db (Join-Path $outputPath "$kind-fallback.json")
  if($p.HasExited){throw "$kind terminated during replay"}
 }finally{
  if($p -and -not $p.HasExited){
   Stop-Process -Id $p.Id -Force -ErrorAction Stop
   $p.WaitForExit()
  }
  # The helper created this directory exclusively in a fresh hosted account.
  # Move rather than delete; retain failed fixtures for the lifetime of CI.
  Move-Item -LiteralPath $profile -Destination (Join-Path $root "$kind-profile")
 }
}
try{
 $old=Expand-Verified (Join-Path $release $zipName) $oldSha 'old'
 $new=Expand-Verified $candidate $env:GITHUB_SHA 'candidate'
 Replay $old 'old'
 Replay $new 'candidate'
 & python (Join-Path $PSScriptRoot 'compare-native-binaries.py') compare $outputPath
 if($LASTEXITCODE){throw 'Binary comparison failed'}
}catch{
 $_.Exception.Message | Set-Content -LiteralPath (Join-Path $outputPath 'failure.txt') -Encoding utf8
 throw
}
