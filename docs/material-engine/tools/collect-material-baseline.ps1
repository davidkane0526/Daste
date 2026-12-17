<#
.SYNOPSIS
  Isolated M0/M1/M2 real-desktop visual, diagnostic & performance collector for Daste.
  Uses an isolated --profile-dir, synthetic SQLite records (never touches live clipboard or user data),
  and Graphics.CopyFromScreen desktop capture.
#>
param(
    [Parameter(Mandatory = $true)][string]$ExePath,
    [Parameter(Mandatory = $true)][string]$OutDir,
    [string]$Label = 'baseline',
    [string]$Candidate = '',
    [int[]]$Modes = @(0, 1, 2, 3, 4, 6, 7, 8),
    [string[]]$Themes = @('light', 'dark'),
    [switch]$Mode3ParamSweep,
    [switch]$MeasurePerf,
    [int]$PerfIterations = 30
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path -LiteralPath $OutDir).Path
$ExePath = (Resolve-Path -LiteralPath $ExePath).Path

if (-not ('DasteInspect' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class DasteInspect {
    public delegate bool EnumProc(IntPtr hwnd, IntPtr arg);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr arg);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr hwnd, StringBuilder cls, int max);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hwnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr hwnd, string name);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hwnd, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hwnd, int cmd);
    [DllImport("user32.dll")] public static extern IntPtr SetActiveWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr SetFocus(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool f);
    [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr hwnd, int id);
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr value);
    [DllImport("dwmapi.dll")] public static extern int DwmFlush();

    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }

    public static IntPtr FindPanel(uint pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, a) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p != pid) return true;
            var cls = new StringBuilder(256); GetClassName(h, cls, 256);
            if (cls.ToString() == "DasteEmbeddedHistory") { found = h; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    public static IntPtr FindPrompt(uint pid, IntPtr owner) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, a) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p != pid || !IsWindowVisible(h)) return true;
            var cls = new StringBuilder(64); GetClassName(h, cls, 64);
            if (cls.ToString() == "#32770" && GetProp(h, "Daste.PromptButtons") != IntPtr.Zero) { found = h; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    public static bool Activate(IntPtr hwnd) {
        uint cur = GetCurrentThreadId(), pid = 0;
        uint fgThread = GetWindowThreadProcessId(GetForegroundWindow(), out pid);
        bool att = fgThread != 0 && fgThread != cur && AttachThreadInput(cur, fgThread, true);
        try {
            ShowWindow(hwnd, 5); BringWindowToTop(hwnd); SetForegroundWindow(hwnd); SetActiveWindow(hwnd); SetFocus(hwnd);
            return GetForegroundWindow() == hwnd;
        } finally { if (att) AttachThreadInput(cur, fgThread, false); }
    }

    public static Dictionary<string, long> ReadProps(IntPtr hwnd, string[] names) {
        var d = new Dictionary<string, long>();
        foreach (var n in names) {
            long v = GetProp(hwnd, n).ToInt64();
            if (v != 0) d[n] = v;
        }
        return d;
    }
}
'@
}
[void][DasteInspect]::SetProcessDpiAwarenessContext([IntPtr](-4))

$propNames = @(
    'Daste.ProgramVersion', 'Daste.RenderRows', 'Daste.ThemeDark',
    'Daste.PresentedPreference', 'Daste.PresentedMaterial', 'Daste.PresentedOpacity',
    'Daste.AcrylicBackend', 'Daste.AcrylicRuntimePath', 'Daste.AcrylicStage', 'Daste.AcrylicError',
    'Daste.AcrylicFactoryStatus', 'Daste.AcrylicSupportStatus',
    'Daste.AcrylicTintApplied', 'Daste.AcrylicLuminosityApplied',
    'Daste.NativeBackdropMode', 'Daste.BackdropState', 'Daste.BackdropInputActive',
    'Daste.LensActive', 'Daste.LensStage', 'Daste.LensError', 'Daste.PanelContourRadius',
    'Daste.LiveBlurAmount', 'Daste.LiveBlurValue', 'Daste.LiveTintValue',
    'Daste.LiveSaturationValue', 'Daste.LiveBrightnessValue', 'Daste.LiveOverlayValue',
    'Daste.MaterialBackend', 'Daste.MaterialRequestedMode', 'Daste.MaterialFallbackReason', 'Daste.MaterialHResult',
    'Daste.HdrPreference', 'Daste.HdrRequested', 'Daste.HdrDisplayState', 'Daste.HdrOutput',
    'Daste.HdrWhiteLevel', 'Daste.HdrImageOutput',
    'Daste.ColdFirstPresentUs', 'Daste.WarmFirstPresentUs', 'Daste.PaintLastUs', 'Daste.PaintPeakUs'
)

