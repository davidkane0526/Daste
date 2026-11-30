# Windows hosted runner smoke check: a disposable portable profile, no clipboard writes.
param([Parameter(Mandatory=$true)][string]$BuildOutput)
$ErrorActionPreference='Stop'
$dir=Join-Path $env:RUNNER_TEMP ("daste-panel-smoke-"+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $dir | Out-Null
Copy-Item (Join-Path $BuildOutput '*') $dir -Recurse
New-Item -ItemType File -Force (Join-Path $dir 'portable') | Out-Null
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class DasteWindowCheck {
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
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
 $proc=Start-Process (Join-Path $dir 'Ditto.exe') -WorkingDirectory $dir -PassThru
 $end=[DateTime]::UtcNow.AddSeconds(35)
 $ok=$false
 while([DateTime]::UtcNow -lt $end){
   $proc.Refresh()
   if($proc.HasExited){throw "Integrated application exited before panel appeared ($($proc.ExitCode))"}
   $hwnd=[DasteWindowCheck]::FindWindow('DasteEmbeddedHistory',$null)
   if($hwnd -ne [IntPtr]::Zero){
     [uint32]$ownerPid=0
     [void][DasteWindowCheck]::GetWindowThreadProcessId($hwnd,[ref]$ownerPid)
     $rect=New-Object DasteWindowCheck+RECT
     if($ownerPid -eq $proc.Id -and [DasteWindowCheck]::IsWindowVisible($hwnd) -and [DasteWindowCheck]::GetClientRect($hwnd,[ref]$rect) -and $rect.Right -gt 200 -and $rect.Bottom -gt 100){
       $ok=$true;Write-Host "PASS: actual integrated DasteEmbeddedHistory window, PID=$ownerPid, client=$($rect.Right)x$($rect.Bottom)";break
     }
   }
   Start-Sleep -Milliseconds 250
 }
 if(-not $ok){throw 'Daste native panel did not become visible. No GUI acceptance claimed.'}
}finally{
 if($proc){$proc.Refresh();if(-not $proc.HasExited){Stop-Process -Id $proc.Id -Force}}
 Remove-Item Env:DASTE_NATIVE_PANEL -ErrorAction SilentlyContinue
 Remove-Item Env:DASTE_OPEN_ON_START -ErrorAction SilentlyContinue
}
