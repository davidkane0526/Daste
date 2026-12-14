# Disallow a live desktop even when a scratch profile was requested: the
# clipboard and global hotkeys are session resources, not Daste profile data.
function Assert-DisposableDesktop($Facts) {
    if (-not $Facts.OptIn -or -not $Facts.SharingOff) {
        throw 'Requires -DisposableVM and -ClipboardSharingOff. Use a clean, dedicated guest OS, never the host or another sign-in on it.'
    }
    if (-not $Facts.Console -or -not $Facts.Interactive -or -not $Facts.STA) {
        throw 'Run PowerShell -STA at the local console of the disposable guest. No RDP or remote clipboard.'
    }
    if (-not $Facts.Hypervisor -or $Facts.Model -notmatch '^(Virtual Machine|VMware Virtual Platform|VirtualBox|KVM|QEMU|Parallels Virtual Platform|Standard PC \(.*\))$') {
        throw 'A supported virtual machine is required. A separate Windows sign-in or a virtual desktop is not an isolated OS.'
    }
    if ($Facts.LiveApp -or $Facts.ExistingProfile) {
        throw 'A desktop app, clipboard redirection or existing Daste profile was detected. Revert to a clean guest snapshot; nothing was closed.'
    }
}

function Get-DesktopFacts {
    # This inventory never opens the clipboard, a document, or an Office COM instance.
    $machine = Get-CimInstance -ClassName Win32_ComputerSystem -ErrorAction Stop
    $busy = @(Get-CimInstance -ClassName Win32_Process -Filter "Name='Daste.exe' OR Name='DasteNativeCandidate.exe' OR Name='Ditto.exe' OR Name='WINWORD.EXE' OR Name='EXCEL.EXE' OR Name='Origin64.exe' OR Name='rdpclip.exe'" -ErrorAction Stop)
    return @{
        OptIn = [bool]$DisposableVM; SharingOff = [bool]$ClipboardSharingOff
        Console = ($env:SESSIONNAME -eq 'Console')
        Interactive = [Environment]::UserInteractive
        STA = ([Threading.Thread]::CurrentThread.GetApartmentState() -eq 'STA')
        Hypervisor = [bool]$machine.HypervisorPresent; Model = [string]$machine.Model
        LiveApp = ($busy.Count -ne 0)
        # A first run creates Daste\Diagnostics even with --profile-dir.
        ExistingProfile = ((Test-Path -LiteralPath (Join-Path $env:LOCALAPPDATA 'Daste\History.db')) -or
                           (Test-Path -LiteralPath (Join-Path $env:LOCALAPPDATA 'DasteNative')))
    }
}