$profileRoot = Join-Path $env:TEMP ("daste-mat-prof-" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $profileRoot | Out-Null

# Initialize synthetic History.db via Python matching Daste's schema or by seeding via python after first run
$seedScript = @'
import sqlite3, sys, time
db_path = sys.argv[1]
settings = dict(kv.split("=", 1) for kv in sys.argv[2:])
conn = sqlite3.connect(db_path)
cur = conn.cursor()
cur.execute("CREATE TABLE IF NOT EXISTS native_settings(key TEXT PRIMARY KEY, kind INTEGER NOT NULL CHECK(kind IN(0,1)), number INTEGER, value TEXT)")
for k, v in settings.items():
    cur.execute("INSERT OR REPLACE INTO native_settings(key, kind, number, value) VALUES(?, 0, ?, NULL)", (k, int(v)))
# Ensure at least 4 synthetic records exist in Daste's clips + imported_formats tables
tables = {r[0] for r in cur.execute("SELECT name FROM sqlite_master WHERE type='table'")}
if "clips" in tables and "imported_formats" in tables:
    cnt = cur.execute("SELECT COUNT(*) FROM clips WHERE is_group=0").fetchone()[0]
    if cnt == 0:
        now_ms = int(time.time() * 1000)
        samples = [
            ("Daste Material Engine Baseline Fixture #1 - Pinned Card", "win32:fixture-editor.exe", 1.0, 1, now_ms - 300000),
            ("struct GlassParamsV1 { uint32_t rgb; float blur, tint, overlay; };", "win32:fixture-ide.exe", -2147483647.0, 0, now_ms - 200000),
            ("https://example.invalid/daste/material-acceptance-test", "win32:fixture-browser.exe", -2147483647.0, 0, now_ms - 100000),
            ("Synthetic clipboard entry #4 for visual regression and SSIM/dE00.", "win32:fixture-notes.exe", -2147483647.0, 0, now_ms - 50000),
        ]
        for idx, (txt, src, pin_val, fav_val, ts_ms) in enumerate(samples, 1):
            cur.execute(
                "INSERT INTO clips(origin, source, captured_ms, title, is_group, parent_legacy, favorite, rank, group_rank, pin, group_pin, legacy_crc, payload, parent_id, kind) "
                "VALUES(1, ?, ?, ?, 0, 0, ?, ?, 0.0, ?, -2147483647.0, 1, NULL, 0, 1)",
                (src, ts_ms, txt, fav_val, float(idx * 10), pin_val),
            )
            cid = cur.lastrowid
            raw = (txt + "\0").encode("utf-16-le")
            cur.execute(
                "INSERT INTO imported_formats(clip_id, ordinal, format_name, bytes) VALUES(?, 0, 'CF_UNICODETEXT', ?)",
                (cid, raw),
            )
conn.commit()
conn.close()
'@
$seedPy = Join-Path $profileRoot "seed.py"
[IO.File]::WriteAllText($seedPy, $seedScript, [Text.UTF8Encoding]::new($false))

# Create deterministic checkerboard + color swatch backdrop window behind the panel
$screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$bgForm = New-Object System.Windows.Forms.Form
$bgForm.FormBorderStyle = 'None'
$bgForm.ShowInTaskbar = $false
$bgForm.StartPosition = 'Manual'
$bgForm.Left = $screen.Left
$bgForm.Top = $screen.Top + [int]($screen.Height * 0.4)
$bgForm.Width = $screen.Width
$bgForm.Height = $screen.Height - $bgForm.Top
$bgBmp = New-Object System.Drawing.Bitmap($bgForm.Width, $bgForm.Height)
$g = [System.Drawing.Graphics]::FromImage($bgBmp)
try {
    $tile = 32
    $c1 = [System.Drawing.Color]::FromArgb(30, 41, 59)
    $c2 = [System.Drawing.Color]::FromArgb(241, 245, 249)
    for ($y = 0; $y -lt $bgForm.Height; $y += $tile) {
        for ($x = 0; $x -lt $bgForm.Width; $x += $tile) {
            $b = if ((($x / $tile) + ($y / $tile)) % 2 -eq 0) { New-Object System.Drawing.SolidBrush($c1) } else { New-Object System.Drawing.SolidBrush($c2) }
            $g.FillRectangle($b, $x, $y, $tile, $tile)
            $b.Dispose()
        }
    }
    # Add colorful bands so blur, tint, saturation, luminosity & refraction are unmistakably visible
    $swatches = @(
        [System.Drawing.Color]::FromArgb(239, 68, 68),
        [System.Drawing.Color]::FromArgb(245, 158, 11),
        [System.Drawing.Color]::FromArgb(16, 185, 129),
        [System.Drawing.Color]::FromArgb(59, 130, 246),
        [System.Drawing.Color]::FromArgb(168, 85, 247),
        [System.Drawing.Color]::FromArgb(236, 72, 153)
    )
    $swW = [int]($bgForm.Width / $swatches.Count)
    for ($i = 0; $i -lt $swatches.Count; $i++) {
        $sb = New-Object System.Drawing.SolidBrush($swatches[$i])
        $g.FillRectangle($sb, $i * $swW, [int]($bgForm.Height * 0.25), $swW, [int]($bgForm.Height * 0.5))
        $sb.Dispose()
    }
    $font = New-Object System.Drawing.Font('Segoe UI', 28, [System.Drawing.FontStyle]::Bold)
    $whiteBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::White)
    $blackBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::Black)
    $g.DrawString("DASTE MATERIAL ENGINE CALIBRATION 1234567890", $font, $blackBrush, 42, [int]($bgForm.Height * 0.42) + 2)
    $g.DrawString("DASTE MATERIAL ENGINE CALIBRATION 1234567890", $font, $whiteBrush, 40, [int]($bgForm.Height * 0.42))
    $font.Dispose(); $whiteBrush.Dispose(); $blackBrush.Dispose()
} finally { $g.Dispose() }
$bgForm.BackgroundImage = $bgBmp
$bgForm.Show()
[System.Windows.Forms.Application]::DoEvents()

