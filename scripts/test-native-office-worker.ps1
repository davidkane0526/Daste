param(
 [Parameter(Mandatory=$true)][ValidateSet('Word','Excel')][string]$Kind,
 [Parameter(Mandatory=$true)][string]$Marker,
 [Parameter(Mandatory=$true)][string]$State,
 [Parameter(Mandatory=$true)][string]$Command
)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted'){throw 'Hosted fixture only'}
. (Join-Path $PSScriptRoot 'NativeOfficeFixtures.ps1')
function Publish([hashtable]$value){
 $temp=$State+'.tmp'
 $value | ConvertTo-Json -Depth 5 -Compress | Set-Content -LiteralPath $temp -Encoding utf8
 Move-Item -LiteralPath $temp -Destination $State -Force
}
function Await([string]$expected){
 $until=[DateTime]::UtcNow.AddSeconds(60)
 do{
  if(Test-Path -LiteralPath $Command){
   $actual=(Get-Content -LiteralPath $Command -Raw).Trim()
   if($actual -eq 'stop'){throw 'Fixture stopped'}
   if($actual -eq $expected){return}
  }
  Start-Sleep -Milliseconds 100
 }while([DateTime]::UtcNow -lt $until)
 throw "Timeout waiting for $expected"
}
$app=$null;$src=$null;$dst=$null
try{
 $app=New-Object -ComObject ($Kind+'.Application')
 $app.Visible=$true
 if($Kind -eq 'Word'){
  $app.DisplayAlerts=0
  $src=$app.Documents.Add()
  $dst=$app.Documents.Add()
  Set-WordFixture $src $Marker
  $src.Activate()
  Publish @{phase='ready';hwnd=[long]$app.ActiveWindow.Hwnd}
  Await 'copy'
  $src.Content.Copy()
  # Keep the source document open for delayed OLE rendering.
  Publish @{phase='copied'}
  Await 'paste'
  $dst.Activate()
  $dst.Range(0,0).Paste()
  Publish (Test-WordFixture $dst $Marker)
 }else{
  $app.DisplayAlerts=$false
  $src=$app.Workbooks.Add()
  $dst=$app.Workbooks.Add()
  $sheet=$src.Worksheets.Item(1)
  Set-ExcelFixture $sheet $Marker
  $src.Activate()
  # Excel COM Range.Copy may mark the clipboard as excluded from monitoring.
  # Select only the synthetic cells. The controller verifies the foreground
  # Excel window and sends a real Ctrl+C; never strip the exclusion marker.
  $sheet.Activate()
  $sheet.Range('A1:C3').Select() | Out-Null
  Publish @{phase='ready';hwnd=[long]$app.Hwnd;copyMode='Ctrl+C'}
  Await 'copy-sent'
  Publish @{phase='copied'}
  Await 'paste'
  $dst.Activate()
  $target=$dst.Worksheets.Item(1)
  $target.Paste($target.Range('A1'))
  Publish (Test-ExcelFixture $target $Marker)
 }
 Await 'stop'
}catch{
 if($_.Exception.Message -ne 'Fixture stopped'){Publish @{phase='error';error=$_.Exception.Message};throw}
}finally{
 if($dst){try{$dst.Close($false)}catch{}}
 if($src){try{$src.Close($false)}catch{}}
 if($app){try{$app.Quit()}catch{}}
}
