<#
.SYNOPSIS
  Runtime loaded-module audit for Group D Daste.exe across Modes 1, 2, 3, 6, 8.
  Verifies zero WindowsAppRuntime / DasteAcrylicBridge / WindowsAppSDK DLLs are loaded.
#>
param(
    [Parameter(Mandatory = $true)][string]$ExePath,
    [Parameter(Mandatory = $true)][string]$OutJson,
    [int[]]$Modes = @(1, 2, 3, 6, 8)
)
$ErrorActionPreference = 'Stop'
$ExePath = (Resolve-Path -LiteralPath $ExePath).Path
if (-not [IO.Path]::IsPathRooted($OutJson)) { $OutJson = Join-Path (Get-Location).Path $OutJson }
$OutJson = [IO.Path]::GetFullPath($OutJson)
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $OutJson) | Out-Null

if (-not ('AuditInspect' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class AuditInspect {
    public delegate bool EnumProc(IntPtr hwnd, IntPtr arg);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr arg);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr hwnd, StringBuilder cls, int max);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr hwnd, string name);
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
}
'@
}

$tmpRoot = Join-Path $env:TEMP ('daste-mod-audit-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $tmpRoot | Out-Null
$seedPy = Join-Path $tmpRoot 'seed.py'
[IO.File]::WriteAllText($seedPy, @'
import sqlite3, sys
conn = sqlite3.connect(sys.argv[1])
cur = conn.cursor()
cur.execute("CREATE TABLE IF NOT EXISTS native_settings(key TEXT PRIMARY KEY, kind INTEGER NOT NULL CHECK(kind IN(0,1)), number INTEGER, value TEXT)")
for kv in sys.argv[2:]:
    k, v = kv.split("=", 1)
    cur.execute("INSERT OR REPLACE INTO native_settings(key, kind, number, value) VALUES(?, 0, ?, NULL)", (k, int(v)))
conn.commit()
conn.close()
'@, [Text.UTF8Encoding]::new($false))

$forbiddenPattern = '(?i)(WindowsAppRuntime|DasteAcrylicBridge|Microsoft\.UI\.Composition|Microsoft\.WindowsAppSDK|Microsoft\.UI\.Xaml|DesktopAcrylicController)'
$results = @()
try {
    $prof = Join-Path $tmpRoot 'prof'
    New-Item -ItemType Directory -Force -Path $prof | Out-Null
    $db = Join-Path $prof 'History.db'
    # Bootstrap DB once
    $env:DASTE_OPEN_ON_START = '1'
    $p0 = Start-Process -FilePath $ExePath -ArgumentList @('--profile-dir', $prof, '--no-consent-prompt', '--allow', 'daste-nonexistent.exe', '--basic-formats') -PassThru
    $dl = [DateTime]::UtcNow.AddSeconds(15)
    while ([DateTime]::UtcNow -lt $dl) {
        $h0 = [AuditInspect]::FindPanel([uint32]$p0.Id)
        if ($h0 -ne [IntPtr]::Zero -and [AuditInspect]::IsWindowVisible($h0)) { break }
        Start-Sleep -Milliseconds 100
    }
    if (-not $p0.HasExited) { Stop-Process -Id $p0.Id -Force; $p0.WaitForExit(5000) | Out-Null }

    foreach ($mode in $Modes) {
        & python $seedPy $db 'DasteAppearance=2' 'DasteAnimations=0' 'DasteUiAutoUpdate=0' 'DasteAcrylic=1' "DasteMaterialMode=$mode" 'DasteSystemAcrylicTint=12' 'DasteSystemAcrylicLuminosity=65' 'DasteAcrylicTint=12'
        if ($LASTEXITCODE -ne 0) { throw "Seed failed for mode $mode" }
        $proc = Start-Process -FilePath $ExePath -ArgumentList @('--profile-dir', $prof, '--no-consent-prompt') -PassThru
        try {
            $dl = [DateTime]::UtcNow.AddSeconds(15)
            $hwnd = [IntPtr]::Zero
            while ([DateTime]::UtcNow -lt $dl) {
                $hwnd = [AuditInspect]::FindPanel([uint32]$proc.Id)
                if ($hwnd -ne [IntPtr]::Zero -and [AuditInspect]::IsWindowVisible($hwnd) -and [AuditInspect]::GetProp($hwnd, 'Daste.RenderRows').ToInt64() -gt 0) { break }
                Start-Sleep -Milliseconds 100
            }
            Start-Sleep -Milliseconds 350
            $proc.Refresh()
            $mods = @($proc.Modules | ForEach-Object { $_.FileName } | Sort-Object -Unique)
            $forbidden = @($mods | Where-Object { $_ -match $forbiddenPattern })
            $results += [ordered]@{
                mode = $mode
                pid = $proc.Id
                materialBackend = [AuditInspect]::GetProp($hwnd, 'Daste.MaterialBackend').ToInt64()
                acrylicBackend = [AuditInspect]::GetProp($hwnd, 'Daste.AcrylicBackend').ToInt64()
                backdropState = [AuditInspect]::GetProp($hwnd, 'Daste.BackdropState').ToInt64()
                moduleCount = $mods.Count
                forbiddenMatches = $forbidden
                passed = ($forbidden.Count -eq 0)
            }
            Write-Host ("Mode {0}: modules={1}, MatBackend={2}, forbidden={3}" -f $mode, $mods.Count, $results[-1].materialBackend, $forbidden.Count)
            if ($forbidden.Count -gt 0) { throw ("Forbidden SDK module loaded in mode ${mode}: " + ($forbidden -join ', ')) }
        } finally {
            if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force; $proc.WaitForExit(5000) | Out-Null }
        }
    }
} finally {
    Remove-Item Env:DASTE_OPEN_ON_START -ErrorAction SilentlyContinue
    if (Test-Path -LiteralPath $tmpRoot) { Remove-Item -LiteralPath $tmpRoot -Recurse -Force }
}

$payload = [ordered]@{
    timestamp = (Get-Date).ToString('o')
    exe = $ExePath
    allPassed = (@($results | Where-Object { -not $_.passed }).Count -eq 0)
    modes = $results
}
[IO.File]::WriteAllText($OutJson, (ConvertTo-Json -InputObject $payload -Depth 5), [Text.UTF8Encoding]::new($false))