function Capture-Region([int]$x, [int]$y, [int]$w, [int]$h, [string]$file) {
    [void][DasteInspect]::DwmFlush()
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $gr = [System.Drawing.Graphics]::FromImage($bmp)
    try {
        $gr.CopyFromScreen($x, $y, 0, 0, (New-Object System.Drawing.Size($w, $h)))
        $bmp.Save($file, [System.Drawing.Imaging.ImageFormat]::Png)
    } finally { $gr.Dispose(); $bmp.Dispose() }
}

function Run-Case([string]$caseId, [hashtable]$settings, [bool]$captureInactive = $false) {
    $prof = Join-Path $profileRoot "prof"
    New-Item -ItemType Directory -Force -Path $prof | Out-Null
    $db = Join-Path $prof "History.db"

    if (-not (Test-Path $db)) {
        # Bootstrap clean database with Daste once
        $env:DASTE_OPEN_ON_START = '1'
        if ($Candidate) { $env:DASTE_MATERIAL_CANDIDATE = $Candidate } else { Remove-Item Env:DASTE_MATERIAL_CANDIDATE -ErrorAction SilentlyContinue }
        $p0 = Start-Process -FilePath $ExePath -ArgumentList @("--profile-dir", $prof, "--no-consent-prompt", "--allow", "daste-nonexistent-fixture.exe", "--basic-formats") -PassThru
        $dl = [DateTime]::UtcNow.AddSeconds(20)
        while ([DateTime]::UtcNow -lt $dl) {
            $h0 = [DasteInspect]::FindPanel([uint32]$p0.Id)
            if ($h0 -ne [IntPtr]::Zero -and [DasteInspect]::IsWindowVisible($h0)) { break }
            Start-Sleep -Milliseconds 100
        }
        Start-Sleep -Milliseconds 400
        if (-not $p0.HasExited) { Stop-Process -Id $p0.Id -Force; $p0.WaitForExit(5000) | Out-Null }
    }

    $kvArgs = @($seedPy, $db)
    foreach ($k in $settings.Keys) { $kvArgs += "$k=$($settings[$k])" }
    & python @kvArgs
    if ($LASTEXITCODE -ne 0) { throw "Failed to seed settings for $caseId" }

    $env:DASTE_OPEN_ON_START = '1'
    if ($Candidate) { $env:DASTE_MATERIAL_CANDIDATE = $Candidate } else { Remove-Item Env:DASTE_MATERIAL_CANDIDATE -ErrorAction SilentlyContinue }
    $proc = Start-Process -FilePath $ExePath -ArgumentList @("--profile-dir", $prof, "--no-consent-prompt") -PassThru
    $record = [ordered]@{
        caseId = $caseId
        settings = $settings
        candidate = $Candidate
        pid = $proc.Id
        ok = $false
    }
    try {
        $dl = [DateTime]::UtcNow.AddSeconds(20)
        $hwnd = [IntPtr]::Zero
        while ([DateTime]::UtcNow -lt $dl) {
            if ($proc.HasExited) { throw "Process exited early for $caseId ($($proc.ExitCode))" }
            $hwnd = [DasteInspect]::FindPanel([uint32]$proc.Id)
            if ($hwnd -ne [IntPtr]::Zero -and [DasteInspect]::IsWindowVisible($hwnd) -and [DasteInspect]::GetProp($hwnd, 'Daste.RenderRows').ToInt64() -gt 0) {
                break
            }
            Start-Sleep -Milliseconds 80
        }
        if ($hwnd -eq [IntPtr]::Zero -or -not [DasteInspect]::IsWindowVisible($hwnd)) { throw "Panel not visible for $caseId" }
        [void][DasteInspect]::Activate($bgForm.Handle)
        [System.Windows.Forms.Application]::DoEvents()
        [void][DasteInspect]::Activate($hwnd)
        Start-Sleep -Milliseconds 450
        [System.Windows.Forms.Application]::DoEvents()

        $rect = New-Object DasteInspect+RECT
        [void][DasteInspect]::GetWindowRect($hwnd, [ref]$rect)
        $w = $rect.Right - $rect.Left; $h = $rect.Bottom - $rect.Top
        $record.rect = @{ left = $rect.Left; top = $rect.Top; width = $w; height = $h; dpi = [DasteInspect]::GetDpiForWindow($hwnd) }
        $record.activeProps = [DasteInspect]::ReadProps($hwnd, $propNames)

        $activePng = Join-Path $OutDir "${caseId}_active.png"
        Capture-Region $rect.Left $rect.Top $w $h $activePng
        $record.activeScreenshot = (Split-Path -Leaf $activePng)

        if ($captureInactive) {
            # Open delete confirmation modal (VK_DELETE = 0x2E) to hold panel open via modalDepth, then activate bgForm
            [void][DasteInspect]::PostMessage($hwnd, 0x0100, [IntPtr]0x2E, [IntPtr]1)
            $dl2 = [DateTime]::UtcNow.AddSeconds(5)
            $dlg = [IntPtr]::Zero
            while ([DateTime]::UtcNow -lt $dl2) {
                $dlg = [DasteInspect]::FindPrompt([uint32]$proc.Id, $hwnd)
                if ($dlg -ne [IntPtr]::Zero) { break }
                Start-Sleep -Milliseconds 50
            }
            if ($dlg -ne [IntPtr]::Zero) {
                [void][DasteInspect]::SetWindowPos($dlg, [IntPtr](-1), 60, 60, 0, 0, 0x0011)
                $dlgRect = New-Object DasteInspect+RECT
                [void][DasteInspect]::GetWindowRect($dlg, [ref]$dlgRect)
                $record.dialogProps = [DasteInspect]::ReadProps($dlg, $propNames + @('Daste.PopupBackdrop', 'Daste.PopupSmoothRadius', 'Daste.DialogHdrOutput'))
                $dlgPng = Join-Path $OutDir "${caseId}_dialog.png"
                Capture-Region $dlgRect.Left $dlgRect.Top ($dlgRect.Right - $dlgRect.Left) ($dlgRect.Bottom - $dlgRect.Top) $dlgPng
                $record.dialogScreenshot = (Split-Path -Leaf $dlgPng)

                # Now deactivate Daste by focusing bgForm
                [void][DasteInspect]::Activate($bgForm.Handle)
                Start-Sleep -Milliseconds 400
                [System.Windows.Forms.Application]::DoEvents()
                $record.inactiveProps = [DasteInspect]::ReadProps($hwnd, $propNames)
                $inactivePng = Join-Path $OutDir "${caseId}_inactive.png"
                Capture-Region $rect.Left $rect.Top $w $h $inactivePng
                $record.inactiveScreenshot = (Split-Path -Leaf $inactivePng)
            }
        }
        $record.ok = $true
    } finally {
        if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force; $proc.WaitForExit(5000) | Out-Null }
    }
    return $record
}

