param(
 [Parameter(Mandatory=$true)][System.Diagnostics.Process]$App,
 [Parameter(Mandatory=$true)][string]$Producer,
 [Parameter(Mandatory=$true)][string]$Database,
 [Parameter(Mandatory=$true)][string]$Output
)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or $env:DASTE_CI_BINARY_PARITY -ne '1'){throw 'Hosted disposable binary replay only'}
if([IO.Path]::GetFullPath($Database) -ne [IO.Path]::GetFullPath((Join-Path $env:LOCALAPPDATA 'DasteNative\History.db')) -or $App.HasExited -or $App.ProcessName -ne 'DasteNativeCandidate'){throw 'Not an isolated native replay process'}
$log=Join-Path $Output 'candidate-tray-commands.txt'
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class DasteTrayFixture {
 delegate bool Callback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr h,string name);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern bool PostMessage(IntPtr h,uint msg,IntPtr w,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,uint msg,IntPtr w,string text);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,uint msg,IntPtr w,StringBuilder text);
 [DllImport("user32.dll")] public static extern IntPtr GetClipboardOwner();
 [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
 public static uint Pid(IntPtr h){uint pid;GetWindowThreadProcessId(h,out pid);return pid;}
 public static string Class(IntPtr h){var s=new StringBuilder(256);GetClassName(h,s,256);return s.ToString();}
 public static string Text(IntPtr h){var s=new StringBuilder(4096);SendMessage(h,13,(IntPtr)s.Capacity,s);return s.ToString();}
 public static string Caption(IntPtr h){var s=new StringBuilder(256);GetWindowText(h,s,256);return s.ToString();}
 public static IntPtr Window(uint pid,string cls,string prop,int button,bool visible){
  IntPtr result=IntPtr.Zero;
  EnumWindows((h,l)=>{if(Pid(h)!=pid||(visible&&!IsWindowVisible(h))||(cls!=""&&Class(h)!=cls)||(prop!=""&&GetProp(h,prop)==IntPtr.Zero)||(button!=0&&GetDlgItem(h,button)==IntPtr.Zero))return true;result=h;return false;},IntPtr.Zero);return result;
 }
 public static string DialogText(IntPtr h){
  var s=new StringBuilder(Caption(h));EnumChildWindows(h,(c,l)=>{if(Class(c)=="Static"){s.Append(" ");s.Append(Text(c));}return true;},IntPtr.Zero);return s.ToString();
 }
 [DllImport("user32.dll")] static extern IntPtr GetParent(IntPtr h);
 static bool FileNameEdit(IntPtr dialog,IntPtr edit){
  if(Class(edit)!="Edit"||!IsWindowVisible(edit))return false;
  for(var h=edit;h!=IntPtr.Zero&&h!=dialog;h=GetParent(h)){
   int id=GetDlgCtrlID(h);
   if(id==1148||id==1152)return true;
  }
  // Explorer-style common dialogs also expose the filename edit as 1001,
  // underneath a ComboBox or ComboBoxEx32 rather than a direct dialog child.
  var parent=GetParent(edit);
  return GetDlgCtrlID(edit)==1001&&(Class(parent)=="ComboBox"||Class(parent)=="ComboBoxEx32");
 }
 public static bool SetFile(IntPtr dialog,string path){
  IntPtr edit=IntPtr.Zero;
  EnumChildWindows(dialog,(c,l)=>{if(FileNameEdit(dialog,c)){edit=c;return false;}return true;},IntPtr.Zero);
  if(edit==IntPtr.Zero)return false;
  SendMessage(edit,12,IntPtr.Zero,path);return Text(edit)==path;
 }
 public static string Controls(IntPtr dialog){
  var s=new StringBuilder(Caption(dialog));
  EnumChildWindows(dialog,(c,l)=>{s.Append(" | ").Append(Class(c)).Append("#").Append(GetDlgCtrlID(c)).Append(IsWindowVisible(c)?":visible":":hidden");return true;},IntPtr.Zero);
  return s.ToString();
 }
 public static bool Click(IntPtr dlg,int button){var b=GetDlgItem(dlg,button);return b!=IntPtr.Zero&&PostMessage(b,0xf5,IntPtr.Zero,IntPtr.Zero);}
 public static bool Key(IntPtr h,int vk){return PostMessage(h,0x100,(IntPtr)vk,(IntPtr)1)&&PostMessage(h,0x101,(IntPtr)vk,(IntPtr)unchecked((int)0xc0000001));}
}
'@
$pidUnderTest=[uint32]$App.Id
function Note([string]$s){Add-Content -LiteralPath $log -Value $s -Encoding utf8;Write-Host "Tray: $s"}
function Wait-For([scriptblock]$Condition,[string]$Description,[int]$Seconds=12){
 $until=[DateTime]::UtcNow.AddSeconds($Seconds)
 do{
  $value=& $Condition
  if($value){return $value}
  Start-Sleep -Milliseconds 80
 }while([DateTime]::UtcNow -lt $until)
 throw "Timeout: $Description"
}
function Window([string]$class,[string]$prop='', [int]$button=0){
 [DasteTrayFixture]::Window($pidUnderTest,$class,$prop,$button,$true)
}
function Panel {Window 'DasteEmbeddedHistory'}
function Select-Tray([int]$command){
 $order=@(1,2,4,5,11,6,7,13,12,8,9,10,3)
 $index=[Array]::IndexOf($order,$command);if($index -lt 0){throw "Unknown tray command $command"}
 $shell=[DasteTrayFixture]::Window($pidUnderTest,'Daste.NativeHost.Message.1','',0,$false)
 if($shell -eq [IntPtr]::Zero){throw 'Native shell missing'}
 [void][DasteTrayFixture]::SetCursorPos(100,100)
 if(-not [DasteTrayFixture]::PostMessage($shell,0x8034,[IntPtr]1,[IntPtr]0x205)){throw 'Tray callback failed'}
 $menu=Wait-For { $h=Window 'DasteModernMenu';if($h -ne [IntPtr]::Zero){$h} } 'actual tray popup'
 if(-not [DasteTrayFixture]::Key($menu,0x24)){throw 'Menu Home failed'}
 for($i=0;$i -lt $index;$i++){if(-not [DasteTrayFixture]::Key($menu,0x28)){throw 'Menu Down failed'}}
 if(-not [DasteTrayFixture]::Key($menu,0x0d)){throw 'Menu Enter failed'}
 [void](Wait-For { -not [DasteTrayFixture]::IsWindow($menu) } "menu closed for $command")
 Note "actual tray popup command $command selected"
}
function Dialog([int]$button,[string]$contains=''){
 Wait-For {
  $h=Window '#32770' '' $button
  if($h -ne [IntPtr]::Zero -and ($contains -eq '' -or [DasteTrayFixture]::DialogText($h).Contains($contains))){$h}
 } "dialog button $button text $contains"
}
function Click-Dialog([IntPtr]$h,[int]$button){
 if(-not [DasteTrayFixture]::Click($h,$button)){throw "Button $button unavailable"}
 [void](Wait-For { -not [DasteTrayFixture]::IsWindow($h) } "dialog $button closed")
}
function Set-FileNameAutomation([IntPtr]$h,[string]$path){
 # Some Explorer dialogs use DirectUI, with no HWND for the filename edit.
 # Scope the UI Automation fallback to the actual filename host or known
 # filename control IDs, never an arbitrary search/address edit.
 Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
 $root=[System.Windows.Automation.AutomationElement]::FromHandle($h)
 if($null -eq $root){return $false}
 $scope=[System.Windows.Automation.TreeScope]::Descendants
 $all=[System.Windows.Automation.Condition]::TrueCondition
 $nodes=$root.FindAll($scope,$all)
 foreach($node in $nodes){
  if($node.Current.ControlType -ne [System.Windows.Automation.ControlType]::Edit -or $node.Current.IsOffscreen){continue}
  $name=$node.Current.Name
  $isFileName=$name -match '^File name\s*:?
function Sql([string]$code,[string[]]$args=@()){
 $value=& python -c "import sqlite3,sys; c=sqlite3.connect(sys.argv[1],timeout=5); $code" $Database @args
 if($LASTEXITCODE){throw "SQL fixture assertion failed: $code"}
 return ($value -join [Environment]::NewLine).Trim()
}
# All effects stay in this disposable profile. Use an absolute new
# filename in the evidence directory, not the user's history location.
try{
 Select-Tray 1
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.RenderRows') -ne [IntPtr]::Zero){$true}} 'history panel render')
 Select-Tray 2
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.SettingsPage') -eq [IntPtr]1){$true}} 'settings page')
 Select-Tray 4
 $h=Wait-For {$x=Window '#32770' 'Daste.GlobalHotkeyDialog' 2;if($x -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($x,'Daste.HotkeyRows').ToInt64() -ge 30){$x}} 'global hotkey rows'
 Click-Dialog $h 2
 Select-Tray 5
 $h=Dialog 6
 Click-Dialog $h 6
 $copy=Start-Process -FilePath $Producer -ArgumentList '--ci-copy-tray-save' -PassThru -NoNewWindow
 try{
  [void](Wait-For {[DasteTrayFixture]::Pid([DasteTrayFixture]::GetClipboardOwner()) -eq $copy.Id} 'actual fixture clipboard owner')
  Start-Sleep -Milliseconds 500
  if((Sql "print(c.execute('SELECT count(*) FROM clips WHERE title=?',('CI tray manual save',)).fetchone()[0])") -ne '0'){throw 'Pause capture failed'}
  Select-Tray 11
  [void](Wait-For {(Sql "print(c.execute('SELECT count(*) FROM clips WHERE title=?',('CI tray manual save',)).fetchone()[0])") -eq '1'} 'manual save while capture paused')
 }finally{if(-not $copy.HasExited){Stop-Process -Id $copy.Id -Force;$copy.WaitForExit()}}
 Select-Tray 5
 Click-Dialog (Dialog 6) 6
 Note 'capture paused; actual manual save committed; capture resumed'
 # Retain the manual clip and all protected data in a real SQLite backup.
 $backup=Join-Path $Output 'tray-history-backup.db'
 if(Test-Path -LiteralPath $backup){throw 'Backup path already exists'}
 $before=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])"
 Select-Tray 6
 Pick-File $backup
 Click-Dialog (Dialog 1) 1
 if(-not(Test-Path -LiteralPath $backup -PathType Leaf)){throw 'Backup missing'}
 $null=Sql "b=sqlite3.connect(sys.argv[2]); assert b.execute('PRAGMA integrity_check').fetchone()[0]=='ok'; assert b.execute('SELECT count(*) FROM clips').fetchone()[0]==int(sys.argv[3]); assert b.execute('SELECT count(*) FROM clips WHERE title=?',('CI tray manual save',)).fetchone()[0]==1" @($backup,$before)
 $hash=(Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash
 Note "backup integrity and record count $before"
 # Real retention cleanup on the synthetic fixture. Reset rules before
 # recovery; existing protected group and buffer entries must survive.
 $null=Sql "c.execute('INSERT OR REPLACE INTO native_settings VALUES(?,0,1,NULL)',('DasteNativeLimitEnabled',)); c.execute('INSERT OR REPLACE INTO native_settings VALUES(?,0,1,NULL)',('DasteNativeMaxEntries',)); c.commit()"
 Select-Tray 13
 Click-Dialog (Dialog 6) 6
 Click-Dialog (Dialog 1) 1
 $after=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0]); assert c.execute('SELECT count(*) FROM native_copy_buffers').fetchone()[0]==5; assert c.execute('SELECT count(*) FROM clips WHERE is_group=1 AND title=?',('CI shortcut group',)).fetchone()[0]==1"
 if([int]$after -ge [int]$before){throw 'Retention did not remove eligible history'}
 $null=Sql "c.execute('UPDATE native_settings SET number=0 WHERE key=?',('DasteNativeLimitEnabled',)); c.commit()"
 Note "retention $before -> $after with protected records"
 Select-Tray 7
 Pick-File $backup
 Click-Dialog (Dialog 6) 6
 Click-Dialog (Dialog 1 'Imported') 1
 $recovered=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])"
 if([int]$recovered -ne ([int]$before+[int]$after) -or (Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash -ne $hash){throw 'Backup recovery count or source integrity mismatch'}
 Note "recovery $recovered records; source SHA256 unchanged"
 # Explicit portable preference import, using normal source and scope
 # choice dialogs. Do not read real registry keys in this test.
 $ini=Join-Path $Output 'tray-fixture.ini'
 "[Ditto]"+[Environment]::NewLine+"MultiPasteReverse=1"+[Environment]::NewLine | Set-Content -LiteralPath $ini -Encoding ascii
 $iniHash=(Get-FileHash -LiteralPath $ini -Algorithm SHA256).Hash
 $null=Sql "c.execute('DELETE FROM native_settings WHERE key=?',('DasteNativeReverseMultiPaste',)); c.commit()"
 Select-Tray 12
 Click-Dialog (Dialog 7) 7
 Pick-File $ini
 Click-Dialog (Dialog 7) 7
 Click-Dialog (Dialog 1) 1
 if((Sql "print(c.execute('SELECT number FROM native_settings WHERE key=?',('DasteNativeReverseMultiPaste',)).fetchone()[0])") -ne '1' -or (Get-FileHash -LiteralPath $ini -Algorithm SHA256).Hash -ne $iniHash){throw 'Settings import failed or source changed'}
 Note 'actual preference import saved mapped key'
 Select-Tray 8
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.SettingsPage') -eq [IntPtr]17){$true}} 'sync settings')
 Select-Tray 9
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.RemoteManualRequested') -eq [IntPtr]1){$true}} 'manual update request')
 Note 'sync settings and manual update request reached; no server response asserted'
 Select-Tray 10
 Click-Dialog (Dialog 1 'Daste Native Alpha') 1
 Select-Tray 3
 if(-not $App.WaitForExit(15000) -or $App.ExitCode -ne 0){throw 'Normal tray exit failed'}
 Note 'PASS all 13 tray commands via actual menu and dialogs'
}catch{Note "FAIL $($_.Exception.Message)";throw}

  $ancestor=$node
  while($null -ne $ancestor -and -not $ancestor.Equals($root)){
   if($ancestor.Current.AutomationId -in @('FileNameControlHost','1148','1152')){$isFileName=$true;break}
   $ancestor=[System.Windows.Automation.TreeWalker]::RawViewWalker.GetParent($ancestor)
  }
  if(-not $isFileName){continue}
  $pattern=$null
  if($node.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern,[ref]$pattern) -and -not $pattern.Current.IsReadOnly){
   $pattern.SetValue($path)
   if($pattern.Current.Value -eq $path){return $true}
  }
 }
 return $false
}
function Pick-File([string]$path){
 $h=Dialog 1
 try{
  [void](Wait-For {
   if([DasteTrayFixture]::SetFile($h,$path)){return $true}
   try{if(Set-FileNameAutomation $h $path){return $true}}
   catch{Write-Verbose $_.Exception.Message}
   return $false
  } 'actual common dialog filename control')
 }catch{
  Note ("File dialog controls: "+[DasteTrayFixture]::Controls($h))
  throw
 }
 Click-Dialog $h 1
}
function Sql([string]$code,[string[]]$args=@()){
 $value=& python -c "import sqlite3,sys; c=sqlite3.connect(sys.argv[1],timeout=5); $code" $Database @args
 if($LASTEXITCODE){throw "SQL fixture assertion failed: $code"}
 return ($value -join [Environment]::NewLine).Trim()
}
# All effects stay in this disposable profile. Use an absolute new
# filename in the evidence directory, not the user's history location.
try{
 Select-Tray 1
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.RenderRows') -ne [IntPtr]::Zero){$true}} 'history panel render')
 Select-Tray 2
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.SettingsPage') -eq [IntPtr]1){$true}} 'settings page')
 Select-Tray 4
 $h=Wait-For {$x=Window '#32770' 'Daste.GlobalHotkeyDialog' 2;if($x -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($x,'Daste.HotkeyRows').ToInt64() -ge 30){$x}} 'global hotkey rows'
 Click-Dialog $h 2
 Select-Tray 5
 $h=Dialog 6
 Click-Dialog $h 6
 $copy=Start-Process -FilePath $Producer -ArgumentList '--ci-copy-tray-save' -PassThru -NoNewWindow
 try{
  [void](Wait-For {[DasteTrayFixture]::Pid([DasteTrayFixture]::GetClipboardOwner()) -eq $copy.Id} 'actual fixture clipboard owner')
  Start-Sleep -Milliseconds 500
  if((Sql "print(c.execute('SELECT count(*) FROM clips WHERE title=?',('CI tray manual save',)).fetchone()[0])") -ne '0'){throw 'Pause capture failed'}
  Select-Tray 11
  [void](Wait-For {(Sql "print(c.execute('SELECT count(*) FROM clips WHERE title=?',('CI tray manual save',)).fetchone()[0])") -eq '1'} 'manual save while capture paused')
 }finally{if(-not $copy.HasExited){Stop-Process -Id $copy.Id -Force;$copy.WaitForExit()}}
 Select-Tray 5
 Click-Dialog (Dialog 6) 6
 Note 'capture paused; actual manual save committed; capture resumed'
 # Retain the manual clip and all protected data in a real SQLite backup.
 $backup=Join-Path $Output 'tray-history-backup.db'
 if(Test-Path -LiteralPath $backup){throw 'Backup path already exists'}
 $before=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])"
 Select-Tray 6
 Pick-File $backup
 Click-Dialog (Dialog 1) 1
 if(-not(Test-Path -LiteralPath $backup -PathType Leaf)){throw 'Backup missing'}
 $null=Sql "b=sqlite3.connect(sys.argv[2]); assert b.execute('PRAGMA integrity_check').fetchone()[0]=='ok'; assert b.execute('SELECT count(*) FROM clips').fetchone()[0]==int(sys.argv[3]); assert b.execute('SELECT count(*) FROM clips WHERE title=?',('CI tray manual save',)).fetchone()[0]==1" @($backup,$before)
 $hash=(Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash
 Note "backup integrity and record count $before"
 # Real retention cleanup on the synthetic fixture. Reset rules before
 # recovery; existing protected group and buffer entries must survive.
 $null=Sql "c.execute('INSERT OR REPLACE INTO native_settings VALUES(?,0,1,NULL)',('DasteNativeLimitEnabled',)); c.execute('INSERT OR REPLACE INTO native_settings VALUES(?,0,1,NULL)',('DasteNativeMaxEntries',)); c.commit()"
 Select-Tray 13
 Click-Dialog (Dialog 6) 6
 Click-Dialog (Dialog 1) 1
 $after=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0]); assert c.execute('SELECT count(*) FROM native_copy_buffers').fetchone()[0]==5; assert c.execute('SELECT count(*) FROM clips WHERE is_group=1 AND title=?',('CI shortcut group',)).fetchone()[0]==1"
 if([int]$after -ge [int]$before){throw 'Retention did not remove eligible history'}
 $null=Sql "c.execute('UPDATE native_settings SET number=0 WHERE key=?',('DasteNativeLimitEnabled',)); c.commit()"
 Note "retention $before -> $after with protected records"
 Select-Tray 7
 Pick-File $backup
 Click-Dialog (Dialog 6) 6
 Click-Dialog (Dialog 1 'Imported') 1
 $recovered=Sql "print(c.execute('SELECT count(*) FROM clips').fetchone()[0])"
 if([int]$recovered -ne ([int]$before+[int]$after) -or (Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash -ne $hash){throw 'Backup recovery count or source integrity mismatch'}
 Note "recovery $recovered records; source SHA256 unchanged"
 # Explicit portable preference import, using normal source and scope
 # choice dialogs. Do not read real registry keys in this test.
 $ini=Join-Path $Output 'tray-fixture.ini'
 "[Ditto]"+[Environment]::NewLine+"MultiPasteReverse=1"+[Environment]::NewLine | Set-Content -LiteralPath $ini -Encoding ascii
 $iniHash=(Get-FileHash -LiteralPath $ini -Algorithm SHA256).Hash
 $null=Sql "c.execute('DELETE FROM native_settings WHERE key=?',('DasteNativeReverseMultiPaste',)); c.commit()"
 Select-Tray 12
 Click-Dialog (Dialog 7) 7
 Pick-File $ini
 Click-Dialog (Dialog 7) 7
 Click-Dialog (Dialog 1) 1
 if((Sql "print(c.execute('SELECT number FROM native_settings WHERE key=?',('DasteNativeReverseMultiPaste',)).fetchone()[0])") -ne '1' -or (Get-FileHash -LiteralPath $ini -Algorithm SHA256).Hash -ne $iniHash){throw 'Settings import failed or source changed'}
 Note 'actual preference import saved mapped key'
 Select-Tray 8
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.SettingsPage') -eq [IntPtr]17){$true}} 'sync settings')
 Select-Tray 9
 [void](Wait-For {$h=Panel;if($h -ne [IntPtr]::Zero -and [DasteTrayFixture]::GetProp($h,'Daste.RemoteManualRequested') -eq [IntPtr]1){$true}} 'manual update request')
 Note 'sync settings and manual update request reached; no server response asserted'
 Select-Tray 10
 Click-Dialog (Dialog 1 'Daste Native Alpha') 1
 Select-Tray 3
 if(-not $App.WaitForExit(15000) -or $App.ExitCode -ne 0){throw 'Normal tray exit failed'}
 Note 'PASS all 13 tray commands via actual menu and dialogs'
}catch{Note "FAIL $($_.Exception.Message)";throw}