function Get-OfficeImage([string]$Name) {
    $key = Get-Item -LiteralPath ("HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\" + $Name + '.exe') -ErrorAction Stop
    $image = Get-Item -LiteralPath ($key.GetValue('').Trim('"')) -ErrorAction Stop
    if ($image.Name -ne ($Name + '.exe')) { throw 'Unexpected Office binary' }
    return $image
}

function Assert-CandidateIdentity([string]$Exe, [string]$ExpectedCommit, [string]$ExpectedHash) {
    if ($ExpectedHash -notmatch '^[0-9a-f]{64}$' -or $ExpectedCommit -notmatch '^[0-9a-f]{40}$') {
        throw 'Provide the published -ExpectedExeSha256 and -ExpectedSourceSha from a verified release.'
    }
    $commit = (Get-Content -LiteralPath (Join-Path (Split-Path -Parent $Exe) 'source-commit.txt') -Raw).Trim()
    if ($commit -ne $ExpectedCommit -or (Get-FileHash -Algorithm SHA256 -LiteralPath $Exe).Hash -ne $ExpectedHash) {
        throw 'Candidate binary or source identity mismatch'
    }
}

function Get-WindowOwnerId([IntPtr]$Window) {
    [uint32]$ownerId = 0
    if ($Window -eq [IntPtr]::Zero -or -not [DasteCompatWin32]::GetWindowThreadProcessId($Window, [ref]$ownerId)) {
        throw 'No window owner'
    }
    return $ownerId
}

function Assert-FreshProcess($Process, [string]$Image, [datetime]$NotBefore) {
    if (-not $Process -or $Process.HasExited -or $Process.SessionId -ne (Get-Process -Id $PID).SessionId -or
        $Process.StartTime.ToUniversalTime() -lt $NotBefore -or $Process.Path -ne $Image -or
        $Process.Handle -eq [IntPtr]::Zero) {
        throw 'Cannot establish process ownership'
    }
}

function Assert-WindowOwner($Process, [IntPtr]$Window) {
    # The opened process handle remains pinned through teardown; a reused
    # numeric PID, another Office window or another process must not qualify.
    if (-not $Process -or $Process.HasExited -or (Get-WindowOwnerId $Window) -ne $Process.Id -or $Process.HasExited) {
        throw 'Fixture window is not owned by the original process'
    }
}

function Open-FixtureOffice([ValidateSet('Word','Excel')][string]$Kind) {
    $image = if ($Kind -eq 'Word') { $wordImage } else { $excelImage }
    if (Get-Process -Name $image.BaseName -ErrorAction SilentlyContinue) { throw 'Office was already running' }
    $since = [datetime]::UtcNow
    $app = New-Object -ComObject ($Kind + '.Application')
    $fresh = @(Get-Process -Name $image.BaseName -ErrorAction Stop)
    if ($fresh.Count -ne 1) { throw 'Ambiguous Office process; leaving it alone' }
    Assert-FreshProcess $fresh[0] $image.FullName $since
    $docs = if ($Kind -eq 'Word') { $app.Documents.Count } else { $app.Workbooks.Count }
    if ($docs -ne 0) { throw 'Unexpected open documents; leaving Office alone' }
    return @{ Kind=$Kind; App=$app; Process=$fresh[0] }
}

function Close-FixtureOffice($Owner, $Source, $Target) {
    if (-not $Owner -or $Owner.Process.HasExited) { return }
    $app = $Owner.App
    $isWord = $Owner.Kind -eq 'Word'
    $window = if ($isWord) { $app.ActiveWindow.Hwnd } else { $app.Hwnd }
    Assert-WindowOwner $Owner.Process ([IntPtr]$window)
    # Only the two object references created by this case may be closed.
    if ($Target) { [void]$Target.Close($false) }
    if ($Source) { [void]$Source.Close($false) }
    if ($Owner.Process.HasExited) { return }
    $count = if ($isWord) { $app.Documents.Count } else { $app.Workbooks.Count }
    if ($count -ne 0) { throw 'Unexpected documents remain; refusing to quit Office' }
    [void]$app.Quit()
}

function Assert-OfficeCapture($Clip, [string]$Source, [switch]$Embedded) {
    if ($Clip.id -le 0 -or $Clip.source -cne $Source -or $null -eq $Clip.partial -or $Clip.partial -ne 0 -or
        $Clip.formats.Count -lt 1 -or (-not $Embedded -and ($Clip.marker_matched -isnot [bool] -or -not $Clip.marker_matched))) {
        throw 'Wrong, incomplete or unrelated Office source record'
    }
}

function Assert-OfficeResults($Results) {
    # Presence of a report or a successful workflow alone is never a pass.
    foreach ($name in 'Word_RichText','Excel_Formulas','Word_EmbeddedExcelOLE') {
        $row = $Results.$name
        $source = if ($name -eq 'Excel_Formulas') { 'win32:excel.exe' } else { 'win32:winword.exe' }
        if ($row.status -cne 'passed' -or $row.source -cne $source -or $row.clip_id -le 0 -or
            $null -eq $row.partial -or $row.partial -ne 0 -or -not $row.stored_formats -or -not $row.replayed_formats) {
            throw "Missing or incomplete Office case: $name"
        }
        $checks = @($row.sentinel_verified, $row.replay_owner_verified)
        if ($name -eq 'Word_EmbeddedExcelOLE') {
            $checks += @($row.has_structured_storage, $row.editable_cell_matched, $row.formula_preserved)
            if ($row.pasted_shape_type -ne 1 -or $row.ole_class_type -notlike 'Excel.Sheet*' -or $row.editable_formula_value -ne 42) {
                throw 'Pasted object was not an editable spreadsheet'
            }
        } else {
            $checks += @($row.marker_matched, $row.target.textMatched, $row.target.bold, $row.target.verified)
            if ($name -eq 'Word_RichText') {
                $checks += @($row.target.link, $row.target.levels)
            } else {
                $checks += @($row.target.formula, $row.target.inputs, $row.target.recalculated)
            }
        }
        foreach ($check in $checks) {
            if ($check -isnot [bool] -or -not $check) { throw "Unverified Office result: $name" }
        }
    }
}