$results = @()
try {
    foreach ($theme in $Themes) {
        $appVal = if ($theme -eq 'dark') { 2 } else { 1 }
        foreach ($mode in $Modes) {
            $acrylic = if ($mode -eq 0) { 0 } else { 1 }
            $matMode = if ($mode -eq 0) { 3 } else { $mode }
            $s = @{
                DasteAppearance = $appVal
                DasteAnimations = 0
                DasteUiAutoUpdate = 0
                DasteAcrylic = $acrylic
                DasteMaterialMode = $matMode
                DasteAcrylicTint = 12
                DasteSystemAcrylicTint = 12
                DasteSystemAcrylicLuminosity = 65
                DasteLiveBlur = 26
                DasteLiveTint = 12
                DasteLiveSaturation = 100
                DasteLiveBrightness = 100
                DasteHdrPreference = 1
            }
            $doInactive = ($mode -in @(1, 2, 3, 6, 8))
            $cid = "mode${mode}_${theme}_default"
            Write-Host "Capturing $cid..."
            $results += Run-Case $cid $s $doInactive
        }
    }

    if ($Mode3ParamSweep) {
        $combos = @(
            @{ tag = 'low';  tint = 0;  lum = 20; overlay = 0 },
            @{ tag = 'mid';  tint = 35; lum = 65; overlay = 20 },
            @{ tag = 'high'; tint = 75; lum = 95; overlay = 40 }
        )
        foreach ($theme in $Themes) {
            $appVal = if ($theme -eq 'dark') { 2 } else { 1 }
            foreach ($c in $combos) {
                $s = @{
                    DasteAppearance = $appVal
                    DasteAnimations = 0
                    DasteUiAutoUpdate = 0
                    DasteAcrylic = 1
                    DasteMaterialMode = 3
                    DasteAcrylicTint = $c.overlay
                    DasteSystemAcrylicTint = $c.tint
                    DasteSystemAcrylicLuminosity = $c.lum
                    DasteHdrPreference = 1
                }
                $cid = "mode3_${theme}_$($c.tag)"
                Write-Host "Capturing $cid..."
                $results += Run-Case $cid $s $false
            }
        }
    }

    $perf = $null
    if ($MeasurePerf) {
        Write-Host "Measuring cold/warm latency ($PerfIterations iterations)..."
        $profPerf = Join-Path $profileRoot "perf"
        New-Item -ItemType Directory -Force -Path $profPerf | Out-Null
        # Bootstrap clean database with Daste once
        $env:DASTE_OPEN_ON_START = '1'
        if ($Candidate) { $env:DASTE_MATERIAL_CANDIDATE = $Candidate } else { Remove-Item Env:DASTE_MATERIAL_CANDIDATE -ErrorAction SilentlyContinue }
        $p = Start-Process -FilePath $ExePath -ArgumentList @("--profile-dir", $profPerf, "--no-consent-prompt", "--allow", "daste-nonexistent-fixture.exe", "--basic-formats") -PassThru
        $dl = [DateTime]::UtcNow.AddSeconds(20)
        while ([DateTime]::UtcNow -lt $dl) {
            $hw0 = [DasteInspect]::FindPanel([uint32]$p.Id)
            if ($hw0 -ne [IntPtr]::Zero -and [DasteInspect]::GetProp($hw0, 'Daste.ColdFirstPresentUs').ToInt64() -gt 0) { break }
            Start-Sleep -Milliseconds 50
        }
        if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; $p.WaitForExit(5000) | Out-Null }
        $coldSamples = @()
        $memSamples = @()
        for ($i = 0; $i -lt $PerfIterations; $i++) {
            $env:DASTE_OPEN_ON_START = '1'
            if ($Candidate) { $env:DASTE_MATERIAL_CANDIDATE = $Candidate } else { Remove-Item Env:DASTE_MATERIAL_CANDIDATE -ErrorAction SilentlyContinue }
            $sw = [Diagnostics.Stopwatch]::StartNew()
            $p = Start-Process -FilePath $ExePath -ArgumentList @("--profile-dir", $profPerf, "--no-consent-prompt") -PassThru
            $dl = [DateTime]::UtcNow.AddSeconds(15)
            $hw = [IntPtr]::Zero
            while ([DateTime]::UtcNow -lt $dl) {
                $hw = [DasteInspect]::FindPanel([uint32]$p.Id)
                if ($hw -ne [IntPtr]::Zero -and [DasteInspect]::GetProp($hw, 'Daste.ColdFirstPresentUs').ToInt64() -gt 0) { break }
                Start-Sleep -Milliseconds 30
            }
            $sw.Stop()
            $p.Refresh()
            $coldUs = [DasteInspect]::GetProp($hw, 'Daste.ColdFirstPresentUs').ToInt64()
            $wsMb = [math]::Round($p.WorkingSet64 / 1MB, 2)
            $coldSamples += [math]::Round($coldUs / 1000.0, 2)
            $memSamples += $wsMb
            if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; $p.WaitForExit(5000) | Out-Null }
        }
        $sortedCold = $coldSamples | Sort-Object
        $sortedMem = $memSamples | Sort-Object
        $p95Idx = [math]::Min($sortedCold.Count - 1, [int][math]::Floor($sortedCold.Count * 0.95))
        $perf = [ordered]@{
            iterations = $PerfIterations
            coldFirstPresentMsMedian = $sortedCold[[int]($sortedCold.Count / 2)]
            coldFirstPresentMsP95 = $sortedCold[$p95Idx]
            workingSetMbMedian = $sortedMem[[int]($sortedMem.Count / 2)]
            workingSetMbP95 = $sortedMem[$p95Idx]
            samplesMs = $coldSamples
        }
    }

    $summary = [ordered]@{
        label = $Label
        exe = $ExePath
        candidate = $Candidate
        osBuild = [Environment]::OSVersion.Version.Build
        capturedUtc = [DateTime]::UtcNow.ToString('o')
        cases = $results
        performance = $perf
    }
    $summary | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $OutDir "capture-report.json") -Encoding UTF8
    Write-Host "Saved capture-report.json to $OutDir"
} finally {
    $bgForm.Dispose()
    $bgBmp.Dispose()
    Remove-Item Env:DASTE_OPEN_ON_START -ErrorAction SilentlyContinue
    Remove-Item Env:DASTE_MATERIAL_CANDIDATE -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $profileRoot -Recurse -Force -ErrorAction SilentlyContinue
}
