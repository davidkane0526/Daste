# Windows PowerShell 5.1, on a separate, disposable GitHub-hosted job only.
# Test the two PUBLISHED builds, never the current checkout's app or updater.
# No user clipboard input: a synthetic row is added to an empty CI-owned DB.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or $env:GITHUB_REPOSITORY -cne 'davidkane0526/Daste' -or
    $env:GITHUB_REF -cne 'refs/heads/main' -or $env:GITHUB_EVENT_NAME -cne 'push' -or
    $env:DASTE_E2E_PUBLISHED_UPGRADE -cne '189-190' -or $PSVersionTable.PSEdition -ne 'Desktop') {
    throw 'Only the dedicated disposable Windows CI job may run this test.'
}
$local = [Environment]::GetFolderPath('LocalApplicationData')
if (!$local -or $local -ne $env:LOCALAPPDATA -or !$env:RUNNER_TEMP) { throw 'Unexpected profile root' }
foreach ($name in @('Daste','DasteNative','Ditto','Programs\Daste')) {
    if (Test-Path -LiteralPath (Join-Path $local $name)) { throw 'Refusing an existing profile or installation' }
}
if (Get-Process -Name Daste,Ditto,DasteNative,DasteNativeCandidate -ErrorAction SilentlyContinue) {
    throw 'Existing clipboard manager'
}
$nonce = [Guid]::NewGuid().ToString('N')
$work = New-Item -ItemType Directory -Path (Join-Path $env:RUNNER_TEMP "published-upgrade-$nonce")
$install = Join-Path $work.FullName 'Installed Daste'
$db = Join-Path $local 'Daste\History.db'
$exe = Join-Path $install 'Daste.exe'
$ui = Join-Path $install 'ui\Daste.ui.json'
$errorFile = Join-Path $install 'DasteUpdate.last-error.txt'
$reportPath = Join-Path $env:RUNNER_TEMP 'daste-189-190.json'
$report = [ordered]@{
    result='incomplete'; run=$env:GITHUB_RUN_ID; harness_commit=$env:GITHUB_SHA
    from='4fb9f52893cdb04b4f32e3881052971038ae1b96'; to='be5d97b89a8acd01c6df58d2d30b43f5c90425bf'
    steps=@()
}
function Record([string]$Step) {
    $report.steps += $Step
    [IO.File]::WriteAllText($reportPath, ($report | ConvertTo-Json -Depth 4))
    Write-Host $Step
}
function Digest([string]$File) {
    return (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash.ToLowerInvariant()
}
function Release-Body([string]$Name, [string]$Hash) {
    $base = 'https://github.com/davidkane0526/Daste/releases/download/v0.1.0-alpha.189/'
    $dest = Join-Path $work.FullName $Name
    Invoke-WebRequest -UseBasicParsing -Uri "$base$Name.sha256" -OutFile "$dest.sha256" -TimeoutSec 60
    if ([IO.File]::ReadAllText("$dest.sha256").Trim() -cne "$Hash  $Name") { throw "Wrong checksum entry for $Name" }
    Invoke-WebRequest -UseBasicParsing -Uri "$base$Name" -OutFile $dest -TimeoutSec 180
    if ((Digest $dest) -cne $Hash) { throw "Wrong release bytes for $Name" }
    return $dest
}
function Check-Package([string]$Dir, [int]$Version) {
    $sha = if ($Version -eq 189) { $report.from } else { $report.to }
    $appHash = if ($Version -eq 189) { 'ceaed0ec810f80de5d355b8dc14122e7bb22b4d280e61ab8109843ed10e7109d' } else { '47afc500c3eaeed31964bfd1f0caf049475e4d7ddbd9e5747bfb615e702fbfa2' }
    $updaterHash = if ($Version -eq 189) { '99ecef577c459c46a78dae5673b2cadc9bd91506068862c150c148d3ee565c07' } else { 'f61632dcca59093c570660d507ad0331ad5e8e47ebf841a9807cdebde3e21692' }
    if ([IO.File]::ReadAllText((Join-Path $Dir 'Daste-version.txt')).Trim() -cne "DASTE-STANDALONE $Version" -or
        [IO.File]::ReadAllText((Join-Path $Dir 'source-commit.txt')).Trim() -cne $sha -or
        (Digest (Join-Path $Dir 'Daste.exe')) -cne $appHash -or
        (Digest (Join-Path $Dir 'DasteUpdate.ps1')) -cne $updaterHash) { throw "Not the original published Alpha $Version payload" }
}
function Wait-Until([string]$Name, [scriptblock]$Check, [int]$Seconds=45) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt $Seconds) {
        if (Test-Path -LiteralPath $errorFile) { throw [IO.File]::ReadAllText($errorFile) }
        $value = & $Check
        if ($value) { return $value }
        Start-Sleep -Milliseconds 200
    }
    throw "Timed out: $Name"
}
function Check-History([string]$Mode) {
    # Match only this newly created DB, require an initialized standalone identity,
    # and add one favorite in the native named-format storage used by Daste.
    $fixture = @'
import pathlib, sqlite3, sys
mode, file, nonce = sys.argv[1:]
path = pathlib.Path(file)
if path.resolve() != path or not path.is_file():
    raise RuntimeError("Unexpected DB path")
title = nonce + "-\u6d4b\u8bd5"
data = (title + "\0").encode("utf-16le")
db = sqlite3.connect(path.as_uri() + ("?mode=rw" if mode == "seed" else "?mode=ro"), uri=True)
if db.execute("PRAGMA application_id").fetchone() != (1145131860,) or not db.execute(
    "SELECT value FROM native_settings WHERE key='DasteStandaloneIdentityV1' AND kind=1").fetchone():
    raise RuntimeError("Not a standalone profile")
if mode == "seed":
    if db.execute("SELECT count(*) FROM clips").fetchone() != (0,):
        raise RuntimeError("CI DB was not empty")
    with db:
        row = db.execute("INSERT INTO clips(origin,title,rank,favorite,kind) VALUES(1,?,1,1,1)", (title,)).lastrowid
        db.execute("INSERT INTO imported_formats VALUES(?,0,'CF_UNICODETEXT',?)", (row,data))
actual = db.execute("SELECT c.title,c.favorite,f.format_name,f.bytes FROM clips c JOIN imported_formats f ON f.clip_id=c.id").fetchall()
if actual != [(title,1,"CF_UNICODETEXT",data)] or db.execute("PRAGMA integrity_check").fetchall() != [("ok",)]:
    raise RuntimeError("History/format data changed or SQLite integrity check failed")
db.close()
'@
    $fixture | python - $Mode $db $nonce
    if ($LASTEXITCODE) { throw "History check failed: $Mode" }
}

