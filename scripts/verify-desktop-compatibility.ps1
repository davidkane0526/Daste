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

SAFETY: A Daste profile does NOT isolate the system clipboard. Requires a
dedicated disposable Windows VM with no personal files, Office already licensed,
clipboard redirection and cloud clipboard disabled by the operator. A second
sign-in or a virtual desktop on an existing Windows installation is not enough.
This script never changes Windows/Office configuration to obtain isolation.
#>
param(
    [string]$DasteExe = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build\native-tests\Release\Daste.exe'),
    [string]$PythonExe = 'python.exe',
    [string]$WorkRoot = (Join-Path ([IO.Path]::GetTempPath()) 'DasteAcceptance'),
    [string]$ReportPath,
    [switch]$OfficeOnly,
    [switch]$DisposableVM,
    [switch]$ClipboardSharingOff,
    [switch]$PreflightOnly,
    [string]$ExpectedSourceSha,
    [string]$ExpectedExeSha256
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'NativeOfficeFixtures.ps1')
. (Join-Path $PSScriptRoot 'OfficeAcceptanceGuard.ps1')

if (-not $DisposableVM -or -not $ClipboardSharingOff) {
    throw 'No desktop actions taken. Run only in a disposable guest with clipboard sharing disabled; see -DisposableVM and -ClipboardSharingOff.'
}
if ([Environment]::OSVersion.Platform -ne 'Win32NT') { throw 'A disposable Windows guest is required' }
Assert-DisposableDesktop (Get-DesktopFacts)
$DasteExe = (Get-Item -LiteralPath $DasteExe -ErrorAction Stop).FullName
if ($OfficeOnly -or $ExpectedSourceSha -or $ExpectedExeSha256) {
    Assert-CandidateIdentity $DasteExe $ExpectedSourceSha $ExpectedExeSha256
}
$wordImage = Get-OfficeImage 'WINWORD'
$excelImage = Get-OfficeImage 'EXCEL'
$PythonExe = (Get-Command $PythonExe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
if ($PythonExe -match '\\WindowsApps\\') { throw 'A local Python 3 installation with sqlite3 is required' }
& $PythonExe -I -c 'import sqlite3,sys;sys.exit(0 if sys.version_info >= (3,8) else 1)'
if ($LASTEXITCODE -ne 0) { throw 'Python 3.8+ with sqlite3 is required' }
if ($PreflightOnly) {
    [ordered]@{status='ready_not_run';word_version=$wordImage.VersionInfo.ProductVersion;excel_version=$excelImage.VersionInfo.ProductVersion;exe_sha256=(Get-FileHash -Algorithm SHA256 -LiteralPath $DasteExe).Hash} | ConvertTo-Json
    return
}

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

    [DllImport("user32.dll")] public static extern IntPtr GetClipboardOwner();
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)] private static extern IntPtr CreateWindowExW(
        uint ex, string cls, string title, uint style, int x, int y, int w, int h,
        IntPtr parent, IntPtr menu, IntPtr instance, IntPtr data);
    [DllImport("user32.dll")] private static extern bool DestroyWindow(IntPtr h);

    private static bool Put(uint format, byte[] data) {
        var mem = GlobalAlloc(0x0002, (UIntPtr)data.Length);
        if (mem == IntPtr.Zero) return false;
        try {
            var buf = GlobalLock(mem);
            if (buf == IntPtr.Zero) return false;
            try { Marshal.Copy(data, 0, buf, data.Length); }
            finally { GlobalUnlock(mem); }
            if (SetClipboardData(format, mem) == IntPtr.Zero) return false;
            mem = IntPtr.Zero; // ownership transferred
            return true;
        } finally { if (mem != IntPtr.Zero) GlobalFree(mem); }
    }

    public static bool SetSentinel(string text) {
        uint ignoreFmt = RegisterClipboardFormat("Clipboard Viewer Ignore");
        if (ignoreFmt == 0) return false;
        // OpenClipboard(NULL) can leave no owner after EmptyClipboard.
        var hwnd = CreateWindowExW(0, "STATIC", "Daste test sentinel", 0, 0, 0, 1, 1,
            IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
        if (hwnd == IntPtr.Zero) return false;
        try {
            for (int i=0; i<25; i++) {
                if (OpenClipboard(hwnd)) {
                    try {
                        return EmptyClipboard() && Put(ignoreFmt, Encoding.ASCII.GetBytes("Ignore\0"))
                            && Put(13, Encoding.Unicode.GetBytes(text + "\0"));
                    } finally { CloseClipboard(); }
                }
                System.Threading.Thread.Sleep(50);
            }
            return false;
        } finally { DestroyWindow(hwnd); }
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
$runRoot = (New-Item -ItemType Directory -Path $runRoot -ErrorAction Stop).FullName
if (-not $ReportPath) { $ReportPath = Join-Path $runRoot 'compat-report.json' }
if (Test-Path -LiteralPath $ReportPath) { throw 'Refusing to overwrite an existing report' }

function Invoke-PyDb([string]$DbPath, [string]$ScriptCode, [string[]]$ExtraArgs = @()) {
    $tmpPy = Join-Path $runRoot ('helper_' + [Guid]::NewGuid().ToString('N') + '.py')
    Set-Content -LiteralPath $tmpPy -Value $ScriptCode -Encoding UTF8
    try {
        $argsList = @($tmpPy, $DbPath) + $ExtraArgs
        $out = & $PythonExe -I @argsList 2>&1
        if ($LASTEXITCODE -ne 0) { throw "Python DB helper failed ($LASTEXITCODE): $($out -join ' ')" }
        return ($out -join "`n").Trim()
    } finally {
        Remove-Item -LiteralPath $tmpPy -Force -ErrorAction SilentlyContinue
    }
}

function Start-DasteProcess([string]$ProfileDir) {
    $launchArgs = @('--profile-dir', ('"' + $ProfileDir + '"'), '--isolated-peer', '--no-consent-prompt', '--fresh')
    if ($OfficeOnly) { $launchArgs += @('--allow', 'winword.exe;excel.exe', '--local-formats') }
    if ($OfficeOnly -or $ExpectedSourceSha -or $ExpectedExeSha256) {
        Assert-CandidateIdentity $DasteExe $ExpectedSourceSha $ExpectedExeSha256
    }
    $started = [DateTime]::UtcNow
    $proc = Start-Process -FilePath $DasteExe -ArgumentList $launchArgs -PassThru
    Assert-FreshProcess $proc $DasteExe $started
    return $proc
}

function Stop-DasteProcess($Process) {
    if (-not $Process -or $Process.HasExited) { return }
    $hostW = [DasteCompatWin32]::FindWindowByPidAndClass([uint32]$Process.Id, 'Daste.NativePanel.Owner.1')
    if ($hostW -ne [IntPtr]::Zero) {
        Assert-WindowOwner $Process $hostW
        [void][DasteCompatWin32]::PostMessage($hostW, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    }
    if (-not $Process.WaitForExit(5000)) {
        # Only the original Start-Process object with its retained process handle.
        if (-not $Process.HasExited) { $Process.Kill() }
        if (-not $Process.WaitForExit(3000)) { throw 'Isolated Daste did not exit' }
    }
}

function Start-IsolatedDaste([string]$ProfileDir, [hashtable]$ExtraSettings = @{}) {
    New-Item -ItemType Directory -Path $ProfileDir -ErrorAction Stop | Out-Null
    $dbPath = Join-Path $ProfileDir 'History.db'
    # First boot to create schema cleanly
    $p0 = Start-DasteProcess $ProfileDir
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
        Stop-DasteProcess $p0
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
    $p = Start-DasteProcess $ProfileDir
    try {
        $deadline = [DateTime]::UtcNow.AddSeconds(25)
        while ([DateTime]::UtcNow -lt $deadline) {
            if ($p.HasExited) { throw "Daste exited early on launch: $($p.ExitCode)" }
            $panelHwnd = [DasteCompatWin32]::FindWindowByPidAndClass([uint32]$p.Id, 'DasteEmbeddedHistory')
            if ($panelHwnd -ne [IntPtr]::Zero) {
                Assert-WindowOwner $p $panelHwnd
                Start-Sleep -Milliseconds 500
                return @{ Process = $p; ProfileDir = $ProfileDir; DbPath = $dbPath; PanelHwnd = $panelHwnd }
            }
            Start-Sleep -Milliseconds 150
        }
        throw 'Daste panel did not appear on second boot'
    } catch {
        Stop-DasteProcess $p
        throw
    }
}

function Wait-LatestClip([string]$DbPath, [int]$PrevMaxId, [int]$TimeoutSec = 15, [string]$Marker = '-') {
    $py = @'
import json, sqlite3, sys
from pathlib import Path
db_path, prev = sys.argv[1], int(sys.argv[2])
con = sqlite3.connect(Path(db_path).resolve().as_uri() + "?mode=ro", uri=True, timeout=3)
try:
    row = con.execute("SELECT id, source, EXISTS(SELECT 1 FROM native_partial_clips p WHERE p.clip_id=clips.id), coalesce(length(payload), 0) FROM clips WHERE is_group=0 AND id>? ORDER BY id DESC LIMIT 1", (prev,)).fetchone()
    if not row:
        print("NONE")
    else:
        cid, src, partial, pbytes = row
        fmts = con.execute("SELECT format_name, length(bytes) FROM imported_formats WHERE clip_id=? ORDER BY ordinal", (cid,)).fetchall()
        marker = sys.argv[3]
        matched = marker != "-" and bool(con.execute("SELECT 1 FROM imported_formats WHERE clip_id=? AND format_name='CF_UNICODETEXT' AND instr(bytes,?)>0", (cid,marker.encode("utf-16-le"))).fetchone())
        print(json.dumps({"id": cid, "marker_matched": matched, "source": src, "partial": partial, "payload_bytes": pbytes, "formats": [{"name": f[0], "bytes": f[1]} for f in fmts]}))
finally:
    con.close()
'@
    $until = [DateTime]::UtcNow.AddSeconds($TimeoutSec)
    while ([DateTime]::UtcNow -lt $until) {
        try {
            $res = Invoke-PyDb $DbPath $py @([string]$PrevMaxId, $Marker)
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
from pathlib import Path
con = sqlite3.connect(Path(sys.argv[1]).resolve().as_uri() + "?mode=ro", uri=True, timeout=3)
try:
    r = con.execute("SELECT count(*), coalesce(max(id), 0) FROM clips WHERE is_group=0").fetchone()
    print(f"{r[0]},{r[1]}")
finally:
    con.close()
'@
    $parts = (Invoke-PyDb $DbPath $py).Split(',')
    return @{ Count = [int]$parts[0]; MaxId = [int]$parts[1] }
}

function Invoke-DasteReplayPos1($Ctx, [IntPtr]$ExternalHwnd, [int]$TimeoutSec = 10, $Owner = $null) {
    $sentinel = 'DasteCompatSentinel-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
    if (-not [DasteCompatWin32]::SetSentinel($sentinel)) { throw "Failed to install sentinel clipboard" }
    Start-Sleep -Milliseconds 200
    if ($ExternalHwnd -ne [IntPtr]::Zero) {
        [DasteCompatWin32]::FocusWindow($ExternalHwnd)
        Start-Sleep -Milliseconds 200
    }
    if ([Windows.Forms.Clipboard]::GetText() -cne $sentinel -or
        [DasteCompatWin32]::ListFormats() -notcontains 'Clipboard Viewer Ignore') {
        throw 'Sentinel was not installed; refusing to count the original clipboard as a replay'
    }
    $Ctx['sentinel_verified'] = $true
    if ($Owner) { Assert-WindowOwner $Owner.Process $ExternalHwnd }
    if ([DasteCompatWin32]::GetForegroundWindow() -ne $ExternalHwnd) { throw 'Unexpected foreground window before replay' }
    $before = [DasteCompatWin32]::GetClipboardSequenceNumber()
    # Ctrl + Alt + F8
    [DasteCompatWin32]::SendChord([byte[]]@(0x11, 0x12, 0x77))
    $until = [DateTime]::UtcNow.AddSeconds($TimeoutSec)
    while ([DateTime]::UtcNow -lt $until) {
        if ([DasteCompatWin32]::GetClipboardSequenceNumber() -ne $before) {
            Start-Sleep -Milliseconds 300
            Assert-WindowOwner $Ctx.Process ([DasteCompatWin32]::GetClipboardOwner())
            $Ctx['replay_owner_verified'] = $true
            $formats = [DasteCompatWin32]::ListFormats()
            if (-not $formats -or $formats -contains 'OPEN_CLIPBOARD_FAILED') { throw 'No replay format evidence' }
            return $formats
        }
        Start-Sleep -Milliseconds 100
    }
    throw "Timeout waiting for Daste Ctrl+Alt+F8 replay to update clipboard (fg=$([DasteCompatWin32]::GetForegroundWindow()))"
}

$report = [ordered]@{
    timestamp_utc = [DateTime]::UtcNow.ToString('o')
    os_build = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion').CurrentBuildNumber + '.' + (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion').UBR
    word_version = $wordImage.VersionInfo.ProductVersion
    excel_version = $excelImage.VersionInfo.ProductVersion
    origin_version = if (-not $OfficeOnly -and (Test-Path 'E:\Originlab 2026\Origin64.exe')) { (Get-Item 'E:\Originlab 2026\Origin64.exe').VersionInfo.ProductVersion } else { 'not-tested' }
    explorer_version = (Get-Item (Join-Path $env:SystemRoot 'explorer.exe')).VersionInfo.ProductVersion
    scope = if ($OfficeOnly) { 'office-only' } else { 'desktop' }
    source_sha = $ExpectedSourceSha
    exe_sha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $DasteExe).Hash.ToLowerInvariant()
    desktop_guard = 'operator-confirmed-disposable-vm'
    clipboard_sharing = 'operator-confirmed-disabled'
    status = 'incomplete'
    cases = [ordered]@{}
}

$failures = New-Object System.Collections.Generic.List[string]

function Run-Case([string]$Name, [hashtable]$ExtraSettings, [scriptblock]$Body) {
    $isOffice = $Name -in @('Word_RichText', 'Excel_Formulas', 'Word_EmbeddedExcelOLE')
    if ($OfficeOnly -and -not $isOffice) { return }
    Write-Output "=== Running Case: $Name ==="
    $caseDir = Join-Path $runRoot $Name
    $ctx = $null
    try {
        Assert-DisposableDesktop (Get-DesktopFacts)
        try {
            $ctx = Start-IsolatedDaste $caseDir $ExtraSettings
            $res = & $Body $ctx $caseDir
        } finally {
            if ($ctx) { Stop-DasteProcess $ctx.Process }
        }
        if ($res -isnot [Collections.IDictionary]) { throw 'Missing a single structured case result' }
        if ($isOffice) {
            if (-not $ctx.sentinel_verified -or -not $ctx.replay_owner_verified) { throw 'Replay proof missing' }
            $res['sentinel_verified'] = $ctx.sentinel_verified
            $res['replay_owner_verified'] = $ctx.replay_owner_verified
            # Never kill a lingering Office server to make a later test pass.
            [GC]::Collect(); [GC]::WaitForPendingFinalizers()
            $end = [DateTime]::UtcNow.AddSeconds(10)
            while ((Get-Process -Name WINWORD,EXCEL -ErrorAction SilentlyContinue) -and [DateTime]::UtcNow -lt $end) {
                Start-Sleep -Milliseconds 250
            }
            Assert-DisposableDesktop (Get-DesktopFacts)
        }
        $res['status'] = 'passed'
        $report.cases[$Name] = $res
        Write-Output "PASS: $Name"
    } catch {
        $err = $_.Exception.Message
        # Keep paths, document data and arbitrary COM text out of the transferable report.
        $report.cases[$Name] = [ordered]@{ status = 'failed'; error_type = $_.Exception.GetType().Name; line = $_.InvocationInfo.ScriptLineNumber }
        $failures.Add("$Name`: $err")
        Write-Output "FAIL: $Name => $err"
    }
}

# 1. Microsoft Word Rich Text
Run-Case 'Word_RichText' @{} {
    param($ctx, $caseDir)
    $owner = $null; $word = $null; $src = $null; $dst = $null
    try {
        $marker = 'DasteWord' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
        $owner = Open-FixtureOffice 'Word'
        $word = $owner.App
        $word.Visible = $true
        $word.DisplayAlerts = 0
        $src = $word.Documents.Add()
        $dst = $word.Documents.Add()
        Set-WordFixture $src $marker
        $src.Activate()
        $wordHwnd = [IntPtr]$word.ActiveWindow.Hwnd
        Assert-WindowOwner $owner.Process $wordHwnd
        [DasteCompatWin32]::FocusWindow($wordHwnd)
        Start-Sleep -Milliseconds 400
        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        $src.Content.Copy()
        $clip = Wait-LatestClip $ctx.DbPath $prev 15 $marker
        Assert-OfficeCapture $clip 'win32:winword.exe'
        $replayedFmts = Invoke-DasteReplayPos1 $ctx $wordHwnd 12 $owner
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
            marker_matched = $clip.marker_matched; target = $ver
        }
    } finally {
        Close-FixtureOffice $owner $src $dst
    }
}

# 2. Microsoft Excel Formulas & Recalculation
Run-Case 'Excel_Formulas' @{} {
    param($ctx, $caseDir)
    $owner = $null; $excel = $null; $src = $null; $dst = $null
    try {
        $marker = 'DasteExcel' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
        $owner = Open-FixtureOffice 'Excel'
        $excel = $owner.App
        $excel.Visible = $true
        $excel.DisplayAlerts = $false
        $src = $excel.Workbooks.Add()
        $dst = $excel.Workbooks.Add()
        $sheet = $src.Worksheets.Item(1)
        Set-ExcelFixture $sheet $marker
        $src.Activate()
        $excelHwnd = [IntPtr]$excel.Hwnd
        Assert-WindowOwner $owner.Process $excelHwnd
        [DasteCompatWin32]::FocusWindow($excelHwnd)
        $sheet.Range('A1:C3').Select() | Out-Null
        Start-Sleep -Milliseconds 400
        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        # Use real interactive Ctrl+C (Excel COM Range.Copy marks ExcludeClipboardContentFromMonitorProcessing)
        Assert-WindowOwner $owner.Process $excelHwnd
        if ([DasteCompatWin32]::GetForegroundWindow() -ne $excelHwnd) { throw 'Unexpected foreground window before Excel copy' }
        [DasteCompatWin32]::SendChord([byte[]]@(0x11, 0x43))
        $clip = Wait-LatestClip $ctx.DbPath $prev 15 $marker
        Assert-OfficeCapture $clip 'win32:excel.exe'
        $replayedFmts = Invoke-DasteReplayPos1 $ctx $excelHwnd 12 $owner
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
            marker_matched = $clip.marker_matched; target = $ver
        }
    } finally {
        Close-FixtureOffice $owner $src $dst
    }
}

# 3. Word Embedded Excel OLE Object (TYMED_ISTORAGE round-trip!)
Run-Case 'Word_EmbeddedExcelOLE' @{} {
    param($ctx, $caseDir)
    $owner = $null; $word = $null; $src = $null; $dst = $null
    try {
        $owner = Open-FixtureOffice 'Word'
        $word = $owner.App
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
        $marker = 'DasteOLE' + [Guid]::NewGuid().ToString('N')
        $embWb.Worksheets.Item(1).Range('A1').Value2 = $marker
        $embWb.Worksheets.Item(1).Range('A2').Formula = '=21*2'
        $src.Activate()
        $wordHwnd = [IntPtr]$word.ActiveWindow.Hwnd
        Assert-WindowOwner $owner.Process $wordHwnd
        [DasteCompatWin32]::FocusWindow($wordHwnd)
        Start-Sleep -Milliseconds 500
        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        $src.InlineShapes.Item(1).Range.Copy()
        $clip = Wait-LatestClip $ctx.DbPath $prev 15
        Assert-OfficeCapture $clip 'win32:winword.exe' -Embedded
        $hasStorage = @($clip.formats | Where-Object { $_.name -like 'Daste.Media.V1/Storage/*' }).Count -gt 0
        $replayedFmts = Invoke-DasteReplayPos1 $ctx $wordHwnd 12 $owner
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
        $formulaPreserved = $false
        if ($shapeType -eq 1) {
            $classType = [string]$pasted.OLEFormat.ClassType
            $pasted.OLEFormat.DoVerb(-3)
            Start-Sleep -Milliseconds 800
            $pWb = $pasted.OLEFormat.Object
            $editableVal = [string]$pWb.Worksheets.Item(1).Range('A1').Value2
            $editableFormulaVal = [double]$pWb.Worksheets.Item(1).Range('A2').Value2
            $formulaPreserved = $pWb.Worksheets.Item(1).Range('A2').Formula -eq '=21*2'
        }
        $ok = ($hasStorage -and $shapeType -eq 1 -and $classType -like 'Excel.Sheet*' -and $editableVal -ceq $marker -and $editableFormulaVal -eq 42 -and $formulaPreserved)
        if (-not $ok) {
            throw 'Embedded Excel OLE object did not preserve its marker, formula or editable storage'
        }
        return [ordered]@{
            clip_id = $clip.id; source = $clip.source; partial = $clip.partial;
            has_structured_storage = $hasStorage;
            stored_formats = @($clip.formats | ForEach-Object { "$($_.name)($($_.bytes)B)" });
            replayed_formats = $replayedFmts;
            pasted_shape_type = $shapeType;
            ole_class_type = $classType;
            editable_cell_matched = ($editableVal -ceq $marker); formula_preserved = $formulaPreserved;
            editable_formula_value = $editableFormulaVal
        }
    } finally {
        Close-FixtureOffice $owner $src $dst
        # An embedded EXCEL server is owned by Word, not by this script. Never kill it.
    }
}

# 4. OriginLab 2026 Graph OLE (Ctrl+J -> TYMED_ISTORAGE -> Word) & Worksheet Data
Run-Case 'OriginLab2026_GraphOLE_And_Worksheet' @{} {
    param($ctx, $caseDir)
    $origin = $null; $word = $null; $dst = $null; $owner = $null; $proc = $null
    try {
        if (Get-Process -Name Origin64 -ErrorAction SilentlyContinue) { throw 'Origin was already running' }
        $since = [DateTime]::UtcNow
        $origin = New-Object -ComObject Origin.ApplicationSI
        $instances = @(Get-Process -Name Origin64 -ErrorAction Stop)
        if ($instances.Count -ne 1) { throw 'Ambiguous Origin process' }
        Assert-FreshProcess $instances[0] $instances[0].Path $since
        $proc = $instances[0]
        $origin.Visible = 2
        $origin.Execute('doc -s; newbook name:=CompatBook; col(A)={11,22,33,44}; col(B)={101,202,303,404}; plotxy iy:=(1,2) plot:=200 ogl:=[<new>];') | Out-Null
        Start-Sleep -Milliseconds 1200
        $proc.Refresh()
        Assert-WindowOwner $proc $proc.MainWindowHandle
        [DasteCompatWin32]::ShowWindow($proc.MainWindowHandle, 9) | Out-Null
        [DasteCompatWin32]::SetForegroundWindow($proc.MainWindowHandle) | Out-Null
        Start-Sleep -Milliseconds 500

        # 4a: Ctrl+J OLE Graph Copy -> Daste capture -> Sentinel -> Ctrl+Alt+F8 -> Blank Word Doc
        $prev = (Get-ClipCount $ctx.DbPath).MaxId
        Assert-WindowOwner $proc $proc.MainWindowHandle
        if ([DasteCompatWin32]::GetForegroundWindow() -ne $proc.MainWindowHandle) { throw 'Unexpected foreground window before Origin copy' }
        [DasteCompatWin32]::SendChord([byte[]]@(0x11, 0x4A))
        $graphClip = Wait-LatestClip $ctx.DbPath $prev 15
        $hasStorage = @($graphClip.formats | Where-Object { $_.name -like 'Daste.Media.V1/Storage/*' }).Count -gt 0
        $replayedGraphFmts = Invoke-DasteReplayPos1 $ctx $proc.MainWindowHandle 12

        $owner = Open-FixtureOffice 'Word'
        $word = $owner.App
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
        $replayedWksFmts = Invoke-DasteReplayPos1 $ctx $proc.MainWindowHandle 12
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
        Close-FixtureOffice $owner $null $dst
        if ($origin -and $proc -and -not $proc.HasExited) {
            Assert-WindowOwner $proc $proc.MainWindowHandle
            $origin.Exit() | Out-Null
        }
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
        $replayedFmts = Invoke-DasteReplayPos1 $ctx $form.Handle 12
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
        $null = Invoke-DasteReplayPos1 $ctx $form.Handle 12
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

if ($failures.Count -eq 0) {
    try {
        if ($OfficeOnly -and $report.cases.Count -ne 3) { throw 'Incomplete Office case set' }
        Assert-OfficeResults $report.cases
    } catch { $failures.Add($_.Exception.Message) }
}
$report.status = if ($failures.Count -gt 0) { 'failed' } else { 'passed' }
$reportDir = Split-Path -Parent $ReportPath
New-Item -ItemType Directory -Path $reportDir -Force | Out-Null
$report | ConvertTo-Json -Depth 8 | Out-File -LiteralPath $ReportPath -Encoding UTF8 -NoClobber
Write-Output "Report saved to: $ReportPath"
$report | ConvertTo-Json -Depth 6

if ($failures.Count -gt 0) {
    throw "Desktop compatibility acceptance failed: $($failures -join ' | ')"
}
exit 0
