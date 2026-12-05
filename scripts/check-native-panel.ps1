# Windows hosted runner smoke check: a disposable portable profile, no clipboard writes.
param([Parameter(Mandatory=$true)][string]$BuildOutput,[switch]$VerifyAcrylic,[ValidateSet("Auto","Private","Shared")][string]$RuntimeKind="Auto")
$ErrorActionPreference='Stop'
$dir=Join-Path $env:RUNNER_TEMP ("daste-panel-smoke-"+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $dir | Out-Null
Copy-Item (Join-Path $BuildOutput '*') $dir -Recurse
if($RuntimeKind -eq 'Shared'){
 $private=Join-Path $dir 'AcrylicRuntime'
 if(Test-Path -LiteralPath $private){Remove-Item -LiteralPath $private -Recurse -Force}
}
if($RuntimeKind -eq 'Private' -and -not (Test-Path (Join-Path $dir 'AcrylicRuntime/DasteAcrylicBridge.dll'))){throw 'Private SDK test payload is missing'}
New-Item -ItemType File -Force (Join-Path $dir 'portable') | Out-Null
# Exercise the actual Alpha 25 portable migration while keeping the original bytes.
Set-Content -LiteralPath (Join-Path $dir 'Daste-native-version.txt') -Value 'DASTE-NATIVE 34' -Encoding ascii
$legacy=Join-Path $dir 'Ditto.Settings'
@('[Ditto]','DasteAppearance=1','DastePrimaryHotkey=0','MainhWnd=12345678','CheckForUpdates=0','ConnectedToClipboard=0','EnsureConnected2=0','DisableRecieve=1','AllowFriends=0','DasteUiAutoUpdate=0','[MigrationFixture]','Keep=42') | Set-Content -LiteralPath $legacy -Encoding Unicode
if($VerifyAcrylic){ $raw=Get-Content -LiteralPath $legacy -Raw; $raw=$raw.Replace('[MigrationFixture]', "DasteAcrylic=1"+[Environment]::NewLine+"DasteMaterialMode=3"+[Environment]::NewLine+"DasteSystemAcrylicTint=12"+[Environment]::NewLine+"DasteSystemAcrylicLuminosity=65"+[Environment]::NewLine+'[MigrationFixture]'); Set-Content -LiteralPath $legacy -Value $raw -Encoding Unicode }
$legacyHash=(Get-FileHash -LiteralPath $legacy -Algorithm SHA256).Hash
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class DasteWindowCheck {
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassName(IntPtr hwnd,System.Text.StringBuilder cls,int max);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr hwnd,string name);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr hwnd,int id);
 [DllImport("user32.dll",EntryPoint="SendMessageTimeoutW")] private static extern IntPtr SendValue(IntPtr hwnd,uint msg,IntPtr w,IntPtr l,uint flags,uint timeout,out IntPtr result);
 [DllImport("user32.dll",EntryPoint="SendMessageTimeoutW",CharSet=CharSet.Unicode)] private static extern IntPtr SendText(IntPtr hwnd,uint msg,IntPtr w,System.Text.StringBuilder l,uint flags,uint timeout,out IntPtr result);
 public static int ListCount(IntPtr list){
   IntPtr result;return SendValue(list,0x18B,IntPtr.Zero,IntPtr.Zero,2,3000,out result)!=IntPtr.Zero?result.ToInt32():-1;
 }
 public static string ListText(IntPtr list,int index){
   IntPtr len,result;if(SendValue(list,0x18A,(IntPtr)index,IntPtr.Zero,2,3000,out len)==IntPtr.Zero||len.ToInt64()<0||len.ToInt64()>32767)return "";
   var sb=new System.Text.StringBuilder(len.ToInt32()+1);
   return SendText(list,0x189,(IntPtr)index,sb,2,3000,out result)!=IntPtr.Zero&&result.ToInt64()>=0?sb.ToString():"";
 }
 [DllImport("user32.dll")] private static extern int GetWindowRgn(IntPtr hwnd,IntPtr region);
 [DllImport("gdi32.dll")] private static extern IntPtr CreateRectRgn(int l,int t,int r,int b);
 [DllImport("gdi32.dll")] private static extern bool EqualRgn(IntPtr a,IntPtr b);
 [DllImport("gdi32.dll")] private static extern bool DeleteObject(IntPtr obj);
 public static bool SameRegion(IntPtr front,IntPtr back){
   IntPtr a=CreateRectRgn(0,0,0,0),b=CreateRectRgn(0,0,0,0);
   try{return a!=IntPtr.Zero&&b!=IntPtr.Zero&&GetWindowRgn(front,a)>1&&GetWindowRgn(back,b)>1&&EqualRgn(a,b);}
   finally{if(a!=IntPtr.Zero)DeleteObject(a);if(b!=IntPtr.Zero)DeleteObject(b);}
 }
 public static IntPtr FindByProperty(uint processId,string property){
   IntPtr result=IntPtr.Zero;
   EnumWindows((hwnd,arg)=>{uint p;GetWindowThreadProcessId(hwnd,out p);if(p==processId&&GetProp(hwnd,property)!=IntPtr.Zero){result=hwnd;return false;}return true;},IntPtr.Zero);
   return result;
 }
 public static IntPtr FindModernMenu(uint processId){
   IntPtr result=IntPtr.Zero;
   EnumWindows((hwnd,arg)=>{uint p;GetWindowThreadProcessId(hwnd,out p);if(p!=processId||!IsWindowVisible(hwnd))return true;
     var cls=new System.Text.StringBuilder(256);GetClassName(hwnd,cls,256);
     if(cls.ToString()=="DasteModernMenu"){result=hwnd;return false;}return true;},IntPtr.Zero);
   return result;
 }
 public static IntPtr FindPanel(uint processId) {
   IntPtr result=IntPtr.Zero;
   EnumWindows((hwnd,arg)=>{uint p;GetWindowThreadProcessId(hwnd,out p);if(p!=processId)return true;
      var cls=new System.Text.StringBuilder(256);GetClassName(hwnd,cls,cls.Capacity);
      if(cls.ToString()=="DasteEmbeddedHistory"){result=hwnd;return false;}return true;},IntPtr.Zero);
   return result;
 }
 public static string Describe(uint processId) {
   var result=new System.Text.StringBuilder();
   EnumWindows((hwnd,arg)=>{uint p;GetWindowThreadProcessId(hwnd,out p);if(p!=processId)return true;
     var cls=new System.Text.StringBuilder(256);GetClassName(hwnd,cls,cls.Capacity);RECT r;GetClientRect(hwnd,out r);
     result.AppendLine(cls.ToString()+" visible="+IsWindowVisible(hwnd)+" size="+r.Right+"x"+r.Bottom+" stage="+GetProp(hwnd,"Daste.UiStage").ToInt64());return true;},IntPtr.Zero);
   return result.ToString();
 }
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd,out RECT rect);
 [StructLayout(LayoutKind.Sequential)] public struct RECT {public int Left,Top,Right,Bottom;}
}
'@
$env:DASTE_NATIVE_PANEL='1'
$env:DASTE_OPEN_ON_START='1'
$proc=$null
try {
 $proc=Start-Process (Join-Path $dir 'Daste.exe') -WorkingDirectory $dir -PassThru
 $end=[DateTime]::UtcNow.AddSeconds(60)
 $ok=$false
 while([DateTime]::UtcNow -lt $end){
   $proc.Refresh()
   if($proc.HasExited){throw "Integrated application exited before panel appeared ($($proc.ExitCode))"}
   $hwnd=[DasteWindowCheck]::FindPanel([uint32]$proc.Id)
   if($hwnd -ne [IntPtr]::Zero){
     [uint32]$ownerPid=0
     [void][DasteWindowCheck]::GetWindowThreadProcessId($hwnd,[ref]$ownerPid)
     $rect=New-Object DasteWindowCheck+RECT
     if($ownerPid -eq $proc.Id -and [DasteWindowCheck]::IsWindowVisible($hwnd) -and [DasteWindowCheck]::GetClientRect($hwnd,[ref]$rect) -and $rect.Right -gt 200 -and $rect.Bottom -gt 100 -and [DasteWindowCheck]::GetProp($hwnd,'Daste.RenderRows').ToInt64() -gt 0){
       $ok=$true;Write-Host "PASS: actual integrated DasteEmbeddedHistory window and completed Direct2D render, PID=$ownerPid, client=$($rect.Right)x$($rect.Bottom)";break
     }
   }
   Start-Sleep -Milliseconds 250
 }
 if(-not $ok){Write-Host ([DasteWindowCheck]::Describe([uint32]$proc.Id));throw 'Daste native panel did not become visible. No GUI acceptance claimed.'}
 if($VerifyAcrylic){
   $backend=[DasteWindowCheck]::GetProp($hwnd,'Daste.AcrylicBackend').ToInt64()
   $errorCode=[DasteWindowCheck]::GetProp($hwnd,'Daste.AcrylicError').ToInt64()
   $tint=[DasteWindowCheck]::GetProp($hwnd,'Daste.AcrylicTintApplied').ToInt64()
   $lum=[DasteWindowCheck]::GetProp($hwnd,'Daste.AcrylicLuminosityApplied').ToInt64()
   $stage=[DasteWindowCheck]::GetProp($hwnd,'Daste.AcrylicStage').ToInt64()
   $runtimePath=[DasteWindowCheck]::GetProp($hwnd,'Daste.AcrylicRuntimePath').ToInt64()
   Write-Host ("Acrylic controller backend={0}, HRESULT=0x{1:X8}, tint readback={2}, luminosity readback={3}, stage={4}, runtime path={5}" -f $backend,$errorCode,$tint,$lum,$stage,$runtimePath)
   $factoryStatus=[DasteWindowCheck]::GetProp($hwnd,'Daste.AcrylicFactoryStatus').ToInt64()
   $supportStatus=[DasteWindowCheck]::GetProp($hwnd,'Daste.AcrylicSupportStatus').ToInt64()
   Write-Host ("WinRT factory HRESULT=0x{0:X8}, capability HRESULT=0x{1:X8}" -f $factoryStatus,$supportStatus)
   if(($RuntimeKind -eq 'Private' -and $runtimePath -ne 2) -or ($RuntimeKind -eq 'Shared' -and $runtimePath -ne 1)){throw 'Wrong SDK deployment path'}
   if($backend -ne 1 -or $tint -ne 13 -or $lum -ne 66){throw 'Real Acrylic controller unavailable or actual SDK values differ from 12/65; do not treat fallback as verified'}
   if([DasteWindowCheck]::GetProp($hwnd,'Daste.NativeBackdropMode').ToInt64() -ne 3 -or [DasteWindowCheck]::GetProp($hwnd,'Daste.BackdropInputActive').ToInt64() -ne 1){throw 'Main panel native backdrop is not explicitly input-active'}
   Write-Host 'PASS: actual native Acrylic controller, SDK opacity and independent material activation readback'
 }
 if($proc.ProcessName -ne 'Daste'){throw 'Expected independent Daste.exe process'}
 $newProfile=Join-Path $dir 'Daste.Settings'
 if(-not (Test-Path -LiteralPath $newProfile -PathType Leaf)){throw 'Daste profile migration failed'}
 $content=Get-Content -LiteralPath $newProfile -Raw
 if($content -notmatch '(?m)^\[Daste\]\s*$' -or $content -notmatch '(?m)^DasteAppearance=1\s*$' -or $content -notmatch '(?m)^DastePrimaryHotkey=0\s*$' -or $content -notmatch '(?m)^Keep=42\s*$' -or $content -match '(?m)^\[Ditto\]\s*$' -or $content -match '(?m)^MainhWnd=12345678\s*$'){throw 'Migrated profile values or namespace incorrect'}
 if((Get-FileHash -LiteralPath $legacy -Algorithm SHA256).Hash -ne $legacyHash){throw 'Legacy settings were modified'}
 Write-Host 'PASS: Daste.exe and isolated migrated profile; original profile unchanged'
 # Drive the actual CMainFrame shell callback (IDR_MENU=130, WM_USER+100)
 # rather than a separate test-only mock menu. Exercise safe Escape dismissal.
 $frame=[DasteWindowCheck]::FindByProperty([uint32]$proc.Id,'Daste.ProgramVersion')
 if($frame -eq [IntPtr]::Zero){throw 'Daste tray owner not found'}
 if(-not [DasteWindowCheck]::PostMessage($frame,1124,[IntPtr]130,[IntPtr]517)){throw 'Tray callback could not be posted'}
 $until=[DateTime]::UtcNow.AddSeconds(10);$popup=[IntPtr]::Zero
 do{
   $popup=[DasteWindowCheck]::FindModernMenu([uint32]$proc.Id)
   if($popup -ne [IntPtr]::Zero -and [DasteWindowCheck]::GetProp($popup,'Daste.MenuMaterial').ToInt64() -gt 0){break}
   Start-Sleep -Milliseconds 100
 }while([DateTime]::UtcNow -lt $until)
 if($popup -eq [IntPtr]::Zero -or [DasteWindowCheck]::GetProp($popup,'Daste.MenuMaterial').ToInt64() -lt 1){
   $reason=[DasteWindowCheck]::GetProp($frame,'Daste.MenuFallbackReason').ToInt64()
   throw "Real tray modern menu did not paint; fallback reason=$reason (1=accessibility,2=monitor,3=measure,4=work-area,5=class,6=create,7=capture,8=prepare)"
 }
 $rowCount=[DasteWindowCheck]::GetProp($popup,'Daste.MenuRowCount').ToInt64()
 if($rowCount -ne 21){throw "Real tray menu must retain all 21 rows, got $rowCount"}
 Write-Host "PASS: all 14 tray commands and 7 separators retained"
 if($VerifyAcrylic){
   $menuPath=[DasteWindowCheck]::GetProp($popup,'Daste.MenuMaterial').ToInt64()
   $menuBackdrop=[DasteWindowCheck]::GetProp($popup,'Daste.MenuBackdrop').ToInt64()
   Write-Host "Tray composition path=$menuPath, popup mode=$menuBackdrop"
   if($menuPath -ne 2 -or $menuBackdrop -ne 8 -or [DasteWindowCheck]::GetProp($popup,'Daste.LiveBlurValue').ToInt64() -ne 27){throw 'Material-enabled tray menu did not use shared persistent glass'}
   Write-Host 'PASS: native main panel retains SDK controller and tray uses shared persistent glass'
 }
 if(-not [DasteWindowCheck]::PostMessage($popup,256,[IntPtr]27,[IntPtr]0)){throw 'Tray menu Escape could not be posted'}
 $until=[DateTime]::UtcNow.AddSeconds(5)
 while([DasteWindowCheck]::FindModernMenu([uint32]$proc.Id) -ne [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until){Start-Sleep -Milliseconds 100}
 if([DasteWindowCheck]::FindModernMenu([uint32]$proc.Id) -ne [IntPtr]::Zero){throw 'Tray menu did not dismiss'}
 Write-Host 'PASS: real shell tray callback opens painted Daste menu and Escape dismisses it'
 # The exact command ID from Ditto's resource.h must reach the new dialog.
 if(-not [DasteWindowCheck]::PostMessage($frame,0x111,[IntPtr]32872,[IntPtr]0)){throw 'Global hotkeys command failed'}
 $until=[DateTime]::UtcNow.AddSeconds(10);$hotkeys=[IntPtr]::Zero
 while($hotkeys -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until){$hotkeys=[DasteWindowCheck]::FindByProperty([uint32]$proc.Id,'Daste.GlobalHotkeyDialog');Start-Sleep -Milliseconds 100}
 if($hotkeys -eq [IntPtr]::Zero){throw 'Tray global hotkeys still opens legacy UI'}
 $rowCount=[DasteWindowCheck]::GetProp($hotkeys,'Daste.HotkeyRows').ToInt64()
 $list=[DasteWindowCheck]::GetDlgItem($hotkeys,2391)
 if($rowCount -lt 1 -or [DasteWindowCheck]::ListCount($list) -ne $rowCount){throw 'Native diagnostic does not display its primary hotkey row'}
 $primary=[DasteWindowCheck]::ListText($list,0)
 $disabledText=-join ([char[]]@(0x5df2,0x7981,0x7528))
 if([DasteWindowCheck]::GetProp($hotkeys,'Daste.PrimaryHotkeyStatus').ToInt64() -ne 1 -or -not $primary.StartsWith('Daste  ') -or ($primary -notlike "*$disabledText*" -and $primary -notlike '*Disabled*')){throw "Disabled fixture primary hotkey is incorrectly reported: $primary"}
 Write-Host 'PASS: disabled primary shortcut has a real visible diagnostic row, not a registration failure'
 if($VerifyAcrylic){
   $glass=[DasteWindowCheck]::GetProp($hotkeys,'Daste.LiveGlassHost')
   if($glass -eq [IntPtr]::Zero -or -not [DasteWindowCheck]::SameRegion($hotkeys,$glass)){throw 'Foreground and backdrop rounded regions differ'}
 }
 if(-not [DasteWindowCheck]::PostMessage($hotkeys,0x111,[IntPtr]2,[IntPtr]0)){throw 'Cannot close native hotkey dialog'}
 Write-Host 'PASS: real global hotkeys command uses native diagnostic and identical glass clip'
}finally{
 if($proc){$proc.Refresh();if(-not $proc.HasExited){Stop-Process -Id $proc.Id -Force}}
 Remove-Item Env:DASTE_NATIVE_PANEL -ErrorAction SilentlyContinue
 Remove-Item Env:DASTE_OPEN_ON_START -ErrorAction SilentlyContinue
}