# Use the same MSAA controls as a screen reader. Do not synthesize global mouse
# or keyboard input, call the updater directly, or accept arbitrary dialogs.
Add-Type -AssemblyName Accessibility
Add-Type -ReferencedAssemblies @('System.dll',[Accessibility.IAccessible].Assembly.Location) -TypeDefinition @'
using System;
using System.Text;
using System.Text.RegularExpressions;
using System.Runtime.InteropServices;
using Accessibility;
public static class PublishedDaste {
    delegate bool Visitor(IntPtr w, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(Visitor fn, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, Visitor fn, IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w, out uint id);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr w);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr w, StringBuilder text, int size);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr w, uint msg, UIntPtr wp, StringBuilder str, uint flags, uint timeout, out UIntPtr count);
    [DllImport("user32.dll")] static extern IntPtr GetDlgItem(IntPtr w, int id);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern bool PostMessage(IntPtr w, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr GetProp(IntPtr w, string key);
    [DllImport("oleacc.dll")] static extern int AccessibleObjectFromWindow(IntPtr w, uint id, ref Guid iid, [MarshalAs(UnmanagedType.Interface)] out IAccessible result);

    static bool Match(IntPtr w, int id, string type) {
        uint owner; GetWindowThreadProcessId(w, out owner);
        var name = new StringBuilder(128);
        return owner == (uint)id && GetClassName(w,name,128)>0 && String.Equals(name.ToString(),type,StringComparison.OrdinalIgnoreCase);
    }
    static IntPtr Find(int id, string type, bool visible) {
        IntPtr result=IntPtr.Zero;
        EnumWindows(delegate(IntPtr w, IntPtr ignored) {
            if ((!visible || IsWindowVisible(w)) && Match(w,id,type)) { result=w; return false; }
            return true;
        },IntPtr.Zero);
        return result;
    }
    public static bool Ready(int id, int rows) {
        IntPtr w=Find(id,"DasteEmbeddedHistory",true);
        // The program stores count + 1 only after presenting a loaded frame.
        return w!=IntPtr.Zero && GetProp(w,"Daste.RenderRows").ToInt64()==rows+1;
    }
    public static bool Close(int id) {
        IntPtr w=Find(id,"Daste.NativePanel.Owner.1",false);
        return w!=IntPtr.Zero && PostMessage(w,0x10,IntPtr.Zero,IntPtr.Zero);
    }
    static string Label(IntPtr w) {
        var text=new StringBuilder(2048); UIntPtr count;
        return SendMessageTimeout(w,13,(UIntPtr)2048,text,2,1000,out count)==IntPtr.Zero ? "" : text.ToString();
    }
    public static bool Confirm(int id, bool upgrade) {
        var w=Find(id,"#32770",true);
        if (w==IntPtr.Zero || Label(w)!="Daste") return false;
        IntPtr yes=GetDlgItem(w,6);
        if (yes==IntPtr.Zero || GetDlgItem(w,7)==IntPtr.Zero || !Match(yes,id,"Button")) return false;
        bool expected=false;
        EnumChildWindows(w, delegate(IntPtr child, IntPtr ignored) {
            string text=Label(child);
            expected=upgrade
                ? (text=="Download the new version and restart automatically after verification?" ||
                   text=="\u4e0b\u8f7d\u65b0\u7248\u672c\u5e76\u5728\u6821\u9a8c\u6210\u529f\u540e\u81ea\u52a8\u91cd\u542f\uff1f")
                : (text.Contains("Start Daste with its independent native database?") &&
                   text.Contains("dasteupgradefixture.exe") && text.Contains("Text only"));
            return !expected;
        },IntPtr.Zero);
        return expected && PostMessage(w,0x111,(IntPtr)6,yes);
    }
    public static bool Activate(int id, string pattern) {
        IntPtr w=Find(id,"DasteEmbeddedHistory",true);
        if (w==IntPtr.Zero) return false;
        Guid iid=typeof(IAccessible).GUID;
        IAccessible panel;
        if (AccessibleObjectFromWindow(w,0xfffffffcU,ref iid,out panel)!=0 || panel==null) return false;
        try {
            for (int i=1; i<=panel.accChildCount; i++) {
                string name=panel.get_accName(i);
                if (name!=null && Regex.IsMatch(name,pattern) && (Convert.ToInt32(panel.get_accState(i)) & (1|0x10000))==0) {
                    panel.accDoDefaultAction(i);
                    return true;
                }
            }
        } catch (COMException) {
            // A remote-check result may have invalidated the snapshot.
            return false;
        } finally { Marshal.ReleaseComObject(panel); }
        return false;
    }
}
'@
function Wait-Frame([Diagnostics.Process]$App, [int]$Rows) {
    Wait-Until 'painted history frame' {
        if ($App.HasExited) { throw 'Daste exited before presenting its history' }
        [PublishedDaste]::Ready($App.Id, $Rows)
    } | Out-Null
}
function Close-App([Diagnostics.Process]$App) {
    $null = $App.Handle  # Keep a waitable handle even for the updater-owned process.
    if (![PublishedDaste]::Close($App.Id) -or !$App.WaitForExit(30000) -or $App.ExitCode -ne 0) {
        throw 'Daste did not close normally'
    }
}
function Open-Action([string]$Pattern) {
    Wait-Until "UI control $Pattern" {
        if ($old.HasExited) { throw 'Alpha 189 exited before update confirmation' }
        [PublishedDaste]::Activate($old.Id, $Pattern)
    } 80 | Out-Null
}

