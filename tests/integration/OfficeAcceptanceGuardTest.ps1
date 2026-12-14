# Test host refusal, process ownership and proof shape without starting Daste,
# contacting Office or touching any clipboard. These are NOT Office results.
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$script = Join-Path $repo 'scripts/verify-desktop-compatibility.ps1'
. (Join-Path $repo 'scripts/OfficeAcceptanceGuard.ps1')
function Reject([scriptblock]$Case) {
    $rejected = $false
    try { & $Case } catch { $rejected = $true }
    if (-not $rejected) { throw "Unexpected acceptance: $Case" }
}
Reject { & $script -OfficeOnly -PreflightOnly }
Reject { & $script -OfficeOnly -DisposableVM -PreflightOnly }
$guest = @{
    OptIn=$true; SharingOff=$true; Console=$true; Interactive=$true; STA=$true
    Hypervisor=$true; Model='Virtual Machine'; LiveApp=$false; ExistingProfile=$false
}
Assert-DisposableDesktop $guest
foreach ($field in 'OptIn','SharingOff','Console','Interactive','STA','Hypervisor','LiveApp','ExistingProfile') {
    $bad = $guest.Clone()
    $bad[$field] = -not $bad[$field]
    Reject { Assert-DisposableDesktop $bad }
}
$bad = $guest.Clone(); $bad.Model = 'Physical PC with Hyper-V enabled'
Reject { Assert-DisposableDesktop $bad }
$clip = @{id=1;source='win32:excel.exe';partial=0;marker_matched=$true;formats=@('test')}
Assert-OfficeCapture $clip 'win32:excel.exe'
Reject { Assert-OfficeCapture $clip 'win32:winword.exe' }
$clip.partial=1; Reject { Assert-OfficeCapture $clip 'win32:excel.exe' }
$clip.partial=0; $clip.marker_matched=$false; Reject { Assert-OfficeCapture $clip 'win32:excel.exe' }
# Model a reused HWND and a new document opened in the same instance.
function Get-WindowOwnerId([IntPtr]$Window) { return 99 }
$app = [pscustomobject]@{ ActiveWindow=@{Hwnd=1}; Documents=@{Count=0}; QuitCalls=0 }
$app | Add-Member ScriptMethod Quit { $this.QuitCalls++ }
$doc = [pscustomobject]@{ CloseCalls=0 }
$doc | Add-Member ScriptMethod Close { param($Save) $this.CloseCalls++ }
$owner = @{Process=@{Id=77;HasExited=$false};Kind='Word';App=$app}
Reject { Close-FixtureOffice $owner $doc $null }
if ($doc.CloseCalls -or $app.QuitCalls) { throw 'A foreign instance was touched' }
$owner.Process.Id=99; $app.Documents.Count=1
Reject { Close-FixtureOffice $owner $doc $null }
if ($doc.CloseCalls -ne 1 -or $app.QuitCalls) { throw 'An unrelated document could be closed' }
$app.Documents.Count=0; Close-FixtureOffice $owner $null $null
if ($app.QuitCalls -ne 1) { throw 'Owned application did not close' }

# Mutations of synthetic result objects must independently invalidate a pass.
$base = @{status='passed';source='win32:winword.exe';clip_id=1;partial=0;stored_formats=@('x');replayed_formats=@('x');sentinel_verified=$true;replay_owner_verified=$true;marker_matched=$true}
$cases = @{Word_RichText=$base.Clone();Excel_Formulas=$base.Clone();Word_EmbeddedExcelOLE=$base.Clone()}
$cases.Word_RichText.target=@{textMatched=$true;bold=$true;verified=$true;link=$true;levels=$true}
$cases.Excel_Formulas.source='win32:excel.exe'
$cases.Excel_Formulas.target=@{textMatched=$true;bold=$true;verified=$true;formula=$true;inputs=$true;recalculated=$true}
$ole=$cases.Word_EmbeddedExcelOLE
$ole.has_structured_storage=$true; $ole.editable_cell_matched=$true; $ole.formula_preserved=$true
$ole.pasted_shape_type=1; $ole.ole_class_type='Excel.Sheet.12'; $ole.editable_formula_value=42
Assert-OfficeResults ($cases | ConvertTo-Json -Depth 6 | ConvertFrom-Json)
Reject { Assert-OfficeResults @{Word=@{status='blocked'};Excel=@{status='blocked'}} }
foreach ($case in $cases.Values) {
    foreach ($key in 'sentinel_verified','replay_owner_verified') {
        $case[$key]=$false; Reject { Assert-OfficeResults $cases }; $case[$key]=$true
    }
    $case.partial=1; Reject { Assert-OfficeResults $cases }; $case.partial=0
    if ($case.target) {
        foreach ($key in @($case.target.Keys)) {
            $case.target[$key]='false'; Reject { Assert-OfficeResults $cases }; $case.target[$key]=$true
        }
    }
}
$ole.formula_preserved=$false; Reject { Assert-OfficeResults $cases }
$ole.formula_preserved=$true; $ole.pasted_shape_type=3; Reject { Assert-OfficeResults $cases }
Write-Output 'Desktop guard and evidence tests passed. No Office application was exercised.'
