$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or $PSVersionTable.PSEdition -ne 'Desktop'){throw 'Disposable CI only'}
if($env:GITHUB_REF -cne 'refs/heads/main' -or $env:GITHUB_REPOSITORY -cne 'davidkane0526/Daste'){throw 'Main release only'}
if((Get-Content -Raw ui/daste-release.txt).Trim() -cnotmatch '^DASTE-STANDALONE 1 ([1-9][0-9]*)$'){throw 'Invalid stable channel'}
$from=[int]$Matches[1]
if((Get-Content -Raw cmake/NativeApplication.cmake) -cnotmatch 'DASTE_STANDALONE_VERSION=([1-9][0-9]*) '){throw 'Missing release version'}
$to=[int]$Matches[1]
if($from -ge $to){throw 'Expected a newer target'}
$local=[Environment]::GetFolderPath('LocalApplicationData')
foreach($name in @('Daste','Programs\Daste')){if(Test-Path -LiteralPath (Join-Path $local $name)){throw 'Existing profile'}}
$nonce=[Guid]::NewGuid().ToString('N')
$work=New-Item -ItemType Directory -Path (Join-Path $env:RUNNER_TEMP "up-$nonce")
$install=Join-Path $work.FullName 'Installed Daste'
$db=Join-Path $local 'Daste\History.db'
$exe=Join-Path $install 'Daste.exe'
$ui=Join-Path $install 'ui\Daste.ui.json'
$errorFile=Join-Path $install 'DasteUpdate.last-error.txt'
$helper=$null
$ProgressPreference='SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
function Record([string]$Step){Write-Host "STEP $Step"}
function Digest([string]$File){return (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash.ToLowerInvariant()}
function Asset([int]$V,[string]$Name){
 $base="https://github.com/davidkane0526/Daste/releases/download/v0.1.0-alpha.$V"
 $dest=Join-Path $work.FullName $Name
 Invoke-WebRequest -UseBasicParsing -Uri "$base/$Name.sha256" -OutFile "$dest.sha256" -TimeoutSec 60
 Invoke-WebRequest -UseBasicParsing -Uri "$base/$Name" -OutFile $dest -TimeoutSec 180
 $h=Digest $dest
 if([IO.File]::ReadAllText("$dest.sha256").Trim() -cne "$h  $Name"){throw "Checksum mismatch $Name"}
 Record "$Name $h"
 return $dest
}
function Wait-Until([string]$Name,[scriptblock]$Check,[int]$Seconds=45){
 $watch=[Diagnostics.Stopwatch]::StartNew()
 while($watch.Elapsed.TotalSeconds -lt $Seconds){
  if(Test-Path -LiteralPath $errorFile){throw [IO.File]::ReadAllText($errorFile)}
  if($helper -and $helper.WaitForExit(0) -and $helper.ExitCode -ne 0){throw "Updater exit code $($helper.ExitCode)"}
  $value=& $Check
  if($value){return $value}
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

Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Text.RegularExpressions;
using System.Runtime.InteropServices;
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

Add-Type -ReferencedAssemblies @('System.dll','System.Core.dll') -TypeDefinition @'
using System;using System.Collections.Generic;using System.Diagnostics;using System.Runtime.InteropServices;using System.Text;using System.Threading;
// Every Daste window that is really on screen (visible and not cloaked) while the update runs.
public static class Seen {
 delegate bool V(IntPtr w,IntPtr d);
 [DllImport("user32.dll")] static extern bool EnumWindows(V f,IntPtr d);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w,out uint id);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr w);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr w,StringBuilder t,int n);
 [DllImport("dwmapi.dll")] static extern int DwmGetWindowAttribute(IntPtr w,int a,out int v,int n);
 [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr w,out R r);
 [StructLayout(LayoutKind.Sequential)] struct R{public int l,t,r,b;}
 static volatile bool stop;static Thread thread;static Stopwatch watch;
 static HashSet<string> keys=new HashSet<string>();public static List<string> Lines=new List<string>();
 public static HashSet<int> Pids=new HashSet<int>(),Shown=new HashSet<int>(),Hidden=new HashSet<int>();
 static void Loop(){
  var known=new Dictionary<uint,bool>();long next=0;
  while(!stop){
   if(watch.ElapsedMilliseconds>=next){next=watch.ElapsedMilliseconds+30;foreach(var p in Process.GetProcessesByName("Daste")){Pids.Add(p.Id);known[(uint)p.Id]=true;p.Dispose();}}
   EnumWindows(delegate(IntPtr w,IntPtr d){
    uint id;GetWindowThreadProcessId(w,out id);if(!known.ContainsKey(id)||!IsWindowVisible(w))return true;
    R r;GetWindowRect(w,out r);if(r.r-r.l<20||r.b-r.t<20)return true;
    int c=0;DwmGetWindowAttribute(w,14,out c,4);var t=new StringBuilder(128);GetClassName(w,t,128);
    (c==0?Shown:Hidden).Add((int)id);
    if(keys.Add(id+t.ToString()+c))Lines.Add(watch.ElapsedMilliseconds+" ms pid "+id+" "+t+" cloaked="+c+" "+(r.r-r.l)+"x"+(r.b-r.t));
    return true;},IntPtr.Zero);
   Thread.Sleep(3);
  }
 }
 public static void Start(){watch=Stopwatch.StartNew();thread=new Thread(Loop);thread.IsBackground=true;thread.Start();}
 public static void Stop(){stop=true;thread.Join();}
}
'@
$setup=Asset $from "Daste-alpha$from-setup-x64.exe"
$zip=Asset $to "Daste-alpha$to-win-x64.zip"
$next=Join-Path $work.FullName "published$to"
Expand-Archive -LiteralPath $zip -DestinationPath $next
if([IO.File]::ReadAllText((Join-Path $next "source-commit.txt")).Trim() -cne $env:GITHUB_SHA){throw "Wrong $to source"}
$p=Start-Process -FilePath $setup -ArgumentList @('/SP-','/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/TASKS=',('/DIR="'+$install+'"')) -PassThru
if(!$p.WaitForExit(180000) -or $p.ExitCode -ne 0){throw "$from setup failed"}
[IO.File]::AppendAllText($ui,' ');$uiHash=Digest $ui
$first=Start-Process -FilePath $exe -ArgumentList '--fresh --basic-formats --allow dasteupgradefixture.exe' -PassThru
Wait-Until 'capture prompt' {[PublishedDaste]::Confirm($first.Id,$false)}|Out-Null
Wait-Frame $first 0 $from
Close-App $first
Check-History 'seed'
$old=Start-Process -FilePath $exe -ArgumentList '--fresh' -PassThru
$null=$old.Handle
Wait-Frame $old 1 $from
Record "$from shows the seeded favourite"
$owner=[PublishedDaste]::Owner($old.Id)
if(!$owner){throw 'No owner window'}
$cmd='-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "'+(Join-Path $install 'DasteUpdate.ps1')+'" -Current '+$from+' -Target '+$to+' -ParentId '+$old.Id+' -HostHandle '+$owner+' -Chinese 1 -Embedded'
$start=[Diagnostics.ProcessStartInfo]::new((Join-Path $PSHOME 'powershell.exe'),$cmd)
$start.WorkingDirectory=$install;$start.UseShellExecute=$false
[Seen]::Start()
$helper=[Diagnostics.Process]::Start($start);$null=$helper.Handle
Record "started the updater shipped with $from"
Wait-Until "$from shutdown" {$old.HasExited} 300|Out-Null
if($old.ExitCode -ne 0){throw "$from exited abnormally"}
$new=Wait-Until "$to restarted" {
 foreach($q in [Diagnostics.Process]::GetProcessesByName("Daste")){if($q.Id -ne $old.Id -and [PublishedDaste]::Ready($q.Id,1,$to) -and $q.MainModule.FileName -eq $exe){return $q}}
} 300
Record "$to restarted by itself and painted the history"
Wait-Until 'updater finished' {$helper.WaitForExit(0) -and (Test-Path -LiteralPath (Join-Path $install 'DasteUpdate.last-success.txt'))} 120|Out-Null
Record ([IO.File]::ReadAllText((Join-Path $install 'DasteUpdate.last-success.txt')))
Start-Sleep -Seconds 2;[Seen]::Stop()
foreach($l in [Seen]::Lines){Record $l}
$others=@([Seen]::Pids | Where-Object {$_ -ne $old.Id -and $_ -ne $new.Id})
Record "old $($old.Id), new $($new.Id), self-test processes: $($others -join ' '); of these on screen: $(@($others | Where-Object {[Seen]::Shown.Contains($_)}) -join ' '); hidden windows only: $(@($others | Where-Object {[Seen]::Hidden.Contains($_) -and ![Seen]::Shown.Contains($_)}) -join ' ')"
if(!$others.Count){throw 'The watcher never saw the self test'}
if(@($others | Where-Object {[Seen]::Shown.Contains($_)}).Count){throw 'A self-test window was on screen during the update'}
if(![Seen]::Shown.Contains($new.Id)){throw "The watcher never saw the restarted $to"}
$count=0
foreach($f in Get-ChildItem -LiteralPath $next -Recurse -File -Force){
 $rel=$f.FullName.Substring($next.Length+1)
 $want=if($rel -eq 'ui\Daste.ui.json'){$uiHash}else{Digest $f.FullName}
 if((Digest (Join-Path $install $rel)) -cne $want){throw "Installed byte mismatch: $rel"}
 $count++
}
Record "$count installed files match the published $to package; UI preferences kept"
if(Get-ChildItem -LiteralPath $install -Force -Directory -Filter '.daste-update-*'){throw 'Update workspace left behind'}
Wait-Frame $new 1 $to
Close-App $new
Check-History 'verify'
Record "PASSED history, favourite and capture policy intact after $from to $to"
