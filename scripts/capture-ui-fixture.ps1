# Explicitly disposable runner profile. Captures only the Daste window, never the desktop.
param([Parameter(Mandatory=$true)][string]$BuildOutput,[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
if (-not $env:GITHUB_ACTIONS -or -not $env:RUNNER_TEMP) { throw 'GitHub Actions disposable runner only' }
$dir=Join-Path $env:RUNNER_TEMP ("daste-panel-smoke-"+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $dir | Out-Null
Copy-Item (Join-Path $BuildOutput '*') $dir -Recurse
New-Item -ItemType File -Force (Join-Path $dir 'portable') | Out-Null
@('[Ditto]','DBPath3=Ditto.db','ConnectedToClipboard=0','EnsureConnected2=0','DisableRecieve=1','AllowFriends=0','CheckForUpdates=0','ShowStartupMessage=0','DasteAppearance=1','DasteAnimations=0') | Set-Content (Join-Path $dir 'Ditto.Settings') -Encoding Unicode
Add-Type -AssemblyName System.Drawing.Common
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class DasteCapture {
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassName(IntPtr hwnd,StringBuilder cls,int max);
 [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr hwnd);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd,out RECT rect);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hwnd,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 [StructLayout(LayoutKind.Sequential)] public struct RECT {public int Left,Top,Right,Bottom;}
 public static IntPtr Find(uint processId) {
   IntPtr result=IntPtr.Zero;
   EnumWindows((hwnd,arg)=>{uint pid;GetWindowThreadProcessId(hwnd,out pid);if(pid!=processId)return true;
    var cls=new StringBuilder(256);GetClassName(hwnd,cls,cls.Capacity);
    if(cls.ToString()=="DasteEmbeddedHistory"&&IsWindowVisible(hwnd)){result=hwnd;return false;}return true;},IntPtr.Zero);
   return result;
 }
}
'@
$env:DASTE_NATIVE_PANEL='1'
$env:DASTE_OPEN_ON_START='1'
$proc=$null
function Start-Panel {
 $script:proc=Start-Process (Join-Path $dir 'Ditto.exe') -WorkingDirectory $dir -PassThru
 $end=[DateTime]::UtcNow.AddSeconds(60)
 while([DateTime]::UtcNow -lt $end){
   $script:proc.Refresh()
   if($script:proc.HasExited){throw 'Application exited before visible window'}
   $hwnd=[DasteCapture]::Find([uint32]$script:proc.Id)
   if($hwnd -ne [IntPtr]::Zero){Start-Sleep -Milliseconds 1200;return $hwnd}
   Start-Sleep -Milliseconds 250
 }
 throw 'No visible native window'
}
function Stop-Panel {
 if($script:proc){$script:proc.Refresh();if(-not $script:proc.HasExited){Stop-Process -Id $script:proc.Id -Force;$script:proc.WaitForExit()};$script:proc=$null}
}
try {
 $null=Start-Panel
 Stop-Panel
 python "$PSScriptRoot/seed-ui-fixture.py" $dir
 if($LASTEXITCODE){throw 'Synthetic fixture failed'}
 $hwnd=Start-Panel
 $rect=New-Object DasteCapture+RECT
 if(-not [DasteCapture]::GetClientRect($hwnd,[ref]$rect) -or $rect.Right -lt 300 -or $rect.Bottom -lt 100){throw 'Unexpected window size'}
 # Capture the exact process window using PrintWindow, not a full-screen capture.
 $bitmap=[System.Drawing.Bitmap]::new($rect.Right,$rect.Bottom)
 $graphics=[System.Drawing.Graphics]::FromImage($bitmap)
 try {
   $dc=$graphics.GetHdc()
   try { $captured=[DasteCapture]::PrintWindow($hwnd,$dc,3) } finally { $graphics.ReleaseHdc($dc) }
   if(-not $captured){throw 'PrintWindow unsupported by this runner'}
   $colors=[System.Collections.Generic.HashSet[int]]::new()
   for($y=8;$y -lt $bitmap.Height;$y+=8){for($x=8;$x -lt $bitmap.Width;$x+=8){[void]$colors.Add($bitmap.GetPixel($x,$y).ToArgb())}}
   if($colors.Count -lt 16){throw 'Blank or insufficiently varied capture; not publishing a fake screenshot'}
   $parent=Split-Path -Parent $Output
   New-Item -ItemType Directory -Force $parent | Out-Null
   $bitmap.Save([IO.Path]::GetFullPath($Output),[System.Drawing.Imaging.ImageFormat]::Png)
   Write-Host "Captured actual Daste window: $($bitmap.Width)x$($bitmap.Height); synthetic data only; visual review still required."
 }finally{$graphics.Dispose();$bitmap.Dispose()}
}finally{
 Stop-Panel
 Remove-Item Env:DASTE_NATIVE_PANEL -ErrorAction SilentlyContinue
 Remove-Item Env:DASTE_OPEN_ON_START -ErrorAction SilentlyContinue
}
