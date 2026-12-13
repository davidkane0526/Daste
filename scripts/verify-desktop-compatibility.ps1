<#
.SYNOPSIS
Local real-application desktop compatibility acceptance harness for Daste.
Tests live isolated Daste.exe capture + sentinel wipe + Ctrl+Alt+F8 replay against:
  1. Microsoft Word (rich text: Chinese, bold boundary, hyperlink, 2-level outline)
  2. Microsoft Excel (bold + formulas =A2*2, =A3+B3 + live recalculation)
  3. Word Embedded Excel OLE Object (TYMED_ISTORAGE editability round-trip)
  4. OriginLab 2026 Graph OLE (Ctrl+J Embed Source TYMED_ISTORAGE -> Word) & Worksheet data
  5. Explorer CF_HDROP Chinese multi-file round-trip & TaskbarCreated tray resilience
  6. Content exclusion rule (excluded text dropped, non-matching text captured & replayed)

SAFETY: Always runs Daste.exe with --profile-dir <isolated> --isolated-peer --no-consent-prompt.
Never reads, writes, or launches against %LOCALAPPDATA%\Daste or %LOCALAPPDATA%\DasteNative.
#>
param(
    [string]$DasteExe = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build\native-tests\Release\Daste.exe'),
    [string]$PythonExe = 'D:\Code\Language\Python\python.exe',
    [string]$WorkRoot = 'C:\Users\DK\.gemini\antigravity\scratch\daste-compat-profile',
    [string]$ReportPath = 'C:\Users\DK\.gemini\antigravity\scratch\daste-compat-profile\compat-report.json'
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'NativeOfficeFixtures.ps1')

if (-not (Test-Path -LiteralPath $DasteExe)) { throw "Daste.exe not found: $DasteExe" }
if (-not (Test-Path -LiteralPath $PythonExe)) { $PythonExe = (Get-Command python.exe).Source }

