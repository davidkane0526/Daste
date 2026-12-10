param([int]$Current,[int]$Target,[int]$ParentId,[UInt64]$HostHandle,[int]$Chinese=0,[switch]$Embedded,[switch]$SelfTest)
$ErrorActionPreference='Stop'
function ProgressLine([int]$Phase,[long]$Done=0,[long]$Total=0){try{[Console]::WriteLine("P $Phase $Done $Total")}catch{}}
function Parse-Checksum([string]$Text,[string]$Name){
 $lines=@($Text.Trim() -split "\r?\n")
 if($lines.Count -ne 1 -or $lines[0] -notmatch ('^([a-fA-F0-9]{64})  '+[regex]::Escape($Name)+'$')){throw 'Malformed standalone checksum'}
 return $Matches[1].ToLowerInvariant()
}
function Assert-Ordinary([string]$Path){
 $item=Get-Item -LiteralPath $Path -Force
 if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw "Reparse point refused: $Path"}
}
$root=[IO.Path]::GetFullPath($PSScriptRoot)
$exe=Join-Path $root 'DasteNativeCandidate.exe'
$work=$null;$shutdown=$false;$backup=$null;$installStarted=$false;$restored=$false
$managed=@('DasteNativeCandidate.exe','DasteNative-version.txt','DasteNativeUpdate.ps1','source-commit.txt','LICENSE.txt','READ-FIRST.md','AcrylicRuntime')
function Restore-Managed {
 foreach($name in $managed){
   $to=Join-Path $root $name;$from=Join-Path $backup $name
   if(Test-Path -LiteralPath $to){Assert-Ordinary $to;Remove-Item -LiteralPath $to -Recurse -Force}
   if(Test-Path -LiteralPath $from){Copy-Item -LiteralPath $from -Destination $to -Recurse -Force}
 }
}
if($SelfTest){
 $h='a'*64;$name='DasteNative-alpha168-setup-x64.exe'
 if((Parse-Checksum "$h  $name" $name) -ne $h){throw 'Checksum parser failed'}
 $bad=$false;try{Parse-Checksum "$h  Daste.exe" $name}catch{$bad=$true};if(-not $bad){throw 'Foreign checksum accepted'}
 $fixture=Join-Path ([IO.Path]::GetTempPath()) ('native-rollback-test-'+[Guid]::NewGuid().ToString('N'))
 try{
  $root=Join-Path $fixture 'app';$backup=Join-Path $fixture 'backup'
  New-Item -ItemType Directory -Path $root,$backup -Force | Out-Null
  Set-Content (Join-Path $backup 'DasteNativeCandidate.exe') 'old-executable'
  Set-Content (Join-Path $backup 'DasteNative-version.txt') 'DASTE-STANDALONE 167'
  New-Item -ItemType Directory -Path (Join-Path $backup 'AcrylicRuntime') | Out-Null
  Set-Content (Join-Path $backup 'AcrylicRuntime/fixture.dll') 'old-runtime'
  Set-Content (Join-Path $root 'DasteNativeCandidate.exe') 'failed-update'
  Set-Content (Join-Path $root 'History.db') 'user-data'
  $before=(Get-FileHash (Join-Path $root 'History.db')).Hash
  Restore-Managed
  if((Get-Content (Join-Path $root 'DasteNativeCandidate.exe') -Raw).Trim() -ne 'old-executable' -or
     (Get-Content (Join-Path $root 'AcrylicRuntime/fixture.dll') -Raw).Trim() -ne 'old-runtime' -or
     (Get-FileHash (Join-Path $root 'History.db')).Hash -ne $before){throw 'Rollback preservation failed'}
 }finally{Remove-Item -LiteralPath $fixture -Recurse -Force -ErrorAction SilentlyContinue}
 exit 0
}
try{
 if(-not $Embedded -or $Current -lt 167 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0 -or -not $HostHandle){throw 'Invalid standalone update request'}
 Assert-Ordinary $root;Assert-Ordinary $exe
 if((Get-Content -LiteralPath (Join-Path $root 'DasteNative-version.txt') -Raw).Trim() -ne "DASTE-STANDALONE $Current"){throw 'Current version marker mismatch'}
 if(-not(Test-Path -LiteralPath (Join-Path $root 'DasteNative-installed.txt') -PathType Leaf) -or -not(Test-Path -LiteralPath (Join-Path $root 'unins000.exe') -PathType Leaf)){throw 'Automatic updates require the standalone installer; portable archives update manually'}
 if((Get-Content -LiteralPath (Join-Path $root 'DasteNative-installed.txt') -Raw).Trim() -ne 'DASTE-STANDALONE-INSTALLED 1'){throw 'Wrong installation identity'}
 if(Test-Path (Join-Path $root 'History.db')){throw 'History directory cannot be updated'}
 if(Test-Path (Join-Path $root 'Daste.exe')){throw 'Legacy installation cannot be updated'}
 foreach($item in Get-ChildItem -LiteralPath $root -Recurse -Force){if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Installation contains a reparse point'}}
 $parent=[Diagnostics.Process]::GetProcessById($ParentId)
 if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Wrong parent executable'}
 Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class DasteNativeClose {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
}
'@
 $hwnd=[IntPtr]([Int64]$HostHandle);[uint32]$owner=0
 if(-not [DasteNativeClose]::GetWindowThreadProcessId($hwnd,[ref]$owner) -or $owner -ne $ParentId){throw 'Wrong host window'}
 $work=Join-Path ([IO.Path]::GetTempPath()) ('DasteNativeUpdate-'+[Guid]::NewGuid().ToString('N'))
 New-Item -ItemType Directory -Path $work | Out-Null
 $name="DasteNative-alpha$Target-setup-x64.exe"
 $base="https://github.com/davidkane0526/Daste/releases/download/v0.1.0-alpha.$Target"
 $setup=Join-Path $work $name;$sum=Join-Path $work ($name+'.sha256')
 ProgressLine 1
 Invoke-WebRequest -UseBasicParsing -Uri "$base/$name.sha256" -OutFile $sum -TimeoutSec 30
 if((Get-Item $sum).Length -gt 256){throw 'Oversized checksum'}
 $expected=Parse-Checksum (Get-Content $sum -Raw) $name
 # Streaming bounded download; no execution before full digest verification.
 Add-Type -AssemblyName System.Net.Http
 $http=New-Object Net.Http.HttpClient
 $http.Timeout=[TimeSpan]::FromMinutes(10)
 try{
  $response=$http.GetAsync("$base/$name",[Net.Http.HttpCompletionOption]::ResponseHeadersRead).GetAwaiter().GetResult()
  try{
   $response.EnsureSuccessStatusCode() | Out-Null
   $total=[long]$response.Content.Headers.ContentLength
   if($total -lt 0 -or $total -gt 536870912){throw 'Invalid update size'}
   $input=$response.Content.ReadAsStreamAsync().GetAwaiter().GetResult()
   $output=[IO.File]::Open($setup,[IO.FileMode]::CreateNew)
   try{$buffer=New-Object byte[] 65536;[long]$done=0;$last=0;while(($n=$input.Read($buffer,0,$buffer.Length)) -gt 0){$done+=$n;if($done -gt 536870912){throw 'Update exceeds cap'};$output.Write($buffer,0,$n);if($done-$last -ge 1048576){ProgressLine 2 $done $total;$last=$done}};if($total -and $done -ne $total){throw 'Incomplete download'}}finally{$output.Dispose();$input.Dispose()}
  }finally{$response.Dispose()}
 }finally{$http.Dispose()}
 ProgressLine 3
 if((Get-FileHash -LiteralPath $setup -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Update checksum mismatch'}
 $backup=Join-Path $work 'backup';New-Item -ItemType Directory -Path $backup | Out-Null
 foreach($name in $managed){$from=Join-Path $root $name;if(Test-Path -LiteralPath $from){Copy-Item -LiteralPath $from -Destination (Join-Path $backup $name) -Recurse -Force}}
 ProgressLine 4
 if(-not [DasteNativeClose]::PostMessage($hwnd,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Could not close application'}
 if(-not $parent.WaitForExit(30000)){throw 'Daste did not exit; update cancelled without replacing files'}
 $shutdown=$true
 $installStarted=$true
 $p=Start-Process -FilePath $setup -ArgumentList @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/SP-',('/DIR="'+$root+'"'),('/LOG="'+(Join-Path $work 'setup.log')+'"')) -PassThru
 if(-not $p.WaitForExit(300000)){& taskkill.exe /PID $p.Id /T /F | Out-Null;throw 'Installer timeout'}
 if($p.ExitCode){throw "Installer failed: $($p.ExitCode)"}
 if((Get-Content (Join-Path $root 'DasteNative-version.txt') -Raw).Trim() -ne "DASTE-STANDALONE $Target"){throw 'Installed version mismatch'}
 $smoke=Start-Process -FilePath $exe -ArgumentList '--self-test-acrylic' -PassThru
 if(-not $smoke.WaitForExit(90000)){Stop-Process -Id $smoke.Id -Force;throw 'Updated app smoke timeout'}
 if($smoke.ExitCode){throw "Updated app smoke failed: $($smoke.ExitCode)"}
 Start-Process -FilePath $exe -ArgumentList '--fresh' | Out-Null
 ProgressLine 6
 Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
 exit 0
}catch{
 $message=$_.Exception.Message
 if($shutdown){
  try{if($installStarted){Restore-Managed;$restored=$true};Start-Process -FilePath $exe -ArgumentList '--fresh' | Out-Null}catch{$message+="; recovery failed: "+$_.Exception.Message}
 }
 if($work){$message+="; recovery files: $work"}
 try{Set-Content -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Value $message -Encoding UTF8}catch{}
 Write-Output ('E '+[Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($message)))
 ProgressLine 5
 exit 1
}