$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
Record 'Dedicated runner: no prior profile or installation'
$channel = Join-Path $work.FullName 'channel.txt'
Invoke-WebRequest -UseBasicParsing -Uri 'https://raw.githubusercontent.com/davidkane0526/Daste/main/ui/daste-release.txt' -OutFile $channel -TimeoutSec 45
if ([IO.File]::ReadAllText($channel).Trim() -cne 'DASTE-STANDALONE 1 190') { throw 'Channel moved; not the 189 to 190 test window' }
$setup = Release-Body 'Daste-alpha189-setup-x64.exe' '6614e70a2b959db19b961de038974b4f5169c388b9951f243f380c53ab0fd2d1'
$zip = Release-Body 'Daste-alpha189-win-x64.zip' '531925cf0c4e45363978aedba2588cd5583ff8137b6405fa3e45079fbc197b72'
$portable = Join-Path $work.FullName 'Rollback 189'
Expand-Archive -LiteralPath $zip -DestinationPath $portable
Check-Package $portable 189
$setupProcess = Start-Process -FilePath $setup -ArgumentList @('/SP-','/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/TASKS=',('/DIR="'+$install+'"')) -PassThru
if (!$setupProcess.WaitForExit(180000) -or $setupProcess.ExitCode -ne 0) { throw 'Alpha 189 setup failed' }
Check-Package $install 189
Record 'Verified 189 installer, portable fallback, source SHA, executable and original updater'
[IO.File]::AppendAllText($ui,' ')
$uiHash = Digest $ui
$first = Start-Process -FilePath $exe -ArgumentList '--fresh --basic-formats --allow dasteupgradefixture.exe' -PassThru
Wait-Until 'CI-only text capture prompt' { [PublishedDaste]::Confirm($first.Id, $false) } | Out-Null
Wait-Frame $first 0
Close-App $first
Check-History 'seed'
$old = Start-Process -FilePath $exe -ArgumentList '--fresh' -PassThru
Wait-Frame $old 1
Record '189 presented the single synthetic favorite from its own profile'
Open-Action '^(Settings|\u8bbe\u7f6e)$'
Open-Action '^(System|\u7cfb\u7edf)$'
Open-Action '^(Updates|\u66f4\u65b0): .*Alpha 190$'
Record '189 update control advertised Alpha 190 from the live channel'
Open-Action '^(Download and install|\u4e0b\u8f7d\u5e76\u5b89\u88c5)$'
Wait-Until 'confirm original update in 189' { [PublishedDaste]::Confirm($old.Id, $true) } | Out-Null
Record 'Confirmed download in the original UI; no direct invocation of the updater or 190 installer'
Wait-Until '189 graceful shutdown' { $old.HasExited } 360 | Out-Null
if ($old.ExitCode -ne 0) { throw 'Alpha 189 exited abnormally' }
# Distinguish the updater smoke-test process from the real, automatically
# restarted application. Require a successful, visible, nonempty history frame.
$new = Wait-Until 'automatic restart with a painted history frame' {
    foreach ($p in [Diagnostics.Process]::GetProcessesByName('Daste')) {
        if ($p.Id -ne $old.Id -and [PublishedDaste]::Ready($p.Id,1) -and $p.MainModule.FileName -eq $exe) { return $p }
    }
} 450
Check-Package $install 190
if ((Digest $ui) -ne $uiHash) { throw 'Upgrade overwrote the UI preference sentinel' }
$report.previous_pid = $old.Id
$report.restarted_pid = $new.Id
Record '190 restarted itself, loaded the favorite and matched the published source, EXE and updater'
Start-Sleep -Seconds 2
Wait-Frame $new 1
Close-App $new
Check-History 'verify'
Wait-Until 'completed transaction removed' {
    !(Get-ChildItem -LiteralPath ([IO.Path]::GetTempPath()) -Directory -Filter 'DasteUpdate-*')
} | Out-Null
Record 'SQLite integrity, Unicode bytes, favorite, UI preference and completed transaction cleanup verified'
# The installer prohibits in-place downgrades. Check the actual separate 189
# portable fallback against the disposable upgraded profile without overwriting 190.
$fallback = Start-Process -FilePath (Join-Path $portable 'Daste.exe') -ArgumentList '--fresh' -PassThru
Wait-Frame $fallback 1
Close-App $fallback
Check-History 'verify'
Check-Package $install 190
$report.result = 'passed'
Record 'Separate portable 189 reopened the CI profile; 190 installation left intact'
# The hosted VM, not this script, disposes of the isolated profile and program.