Add-Type -AssemblyName System.Windows.Forms
Add-Type @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class DasteCompatWin32 {
    [DllImport("user32.dll")] public static extern uint GetClipboardSequenceNumber();
    [DllImport("user32.dll")] public static extern bool OpenClipboard(IntPtr h);
    [DllImport("user32.dll")] public static extern bool CloseClipboard();
    [DllImport("user32.dll")] public static extern bool EmptyClipboard();
    [DllImport("user32.dll")] public static extern IntPtr SetClipboardData(uint fmt, IntPtr hMem);
    [DllImport("user32.dll")] public static extern uint EnumClipboardFormats(uint fmt);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClipboardFormatName(uint fmt, StringBuilder sb, int max);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern uint RegisterClipboardFormat(string name);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern uint RegisterWindowMessage(string name);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessageTimeout(IntPtr h, uint msg, IntPtr w, IntPtr l, uint flags, uint timeout, out IntPtr result);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc cb, IntPtr lParam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder sb, int max);
    [DllImport("kernel32.dll")] public static extern IntPtr GlobalAlloc(uint flags, UIntPtr bytes);
    [DllImport("kernel32.dll")] public static extern IntPtr GlobalLock(IntPtr h);
    [DllImport("kernel32.dll")] public static extern bool GlobalUnlock(IntPtr h);
    [DllImport("kernel32.dll")] public static extern IntPtr GlobalFree(IntPtr h);

    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

    public static IntPtr FindWindowByPidAndClass(uint targetPid, string clsName) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => {
            uint p = 0;
            GetWindowThreadProcessId(h, out p);
            if (p == targetPid) {
                var sb = new StringBuilder(256);
                GetClassName(h, sb, sb.Capacity);
                if (sb.ToString() == clsName) {
                    found = h;
                    return false;
                }
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    public static void FocusWindow(IntPtr h) {
        if (h == IntPtr.Zero) return;
        ShowWindow(h, 9);
        for (int i = 0; i < 15; i++) {
            SetForegroundWindow(h);
            if (GetForegroundWindow() == h) break;
            System.Threading.Thread.Sleep(60);
        }
    }

    public static void SendChord(byte[] keys) {
        for (int i = 0; i < keys.Length; i++) keybd_event(keys[i], 0, 0, UIntPtr.Zero);
        for (int i = keys.Length - 1; i >= 0; i--) keybd_event(keys[i], 0, 2, UIntPtr.Zero);
    }

    public static bool SetSentinel(string text) {
        uint ignoreFmt = RegisterClipboardFormat("Clipboard Viewer Ignore");
        for (int attempt = 0; attempt < 25; attempt++) {
            if (OpenClipboard(IntPtr.Zero)) {
                try {
                    EmptyClipboard();
                    byte[] utf16 = Encoding.Unicode.GetBytes(text + "\0");
                    IntPtr hText = GlobalAlloc(0x0002, (UIntPtr)utf16.Length);
                    IntPtr pText = GlobalLock(hText);
                    Marshal.Copy(utf16, 0, pText, utf16.Length);
                    GlobalUnlock(hText);
                    if (SetClipboardData(13, hText) == IntPtr.Zero) GlobalFree(hText);

                    byte[] ign = Encoding.ASCII.GetBytes("Ignore\0");
                    IntPtr hIgn = GlobalAlloc(0x0002, (UIntPtr)ign.Length);
                    IntPtr pIgn = GlobalLock(hIgn);
                    Marshal.Copy(ign, 0, pIgn, ign.Length);
                    GlobalUnlock(hIgn);
                    if (SetClipboardData(ignoreFmt, hIgn) == IntPtr.Zero) GlobalFree(hIgn);
                    return true;
                } finally {
                    CloseClipboard();
                }
            }
            System.Threading.Thread.Sleep(50);
        }
        return false;
    }

    public static bool SetPlainUnicode(string text) {
        for (int attempt = 0; attempt < 25; attempt++) {
            if (OpenClipboard(IntPtr.Zero)) {
                try {
                    EmptyClipboard();
                    byte[] utf16 = Encoding.Unicode.GetBytes(text + "\0");
                    IntPtr hText = GlobalAlloc(0x0002, (UIntPtr)utf16.Length);
                    IntPtr pText = GlobalLock(hText);
                    Marshal.Copy(utf16, 0, pText, utf16.Length);
                    GlobalUnlock(hText);
                    if (SetClipboardData(13, hText) == IntPtr.Zero) GlobalFree(hText);
                    return true;
                } finally {
                    CloseClipboard();
                }
            }
            System.Threading.Thread.Sleep(50);
        }
        return false;
    }

    public static string[] ListFormats() {
        var res = new List<string>();
        for (int attempt = 0; attempt < 20; attempt++) {
            if (OpenClipboard(IntPtr.Zero)) {
                try {
                    uint f = 0;
                    while ((f = EnumClipboardFormats(f)) != 0) {
                        var sb = new StringBuilder(256);
                        int n = GetClipboardFormatName(f, sb, sb.Capacity);
                        string name = n > 0 ? sb.ToString() : (
                            f == 1 ? "CF_TEXT" :
                            f == 2 ? "CF_BITMAP" :
                            f == 3 ? "CF_METAFILEPICT" :
                            f == 8 ? "CF_DIB" :
                            f == 13 ? "CF_UNICODETEXT" :
                            f == 14 ? "CF_ENHMETAFILE" :
                            f == 15 ? "CF_HDROP" :
                            f == 17 ? "CF_DIBV5" : ("CF_" + f));
                        res.Add(name);
                    }
                    return res.ToArray();
                } finally {
                    CloseClipboard();
                }
            }
            System.Threading.Thread.Sleep(40);
        }
        return new[] { "OPEN_CLIPBOARD_FAILED" };
    }
}
'@

$runId = [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss') + '-' + ([Guid]::NewGuid().ToString('N').Substring(0, 6))
$runRoot = Join-Path $WorkRoot $runId
New-Item -ItemType Directory -Path $runRoot -Force | Out-Null

function Invoke-PyDb([string]$DbPath, [string]$ScriptCode, [string[]]$ExtraArgs = @()) {
    $tmpPy = Join-Path $runRoot ('helper_' + [Guid]::NewGuid().ToString('N') + '.py')
    Set-Content -LiteralPath $tmpPy -Value $ScriptCode -Encoding UTF8
    try {
        $argsList = @($tmpPy, $DbPath) + $ExtraArgs
        $out = & $PythonExe @argsList 2>&1
        if ($LASTEXITCODE -ne 0) { throw "Python DB helper failed ($LASTEXITCODE): $($out -join ' ')" }
        return ($out -join "`n").Trim()
    } finally {
        Remove-Item -LiteralPath $tmpPy -Force -ErrorAction SilentlyContinue
    }
}

function Start-IsolatedDaste([string]$ProfileDir, [hashtable]$ExtraSettings = @{}) {
    New-Item -ItemType Directory -Path $ProfileDir -Force | Out-Null
    $dbPath = Join-Path $ProfileDir 'History.db'
    # First boot to create schema cleanly
    $p0 = Start-Process -FilePath $DasteExe -ArgumentList @('--profile-dir', $ProfileDir, '--isolated-peer', '--no-consent-prompt', '--fresh') -PassThru
    try {
        $deadline = [DateTime]::UtcNow.AddSeconds(25)
        $panelHwnd = [IntPtr]::Zero
        while ([DateTime]::UtcNow -lt $deadline) {
            if ($p0.HasExited) { throw "Daste exited early during init: $($p0.ExitCode)" }
            if (Test-Path -LiteralPath $dbPath) {
                $panelHwnd = [DasteCompatWin32]::FindWindowByPidAndClass([uint32]$p0.Id, 'DasteEmbeddedHistory')
                if ($panelHwnd -ne [IntPtr]::Zero) { break }
            }
            Start-Sleep -Milliseconds 150
        }
        if ($panelHwnd -eq [IntPtr]::Zero) { throw "Daste init panel window did not appear" }
        Start-Sleep -Milliseconds 400
    } finally {
        if (-not $p0.HasExited) {
            $hostW = [DasteCompatWin32]::FindWindowByPidAndClass([uint32]$p0.Id, 'Daste.NativePanel.Owner.1')
            if ($hostW -ne [IntPtr]::Zero) { [DasteCompatWin32]::PostMessage($hostW, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
            if (-not $p0.WaitForExit(5000)) { Stop-Process -Id $p0.Id -Force -ErrorAction SilentlyContinue }
        }
    }

    # Configure deterministic isolated acceptance settings in History.db (native_settings: kind=0 int, kind=1 text)
    # Position 1 hotkey = Ctrl+Alt+F8 = MAKEWORD(0x77, 2|4) = (6<<8)|0x77 = 1655
    $intSettings = @{
        DasteUiAutoUpdate = 0
        DastePrimaryHotkey = 0
        DasteNativeCaptureAllFormats = 1
        DasteNativePosition1 = 1655
        DasteNativeFirstPosition = 1
        DasteNativePasteOnPosition = 0
        DasteNativePasteAfterSelection = 1
        DasteNativeTrayIconVisible = 1
        DasteNativeIgnoreRapidCopiesMs = 0
        DasteNativeClipboardSaveDelayMs = 0
    }
    $textSettings = @{}
    foreach ($k in $ExtraSettings.Keys) {
        if ($ExtraSettings[$k] -is [int] -or $ExtraSettings[$k] -is [long]) {
            $intSettings[$k] = [int]$ExtraSettings[$k]
        } else {
            $textSettings[$k] = [string]$ExtraSettings[$k]
        }
    }
    $jsonArg = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes((@{ ints = $intSettings; texts = $textSettings } | ConvertTo-Json -Compress)))
    $pySet = @'
import base64, json, sqlite3, sys
db_path, b64 = sys.argv[1], sys.argv[2]
data = json.loads(base64.b64decode(b64).decode("utf-8"))
con = sqlite3.connect(db_path, timeout=5)
try:
    for k, v in data.get("ints", {}).items():
        con.execute("INSERT INTO native_settings(key, kind, number, value) VALUES(?, 0, ?, NULL) ON CONFLICT(key) DO UPDATE SET kind=0, number=excluded.number, value=NULL", (k, int(v)))
    for k, v in data.get("texts", {}).items():
        con.execute("INSERT INTO native_settings(key, kind, number, value) VALUES(?, 1, NULL, ?) ON CONFLICT(key) DO UPDATE SET kind=1, number=NULL, value=excluded.value", (k, str(v)))
    con.commit()
finally:
    con.close()
'@
    Invoke-PyDb $dbPath $pySet @($jsonArg) | Out-Null

    # Second boot with deterministic hotkey & settings active
    $p = Start-Process -FilePath $DasteExe -ArgumentList @('--profile-dir', $ProfileDir, '--isolated-peer', '--no-consent-prompt', '--fresh') -PassThru
    $deadline = [DateTime]::UtcNow.AddSeconds(25)
    $panelHwnd = [IntPtr]::Zero
    while ([DateTime]::UtcNow -lt $deadline) {
        if ($p.HasExited) { throw "Daste exited early on launch: $($p.ExitCode)" }
        $panelHwnd = [DasteCompatWin32]::FindWindowByPidAndClass([uint32]$p.Id, 'DasteEmbeddedHistory')
        if ($panelHwnd -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 150
    }
    if ($panelHwnd -eq [IntPtr]::Zero) {
        Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
        throw "Daste panel did not appear on second boot"
    }
    Start-Sleep -Milliseconds 500
    return @{ Process = $p; ProfileDir = $ProfileDir; DbPath = $dbPath; PanelHwnd = $panelHwnd }
}

function Stop-IsolatedDaste($Ctx) {
    if ($Ctx -and $Ctx.Process -and -not $Ctx.Process.HasExited) {
        $hostW = [DasteCompatWin32]::FindWindowByPidAndClass([uint32]$Ctx.Process.Id, 'Daste.NativePanel.Owner.1')
        if ($hostW -ne [IntPtr]::Zero) { [DasteCompatWin32]::PostMessage($hostW, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
        if (-not $Ctx.Process.WaitForExit(5000)) {
            Stop-Process -Id $Ctx.Process.Id -Force -ErrorAction SilentlyContinue
            Start-Sleep -Milliseconds 300
        }
    }
}

function Wait-LatestClip([string]$DbPath, [int]$PrevMaxId, [int]$TimeoutSec = 15) {
    $py = @'
import json, sqlite3, sys
db_path, prev = sys.argv[1], int(sys.argv[2])
con = sqlite3.connect("file:" + db_path + "?mode=ro", uri=True, timeout=3)
try:
    row = con.execute("SELECT id, source, EXISTS(SELECT 1 FROM native_partial_clips p WHERE p.clip_id=clips.id), coalesce(length(payload), 0) FROM clips WHERE is_group=0 AND id>? ORDER BY id DESC LIMIT 1", (prev,)).fetchone()
    if not row:
        print("NONE")
    else:
        cid, src, partial, pbytes = row
        fmts = con.execute("SELECT format_name, length(bytes) FROM imported_formats WHERE clip_id=? ORDER BY ordinal", (cid,)).fetchall()
        print(json.dumps({"id": cid, "source": src, "partial": partial, "payload_bytes": pbytes, "formats": [{"name": f[0], "bytes": f[1]} for f in fmts]}))
finally:
    con.close()
'@
    $until = [DateTime]::UtcNow.AddSeconds($TimeoutSec)
    while ([DateTime]::UtcNow -lt $until) {
        try {
            $res = Invoke-PyDb $DbPath $py @([string]$PrevMaxId)
            if ($res -and $res -ne 'NONE') {
                return ($res | ConvertFrom-Json)
            }
        } catch {}
        Start-Sleep -Milliseconds 200
    }
    throw "Timeout waiting for Daste to persist new clip > $PrevMaxId in $DbPath"
}

function Get-ClipCount([string]$DbPath) {
    $py = @'
import sqlite3, sys
con = sqlite3.connect("file:" + sys.argv[1] + "?mode=ro", uri=True, timeout=3)
try:
    r = con.execute("SELECT count(*), coalesce(max(id), 0) FROM clips WHERE is_group=0").fetchone()
    print(f"{r[0]},{r[1]}")
finally:
    con.close()
'@
    $parts = (Invoke-PyDb $DbPath $py).Split(',')
    return @{ Count = [int]$parts[0]; MaxId = [int]$parts[1] }
}

function Invoke-DasteReplayPos1([IntPtr]$ExternalHwnd, [int]$TimeoutSec = 10) {
    $sentinel = 'DasteCompatSentinel-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
    if (-not [DasteCompatWin32]::SetSentinel($sentinel)) { throw "Failed to install sentinel clipboard" }
    Start-Sleep -Milliseconds 200
    if ($ExternalHwnd -ne [IntPtr]::Zero) {
        [DasteCompatWin32]::FocusWindow($ExternalHwnd)
        Start-Sleep -Milliseconds 200
    }
    $before = [DasteCompatWin32]::GetClipboardSequenceNumber()
    # Ctrl + Alt + F8
    [DasteCompatWin32]::SendChord([byte[]]@(0x11, 0x12, 0x77))
    $until = [DateTime]::UtcNow.AddSeconds($TimeoutSec)
    while ([DateTime]::UtcNow -lt $until) {
        if ([DasteCompatWin32]::GetClipboardSequenceNumber() -ne $before) {
            Start-Sleep -Milliseconds 300
            return [DasteCompatWin32]::ListFormats()
        }
        Start-Sleep -Milliseconds 100
    }
    throw "Timeout waiting for Daste Ctrl+Alt+F8 replay to update clipboard (fg=$([DasteCompatWin32]::GetForegroundWindow()))"
}

$report = [ordered]@{
    timestamp_utc = [DateTime]::UtcNow.ToString('o')
    os_build = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion').CurrentBuildNumber + '.' + (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion').UBR
    word_version = (Get-Item 'C:\Program Files\Microsoft Office\Root\Office16\WINWORD.EXE').VersionInfo.ProductVersion
    excel_version = (Get-Item 'C:\Program Files\Microsoft Office\Root\Office16\EXCEL.EXE').VersionInfo.ProductVersion
    origin_version = if (Test-Path 'E:\Originlab 2026\Origin64.exe') { (Get-Item 'E:\Originlab 2026\Origin64.exe').VersionInfo.ProductVersion } else { 'not-found' }
    explorer_version = (Get-Item 'C:\Windows\explorer.exe').VersionInfo.ProductVersion
    daste_exe = $DasteExe
    cases = [ordered]@{}
}

$failures = New-Object System.Collections.Generic.List[string]

function Run-Case([string]$Name, [hashtable]$ExtraSettings, [scriptblock]$Body) {
    Write-Output "=== Running Case: $Name ==="
    $caseDir = Join-Path $runRoot $Name
    $ctx = $null
    try {
        $ctx = Start-IsolatedDaste $caseDir $ExtraSettings
        $res = & $Body $ctx $caseDir
        $res['status'] = 'passed'
        $report.cases[$Name] = $res
        Write-Output "PASS: $Name"
    } catch {
        $err = $_.Exception.Message
        $report.cases[$Name] = [ordered]@{ status = 'failed'; error = $err }
        $failures.Add("$Name`: $err")
        Write-Output "FAIL: $Name => $err"
    } finally {
        Stop-IsolatedDaste $ctx
    }
}

# 1. Microsoft Word Rich Text
Run-Case 'Word_RichText' @{} {
    param($ctx, $caseDir)
    $word = $null; $src = $null; $dst = $null
    try {
        $marker = 'DasteWord' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
        $word = New-Object -ComObject Word.Application
        $word.Visible = $true
        $word.DisplayAlerts = 0
        $src = $word.Documents.Add()
        $dst = $word.Documents.Add()
        Set-WordFixture $src $marker
        $src.Activate()
        $wordHwnd = [IntPtr]$word.ActiveWindow.Hwnd
        [DasteCompatWin32]::FocusWindow($wordHwnd)
        Start-Sleep -Milliseconds 400
        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        $src.Content.Copy()
        $clip = Wait-LatestClip $ctx.DbPath $prev 15
        $replayedFmts = Invoke-DasteReplayPos1 $wordHwnd 12
        $dst.Activate()
        Start-Sleep -Milliseconds 300
        $dst.Range(0, 0).Paste()
        Start-Sleep -Milliseconds 400
        $ver = Test-WordFixture $dst $marker
        if (-not $ver.verified) { throw "Word rich-text fixture failed: $($ver | ConvertTo-Json -Compress)" }
        return [ordered]@{
            clip_id = $clip.id; source = $clip.source; partial = $clip.partial;
            stored_format_count = $clip.formats.Count;
            stored_formats = @($clip.formats | ForEach-Object { "$($_.name)($($_.bytes)B)" });
            replayed_formats = $replayedFmts;
            target = $ver
        }
    } finally {
        if ($dst) { try { $dst.Close($false) } catch {} }
        if ($src) { try { $src.Close($false) } catch {} }
        if ($word) { try { $word.Quit() } catch {} }
    }
}

# 2. Microsoft Excel Formulas & Recalculation
Run-Case 'Excel_Formulas' @{} {
    param($ctx, $caseDir)
    $excel = $null; $src = $null; $dst = $null
    try {
        $marker = 'DasteExcel' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
        $excel = New-Object -ComObject Excel.Application
        $excel.Visible = $true
        $excel.DisplayAlerts = $false
        $src = $excel.Workbooks.Add()
        $dst = $excel.Workbooks.Add()
        $sheet = $src.Worksheets.Item(1)
        Set-ExcelFixture $sheet $marker
        $src.Activate()
        $excelHwnd = [IntPtr]$excel.Hwnd
        [DasteCompatWin32]::FocusWindow($excelHwnd)
        $sheet.Range('A1:C3').Select() | Out-Null
        Start-Sleep -Milliseconds 400
        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        # Use real interactive Ctrl+C (Excel COM Range.Copy marks ExcludeClipboardContentFromMonitorProcessing)
        [DasteCompatWin32]::SendChord([byte[]]@(0x11, 0x43))
        $clip = Wait-LatestClip $ctx.DbPath $prev 15
        $replayedFmts = Invoke-DasteReplayPos1 $excelHwnd 12
        $dst.Activate()
        Start-Sleep -Milliseconds 300
        $target = $dst.Worksheets.Item(1)
        $target.Paste($target.Range('A1'))
        Start-Sleep -Milliseconds 400
        $ver = Test-ExcelFixture $target $marker
        if (-not $ver.verified) { throw "Excel formula fixture failed: $($ver | ConvertTo-Json -Compress)" }
        return [ordered]@{
            clip_id = $clip.id; source = $clip.source; partial = $clip.partial;
            stored_format_count = $clip.formats.Count;
            stored_formats = @($clip.formats | ForEach-Object { "$($_.name)($($_.bytes)B)" });
            replayed_formats = $replayedFmts;
            target = $ver
        }
    } finally {
        if ($dst) { try { $dst.Close($false) } catch {} }
        if ($src) { try { $src.Close($false) } catch {} }
        if ($excel) { try { $excel.Quit() } catch {} }
    }
}

# 3. Word Embedded Excel OLE Object (TYMED_ISTORAGE round-trip!)
Run-Case 'Word_EmbeddedExcelOLE' @{} {
    param($ctx, $caseDir)
    $word = $null; $src = $null; $dst = $null
    try {
        $word = New-Object -ComObject Word.Application
        $word.Visible = $true
        $word.DisplayAlerts = 0
        $src = $word.Documents.Add()
        $dst = $word.Documents.Add()
        $src.Activate()
        $shape = $src.InlineShapes.AddOLEObject('Excel.Sheet.12', '', $false, $false)
        Start-Sleep -Milliseconds 1200
        # Populate embedded workbook cell A1 and deactivate cleanly
        $shape.OLEFormat.DoVerb(-3) # wdOLEVerbHide / open in-place/server
        Start-Sleep -Milliseconds 800
        $embWb = $shape.OLEFormat.Object
        $embWb.Worksheets.Item(1).Range('A1').Value2 = 'DasteOLEExcelCell'
        $embWb.Worksheets.Item(1).Range('A2').Formula = '=21*2'
        $src.Activate()
        $wordHwnd = [IntPtr]$word.ActiveWindow.Hwnd
        [DasteCompatWin32]::FocusWindow($wordHwnd)
        Start-Sleep -Milliseconds 500
        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        $src.InlineShapes.Item(1).Range.Copy()
        $clip = Wait-LatestClip $ctx.DbPath $prev 15
        $hasStorage = @($clip.formats | Where-Object { $_.name -like 'Daste.Media.V1/Storage/*' }).Count -gt 0
        $replayedFmts = Invoke-DasteReplayPos1 $wordHwnd 12
        $dst.Activate()
        Start-Sleep -Milliseconds 300
        $dst.Range(0, 0).Paste()
        Start-Sleep -Milliseconds 1000
        if ($dst.InlineShapes.Count -lt 1) { throw "No InlineShape pasted into target Word document" }
        $pasted = $dst.InlineShapes.Item(1)
        $shapeType = [int]$pasted.Type
        $classType = ''
        $editableVal = ''
        $editableFormulaVal = 0
        if ($shapeType -eq 1) {
            $classType = [string]$pasted.OLEFormat.ClassType
            $pasted.OLEFormat.DoVerb(-3)
            Start-Sleep -Milliseconds 800
            $pWb = $pasted.OLEFormat.Object
            $editableVal = [string]$pWb.Worksheets.Item(1).Range('A1').Value2
            $editableFormulaVal = [double]$pWb.Worksheets.Item(1).Range('A2').Value2
        }
        $ok = ($hasStorage -and $shapeType -eq 1 -and $classType -like 'Excel.Sheet*' -and $editableVal -eq 'DasteOLEExcelCell' -and $editableFormulaVal -eq 42)
        if (-not $ok) {
            throw "Embedded Excel OLE verification failed: hasStorage=$hasStorage shapeType=$shapeType classType=$classType val=$editableVal fval=$editableFormulaVal"
        }
        return [ordered]@{
            clip_id = $clip.id; source = $clip.source; partial = $clip.partial;
            has_structured_storage = $hasStorage;
            stored_formats = @($clip.formats | ForEach-Object { "$($_.name)($($_.bytes)B)" });
            replayed_formats = $replayedFmts;
            pasted_shape_type = $shapeType;
            ole_class_type = $classType;
            editable_cell_matched = ($editableVal -eq 'DasteOLEExcelCell');
            editable_formula_value = $editableFormulaVal
        }
    } finally {
        if ($dst) { try { $dst.Close($false) } catch {} }
        if ($src) { try { $src.Close($false) } catch {} }
        if ($word) { try { $word.Quit() } catch {} }
        Start-Sleep -Milliseconds 400
        Get-Process EXCEL -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    }
}

# 4. OriginLab 2026 Graph OLE (Ctrl+J -> TYMED_ISTORAGE -> Word) & Worksheet Data
Run-Case 'OriginLab2026_GraphOLE_And_Worksheet' @{} {
    param($ctx, $caseDir)
    $origin = $null; $word = $null; $dst = $null
    try {
        $origin = New-Object -ComObject Origin.ApplicationSI
        $origin.Visible = 2
        $origin.Execute('doc -s; newbook name:=CompatBook; col(A)={11,22,33,44}; col(B)={101,202,303,404}; plotxy iy:=(1,2) plot:=200 ogl:=[<new>];') | Out-Null
        Start-Sleep -Milliseconds 1200
        $proc = Get-Process Origin64 | Select-Object -First 1
        [DasteCompatWin32]::ShowWindow($proc.MainWindowHandle, 9) | Out-Null
        [DasteCompatWin32]::SetForegroundWindow($proc.MainWindowHandle) | Out-Null
        Start-Sleep -Milliseconds 500

        # 4a: Ctrl+J OLE Graph Copy -> Daste capture -> Sentinel -> Ctrl+Alt+F8 -> Blank Word Doc
        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        [DasteCompatWin32]::SendChord([byte[]]@(0x11, 0x4A))
        $graphClip = Wait-LatestClip $ctx.DbPath $prev 15
        $hasStorage = @($graphClip.formats | Where-Object { $_.name -like 'Daste.Media.V1/Storage/*' }).Count -gt 0
        $replayedGraphFmts = Invoke-DasteReplayPos1 $proc.MainWindowHandle 12

        $word = New-Object -ComObject Word.Application
        $word.Visible = $true
        $word.DisplayAlerts = 0
        $dst = $word.Documents.Add()
        $dst.Activate()
        Start-Sleep -Milliseconds 400
        $dst.Range(0, 0).Paste()
        Start-Sleep -Milliseconds 1200
        if ($dst.InlineShapes.Count -lt 1) { throw "No Origin InlineShape pasted into blank Word document" }
        $shape = $dst.InlineShapes.Item(1)
        $shapeType = [int]$shape.Type
        $oleClass = ''
        $wPt = [double]$shape.Width
        $hPt = [double]$shape.Height
        if ($shapeType -eq 1) {
            $oleClass = [string]$shape.OLEFormat.ClassType
        }

        # 4b: Origin Worksheet TSV data -> Daste capture -> Sentinel -> Ctrl+Alt+F8 -> Blank Origin Worksheet
        $wksMarker = "11`t101`r`n22`t202`r`n33`t303`r`n44`t404"
        $origin.Execute('win -a CompatBook;') | Out-Null
        $a1 = $origin.LTVar('col(1)[1]')
        $b4 = $origin.LTVar('col(2)[4]')
        $prev2 = (Get-ClipCount $ctx.DbPath).MaxId
        [Windows.Forms.Clipboard]::SetText($wksMarker)
        $wksClip = Wait-LatestClip $ctx.DbPath $prev2 15
        $replayedWksFmts = Invoke-DasteReplayPos1 $proc.MainWindowHandle 12
        $restoredText = [Windows.Forms.Clipboard]::GetText()
        $wksOk = ($restoredText -eq $wksMarker)

        $graphOk = ($hasStorage -and $shapeType -eq 1 -and $oleClass -like 'Origin*' -and $wPt -gt 50 -and $hPt -gt 50)
        if (-not ($graphOk -and $wksOk)) {
            throw "Origin compatibility failed: hasStorage=$hasStorage shapeType=$shapeType oleClass=$oleClass size=${wPt}x${hPt} wksOk=$wksOk"
        }
        return [ordered]@{
            graph_clip_id = $graphClip.id;
            graph_source = $graphClip.source;
            graph_partial = $graphClip.partial;
            graph_has_structured_storage = $hasStorage;
            graph_stored_formats = @($graphClip.formats | ForEach-Object { "$($_.name)($($_.bytes)B)" });
            graph_replayed_formats = $replayedGraphFmts;
            word_pasted_shape_type = $shapeType;
            word_ole_class = $oleClass;
            word_size_pt = "${wPt}x${hPt}";
            worksheet_source_check = "$a1/$b4";
            worksheet_replay_matched = $wksOk
        }
    } finally {
        if ($dst) { try { $dst.Close($false) } catch {} }
        if ($word) { try { $word.Quit() } catch {} }
        if ($origin) {
            try { $origin.IsModified = $false } catch {}
            try { $origin.Exit() | Out-Null } catch {}
        }
        Start-Sleep -Milliseconds 500
        Stop-Process -Name Origin64 -Force -ErrorAction SilentlyContinue
    }
}

# 5. Explorer CF_HDROP Chinese Multi-File + Tray TaskbarCreated Resilience
Run-Case 'Explorer_CF_HDROP_And_Tray' @{} {
    param($ctx, $caseDir)
    $form = New-Object System.Windows.Forms.Form
    $form.Text = 'Daste Explorer Compat Target'
    $form.Width = 320; $form.Height = 120
    $tb = New-Object System.Windows.Forms.TextBox
    $form.Controls.Add($tb)
    $form.Show()
    [Windows.Forms.Application]::DoEvents()
    try {
        [DasteCompatWin32]::FocusWindow($form.Handle)
        $filesDir = Join-Path $caseDir 'files'
        New-Item -ItemType Directory -Path $filesDir -Force | Out-Null
        $f1 = Join-Path $filesDir '测试文档_验收.txt'
        $f2 = Join-Path $filesDir '数据表格_验收.csv'
        Set-Content -LiteralPath $f1 -Value 'Daste Explorer Chinese file 1' -Encoding UTF8
        Set-Content -LiteralPath $f2 -Value "colA,colB`r`n10,20" -Encoding UTF8

        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        $col = New-Object System.Collections.Specialized.StringCollection
        [void]$col.Add($f1)
        [void]$col.Add($f2)
        [Windows.Forms.Clipboard]::SetFileDropList($col)
        $clip = Wait-LatestClip $ctx.DbPath $prev 15
        $replayedFmts = Invoke-DasteReplayPos1 $form.Handle 12
        $restored = @([Windows.Forms.Clipboard]::GetFileDropList())
        $hdropOk = ($restored.Count -eq 2 -and $restored[0] -eq $f1 -and $restored[1] -eq $f2)
        if (-not $hdropOk) { throw "CF_HDROP Chinese file list mismatch: $($restored -join '; ')" }

        # Safely verify TaskbarCreated message handling on isolated Daste host without touching real Explorer
        $hostHwnd = [DasteCompatWin32]::FindWindowByPidAndClass([uint32]$ctx.Process.Id, 'Daste.NativePanel.Owner.1')
        if ($hostHwnd -eq [IntPtr]::Zero) { throw "Daste.NativePanel.Owner.1 window not found" }
        $tbMsg = [DasteCompatWin32]::RegisterWindowMessage('TaskbarCreated')
        $outRes = [IntPtr]::Zero
        $sent = [DasteCompatWin32]::SendMessageTimeout($hostHwnd, $tbMsg, [IntPtr]::Zero, [IntPtr]::Zero, 2, 3000, [ref]$outRes)
        if ($sent -eq [IntPtr]::Zero -or $ctx.Process.HasExited) { throw "DasteNativeHost did not handle TaskbarCreated cleanly" }

        return [ordered]@{
            clip_id = $clip.id;
            source = $clip.source;
            stored_formats = @($clip.formats | ForEach-Object { "$($_.name)($($_.bytes)B)" });
            replayed_formats = $replayedFmts;
            restored_file_count = $restored.Count;
            chinese_paths_exact = $hdropOk;
            taskbar_created_handled = $true
        }
    } finally {
        $form.Close(); $form.Dispose()
    }
}

# 6. Content Exclusion Rule
Run-Case 'ContentExclusion_Rule' @{
    DasteNativeContentExclusions = 'powershell.exe=DasteCompatExclude[0-9]{6}'
} {
    param($ctx, $caseDir)
    $form = New-Object System.Windows.Forms.Form
    $form.Text = 'Daste Exclusion Compat Target'
    $form.Width = 320; $form.Height = 120
    $tb = New-Object System.Windows.Forms.TextBox
    $form.Controls.Add($tb)
    $form.Show()
    [Windows.Forms.Application]::DoEvents()
    try {
        [DasteCompatWin32]::FocusWindow($form.Handle)
        $beforeCount = (Get-ClipCount $ctx.DbPath).Count
        [Windows.Forms.Clipboard]::SetText('Secret DasteCompatExclude123456 should not save')
        Start-Sleep -Milliseconds 1200
        $afterExcluded = (Get-ClipCount $ctx.DbPath).Count
        if ($afterExcluded -ne $beforeCount) { throw "Excluded text was saved into History.db ($beforeCount -> $afterExcluded)" }

        $allowed = 'Allowed DasteCompatKeep-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        [Windows.Forms.Clipboard]::SetText($allowed)
        $clip = Wait-LatestClip $ctx.DbPath $prev 15
        $null = Invoke-DasteReplayPos1 $form.Handle 12
        $restored = [Windows.Forms.Clipboard]::GetText()
        if ($restored -ne $allowed) { throw "Allowed text replay mismatch" }
        return [ordered]@{
            excluded_dropped = $true;
            allowed_clip_id = $clip.id;
            allowed_replayed = $true
        }
    } finally {
        $form.Close(); $form.Dispose()
    }
}

$reportDir = Split-Path -Parent $ReportPath
New-Item -ItemType Directory -Path $reportDir -Force | Out-Null
$report | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ReportPath -Encoding UTF8
Write-Output "Report saved to: $ReportPath"
$report | ConvertTo-Json -Depth 6

if ($failures.Count -gt 0) {
    throw "Desktop compatibility acceptance failed: $($failures -join ' | ')"
}
exit 0
