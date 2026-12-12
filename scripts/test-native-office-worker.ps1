param(
 [Parameter(Mandatory=$true)][ValidateSet('Word','Excel')][string]$Kind,
 [Parameter(Mandatory=$true)][string]$Marker,
 [Parameter(Mandatory=$true)][string]$State,
 [Parameter(Mandatory=$true)][string]$Command
)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted'){throw 'Hosted fixture only'}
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
  $src.Content.Text=$Marker+" formatted text"
  $src.Range(0,$Marker.Length).Bold=-1
  $src.Activate()
  Publish @{phase='ready';hwnd=[long]$app.ActiveWindow.Hwnd}
  Await 'copy'
  $src.Content.Copy()
  # Keep the source document open for delayed OLE rendering.
  Publish @{phase='copied'}
  Await 'paste'
  $dst.Activate()
  $dst.Range(0,0).Paste()
  $text=$dst.Content.Text
  $bold=$dst.Range(0,$Marker.Length).Bold
  Publish @{phase='pasted';text=$text;bold=$bold;verified=($text.Contains($Marker) -and $bold -eq -1)}
 }else{
  $app.DisplayAlerts=$false
  $src=$app.Workbooks.Add()
  $dst=$app.Workbooks.Add()
  $sheet=$src.Worksheets.Item(1)
  $sheet.Range('A1').Value2=$Marker
  $sheet.Range('A2').Value2=17
  $sheet.Range('B2').Formula='=A2*2'
  $sheet.Range('A1').Font.Bold=$true
  $src.Activate()
  Publish @{phase='ready';hwnd=[long]$app.Hwnd}
  Await 'copy'
  $sheet.Range('A1:B2').Copy()
  Publish @{phase='copied'}
  Await 'paste'
  $dst.Activate()
  $target=$dst.Worksheets.Item(1)
  $target.Paste($target.Range('A1'))
  $app.Calculate()
  $text=[string]$target.Range('A1').Value2
  $number=$target.Range('B2').Value2
  $formula=[string]$target.Range('B2').Formula
  $bold=[bool]$target.Range('A1').Font.Bold
  Publish @{phase='pasted';text=$text;number=$number;formula=$formula;bold=$bold;verified=($text -eq $Marker -and $number -eq 34 -and $formula -eq '=A2*2' -and $bold)}
 }
 Await 'stop'
}catch{
 if($_.Exception.Message -ne 'Fixture stopped'){Publish @{phase='error';error=$_.Exception.Message};throw}
}finally{
 if($dst){try{$dst.Close($false)}catch{}}
 if($src){try{$src.Close($false)}catch{}}
 if($app){try{$app.Quit()}catch{}}
}
