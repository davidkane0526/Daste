# Real Alpha 197 -> Alpha 198 on a dedicated, disposable GitHub-hosted VM.
# -PreChannel: pin the artifacts to this build, invoke the installed 197 helper
# with the real 197 PID and owner HWND. This is NOT evidence of UI discovery.
# After channel promotion, use a fresh runner and the original MSAA update path.
param(
    [switch]$PreChannel,
    [switch]$RecheckPublished,
    [string]$TargetSource=$env:GITHUB_SHA,
    [string]$ExpectedPackageSha256,
    [string]$ExpectedSetupSha256
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or $env:GITHUB_REPOSITORY -cne 'davidkane0526/Daste' -or
    $env:GITHUB_REF -cne 'refs/heads/main' -or ($env:GITHUB_EVENT_NAME -cne 'push' -and !($PreChannel -and $env:GITHUB_EVENT_NAME -ceq 'workflow_dispatch')) -or
    $env:DASTE_E2E_PUBLISHED_UPGRADE -cne '197-198' -or $PSVersionTable.PSEdition -ne 'Desktop') {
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
$reportPath = Join-Path $env:RUNNER_TEMP 'daste-197-198.json'
if ($RecheckPublished) {
    if (!$PreChannel -or $env:GITHUB_EVENT_NAME -cne 'push' -or
        $TargetSource -cne '9b4cf7d4228907d40e8301ea00e8697653844a54' -or
        $ExpectedPackageSha256 -cne 'dd8eb1c83e02599e5577ebd05cd5ef2aa8b424d1b0c777a663a5d5a85a180cc0' -or
        $ExpectedSetupSha256 -cne 'a8eb94be3f615e617658b4be55bc905fd4313341ea0934db08479cebd335e388') {
        throw 'Recheck requires the original approved public Alpha 198 binaries'
    }
} elseif ($TargetSource -cnotmatch '\A[0-9a-f]{40}\z' -or ($PreChannel -and $TargetSource -cne $env:GITHUB_SHA)) {
    throw 'Expected the exact Alpha 198 source SHA'
}
$route = if ($PreChannel) { 'original-197-embedded-helper' } else { 'published-197-ui-live-channel' }
$report = [ordered]@{
    result='incomplete'; run=$env:GITHUB_RUN_ID; harness_commit=$env:GITHUB_SHA; route=$route
    from='f61cd1e4ebae16104c41999ea9b7c71e75b79827'; to=$TargetSource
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
function Verified-Hash([string]$Name) {
    $files = @(Get-ChildItem -LiteralPath 'build/verified' -Recurse -File -Filter $Name)
    $sums = @(Get-ChildItem -LiteralPath 'build/verified' -Recurse -File -Filter "$Name.sha256")
    if ($files.Count -ne 1 -or $sums.Count -ne 1) { throw "Missing or ambiguous CI artifact $Name" }
    $hash = Digest $files[0].FullName
    if ([IO.File]::ReadAllText($sums[0].FullName).Trim() -cne "$hash  $Name") { throw "CI checksum mismatch: $Name" }
    return $hash
}
function Read-Asset([string]$Url, [string]$Destination) {
    # Allow brief propagation of freshly published public assets, not a different version.
    for ($attempt=1; $attempt -le 4; ++$attempt) {
        try {
            Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $Destination -TimeoutSec 180
            return
        } catch {
            if ($attempt -eq 4) { throw }
            Start-Sleep -Seconds 6
        }
    }
}
function Release-Body([int]$Version,[string]$Name,[string]$Hash) {
    if ($Hash -cnotmatch '\A[0-9a-f]{64}\z') { throw "Missing approved digest for $Name" }
    $base = "https://github.com/davidkane0526/Daste/releases/download/v0.1.0-alpha.$Version"
    $dest = Join-Path $work.FullName $Name
    Read-Asset "$base/$Name.sha256" "$dest.sha256"
    if ([IO.File]::ReadAllText("$dest.sha256").Trim() -cne "$Hash  $Name") { throw "Wrong checksum entry for $Name" }
    Read-Asset "$base/$Name" $dest
    if ((Digest $dest) -cne $Hash) { throw "Wrong release bytes for $Name" }
    return $dest
}
function Inventory([string]$Directory,[int]$Version,[string]$Source) {
    $expected = @('AcrylicRuntime','Daste.exe','Daste-version.txt','DasteUpdate.ps1','LICENSE.txt','READ-FIRST.md','source-commit.txt','ui')
    $names = @(Get-ChildItem -LiteralPath $Directory -Force | ForEach-Object Name)
    if (Compare-Object $expected $names) { throw 'Unexpected top-level inventory outside the Alpha 197 update contract' }
    if ([IO.File]::ReadAllText((Join-Path $Directory 'Daste-version.txt')).Trim() -cne "DASTE-STANDALONE $Version" -or
        [IO.File]::ReadAllText((Join-Path $Directory 'source-commit.txt')).Trim() -cne $Source) { throw 'Release version or source mismatch' }
    $map = @{}
    foreach ($file in Get-ChildItem -LiteralPath $Directory -Recurse -File -Force) {
        $relative = $file.FullName.Substring($Directory.Length+1).Replace('\','/')
        if ($map.ContainsKey($relative)) { throw 'Duplicate release path' }
        $map[$relative] = Digest $file.FullName
    }
    if (!$map['ui/Daste.ui.json'] -or !$map['AcrylicRuntime/DasteAcrylicBridge.dll']) { throw 'Missing UI or runtime asset' }
    return $map
}
function Check-Install($Map,[string]$UiDigest) {
    if ([IO.File]::ReadAllText((Join-Path $install 'Daste-installed.txt')).Trim() -cne 'DASTE-STANDALONE-INSTALLED 1' -or
        !(Test-Path -LiteralPath (Join-Path $install 'unins000.exe') -PathType Leaf)) { throw 'Not an installed Daste' }
    foreach ($name in $Map.Keys) {
        $expected = if ($name -eq 'ui/Daste.ui.json') { $UiDigest } else { $Map[$name] }
        if ((Digest (Join-Path $install $name)) -cne $expected) { throw "Installed byte mismatch: $name" }
    }
}
function Check-Channel {
    $channel = Join-Path $work.FullName 'channel.txt'
    $url = 'https://raw.githubusercontent.com/davidkane0526/Daste/main/ui/daste-release.txt'
    $expected = if ($PreChannel) { 'DASTE-STANDALONE 1 197' } else { 'DASTE-STANDALONE 1 198' }
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        Invoke-WebRequest -UseBasicParsing -Uri $url -Headers @{'Cache-Control'='no-cache'} -OutFile $channel -TimeoutSec 45
        $value = [IO.File]::ReadAllText($channel).Trim()
        if ($value -ceq $expected) { $report.channel=$value; return }
        if ($PreChannel -or $value -cne 'DASTE-STANDALONE 1 197') { throw 'Unexpected live update channel' }
        Start-Sleep -Seconds 10
    } while ($timer.Elapsed.TotalSeconds -lt 420)
    throw 'Public raw channel did not propagate to Alpha 198'
}
function Wait-Until([string]$Name, [scriptblock]$Check, [int]$Seconds=45) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt $Seconds) {
        if (Test-Path -LiteralPath $errorFile) { throw [IO.File]::ReadAllText($errorFile) }
        if ($helper -and $helper.WaitForExit(0)) {
            $code = $helper.ExitCode
            if ($null -eq $code -or $code -ne 0) { throw "Embedded 197 helper failed or its code was unavailable: $code" }
        }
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
import hashlib, pathlib, sqlite3, sys
mode, file, nonce, receipt = sys.argv[1:]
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
bindings = db.execute("SELECT key, kind, hex(value) FROM native_settings WHERE key IN ('DasteStandaloneIdentityV1','DasteStandaloneNamedConsentV1','DasteStandalonePolicyV1') ORDER BY key").fetchall()
if len(bindings) < 2 or not any(b[0] == "DasteStandalonePolicyV1" for b in bindings):
    raise RuntimeError("Persistent profile or capture policy missing")
fingerprint = hashlib.sha256(repr(bindings).encode("ascii")).hexdigest()
if mode == "seed":
    pathlib.Path(receipt).write_text(fingerprint, encoding="ascii")
elif pathlib.Path(receipt).read_text(encoding="ascii") != fingerprint:
    raise RuntimeError("Synthetic profile identity or capture policy changed")
db.close()
'@
    $receipt = Join-Path $work.FullName 'profile-digest.txt'
    $fixture | python - $Mode $db $nonce $receipt
    if ($LASTEXITCODE) { throw "History check failed: $Mode" }
}

# Use existing MSAA controls. Only the pre-channel gate substitutes the
# helper launch for channel discovery. Never send global mouse or key events.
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
    public static long Owner(int id) {
        return Find(id,"Daste.NativePanel.Owner.1",false).ToInt64();
    }
    public static bool Ready(int id, int rows, int version) {
        IntPtr w=Find(id,"DasteEmbeddedHistory",true);
        // The program stores count + 1 only after presenting a loaded frame.
        return w!=IntPtr.Zero && GetProp(w,"Daste.RenderRows").ToInt64()==rows+1 &&
               GetProp(w,"Daste.ProgramVersion").ToInt64()==version;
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
    [DllImport("user32.dll")] static extern bool IsWindowEnabled(IntPtr w);
    [DllImport("kernel32.dll",SetLastError=true)] static extern uint GetProcessId(IntPtr process);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern bool QueryFullProcessImageName(IntPtr process, uint flags, StringBuilder path, ref uint length);
    public static bool ExactImage(IntPtr process, int pid, string expected) {
        // Use the actual retained process handle, not a potentially stale PID
        // or the loader's module enumeration during process initialization.
        if (process==IntPtr.Zero || pid<=0 || GetProcessId(process)!=(uint)pid) return false;
        var path=new StringBuilder(32768);
        uint size=(uint)path.Capacity;
        if (!QueryFullProcessImageName(process,0,path,ref size) || size==0 || size!=(uint)path.Length) return false;
        return String.Equals(path.ToString(),expected,StringComparison.OrdinalIgnoreCase);
    }
    public static long PanelState(int id, string property) {
        var w=Find(id,"DasteEmbeddedHistory",true);
        return w==IntPtr.Zero || !IsWindowEnabled(w) ? -1 : GetProp(w,property).ToInt64();
    }
    public static bool Key(int id, int vk) {
        var w=Find(id,"DasteEmbeddedHistory",true);
        return w!=IntPtr.Zero && IsWindowEnabled(w) &&
            PostMessage(w,0x100,(IntPtr)vk,(IntPtr)1) &&
            PostMessage(w,0x101,(IntPtr)vk,(IntPtr)unchecked((int)0xc0000001));
    }
    public static bool Consent(int id, int answer) {
        if (answer!=6 && answer!=7) return false;
        var w=Find(id,"#32770",true);
        if (w==IntPtr.Zero || GetProp(w,"Daste.PromptDefault").ToInt64()!=7 ||
            GetProp(w,"Daste.PromptButtons").ToInt64()!=2) return false;
        var title=Label(w);
        if (title!="MCP diagnostics" && title!="MCP \u8bca\u65ad") return false;
        var expected=false;
        EnumChildWindows(w,delegate(IntPtr child, IntPtr ignored) {
            if (!Match(child,id,"Static")) return true;
            var t=Label(child);
            expected=t.Contains("Enable MCP diagnostics for this session only?") ||
                     t.Contains("\u4ec5\u5728\u672c\u6b21\u8fd0\u884c\u671f\u95f4\u5f00\u542f MCP \u8bca\u65ad\u5171\u4eab\uff1f");
            return !expected;
        }, IntPtr.Zero);
        var b=GetDlgItem(w,answer);
        return expected && b!=IntPtr.Zero && Match(b,id,"Button") &&
            IsWindowVisible(b) && IsWindowEnabled(b) && PostMessage(b,0xf5,IntPtr.Zero,IntPtr.Zero);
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
function Wait-Frame([Diagnostics.Process]$App, [int]$Rows, [int]$Version) {
    Wait-Until 'painted history frame' {
        if ($App.HasExited) { throw 'Daste exited before presenting its history' }
        [PublishedDaste]::Ready($App.Id, $Rows, $Version)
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
        if ($old.HasExited) { throw 'Alpha 197 exited before update confirmation' }
        [PublishedDaste]::Activate($old.Id, $Pattern)
    } 80 | Out-Null
}

function Check-Mcp([string]$Mode) {
    # Use the same checks as the existing isolated packaged-app replay.
    $previous = $env:DASTE_CI_BINARY_PARITY
    try {
        $env:DASTE_CI_BINARY_PARITY = '1'
        python -B tests/integration/McpStdioTest.py $Mode $exe
        if ($LASTEXITCODE) { throw "MCP state mismatch: $Mode" }
    } finally { $env:DASTE_CI_BINARY_PARITY = $previous }
}

# Keep one local client connected across denial, acceptance and revocation.
# Windows PowerShell 5.1: write UTF-8 without a BOM via the underlying pipe.
function Write-RpcLine([string]$Line) {
    $b=[Text.Encoding]::UTF8.GetBytes($Line+[Environment]::NewLine)
    $pipe=$McpBroker.StandardInput.BaseStream
    $pipe.Write($b,0,$b.Length)
    $pipe.Flush()
}
function Mcp-Request([int]$number,[string]$method,$parameters){
 $wire=@{jsonrpc='2.0';id=$number;method=$method;params=$parameters}|ConvertTo-Json -Compress -Depth 8
 Write-RpcLine $wire
 $reply=$McpBroker.StandardOutput.ReadLineAsync()
 if(-not $reply.Wait(7000) -or $McpBroker.HasExited){throw "MCP request $number did not complete"}
 $message=$reply.Result | ConvertFrom-Json
 if($message.id -ne $number -or $null -eq $message.result){throw "Invalid MCP response $number"}
 return $message.result
}
function Assert-McpBridge([int]$id,[string]$expected){
 $r=Mcp-Request $id 'tools/call' @{name='daste_status';arguments=@{}}
 $s=$r.structuredContent
 if($r.isError -or $s.bridge -ne $expected){throw "MCP expected $expected, got $($s.bridge)"}
 if($expected -eq 'live'){
  if($s.host -ne 'running' -or $s.hostVersion -ne 198 -or $s.ageMs -gt 2500){throw 'Stale or incomplete live host'}
 }elseif($null -ne $s.host -or $null -ne $s.ageMs){throw 'Disabled bridge exposed a sample'}
 foreach($tool in @('daste_health','daste_performance')){
  $id++
  $report=Mcp-Request $id 'tools/call' @{name=$tool;arguments=@{}}
  if($expected -eq 'live'){
   if($report.isError -or $null -eq $report.structuredContent -or $report.structuredContent.ageMs -gt 2500){throw "No current $tool"}
  }elseif(-not $report.isError -or $null -ne $report.structuredContent){throw "Revoked client retained $tool"}
 }
}
function Toggle-Sharing([int]$Answer) {
    if ([PublishedDaste]::PanelState($new.Id,'Daste.SettingsPage') -ne 18) { throw 'Not on the MCP page' }
    $before = [PublishedDaste]::PanelState($new.Id,'Daste.AccessToken')
    if (![PublishedDaste]::Key($new.Id,0x0d)) { throw 'MCP control unavailable' }
    if ($Answer) {
        Wait-Until 'MCP consent with No as default' { [PublishedDaste]::Consent($new.Id,$Answer) } 15 | Out-Null
    }
    Wait-Until 'MCP control refreshed' {
        $now=[PublishedDaste]::PanelState($new.Id,'Daste.AccessToken')
        $now -gt 0 -and $now -ne $before
    } 15 | Out-Null
}
function Confirm-ClientIdentity {
    Wait-Until 'same live installed executable for GUI and MCP client' {
        if ($new.HasExited -or $McpBroker.HasExited -or $new.Id -eq $McpBroker.Id) { throw 'MCP host or client stopped or reused the same PID' }
        [PublishedDaste]::ExactImage($new.Handle,$new.Id,$exe) -and
            [PublishedDaste]::ExactImage($McpBroker.Handle,$McpBroker.Id,$exe)
    } 8 | Out-Null
    if ((Digest $exe) -cne $report.new_exe) { throw 'MCP executable changed' }
}
function Check-InstalledMcp {
    $info=[Diagnostics.ProcessStartInfo]::new($exe,'--mcp-stdio')
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $info.RedirectStandardInput=$true
    $info.RedirectStandardOutput=$true
    $info.RedirectStandardError=$true
    # .NET Framework can emit the console encoding preamble when opening
    # redirected stdin. Keep the pipe BOM-free on the disposable worker.
    $inputEncoding=[Console]::InputEncoding
    $hasPreamble=$inputEncoding.GetPreamble().Length -gt 0
    try {
        if ($hasPreamble) { [Console]::InputEncoding=[Text.UTF8Encoding]::new($false) }
        $McpBroker=[Diagnostics.Process]::Start($info)
    } finally { if ($hasPreamble) { [Console]::InputEncoding=$inputEncoding } }
    try {
        $null=$McpBroker.Handle
        if ($new.HasExited) { throw 'Updated desktop app stopped before MCP initialization' }
        $init=Mcp-Request 1 'initialize' @{protocolVersion='2025-11-25';capabilities=@{};clientInfo=@{name='upgrade-replay';version='1'}}
        if ($init.protocolVersion -ne '2025-11-25') { throw 'MCP initialization failed' }
        Write-RpcLine '{"jsonrpc":"2.0","method":"notifications/initialized"}'
        Confirm-ClientIdentity
        Assert-McpBridge 10 'unavailable'
        Record 'Initialized a distinct client and verified both live image handles against installed 198; sharing still off'
        Wait-Until '198 Settings' { [PublishedDaste]::Activate($new.Id,'^(Settings|\u8bbe\u7f6e)$') } 30 | Out-Null
        Wait-Until '198 Settings visible' { [PublishedDaste]::PanelState($new.Id,'Daste.SettingsPage') -eq 1 } 15 | Out-Null
        if (![PublishedDaste]::Key($new.Id,0x75)) { throw 'Settings index not reachable' }
        Wait-Until 'settings categories' { [PublishedDaste]::PanelState($new.Id,'Daste.SettingsIndexPainted') -eq 1 } 15 | Out-Null
        foreach ($key in @(0x24,0x23,0x0d)) { if (![PublishedDaste]::Key($new.Id,$key)) { throw 'MCP keyboard navigation failed' } }
        Wait-Until 'MCP category opened' {
            [PublishedDaste]::PanelState($new.Id,'Daste.SettingsIndex') -eq 0 -and
            [PublishedDaste]::PanelState($new.Id,'Daste.SettingsPage') -eq 18
        } 15 | Out-Null
        Assert-McpBridge 20 'unavailable'
        # Alpha 198: only the local STDIO control (tile 6) is needed for this upgrade probe.
        foreach ($key in @(0x28,0x28,0x28)) { if (![PublishedDaste]::Key($new.Id,$key)) { throw 'Local STDIO control not reachable' } }
        Toggle-Sharing 7
        Assert-McpBridge 30 'unavailable'
        Record 'Settings opened with MCP off; rejected default-No prompt and confirmed no disclosure'
        Toggle-Sharing 6
        Assert-McpBridge 40 'live'
        Toggle-Sharing 0
        Assert-McpBridge 50 'unavailable'
        Record 'Explicit grant observed live; same client lost status samples, health and performance on revocation'
        Toggle-Sharing 6
        Assert-McpBridge 60 'live'
        Confirm-ClientIdentity
        $report.mcp_client_pid=$McpBroker.Id
    } finally {
        $McpBroker.StandardInput.BaseStream.Close()
        if (!$McpBroker.WaitForExit(7000) -or $McpBroker.ExitCode -ne 0 -or $McpBroker.StandardError.ReadToEnd()) { throw 'MCP broker did not stop cleanly' }
        $McpBroker.Dispose()
    }
    Record '198 Settings: off, declined, live, revoked, re-enabled on one stdio client'
}

$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$helper = $null
Record 'Disposable hosted VM: no prior clipboard manager, installation or profile'
if ($PreChannel -and !$RecheckPublished) {
    $ExpectedPackageSha256 = Verified-Hash 'Daste-alpha198-win-x64.zip'
    $ExpectedSetupSha256 = Verified-Hash 'Daste-alpha198-setup-x64.exe'
}
if ($ExpectedPackageSha256 -cnotmatch '\A[0-9a-f]{64}\z' -or $ExpectedSetupSha256 -cnotmatch '\A[0-9a-f]{64}\z') {
    throw 'Both approved Alpha 198 SHA-256 values are required'
}
$report.package_sha256=$ExpectedPackageSha256
$report.setup_sha256=$ExpectedSetupSha256
Check-Channel
Record "Confirmed $($report.channel) for $route"
$setup = Release-Body 197 'Daste-alpha197-setup-x64.exe' '3eece7ae278cfaad2e34a936a9d6023d5801de842ee26c1cba6224d4294e9a73'
$zip = Release-Body 197 'Daste-alpha197-win-x64.zip' '7cca28b0a4eb09ed2488af0e08819bc4a97364717b20eb41e1bc5fc255b82e0b'
$targetZip = Release-Body 198 'Daste-alpha198-win-x64.zip' $ExpectedPackageSha256
# Do not run this copy of setup. The original 197 updater retrieves its own
# copy and checksum from the normal release URLs on both routes.
$null = Release-Body 198 'Daste-alpha198-setup-x64.exe' $ExpectedSetupSha256
$portable = Join-Path $work.FullName 'Rollback 197'
$candidate = Join-Path $work.FullName 'Published 198'
Expand-Archive -LiteralPath $zip -DestinationPath $portable
Expand-Archive -LiteralPath $targetZip -DestinationPath $candidate
$oldMap = Inventory $portable 197 $report.from
$newMap = Inventory $candidate 198 $report.to
# Release-Body has already verified the immutable 197 archive against its
# pinned SHA-256, and Inventory has checked its source and version. Its
# per-file map therefore authenticates the executable without copying the
# previous version's unrelated executable digest. Check-Install below
# compares every installed byte against that authenticated map.
if ($oldMap.Count -ne 289) { throw "Wrong Alpha 197 inventory count: $($oldMap.Count)" }
if ($oldMap['Daste.exe'] -cnotmatch '\A[0-9a-f]{64}\z') { throw 'Missing authenticated Alpha 197 executable' }
if ($oldMap['DasteUpdate.ps1'] -cne '9e16d922c4fc55dfc7405f3a486b50fa8d1874a3f7959f61a0bc52c8bdc9092a') { throw 'Wrong published Alpha 197 updater' }
$report.previous_exe=$oldMap['Daste.exe']
Record "Authenticated Alpha 197 executable SHA-256: $($report.previous_exe)"
if ($newMap['DasteUpdate.ps1'] -cne $oldMap['DasteUpdate.ps1']) { throw 'Unexpected change to the published updater' }
if (Compare-Object @($oldMap.Keys) @($newMap.Keys)) { throw 'Release inventory changed across versions' }
$report.inventory_files=$oldMap.Count
$report.previous_updater=$oldMap['DasteUpdate.ps1']
$report.new_exe=$newMap['Daste.exe']
$report.new_updater=$newMap['DasteUpdate.ps1']
Record 'Verified four public packages and sidecars, source commits, original helper and inventory parity'
$setupProcess = Start-Process -FilePath $setup -ArgumentList @('/SP-','/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/TASKS=',('/DIR="'+$install+'"')) -PassThru
if (!$setupProcess.WaitForExit(180000) -or $setupProcess.ExitCode -ne 0) { throw 'Alpha 197 installation failed' }
Check-Install $oldMap $oldMap['ui/Daste.ui.json']
[IO.File]::AppendAllText($ui,' ')
$uiHash = Digest $ui
$manual = Join-Path $install 'manual-backup'
$null = [IO.Directory]::CreateDirectory($manual)
$sentinel = Join-Path $manual 'settings.txt'
[IO.File]::WriteAllText($sentinel,$nonce)
$first = Start-Process -FilePath $exe -ArgumentList '--fresh --basic-formats --allow dasteupgradefixture.exe' -PassThru
Wait-Until 'CI-only text capture prompt' { [PublishedDaste]::Confirm($first.Id, $false) } | Out-Null
Wait-Frame $first 0 197
Close-App $first
Check-History 'seed'
$old = Start-Process -FilePath $exe -ArgumentList '--fresh' -PassThru
$null = $old.Handle
Wait-Frame $old 1 197
Record 'Installed 197 rendered a single synthetic Unicode favorite; profile and UI fingerprints recorded'

if ($PreChannel) {
    $owner = [PublishedDaste]::Owner($old.Id)
    if (!$owner) { throw 'Missing original Daste 197 owner window' }
    $updater = Join-Path $install 'DasteUpdate.ps1'
    if ((Digest $updater) -cne $report.previous_updater) { throw 'Installed 197 helper changed' }
    $arguments = @('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',('"'+$updater+'"'),
                   '-Current','197','-Target','198','-ParentId',$old.Id,'-HostHandle',$owner,'-Chinese','0','-Embedded')
    # WinPS 5.1 Start-Process -NoNewWindow can lose the exit code when
    # polling a process that has already exited. Retain the native handle.
    $start = [Diagnostics.ProcessStartInfo]::new((Join-Path $PSHOME 'powershell.exe'), ($arguments -join ' '))
    $start.WorkingDirectory = $install
    $start.UseShellExecute = $false
    $helper = [Diagnostics.Process]::Start($start)
    $null = $helper.Handle
    Record 'Pre-channel: invoked original installed 197 helper with live 197 PID/HWND, not UI discovery'
} else {
    Open-Action '^(Settings|\u8bbe\u7f6e)$'
    Open-Action '^(System|\u7cfb\u7edf)$'
    Open-Action '^(Updates|\u66f4\u65b0): .*Alpha 198$'
    Record 'Live channel: the original installed 197 UI advertised Alpha 198'
    Open-Action '^(Download and install|\u4e0b\u8f7d\u5e76\u5b89\u88c5)$'
    Wait-Until '197 update confirmation' { [PublishedDaste]::Confirm($old.Id, $true) } | Out-Null
    Record 'Live channel: confirmed original UI; no direct invocation of the updater or 198 installer'
}
Wait-Until '197 graceful shutdown' { $old.HasExited } 420 | Out-Null
if ($old.ExitCode -ne 0) { throw 'Alpha 197 exited abnormally' }
# Do not mistake the self-test process or the old process for a successful launch.
$new = Wait-Until 'restarted 198 with a painted history frame' {
    foreach ($p in [Diagnostics.Process]::GetProcessesByName('Daste')) {
        if ($p.Id -ne $old.Id -and [PublishedDaste]::Ready($p.Id,1,198) -and $p.MainModule.FileName -eq $exe) { return $p }
    }
} 450
$report.previous_pid=$old.Id
$report.restarted_pid=$new.Id
Record 'New 198 PID rendered the favorite in the original install path'
$receipt = Join-Path $install 'DasteUpdate.last-success.txt'
$cleanup = Join-Path $install 'DasteUpdate.last-cleanup.json'
Wait-Until '197 updater commit and cleanup' {
    if ($new.HasExited) { throw 'New app exited during startup confirmation' }
    if ($helper -and !$helper.WaitForExit(0)) { return $false }
    if (!(Test-Path -LiteralPath $receipt) -or !(Test-Path -LiteralPath $cleanup)) { return $false }
    if ([IO.File]::ReadAllText($receipt).Trim() -cne "Verified Alpha 198; PID $($new.Id)") { throw 'Wrong readiness receipt' }
    if (Get-ChildItem -LiteralPath $install -Force -Directory -Filter '.daste-update-*') { return $false }
    if (Get-ChildItem -LiteralPath ([IO.Path]::GetTempPath()) -Directory -Filter 'DasteUpdate-*') { return $false }
    return $true
} 150 | Out-Null
if ($helper) {
    if (!$helper.WaitForExit(0) -or $null -eq $helper.ExitCode -or $helper.ExitCode -ne 0) { throw 'Missing successful updater exit status' }
    $report.updater_exit_code = $helper.ExitCode
}
$summary = ConvertFrom-Json -InputObject ([IO.File]::ReadAllText($cleanup))
if ($summary.schema -cne 'daste-cleanup/1' -or $summary.removed -ne 1 -or $summary.bytes -le 0 -or $summary.retained -ne 0) {
    throw 'Updater did not confirm removal of exactly one resolved transaction'
}
$report.removed_bytes=$summary.bytes
Check-Install $newMap $uiHash
if ([IO.File]::ReadAllText($sentinel) -cne $nonce) { throw 'Manual backup changed' }
Wait-Frame $new 1 198
Check-Mcp 'disabled'
Record 'Installed 198 hash, ready PID, resolved cleanup, protected UI and manual backup verified; default MCP disabled'
Check-InstalledMcp
# Exit while sharing is enabled. An ordinary restart must not inherit the grant.
Close-App $new
Check-History 'verify'
Record '198 matched every release byte except preserved UI. History, favorites, capture policy, identity, manual backup and cleanup verified.'
$normal = Start-Process -FilePath $exe -ArgumentList '--fresh' -PassThru
Wait-Frame $normal 1 198
Check-Mcp 'disabled'
Close-App $normal
Check-History 'verify'
Record 'Closed while sharing was live; ordinary restart returned MCP to unavailable'
# Do not downgrade in place. Reopen the isolated profile from the separate 197 archive.
$fallback = Start-Process -FilePath (Join-Path $portable 'Daste.exe') -ArgumentList '--fresh' -PassThru
Wait-Frame $fallback 1 197
Close-App $fallback
Check-History 'verify'
Check-Install $newMap $uiHash
Check-Channel
$report.result='passed'
Record 'Separate 197 fallback reopened the synthetic profile; 198 installation intact and channel unchanged for this gate'
# Cleanup belongs to the disposable hosted VM; no profile or dump is uploaded.
