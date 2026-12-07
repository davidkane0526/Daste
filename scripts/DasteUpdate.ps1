# Daste native release updater. Local, user-initiated, never elevated.
param([int]$Current,[int]$Target,[int]$ParentId,[long]$HostHandle,[int]$Chinese=0,[switch]$SelfTest,[switch]$Embedded,[switch]$VerifyPackage,[switch]$RecoverPending,[string]$PackagePath,[string]$ChecksumPath)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
# Capture initialization errors as well as failures inside the main transaction.
$phase=0
function Write-Failure([string]$Message){
    $diagnostic='{0:o} Alpha {1} -> {2}; phase {3}; {4}' -f [DateTimeOffset]::Now,$Current,$Target,$script:phase,$Message
    try{[IO.File]::WriteAllText((Join-Path $PSScriptRoot 'DasteUpdate.last-error.txt'),$diagnostic)}catch{}
    if($Embedded){
        try{[Console]::WriteLine('E '+[Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($diagnostic)));[Console]::Out.Flush()}catch{}
    }
}
trap {
    if(-not $SelfTest -and -not $VerifyPackage){Write-Failure $_.Exception.GetBaseException().Message}
    Write-Error $_ -ErrorAction Continue
    exit 1
}
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
function Is-Managed([string]$Name){
    # No database, profile, startup registry, or user clipboard files.
    if($Name -notmatch '^[A-Za-z0-9 _.\-/()]+$' -or $Name -match '(^|/)\.{1,2}(/|$)|//|[ .](/|$)') {return $false}
    foreach($part in $Name.Split('/')){
        if($part -match '^(?i:CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(?:\.|$)'){return $false}
    }
    if($Name -match '^[^/]+\.(exe|dll|manifest|pdb)$'){return $true}
    if($Name -in @('DasteUpdate.ps1','Start-Daste.cmd','Start-Daste-preview.cmd','READ-FIRST.md','LICENSE-Ditto.txt','source-commit.txt','exe-sha256.txt','Daste-native-version.txt','ui/Daste.ui.json','ui/README.md','ui/REMOTE-UPDATE.md')){return $true}
    # Private SDK runtime directory: never accept database/profile/script files.
    if($Name -match '^AcrylicRuntime/(?:[^/]+/)*[^/]+\.(dll|exe|pri|winmd|manifest|json|xml|png|jpg|jpeg|bmp|ico|txt|md|dat|bin|xaml|xbf|mui|res|config|onnx|msix|cat|lic|license|html|css|js|ttf|otf|wav|map|pem|p7x|appx)$'){return $true}
    return $Name -match '^(Language|Themes|Addins)/[^/]+\.(xml|dll|png|ico|bmp|txt)$'
}
function Get-ExpectedHash([string]$Text,[string]$Name){
    $matchesFound=@([regex]::Matches($Text,'(?m)^([a-fA-F0-9]{64})[ \t]+\*?'+[regex]::Escape($Name)+'\r?$'))
    if($matchesFound.Count -ne 1){throw 'Missing or ambiguous release checksum'}
    return $matchesFound[0].Groups[1].Value.ToLowerInvariant()
}
function Safe-Path([string]$Base,[string]$Relative){
    if(-not (Is-Managed $Relative)){throw "Unmanaged path: $Relative"}
    $baseFull=[IO.Path]::GetFullPath($Base).TrimEnd('\')+'\'
    $full=[IO.Path]::GetFullPath([IO.Path]::Combine($baseFull,$Relative.Replace('/','\')))
    if(-not $full.StartsWith($baseFull,[StringComparison]::OrdinalIgnoreCase)){throw 'Path escapes directory'}
    $path=$baseFull.TrimEnd('\')
    foreach($component in $Relative.Split('/')){
        $path=[IO.Path]::Combine($path,$component)
        if(Test-Path -LiteralPath $path){
            if(([IO.File]::GetAttributes($path) -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw "Reparse point refused: $path"}
        }
    }
    return $full
}
function Expand-Managed([string]$Zip,[string]$Stage){
    $archive=[IO.Compression.ZipFile]::OpenRead($Zip)
    $seen=New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    $total=0L
    try{
        if($archive.Entries.Count -gt 10000){throw 'Archive contains too many entries'}
        foreach($entry in $archive.Entries){
            $name=$entry.FullName.Replace('\','/')
            if($name -match '(^/|:|(^|/)\.{1,2}(/|$)|//)'){throw 'Unsafe archive path'}
            if($name.EndsWith('/')){continue}
            if(-not (Is-Managed $name)){continue}
            if(-not $seen.Add($name)){throw 'Duplicate release file'}
            $total+=$entry.Length
            if($total -gt 1073741824 -or $entry.Length -gt 536870912){throw 'Archive expansion too large'}
            $dest=Safe-Path $Stage $name
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,$dest,$false)
        }
    }finally{$archive.Dispose()}
    if(-not $seen.Contains('Daste.exe') -or -not $seen.Contains('DasteUpdate.ps1') -or -not $seen.Contains('Daste-native-version.txt') -or -not $seen.Contains('exe-sha256.txt')){throw 'Not a complete Daste update package'}
    foreach($name in $seen){$name}
}
function Get-ExeManifestHash([string]$Manifest){
    $found=@([regex]::Matches($Manifest,'(?im)^\s*Hash\s*:\s*([a-f0-9]{64})\s*$'))
    if($found.Count -ne 1){throw 'Missing or ambiguous executable hash'}
    return $found[0].Groups[1].Value.ToLowerInvariant()
}
function Assert-InstalledExe([string]$Root,[string]$ExpectedHash,[int]$Version){
    $file=Join-Path $Root 'Daste.exe'
    if((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant() -ne $ExpectedHash){throw 'Installed executable hash mismatch'}
    if([IO.File]::ReadAllText((Join-Path $Root 'Daste-native-version.txt')).Trim() -ne "DASTE-NATIVE $Version"){throw 'Installed version marker mismatch'}
}
function Apply-Managed([string]$Root,[string]$Stage,[string]$Backup,[string[]]$Names,[int]$FailAfter=-1){
    $changes=New-Object 'System.Collections.Generic.List[object]'
    try{
        # Replace dependencies first, the executable next, and version marker last.
        foreach($name in @($Names | Sort-Object @{Expression={if($_ -eq 'Daste-native-version.txt'){2}elseif($_ -eq 'Daste.exe'){1}else{0}}},@{Expression={$_}})){
            $dest=Safe-Path $Root $name
            if($name -eq 'ui/Daste.ui.json' -and (Test-Path -LiteralPath $dest)){continue}
            $source=Safe-Path $Stage $name
            $old=Safe-Path $Backup $name
            # Retain recoverable bytes without a launchable old Daste.exe in the backup.
            if($name -match '(?i)\.exe$'){$old+='.rollback'}
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
            $had=[IO.File]::Exists($dest)
            if($had){
                [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($old))
                [IO.File]::Move($dest,$old)
            }
            $changes.Add([pscustomobject]@{Dest=$dest;Old=$old;Had=$had})
            [IO.File]::Move($source,$dest)
            if($FailAfter -ge 0 -and $changes.Count -ge $FailAfter){throw 'Injected rollback test'}
        }
        return @($changes.ToArray())
    }catch{
        Undo-Managed ($changes.ToArray())
        throw
    }
}
function Undo-Managed($Changes){
    $errors=@()
    for($i=$Changes.Count-1;$i -ge 0;--$i){
        $c=$Changes[$i]
        try{if([IO.File]::Exists($c.Dest)){[IO.File]::Delete($c.Dest)}
            if($c.Had){[IO.File]::Move($c.Old,$c.Dest)}
        }catch{$errors+= $_.Exception.Message}
    }
    if($errors.Count){throw ('Rollback incomplete: '+($errors -join '; '))}
}

# Durable intent is written before the first rename. All paths are reconstructed
# from the managed allowlist, never from absolute paths supplied by the journal.
function Write-DurableNew([string]$Path,[string]$Text){
    $tmp=$Path+'.writing'
    $bytes=[Text.Encoding]::UTF8.GetBytes($Text)
    $stream=[IO.FileStream]::new($tmp,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None,4096,[IO.FileOptions]::WriteThrough)
    try{$stream.Write($bytes,0,$bytes.Length);$stream.Flush($true)}finally{$stream.Dispose()}
    [IO.File]::Move($tmp,$Path)
}
function Assert-PlainDirectory([string]$Path){
    if(-not [IO.Directory]::Exists($Path) -or ([IO.File]::GetAttributes($Path) -band [IO.FileAttributes]::ReparsePoint)){throw "Unsafe recovery directory: $Path"}
}
function Assert-Workspace([string]$Root,[string]$Work){
    Assert-PlainDirectory $Root
    Assert-PlainDirectory $Work
    if([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($Work)) -ne [IO.Path]::GetFullPath($Root).TrimEnd('\') -or [IO.Path]::GetFileName($Work) -notmatch '^\.daste-update-[a-f0-9]{32}
    if($Target -le 0 -or -not $PackagePath -or -not $ChecksumPath){throw 'VerifyPackage requires Target, PackagePath and ChecksumPath'}
    $zip=(Resolve-Path -LiteralPath $PackagePath).Path
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText((Resolve-Path -LiteralPath $ChecksumPath).Path)) ([IO.Path]::GetFileName($zip))
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Real release ZIP checksum mismatch'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DastePackageCheck-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$work=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'));$stage=Join-Path $work 'stage';$backup=Join-Path $work 'backup'
        [void][IO.Directory]::CreateDirectory($stage);[void][IO.Directory]::CreateDirectory($backup)
        $names=@(Expand-Managed $zip $stage)
        $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
        Assert-InstalledExe $stage $exeHash $Target
        if($zip -like '*-win-x64.zip'){
            foreach($required in @('AcrylicRuntime/DasteAcrylicBridge.dll','AcrylicRuntime/Microsoft.WindowsAppRuntime.dll')){
                if($required -notin $names){throw "Portable release missing managed runtime: $required"}
            }
        }
        foreach($file in @('Daste.exe','Daste.Settings','Daste.db','Ditto.db','portable')){
            [IO.File]::WriteAllText((Join-Path $root $file),"fixture:$file")
        }
        $null=New-Intent $root $work $names
        Install-Intent $root $work
        Assert-InstalledExe $root $exeHash $Target
        foreach($file in @('Daste.Settings','Daste.db','Ditto.db','portable')){
            if([IO.File]::ReadAllText((Join-Path $root $file)) -ne "fixture:$file"){throw "Real package changed user data: $file"}
        }
        Undo-Intent $root $work
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'fixture:Daste.exe'){throw 'Real package rollback failed'}
        Write-Host "PASS: real release archive verification, replacement and rollback: $zip"
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    exit 0
}
if($SelfTest){
    foreach($bad in @('../Daste.exe','C:/Daste.exe','/Daste.exe','Ditto.db','Daste.db','Ditto.Settings','Daste.Settings','ui/Daste.previous.json','foo/../Daste.exe','CON.exe','Language/NUL.xml','ui//README.md')){if(Is-Managed $bad){throw "Accepted unsafe path $bad"}}
    if(-not (Is-Managed 'Daste.exe') -or -not (Is-Managed 'Language/Chinese Simplified.xml') -or -not (Is-Managed 'AcrylicRuntime/Microsoft.WindowsAppRuntime.dll') -or -not (Is-Managed 'AcrylicRuntime/en-US/resources.pri')){throw 'Valid payload rejected'}
    foreach($bad in @('AcrylicRuntime/Daste.db','AcrylicRuntime/../Daste.exe','AcrylicRuntime/Daste.Settings','AcrylicRuntime/test.ps1')){if(Is-Managed $bad){throw "Accepted unmanaged runtime path $bad"}}
    $h='a'*64
    if((Get-ExpectedHash "$h  Daste-v0.1.0-alpha.22-win-x64.zip" 'Daste-v0.1.0-alpha.22-win-x64.zip') -ne $h){throw 'Hash parser failed'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DasteUpdaterTest-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        [IO.File]::WriteAllText((Join-Path $root 'Daste.exe'),'old')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.db'),'database')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.Settings'),'settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.Settings'),'daste settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.db'),'daste database')
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $failed=$false;try{Apply-Managed $root $stage $backup @('Daste.exe') 1}catch{$failed=$true}
        if(-not $failed -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Rollback failed'}
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $changed=@(Apply-Managed $root $stage $backup @('Daste.exe'))
        if(-not (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe.rollback') -PathType Leaf) -or (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe'))){throw 'Old executable is still launchable by its original name'}
        if($changed.Count -ne 1 -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'new' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.db')) -ne 'database' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.Settings')) -ne 'settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.Settings')) -ne 'daste settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.db')) -ne 'daste database'){throw 'Update preservation test failed'}
        $expectedExe=(Get-FileHash -LiteralPath (Join-Path $root 'Daste.exe') -Algorithm SHA256).Hash.ToLowerInvariant()
        $manifest="Algorithm : SHA256`r`nHash : $expectedExe`r`nPath : ignored"
        if((Get-ExeManifestHash $manifest) -ne $expectedExe){throw 'Executable hash parser failed'}
        [IO.File]::WriteAllText((Join-Path $root 'Daste-native-version.txt'),'DASTE-NATIVE 42')
        Assert-InstalledExe $root $expectedExe 42
        $rejected=$false;try{Assert-InstalledExe $root ('0'*64) 42}catch{$rejected=$true}
        if(-not $rejected){throw 'Wrong executable accepted'}
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Manual rollback failed'}
        # Simulate interruption at both rename boundaries, full installation
        # before readiness, and a second recovery after interrupted rollback.
        foreach($boundary in @('old-moved','new-moved','installed','conflict')){
            $work=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
            $st=Join-Path $work 'stage';$bk=Join-Path $work 'backup'
            [void][IO.Directory]::CreateDirectory($st);[void][IO.Directory]::CreateDirectory($bk)
            [IO.File]::WriteAllText((Join-Path $root 'Daste-native-version.txt'),'DASTE-NATIVE 42')
            [IO.File]::WriteAllText((Join-Path $st 'Daste.exe'),'new')
            [IO.File]::WriteAllText((Join-Path $st 'Daste-native-version.txt'),'DASTE-NATIVE 43')
            [IO.File]::WriteAllText((Join-Path $st 'extra.dll'),'new dependency')
            $null=New-Intent $root $work @('Daste.exe','Daste-native-version.txt','extra.dll')
            if($boundary -in @('installed','conflict')){Install-Intent $root $work}
            else{
                [IO.File]::Move((Join-Path $root 'Daste.exe'),(Join-Path $bk 'Daste.exe.rollback'))
                if($boundary -eq 'new-moved'){[IO.File]::Move((Join-Path $st 'Daste.exe'),(Join-Path $root 'Daste.exe'))}
            }
            if(@(Pending-Intent $root).Count -ne 1){throw 'Pending journal not discovered'}
            if($boundary -eq 'conflict'){
                [IO.File]::WriteAllText((Join-Path $root 'Daste.exe'),'unexpected')
                $rejected=$false;try{Undo-Intent $root $work}catch{$rejected=$true}
                if(-not $rejected -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'unexpected' -or -not (Test-Path -LiteralPath (Join-Path $bk 'Daste.exe.rollback'))){throw 'Conflicting file was not retained'}
                [IO.File]::WriteAllText((Join-Path $root 'Daste.exe'),'new')
            }
            Undo-Intent $root $work
            Undo-Intent $root $work
            if(@(Pending-Intent $root).Count -ne 0 -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old' -or [IO.File]::ReadAllText((Join-Path $root 'Daste-native-version.txt')) -ne 'DASTE-NATIVE 42' -or (Test-Path -LiteralPath (Join-Path $root 'extra.dll')) -or [IO.File]::ReadAllText((Join-Path $root 'Daste.db')) -ne 'daste database'){throw "Durable rollback failed: $boundary"}
        }
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    Write-Host 'PASS: update path allowlist, hash parsing, file replacement and rollback'
    exit 0
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class DasteUpdateWindow {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern IntPtr GetProp(IntPtr hwnd,string name);
 public static bool Ready(uint pid,int version){
  bool versionFound=false,frameFound=false;EnumWindows(delegate(IntPtr hwnd,IntPtr arg){
    uint owner;GetWindowThreadProcessId(hwnd,out owner);
    if(owner==pid){if(GetProp(hwnd,"Daste.ProgramVersion").ToInt64()==version)versionFound=true;
      if(GetProp(hwnd,"Daste.RenderRows").ToInt64()>0)frameFound=true;}
    return true;
  },IntPtr.Zero);return versionFound&&frameFound;
 }
}
'@
# Use English in the source file for Windows PowerShell 5.1 compatibility.
# The native Daste menu itself is localized.
$form=$null;$label=$null;$bar=$null
if(-not $Embedded){
$form=New-Object Windows.Forms.Form
$form.Text="Daste - Alpha $Target"
$form.Width=440;$form.Height=148;$form.StartPosition='CenterScreen'
$form.FormBorderStyle='FixedDialog';$form.MaximizeBox=$false;$form.MinimizeBox=$false;$form.ControlBox=$false
$label=New-Object Windows.Forms.Label
$label.Left=18;$label.Top=15;$label.Width=392;$label.Height=38
$bar=New-Object Windows.Forms.ProgressBar
$bar.Left=18;$bar.Top=61;$bar.Width=392;$bar.Height=20;$bar.Style='Marquee'
$form.Controls.Add($label);$form.Controls.Add($bar)
}
function Show-State([string]$Message){if(-not $Embedded){$label.Text=$Message;[Windows.Forms.Application]::DoEvents()}}
$phase=0
function Report([int]$Phase,[long]$Done=0,[long]$Total=0){
    $script:phase=$Phase
    if($Embedded){try{[Console]::WriteLine("P $Phase $Done $Total");[Console]::Out.Flush()}catch{}}
}
# Windows PowerShell 5.1 can inherit obsolete TLS defaults from .NET.
[Net.ServicePointManager]::SecurityProtocol=[Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
function Download-AssetOnce([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    $uri=[Uri]$Url
    for($r=0;$r -lt 6;$r++){
        if($uri.Scheme -ne 'https' -or $uri.Host -notin @('github.com','release-assets.githubusercontent.com','objects.githubusercontent.com')){throw 'Unexpected download host'}
        $req=[Net.HttpWebRequest]::Create($uri)
        $req.AllowAutoRedirect=$false;$req.Timeout=60000;$req.ReadWriteTimeout=60000;$req.UserAgent='DasteUpdater/2'
        $resp=$req.GetResponse()
        try{
            if([int]$resp.StatusCode -in @(301,302,303,307,308)){$uri=[Uri]::new($uri,$resp.Headers['Location']);continue}
            if([int]$resp.StatusCode -ne 200 -or $resp.ContentLength -gt $Limit){throw 'Invalid download response'}
            $stream=$resp.GetResponseStream();$output=[IO.File]::Open($Dest,[IO.FileMode]::CreateNew)
            try{
                $buf=New-Object byte[] 65536;$total=0L;$timer=[Diagnostics.Stopwatch]::StartNew();$lastReport=-1000L
                while(($n=$stream.Read($buf,0,$buf.Length)) -gt 0){
                    $total+=$n
                    if($total -gt $Limit -or $timer.Elapsed.TotalMinutes -gt 15){throw 'Download limit exceeded'}
                    $output.Write($buf,0,$n)
                    if(-not $Embedded -and $resp.ContentLength -gt 0){$bar.Style='Continuous';$bar.Value=[int][Math]::Min(100,[Math]::Floor(100*$total/$resp.ContentLength))}
                    if($timer.ElapsedMilliseconds-$lastReport -ge 150){Report $Phase $total ([Math]::Max(0L,$resp.ContentLength));$lastReport=$timer.ElapsedMilliseconds}
                    Show-State ("Downloading: {0:N1} MiB" -f ($total/1MB))
                }
                if($total -le 0 -or ($resp.ContentLength -ge 0 -and $total -ne $resp.ContentLength)){throw 'Incomplete download'}
                $output.Flush();Report $Phase $total ([Math]::Max(0L,$resp.ContentLength))
            }finally{$output.Dispose();$stream.Dispose()}
            return
        }finally{$resp.Dispose()}
    }
    throw 'Too many redirects'
}
function Download-Asset([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    for($attempt=1;$attempt -le 3;$attempt++){
        try{
            Report $Phase
            Download-AssetOnce $Url $Dest $Limit $Phase
            return
        }catch{
            $failure=$_.Exception.GetBaseException().Message
            Remove-Item -LiteralPath $Dest -Force -ErrorAction SilentlyContinue
            if($attempt -eq 3){throw "Download failed after 3 attempts: $failure"}
            Show-State "Download interrupted; retrying ($attempt/3)..."
            Start-Sleep -Seconds (2*$attempt)
        }
    }
}
$work=$null;$mutex=$null;$locked=$false;$restart=$false;$intent=$false;$newProcess=$null
try{
    if($Current -lt 21 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0){throw 'Invalid version request'}
    $root=[IO.Path]::GetFullPath($PSScriptRoot)
    $exe=Join-Path $root 'Daste.exe'
    if(-not (Test-Path -LiteralPath (Join-Path $root 'portable') -PathType Leaf) -or (Get-Content -LiteralPath (Join-Path $root 'Daste-native-version.txt') -Raw).Trim() -ne "DASTE-NATIVE $Current"){throw 'Only a packaged portable Daste installation can be updated'}
    if(([IO.File]::GetAttributes($root) -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw 'Reparse-point install root refused'}
    $parent=[Diagnostics.Process]::GetProcessById($ParentId)
    if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected parent executable'}
    [uint32]$pidCheck=0
    if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$pidCheck) -eq 0 -or $pidCheck -ne $ParentId){throw 'Invalid Daste main window'}
    $mutex=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate')
    try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(-not $locked){throw 'Another Daste update is running'}
    $pending=@(Pending-Intent $root)
    if($pending.Count){throw ('Pending update recovery. Close Daste and run Recover-DasteUpdate.ps1 -RecoverPending in: '+($pending -join '; '))}
    $work=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    $stage=Join-Path $work 'stage';$backup=Join-Path $work 'backup'
    [void][IO.Directory]::CreateDirectory($stage);[void][IO.Directory]::CreateDirectory($backup)
    if(-not $Embedded){$form.Show()}
    $tag="v0.1.0-alpha.$Target";$name=if(Test-Path -LiteralPath (Join-Path $root 'Daste-installed.txt') -PathType Leaf){"Daste-$tag-installed-update-x64.zip"}else{"Daste-$tag-win-x64.zip"}
    $url="https://github.com/davidkane0526/Daste/releases/download/$tag"
    $sum=Join-Path $work 'SHA256SUMS.txt';$zip=Join-Path $work $name
    Show-State 'Downloading release checksum...'
    Report 1;Download-Asset "$url/SHA256SUMS.txt" $sum 65536 1
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText($sum)) $name
    Report 2;Download-Asset "$url/$name" $zip 536870912 2
    Report 3;Show-State 'Verifying SHA-256 and preparing files...'
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Release checksum mismatch'}
    $names=@(Expand-Managed $zip $stage)
    if([IO.File]::ReadAllText((Join-Path $stage 'Daste-native-version.txt')).Trim() -ne "DASTE-NATIVE $Target"){throw 'Release version marker mismatch'}
    $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
    Assert-InstalledExe $stage $exeHash $Target
    foreach($n in $names){[void](Safe-Path $root $n)}
    if(-not $Embedded){$bar.Style='Continuous';$bar.Value=100}
    Show-State 'Verified. Ready to install.'
    if(-not $Embedded -and [Windows.Forms.MessageBox]::Show($form,"Install Alpha $Target and restart Daste? Clipboard history and settings will be kept.","Daste update",'YesNo','Question') -ne 'Yes'){return}
    Report 4;Show-State 'Closing Daste normally...'
    if(-not $parent.HasExited){
        [uint32]$ownerPid=0
        if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$ownerPid) -eq 0 -or $ownerPid -ne $ParentId -or -not [DasteUpdateWindow]::PostMessage([IntPtr]$HostHandle,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Cannot request normal shutdown'}
        if(-not $parent.WaitForExit(60000)){throw 'Daste did not exit; no files changed'}
    }
    foreach($running in @(Get-Process -Name Daste -ErrorAction SilentlyContinue)){
        try{$runningPath=$running.MainModule.FileName}catch{continue}
        if([string]::Equals($runningPath,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Another Daste process is still running; no files changed'}
    }
    $restart=$true
    Show-State 'Installing program files...'
    $null=New-Intent $root $work $names
    $intent=$true
    Install-Intent $root $work
    Assert-InstalledExe $root $exeHash $Target
    $env:DASTE_NATIVE_PANEL='1';$env:DASTE_OPEN_ON_START='1';$env:DASTE_DEBUG_SESSION=''
    $newProcess=Start-Process -FilePath $exe -WorkingDirectory $root -PassThru -ErrorAction Stop
    # A live but unready process is never killed or replaced.
    $restart=$false
    $deadline=[DateTime]::UtcNow.AddSeconds(45)
    $ready=$false
    do{
        $newProcess.Refresh()
        if($newProcess.HasExited){break}
        if([DasteUpdateWindow]::Ready([uint32]$newProcess.Id,$Target)){$ready=$true;break}
        Start-Sleep -Milliseconds 200
    }while([DateTime]::UtcNow -lt $deadline)
    if(-not $ready){
        throw "Alpha $Target startup or actual first frame not confirmed. Recovery files retained at $work."
    }
    Assert-InstalledExe $root $exeHash $Target
    Write-DurableNew (Join-Path $work 'committed') "DASTE-NATIVE $Target"
    $intent=$false

    $success='{0:o} Alpha {1} -> {2}; PID {3}; EXE {4}; SHA256 {5}' -f [DateTimeOffset]::Now,$Current,$Target,$newProcess.Id,$exe,$exeHash
    [IO.File]::WriteAllText((Join-Path $root 'DasteUpdate.last-success.txt'),$success)
    Remove-Item -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Force -ErrorAction SilentlyContinue
    Report 6;Show-State 'Update installed and verified.'
    # Keep the previous program files for manual recovery; remove only staging.
    Remove-Item -LiteralPath $zip,$sum -Force -ErrorAction SilentlyContinue
     # Keep empty stage directory for workspace validation of committed journals.
    Get-ChildItem -LiteralPath $stage -Force | Remove-Item -Recurse -Force -ErrorAction SilentlyContinue
    if(-not $Embedded){[Windows.Forms.MessageBox]::Show($form,"Alpha $Target installed. Previous files: $backup",'Daste update','OK','Information') | Out-Null}
}catch{
    $message=$_.Exception.GetBaseException().Message
    if($intent){
        try{
            if($newProcess){$newProcess.Refresh();if(-not $newProcess.HasExited){throw 'New Daste is still running; close it before offline recovery'}}
            Undo-Intent $root $work
            $intent=$false;$restart=$true
            $message+=' Previous program files restored and verified.'
        }catch{$restart=$false;$message+=' Recovery retained: '+$_.Exception.GetBaseException().Message}
    }
    Write-Failure $message
    if($restart -and -not $intent -and (Test-Path -LiteralPath $exe)){try{Start-Process -FilePath $exe -WorkingDirectory $root}catch{}}
    Report 5
    if(-not $Embedded -or $restart -or $phase -eq 4){[Windows.Forms.MessageBox]::Show("Update failed: $message"+$(if($work){"\r\nRecovery files: $work"}else{''}),'Daste update','OK','Error') | Out-Null}
    if($Embedded){exit 1}
}finally{
    if($form){$form.Dispose()}
    # Failed installs with backup files are retained; never delete recovery data.
    if($work -and (Test-Path -LiteralPath $work) -and -not (Test-Path -LiteralPath (Join-Path $work 'intent.json')) -and @(Get-ChildItem -LiteralPath (Join-Path $work 'backup') -File -Recurse -ErrorAction SilentlyContinue).Count -eq 0){Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
    if($locked){$mutex.ReleaseMutex()}
    if($mutex){$mutex.Dispose()}
}
){throw 'Invalid update workspace'}
    Assert-PlainDirectory (Join-Path $Work 'stage')
    Assert-PlainDirectory (Join-Path $Work 'backup')
}
function File-HashOrAbsent([string]$Path){
    if(Test-Path -LiteralPath $Path){
        $attributes=[IO.File]::GetAttributes($Path)
        if($attributes -band ([IO.FileAttributes]::Directory -bor [IO.FileAttributes]::ReparsePoint)){throw "Unsafe managed file: $Path"}
        return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    return ''
}
function Rollback-Path([string]$Backup,[string]$Name){
    $old=Safe-Path $Backup $Name
    if($Name -match '(?i)\.exe
    if($Target -le 0 -or -not $PackagePath -or -not $ChecksumPath){throw 'VerifyPackage requires Target, PackagePath and ChecksumPath'}
    $zip=(Resolve-Path -LiteralPath $PackagePath).Path
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText((Resolve-Path -LiteralPath $ChecksumPath).Path)) ([IO.Path]::GetFileName($zip))
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Real release ZIP checksum mismatch'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DastePackageCheck-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        $names=@(Expand-Managed $zip $stage)
        $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
        Assert-InstalledExe $stage $exeHash $Target
        if($zip -like '*-win-x64.zip'){
            foreach($required in @('AcrylicRuntime/DasteAcrylicBridge.dll','AcrylicRuntime/Microsoft.WindowsAppRuntime.dll')){
                if($required -notin $names){throw "Portable release missing managed runtime: $required"}
            }
        }
        foreach($file in @('Daste.exe','Daste.Settings','Daste.db','Ditto.db','portable')){
            [IO.File]::WriteAllText((Join-Path $root $file),"fixture:$file")
        }
        $changed=@(Apply-Managed $root $stage $backup $names)
        Assert-InstalledExe $root $exeHash $Target
        foreach($file in @('Daste.Settings','Daste.db','Ditto.db','portable')){
            if([IO.File]::ReadAllText((Join-Path $root $file)) -ne "fixture:$file"){throw "Real package changed user data: $file"}
        }
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'fixture:Daste.exe'){throw 'Real package rollback failed'}
        Write-Host "PASS: real release archive verification, replacement and rollback: $zip"
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    exit 0
}
if($SelfTest){
    foreach($bad in @('../Daste.exe','C:/Daste.exe','/Daste.exe','Ditto.db','Daste.db','Ditto.Settings','Daste.Settings','ui/Daste.previous.json','foo/../Daste.exe','CON.exe','Language/NUL.xml','ui//README.md')){if(Is-Managed $bad){throw "Accepted unsafe path $bad"}}
    if(-not (Is-Managed 'Daste.exe') -or -not (Is-Managed 'Language/Chinese Simplified.xml') -or -not (Is-Managed 'AcrylicRuntime/Microsoft.WindowsAppRuntime.dll') -or -not (Is-Managed 'AcrylicRuntime/en-US/resources.pri')){throw 'Valid payload rejected'}
    foreach($bad in @('AcrylicRuntime/Daste.db','AcrylicRuntime/../Daste.exe','AcrylicRuntime/Daste.Settings','AcrylicRuntime/test.ps1')){if(Is-Managed $bad){throw "Accepted unmanaged runtime path $bad"}}
    $h='a'*64
    if((Get-ExpectedHash "$h  Daste-v0.1.0-alpha.22-win-x64.zip" 'Daste-v0.1.0-alpha.22-win-x64.zip') -ne $h){throw 'Hash parser failed'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DasteUpdaterTest-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        [IO.File]::WriteAllText((Join-Path $root 'Daste.exe'),'old')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.db'),'database')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.Settings'),'settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.Settings'),'daste settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.db'),'daste database')
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $failed=$false;try{Apply-Managed $root $stage $backup @('Daste.exe') 1}catch{$failed=$true}
        if(-not $failed -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Rollback failed'}
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $changed=@(Apply-Managed $root $stage $backup @('Daste.exe'))
        if(-not (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe.rollback') -PathType Leaf) -or (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe'))){throw 'Old executable is still launchable by its original name'}
        if($changed.Count -ne 1 -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'new' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.db')) -ne 'database' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.Settings')) -ne 'settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.Settings')) -ne 'daste settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.db')) -ne 'daste database'){throw 'Update preservation test failed'}
        $expectedExe=(Get-FileHash -LiteralPath (Join-Path $root 'Daste.exe') -Algorithm SHA256).Hash.ToLowerInvariant()
        $manifest="Algorithm : SHA256`r`nHash : $expectedExe`r`nPath : ignored"
        if((Get-ExeManifestHash $manifest) -ne $expectedExe){throw 'Executable hash parser failed'}
        [IO.File]::WriteAllText((Join-Path $root 'Daste-native-version.txt'),'DASTE-NATIVE 42')
        Assert-InstalledExe $root $expectedExe 42
        $rejected=$false;try{Assert-InstalledExe $root ('0'*64) 42}catch{$rejected=$true}
        if(-not $rejected){throw 'Wrong executable accepted'}
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Manual rollback failed'}
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    Write-Host 'PASS: update path allowlist, hash parsing, file replacement and rollback'
    exit 0
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class DasteUpdateWindow {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern IntPtr GetProp(IntPtr hwnd,string name);
 public static bool Ready(uint pid,int version){
  bool found=false;EnumWindows(delegate(IntPtr hwnd,IntPtr arg){
    uint owner;GetWindowThreadProcessId(hwnd,out owner);
    if(owner==pid&&GetProp(hwnd,"Daste.ProgramVersion").ToInt64()==version){found=true;return false;}
    return true;
  },IntPtr.Zero);return found;
 }
}
'@
# Use English in the source file for Windows PowerShell 5.1 compatibility.
# The native Daste menu itself is localized.
$form=$null;$label=$null;$bar=$null
if(-not $Embedded){
$form=New-Object Windows.Forms.Form
$form.Text="Daste - Alpha $Target"
$form.Width=440;$form.Height=148;$form.StartPosition='CenterScreen'
$form.FormBorderStyle='FixedDialog';$form.MaximizeBox=$false;$form.MinimizeBox=$false;$form.ControlBox=$false
$label=New-Object Windows.Forms.Label
$label.Left=18;$label.Top=15;$label.Width=392;$label.Height=38
$bar=New-Object Windows.Forms.ProgressBar
$bar.Left=18;$bar.Top=61;$bar.Width=392;$bar.Height=20;$bar.Style='Marquee'
$form.Controls.Add($label);$form.Controls.Add($bar)
}
function Show-State([string]$Message){if(-not $Embedded){$label.Text=$Message;[Windows.Forms.Application]::DoEvents()}}
$phase=0
function Report([int]$Phase,[long]$Done=0,[long]$Total=0){
    $script:phase=$Phase
    if($Embedded){try{[Console]::WriteLine("P $Phase $Done $Total");[Console]::Out.Flush()}catch{}}
}
# Windows PowerShell 5.1 can inherit obsolete TLS defaults from .NET.
[Net.ServicePointManager]::SecurityProtocol=[Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
function Download-AssetOnce([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    $uri=[Uri]$Url
    for($r=0;$r -lt 6;$r++){
        if($uri.Scheme -ne 'https' -or $uri.Host -notin @('github.com','release-assets.githubusercontent.com','objects.githubusercontent.com')){throw 'Unexpected download host'}
        $req=[Net.HttpWebRequest]::Create($uri)
        $req.AllowAutoRedirect=$false;$req.Timeout=60000;$req.ReadWriteTimeout=60000;$req.UserAgent='DasteUpdater/2'
        $resp=$req.GetResponse()
        try{
            if([int]$resp.StatusCode -in @(301,302,303,307,308)){$uri=[Uri]::new($uri,$resp.Headers['Location']);continue}
            if([int]$resp.StatusCode -ne 200 -or $resp.ContentLength -gt $Limit){throw 'Invalid download response'}
            $stream=$resp.GetResponseStream();$output=[IO.File]::Open($Dest,[IO.FileMode]::CreateNew)
            try{
                $buf=New-Object byte[] 65536;$total=0L;$timer=[Diagnostics.Stopwatch]::StartNew();$lastReport=-1000L
                while(($n=$stream.Read($buf,0,$buf.Length)) -gt 0){
                    $total+=$n
                    if($total -gt $Limit -or $timer.Elapsed.TotalMinutes -gt 15){throw 'Download limit exceeded'}
                    $output.Write($buf,0,$n)
                    if(-not $Embedded -and $resp.ContentLength -gt 0){$bar.Style='Continuous';$bar.Value=[int][Math]::Min(100,[Math]::Floor(100*$total/$resp.ContentLength))}
                    if($timer.ElapsedMilliseconds-$lastReport -ge 150){Report $Phase $total ([Math]::Max(0L,$resp.ContentLength));$lastReport=$timer.ElapsedMilliseconds}
                    Show-State ("Downloading: {0:N1} MiB" -f ($total/1MB))
                }
                if($total -le 0 -or ($resp.ContentLength -ge 0 -and $total -ne $resp.ContentLength)){throw 'Incomplete download'}
                $output.Flush();Report $Phase $total ([Math]::Max(0L,$resp.ContentLength))
            }finally{$output.Dispose();$stream.Dispose()}
            return
        }finally{$resp.Dispose()}
    }
    throw 'Too many redirects'
}
function Download-Asset([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    for($attempt=1;$attempt -le 3;$attempt++){
        try{
            Report $Phase
            Download-AssetOnce $Url $Dest $Limit $Phase
            return
        }catch{
            $failure=$_.Exception.GetBaseException().Message
            Remove-Item -LiteralPath $Dest -Force -ErrorAction SilentlyContinue
            if($attempt -eq 3){throw "Download failed after 3 attempts: $failure"}
            Show-State "Download interrupted; retrying ($attempt/3)..."
            Start-Sleep -Seconds (2*$attempt)
        }
    }
}
$work=$null;$mutex=$null;$locked=$false;$restart=$false;$changes=@()
try{
    if($Current -lt 21 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0){throw 'Invalid version request'}
    $root=[IO.Path]::GetFullPath($PSScriptRoot)
    $exe=Join-Path $root 'Daste.exe'
    if(-not (Test-Path -LiteralPath (Join-Path $root 'portable') -PathType Leaf) -or (Get-Content -LiteralPath (Join-Path $root 'Daste-native-version.txt') -Raw).Trim() -ne "DASTE-NATIVE $Current"){throw 'Only a packaged portable Daste installation can be updated'}
    if(([IO.File]::GetAttributes($root) -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw 'Reparse-point install root refused'}
    $parent=[Diagnostics.Process]::GetProcessById($ParentId)
    if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected parent executable'}
    [uint32]$pidCheck=0
    if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$pidCheck) -eq 0 -or $pidCheck -ne $ParentId){throw 'Invalid Daste main window'}
    $mutex=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate')
    try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(-not $locked){throw 'Another Daste update is running'}
    $work=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    $stage=Join-Path $work 'stage';$backup=Join-Path $work 'backup'
    [void][IO.Directory]::CreateDirectory($stage);[void][IO.Directory]::CreateDirectory($backup)
    if(-not $Embedded){$form.Show()}
    $tag="v0.1.0-alpha.$Target";$name=if(Test-Path -LiteralPath (Join-Path $root 'Daste-installed.txt') -PathType Leaf){"Daste-$tag-installed-update-x64.zip"}else{"Daste-$tag-win-x64.zip"}
    $url="https://github.com/davidkane0526/Daste/releases/download/$tag"
    $sum=Join-Path $work 'SHA256SUMS.txt';$zip=Join-Path $work $name
    Show-State 'Downloading release checksum...'
    Report 1;Download-Asset "$url/SHA256SUMS.txt" $sum 65536 1
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText($sum)) $name
    Report 2;Download-Asset "$url/$name" $zip 536870912 2
    Report 3;Show-State 'Verifying SHA-256 and preparing files...'
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Release checksum mismatch'}
    $names=@(Expand-Managed $zip $stage)
    if([IO.File]::ReadAllText((Join-Path $stage 'Daste-native-version.txt')).Trim() -ne "DASTE-NATIVE $Target"){throw 'Release version marker mismatch'}
    $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
    Assert-InstalledExe $stage $exeHash $Target
    foreach($n in $names){[void](Safe-Path $root $n)}
    if(-not $Embedded){$bar.Style='Continuous';$bar.Value=100}
    Show-State 'Verified. Ready to install.'
    if(-not $Embedded -and [Windows.Forms.MessageBox]::Show($form,"Install Alpha $Target and restart Daste? Clipboard history and settings will be kept.","Daste update",'YesNo','Question') -ne 'Yes'){return}
    Report 4;Show-State 'Closing Daste normally...'
    if(-not $parent.HasExited){
        [uint32]$ownerPid=0
        if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$ownerPid) -eq 0 -or $ownerPid -ne $ParentId -or -not [DasteUpdateWindow]::PostMessage([IntPtr]$HostHandle,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Cannot request normal shutdown'}
        if(-not $parent.WaitForExit(60000)){throw 'Daste did not exit; no files changed'}
    }
    foreach($running in @(Get-Process -Name Daste -ErrorAction SilentlyContinue)){
        try{$runningPath=$running.MainModule.FileName}catch{continue}
        if([string]::Equals($runningPath,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Another Daste process is still running; no files changed'}
    }
    $restart=$true
    Show-State 'Installing program files...'
    $changes=@(Apply-Managed $root $stage $backup $names)
    try{
        Assert-InstalledExe $root $exeHash $Target
        # Relaunch only the verified executable at the original installation path.
        $env:DASTE_NATIVE_PANEL='1';$env:DASTE_OPEN_ON_START='1';$env:DASTE_DEBUG_SESSION=''
        $newProcess=Start-Process -FilePath $exe -WorkingDirectory $root -PassThru -ErrorAction Stop
    }catch{Undo-Managed $changes;$changes=@();throw}
    # Never roll back while a new process is alive. A failed readiness check is
    # reported, not silently treated as a successful update.
    $restart=$false
    $deadline=[DateTime]::UtcNow.AddSeconds(45)
    $ready=$false
    do{
        $newProcess.Refresh()
        if($newProcess.HasExited){break}
        if([DasteUpdateWindow]::Ready([uint32]$newProcess.Id,$Target)){$ready=$true;break}
        Start-Sleep -Milliseconds 200
    }while([DateTime]::UtcNow -lt $deadline)
    if(-not $ready){
        throw "New executable installed at $exe but Alpha $Target startup was not confirmed. Previous files retained at $backup."
    }
    Assert-InstalledExe $root $exeHash $Target
    $success='{0:o} Alpha {1} -> {2}; PID {3}; EXE {4}; SHA256 {5}' -f [DateTimeOffset]::Now,$Current,$Target,$newProcess.Id,$exe,$exeHash
    [IO.File]::WriteAllText((Join-Path $root 'DasteUpdate.last-success.txt'),$success)
    Remove-Item -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Force -ErrorAction SilentlyContinue
    Report 6;Show-State 'Update installed and verified.'
    # Keep the previous program files for manual recovery; remove only staging.
    Remove-Item -LiteralPath $zip,$sum -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    if(-not $Embedded){[Windows.Forms.MessageBox]::Show($form,"Alpha $Target installed. Previous files: $backup",'Daste update','OK','Information') | Out-Null}
}catch{
    $message=$_.Exception.GetBaseException().Message
    Write-Failure $message
    if($restart -and $message -notlike 'Rollback incomplete:*' -and (Test-Path -LiteralPath $exe)){try{Start-Process -FilePath $exe -WorkingDirectory $root}catch{}}
    Report 5
    if(-not $Embedded -or $restart -or $phase -eq 4){[Windows.Forms.MessageBox]::Show("Update failed: $message"+$(if($work){"\r\nRecovery files: $work"}else{''}),'Daste update','OK','Error') | Out-Null}
    if($Embedded){exit 1}
}finally{
    if($form){$form.Dispose()}
    # Failed installs with backup files are retained; never delete recovery data.
    if($work -and (Test-Path -LiteralPath $work) -and @(Get-ChildItem -LiteralPath (Join-Path $work 'backup') -File -Recurse -ErrorAction SilentlyContinue).Count -eq 0){Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
    if($locked){$mutex.ReleaseMutex()}
    if($mutex){$mutex.Dispose()}
}
){$old+='.rollback'}
    return $old
}
function Read-Intent([string]$Root,[string]$Work){
    Assert-Workspace $Root $Work
    $journal=Join-Path $Work 'intent.json'
    if(-not (File-HashOrAbsent $journal) -or (Get-Item -LiteralPath $journal).Length -gt 4194304){throw 'Invalid recovery journal'}
    $plan=@(ConvertFrom-Json -InputObject ([IO.File]::ReadAllText($journal)))
    if($plan.Count -lt 1 -or $plan.Count -gt 10000){throw 'Invalid recovery plan length'}
    $seen=New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach($item in $plan){
        if($item.name -isnot [string] -or -not (Is-Managed $item.name) -or -not $seen.Add($item.name) -or $item.old -isnot [string] -or $item.new -isnot [string] -or $item.old -notmatch '^(?:[a-f0-9]{64})?
    if($Target -le 0 -or -not $PackagePath -or -not $ChecksumPath){throw 'VerifyPackage requires Target, PackagePath and ChecksumPath'}
    $zip=(Resolve-Path -LiteralPath $PackagePath).Path
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText((Resolve-Path -LiteralPath $ChecksumPath).Path)) ([IO.Path]::GetFileName($zip))
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Real release ZIP checksum mismatch'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DastePackageCheck-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        $names=@(Expand-Managed $zip $stage)
        $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
        Assert-InstalledExe $stage $exeHash $Target
        if($zip -like '*-win-x64.zip'){
            foreach($required in @('AcrylicRuntime/DasteAcrylicBridge.dll','AcrylicRuntime/Microsoft.WindowsAppRuntime.dll')){
                if($required -notin $names){throw "Portable release missing managed runtime: $required"}
            }
        }
        foreach($file in @('Daste.exe','Daste.Settings','Daste.db','Ditto.db','portable')){
            [IO.File]::WriteAllText((Join-Path $root $file),"fixture:$file")
        }
        $changed=@(Apply-Managed $root $stage $backup $names)
        Assert-InstalledExe $root $exeHash $Target
        foreach($file in @('Daste.Settings','Daste.db','Ditto.db','portable')){
            if([IO.File]::ReadAllText((Join-Path $root $file)) -ne "fixture:$file"){throw "Real package changed user data: $file"}
        }
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'fixture:Daste.exe'){throw 'Real package rollback failed'}
        Write-Host "PASS: real release archive verification, replacement and rollback: $zip"
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    exit 0
}
if($SelfTest){
    foreach($bad in @('../Daste.exe','C:/Daste.exe','/Daste.exe','Ditto.db','Daste.db','Ditto.Settings','Daste.Settings','ui/Daste.previous.json','foo/../Daste.exe','CON.exe','Language/NUL.xml','ui//README.md')){if(Is-Managed $bad){throw "Accepted unsafe path $bad"}}
    if(-not (Is-Managed 'Daste.exe') -or -not (Is-Managed 'Language/Chinese Simplified.xml') -or -not (Is-Managed 'AcrylicRuntime/Microsoft.WindowsAppRuntime.dll') -or -not (Is-Managed 'AcrylicRuntime/en-US/resources.pri')){throw 'Valid payload rejected'}
    foreach($bad in @('AcrylicRuntime/Daste.db','AcrylicRuntime/../Daste.exe','AcrylicRuntime/Daste.Settings','AcrylicRuntime/test.ps1')){if(Is-Managed $bad){throw "Accepted unmanaged runtime path $bad"}}
    $h='a'*64
    if((Get-ExpectedHash "$h  Daste-v0.1.0-alpha.22-win-x64.zip" 'Daste-v0.1.0-alpha.22-win-x64.zip') -ne $h){throw 'Hash parser failed'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DasteUpdaterTest-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        [IO.File]::WriteAllText((Join-Path $root 'Daste.exe'),'old')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.db'),'database')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.Settings'),'settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.Settings'),'daste settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.db'),'daste database')
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $failed=$false;try{Apply-Managed $root $stage $backup @('Daste.exe') 1}catch{$failed=$true}
        if(-not $failed -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Rollback failed'}
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $changed=@(Apply-Managed $root $stage $backup @('Daste.exe'))
        if(-not (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe.rollback') -PathType Leaf) -or (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe'))){throw 'Old executable is still launchable by its original name'}
        if($changed.Count -ne 1 -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'new' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.db')) -ne 'database' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.Settings')) -ne 'settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.Settings')) -ne 'daste settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.db')) -ne 'daste database'){throw 'Update preservation test failed'}
        $expectedExe=(Get-FileHash -LiteralPath (Join-Path $root 'Daste.exe') -Algorithm SHA256).Hash.ToLowerInvariant()
        $manifest="Algorithm : SHA256`r`nHash : $expectedExe`r`nPath : ignored"
        if((Get-ExeManifestHash $manifest) -ne $expectedExe){throw 'Executable hash parser failed'}
        [IO.File]::WriteAllText((Join-Path $root 'Daste-native-version.txt'),'DASTE-NATIVE 42')
        Assert-InstalledExe $root $expectedExe 42
        $rejected=$false;try{Assert-InstalledExe $root ('0'*64) 42}catch{$rejected=$true}
        if(-not $rejected){throw 'Wrong executable accepted'}
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Manual rollback failed'}
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    Write-Host 'PASS: update path allowlist, hash parsing, file replacement and rollback'
    exit 0
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class DasteUpdateWindow {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern IntPtr GetProp(IntPtr hwnd,string name);
 public static bool Ready(uint pid,int version){
  bool found=false;EnumWindows(delegate(IntPtr hwnd,IntPtr arg){
    uint owner;GetWindowThreadProcessId(hwnd,out owner);
    if(owner==pid&&GetProp(hwnd,"Daste.ProgramVersion").ToInt64()==version){found=true;return false;}
    return true;
  },IntPtr.Zero);return found;
 }
}
'@
# Use English in the source file for Windows PowerShell 5.1 compatibility.
# The native Daste menu itself is localized.
$form=$null;$label=$null;$bar=$null
if(-not $Embedded){
$form=New-Object Windows.Forms.Form
$form.Text="Daste - Alpha $Target"
$form.Width=440;$form.Height=148;$form.StartPosition='CenterScreen'
$form.FormBorderStyle='FixedDialog';$form.MaximizeBox=$false;$form.MinimizeBox=$false;$form.ControlBox=$false
$label=New-Object Windows.Forms.Label
$label.Left=18;$label.Top=15;$label.Width=392;$label.Height=38
$bar=New-Object Windows.Forms.ProgressBar
$bar.Left=18;$bar.Top=61;$bar.Width=392;$bar.Height=20;$bar.Style='Marquee'
$form.Controls.Add($label);$form.Controls.Add($bar)
}
function Show-State([string]$Message){if(-not $Embedded){$label.Text=$Message;[Windows.Forms.Application]::DoEvents()}}
$phase=0
function Report([int]$Phase,[long]$Done=0,[long]$Total=0){
    $script:phase=$Phase
    if($Embedded){try{[Console]::WriteLine("P $Phase $Done $Total");[Console]::Out.Flush()}catch{}}
}
# Windows PowerShell 5.1 can inherit obsolete TLS defaults from .NET.
[Net.ServicePointManager]::SecurityProtocol=[Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
function Download-AssetOnce([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    $uri=[Uri]$Url
    for($r=0;$r -lt 6;$r++){
        if($uri.Scheme -ne 'https' -or $uri.Host -notin @('github.com','release-assets.githubusercontent.com','objects.githubusercontent.com')){throw 'Unexpected download host'}
        $req=[Net.HttpWebRequest]::Create($uri)
        $req.AllowAutoRedirect=$false;$req.Timeout=60000;$req.ReadWriteTimeout=60000;$req.UserAgent='DasteUpdater/2'
        $resp=$req.GetResponse()
        try{
            if([int]$resp.StatusCode -in @(301,302,303,307,308)){$uri=[Uri]::new($uri,$resp.Headers['Location']);continue}
            if([int]$resp.StatusCode -ne 200 -or $resp.ContentLength -gt $Limit){throw 'Invalid download response'}
            $stream=$resp.GetResponseStream();$output=[IO.File]::Open($Dest,[IO.FileMode]::CreateNew)
            try{
                $buf=New-Object byte[] 65536;$total=0L;$timer=[Diagnostics.Stopwatch]::StartNew();$lastReport=-1000L
                while(($n=$stream.Read($buf,0,$buf.Length)) -gt 0){
                    $total+=$n
                    if($total -gt $Limit -or $timer.Elapsed.TotalMinutes -gt 15){throw 'Download limit exceeded'}
                    $output.Write($buf,0,$n)
                    if(-not $Embedded -and $resp.ContentLength -gt 0){$bar.Style='Continuous';$bar.Value=[int][Math]::Min(100,[Math]::Floor(100*$total/$resp.ContentLength))}
                    if($timer.ElapsedMilliseconds-$lastReport -ge 150){Report $Phase $total ([Math]::Max(0L,$resp.ContentLength));$lastReport=$timer.ElapsedMilliseconds}
                    Show-State ("Downloading: {0:N1} MiB" -f ($total/1MB))
                }
                if($total -le 0 -or ($resp.ContentLength -ge 0 -and $total -ne $resp.ContentLength)){throw 'Incomplete download'}
                $output.Flush();Report $Phase $total ([Math]::Max(0L,$resp.ContentLength))
            }finally{$output.Dispose();$stream.Dispose()}
            return
        }finally{$resp.Dispose()}
    }
    throw 'Too many redirects'
}
function Download-Asset([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    for($attempt=1;$attempt -le 3;$attempt++){
        try{
            Report $Phase
            Download-AssetOnce $Url $Dest $Limit $Phase
            return
        }catch{
            $failure=$_.Exception.GetBaseException().Message
            Remove-Item -LiteralPath $Dest -Force -ErrorAction SilentlyContinue
            if($attempt -eq 3){throw "Download failed after 3 attempts: $failure"}
            Show-State "Download interrupted; retrying ($attempt/3)..."
            Start-Sleep -Seconds (2*$attempt)
        }
    }
}
$work=$null;$mutex=$null;$locked=$false;$restart=$false;$changes=@()
try{
    if($Current -lt 21 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0){throw 'Invalid version request'}
    $root=[IO.Path]::GetFullPath($PSScriptRoot)
    $exe=Join-Path $root 'Daste.exe'
    if(-not (Test-Path -LiteralPath (Join-Path $root 'portable') -PathType Leaf) -or (Get-Content -LiteralPath (Join-Path $root 'Daste-native-version.txt') -Raw).Trim() -ne "DASTE-NATIVE $Current"){throw 'Only a packaged portable Daste installation can be updated'}
    if(([IO.File]::GetAttributes($root) -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw 'Reparse-point install root refused'}
    $parent=[Diagnostics.Process]::GetProcessById($ParentId)
    if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected parent executable'}
    [uint32]$pidCheck=0
    if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$pidCheck) -eq 0 -or $pidCheck -ne $ParentId){throw 'Invalid Daste main window'}
    $mutex=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate')
    try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(-not $locked){throw 'Another Daste update is running'}
    $work=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    $stage=Join-Path $work 'stage';$backup=Join-Path $work 'backup'
    [void][IO.Directory]::CreateDirectory($stage);[void][IO.Directory]::CreateDirectory($backup)
    if(-not $Embedded){$form.Show()}
    $tag="v0.1.0-alpha.$Target";$name=if(Test-Path -LiteralPath (Join-Path $root 'Daste-installed.txt') -PathType Leaf){"Daste-$tag-installed-update-x64.zip"}else{"Daste-$tag-win-x64.zip"}
    $url="https://github.com/davidkane0526/Daste/releases/download/$tag"
    $sum=Join-Path $work 'SHA256SUMS.txt';$zip=Join-Path $work $name
    Show-State 'Downloading release checksum...'
    Report 1;Download-Asset "$url/SHA256SUMS.txt" $sum 65536 1
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText($sum)) $name
    Report 2;Download-Asset "$url/$name" $zip 536870912 2
    Report 3;Show-State 'Verifying SHA-256 and preparing files...'
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Release checksum mismatch'}
    $names=@(Expand-Managed $zip $stage)
    if([IO.File]::ReadAllText((Join-Path $stage 'Daste-native-version.txt')).Trim() -ne "DASTE-NATIVE $Target"){throw 'Release version marker mismatch'}
    $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
    Assert-InstalledExe $stage $exeHash $Target
    foreach($n in $names){[void](Safe-Path $root $n)}
    if(-not $Embedded){$bar.Style='Continuous';$bar.Value=100}
    Show-State 'Verified. Ready to install.'
    if(-not $Embedded -and [Windows.Forms.MessageBox]::Show($form,"Install Alpha $Target and restart Daste? Clipboard history and settings will be kept.","Daste update",'YesNo','Question') -ne 'Yes'){return}
    Report 4;Show-State 'Closing Daste normally...'
    if(-not $parent.HasExited){
        [uint32]$ownerPid=0
        if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$ownerPid) -eq 0 -or $ownerPid -ne $ParentId -or -not [DasteUpdateWindow]::PostMessage([IntPtr]$HostHandle,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Cannot request normal shutdown'}
        if(-not $parent.WaitForExit(60000)){throw 'Daste did not exit; no files changed'}
    }
    foreach($running in @(Get-Process -Name Daste -ErrorAction SilentlyContinue)){
        try{$runningPath=$running.MainModule.FileName}catch{continue}
        if([string]::Equals($runningPath,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Another Daste process is still running; no files changed'}
    }
    $restart=$true
    Show-State 'Installing program files...'
    $changes=@(Apply-Managed $root $stage $backup $names)
    try{
        Assert-InstalledExe $root $exeHash $Target
        # Relaunch only the verified executable at the original installation path.
        $env:DASTE_NATIVE_PANEL='1';$env:DASTE_OPEN_ON_START='1';$env:DASTE_DEBUG_SESSION=''
        $newProcess=Start-Process -FilePath $exe -WorkingDirectory $root -PassThru -ErrorAction Stop
    }catch{Undo-Managed $changes;$changes=@();throw}
    # Never roll back while a new process is alive. A failed readiness check is
    # reported, not silently treated as a successful update.
    $restart=$false
    $deadline=[DateTime]::UtcNow.AddSeconds(45)
    $ready=$false
    do{
        $newProcess.Refresh()
        if($newProcess.HasExited){break}
        if([DasteUpdateWindow]::Ready([uint32]$newProcess.Id,$Target)){$ready=$true;break}
        Start-Sleep -Milliseconds 200
    }while([DateTime]::UtcNow -lt $deadline)
    if(-not $ready){
        throw "New executable installed at $exe but Alpha $Target startup was not confirmed. Previous files retained at $backup."
    }
    Assert-InstalledExe $root $exeHash $Target
    $success='{0:o} Alpha {1} -> {2}; PID {3}; EXE {4}; SHA256 {5}' -f [DateTimeOffset]::Now,$Current,$Target,$newProcess.Id,$exe,$exeHash
    [IO.File]::WriteAllText((Join-Path $root 'DasteUpdate.last-success.txt'),$success)
    Remove-Item -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Force -ErrorAction SilentlyContinue
    Report 6;Show-State 'Update installed and verified.'
    # Keep the previous program files for manual recovery; remove only staging.
    Remove-Item -LiteralPath $zip,$sum -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    if(-not $Embedded){[Windows.Forms.MessageBox]::Show($form,"Alpha $Target installed. Previous files: $backup",'Daste update','OK','Information') | Out-Null}
}catch{
    $message=$_.Exception.GetBaseException().Message
    Write-Failure $message
    if($restart -and $message -notlike 'Rollback incomplete:*' -and (Test-Path -LiteralPath $exe)){try{Start-Process -FilePath $exe -WorkingDirectory $root}catch{}}
    Report 5
    if(-not $Embedded -or $restart -or $phase -eq 4){[Windows.Forms.MessageBox]::Show("Update failed: $message"+$(if($work){"\r\nRecovery files: $work"}else{''}),'Daste update','OK','Error') | Out-Null}
    if($Embedded){exit 1}
}finally{
    if($form){$form.Dispose()}
    # Failed installs with backup files are retained; never delete recovery data.
    if($work -and (Test-Path -LiteralPath $work) -and @(Get-ChildItem -LiteralPath (Join-Path $work 'backup') -File -Recurse -ErrorAction SilentlyContinue).Count -eq 0){Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
    if($locked){$mutex.ReleaseMutex()}
    if($mutex){$mutex.Dispose()}
}
 -or $item.new -notmatch '^[a-f0-9]{64}
    if($Target -le 0 -or -not $PackagePath -or -not $ChecksumPath){throw 'VerifyPackage requires Target, PackagePath and ChecksumPath'}
    $zip=(Resolve-Path -LiteralPath $PackagePath).Path
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText((Resolve-Path -LiteralPath $ChecksumPath).Path)) ([IO.Path]::GetFileName($zip))
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Real release ZIP checksum mismatch'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DastePackageCheck-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        $names=@(Expand-Managed $zip $stage)
        $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
        Assert-InstalledExe $stage $exeHash $Target
        if($zip -like '*-win-x64.zip'){
            foreach($required in @('AcrylicRuntime/DasteAcrylicBridge.dll','AcrylicRuntime/Microsoft.WindowsAppRuntime.dll')){
                if($required -notin $names){throw "Portable release missing managed runtime: $required"}
            }
        }
        foreach($file in @('Daste.exe','Daste.Settings','Daste.db','Ditto.db','portable')){
            [IO.File]::WriteAllText((Join-Path $root $file),"fixture:$file")
        }
        $changed=@(Apply-Managed $root $stage $backup $names)
        Assert-InstalledExe $root $exeHash $Target
        foreach($file in @('Daste.Settings','Daste.db','Ditto.db','portable')){
            if([IO.File]::ReadAllText((Join-Path $root $file)) -ne "fixture:$file"){throw "Real package changed user data: $file"}
        }
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'fixture:Daste.exe'){throw 'Real package rollback failed'}
        Write-Host "PASS: real release archive verification, replacement and rollback: $zip"
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    exit 0
}
if($SelfTest){
    foreach($bad in @('../Daste.exe','C:/Daste.exe','/Daste.exe','Ditto.db','Daste.db','Ditto.Settings','Daste.Settings','ui/Daste.previous.json','foo/../Daste.exe','CON.exe','Language/NUL.xml','ui//README.md')){if(Is-Managed $bad){throw "Accepted unsafe path $bad"}}
    if(-not (Is-Managed 'Daste.exe') -or -not (Is-Managed 'Language/Chinese Simplified.xml') -or -not (Is-Managed 'AcrylicRuntime/Microsoft.WindowsAppRuntime.dll') -or -not (Is-Managed 'AcrylicRuntime/en-US/resources.pri')){throw 'Valid payload rejected'}
    foreach($bad in @('AcrylicRuntime/Daste.db','AcrylicRuntime/../Daste.exe','AcrylicRuntime/Daste.Settings','AcrylicRuntime/test.ps1')){if(Is-Managed $bad){throw "Accepted unmanaged runtime path $bad"}}
    $h='a'*64
    if((Get-ExpectedHash "$h  Daste-v0.1.0-alpha.22-win-x64.zip" 'Daste-v0.1.0-alpha.22-win-x64.zip') -ne $h){throw 'Hash parser failed'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DasteUpdaterTest-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        [IO.File]::WriteAllText((Join-Path $root 'Daste.exe'),'old')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.db'),'database')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.Settings'),'settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.Settings'),'daste settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.db'),'daste database')
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $failed=$false;try{Apply-Managed $root $stage $backup @('Daste.exe') 1}catch{$failed=$true}
        if(-not $failed -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Rollback failed'}
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $changed=@(Apply-Managed $root $stage $backup @('Daste.exe'))
        if(-not (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe.rollback') -PathType Leaf) -or (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe'))){throw 'Old executable is still launchable by its original name'}
        if($changed.Count -ne 1 -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'new' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.db')) -ne 'database' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.Settings')) -ne 'settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.Settings')) -ne 'daste settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.db')) -ne 'daste database'){throw 'Update preservation test failed'}
        $expectedExe=(Get-FileHash -LiteralPath (Join-Path $root 'Daste.exe') -Algorithm SHA256).Hash.ToLowerInvariant()
        $manifest="Algorithm : SHA256`r`nHash : $expectedExe`r`nPath : ignored"
        if((Get-ExeManifestHash $manifest) -ne $expectedExe){throw 'Executable hash parser failed'}
        [IO.File]::WriteAllText((Join-Path $root 'Daste-native-version.txt'),'DASTE-NATIVE 42')
        Assert-InstalledExe $root $expectedExe 42
        $rejected=$false;try{Assert-InstalledExe $root ('0'*64) 42}catch{$rejected=$true}
        if(-not $rejected){throw 'Wrong executable accepted'}
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Manual rollback failed'}
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    Write-Host 'PASS: update path allowlist, hash parsing, file replacement and rollback'
    exit 0
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class DasteUpdateWindow {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern IntPtr GetProp(IntPtr hwnd,string name);
 public static bool Ready(uint pid,int version){
  bool found=false;EnumWindows(delegate(IntPtr hwnd,IntPtr arg){
    uint owner;GetWindowThreadProcessId(hwnd,out owner);
    if(owner==pid&&GetProp(hwnd,"Daste.ProgramVersion").ToInt64()==version){found=true;return false;}
    return true;
  },IntPtr.Zero);return found;
 }
}
'@
# Use English in the source file for Windows PowerShell 5.1 compatibility.
# The native Daste menu itself is localized.
$form=$null;$label=$null;$bar=$null
if(-not $Embedded){
$form=New-Object Windows.Forms.Form
$form.Text="Daste - Alpha $Target"
$form.Width=440;$form.Height=148;$form.StartPosition='CenterScreen'
$form.FormBorderStyle='FixedDialog';$form.MaximizeBox=$false;$form.MinimizeBox=$false;$form.ControlBox=$false
$label=New-Object Windows.Forms.Label
$label.Left=18;$label.Top=15;$label.Width=392;$label.Height=38
$bar=New-Object Windows.Forms.ProgressBar
$bar.Left=18;$bar.Top=61;$bar.Width=392;$bar.Height=20;$bar.Style='Marquee'
$form.Controls.Add($label);$form.Controls.Add($bar)
}
function Show-State([string]$Message){if(-not $Embedded){$label.Text=$Message;[Windows.Forms.Application]::DoEvents()}}
$phase=0
function Report([int]$Phase,[long]$Done=0,[long]$Total=0){
    $script:phase=$Phase
    if($Embedded){try{[Console]::WriteLine("P $Phase $Done $Total");[Console]::Out.Flush()}catch{}}
}
# Windows PowerShell 5.1 can inherit obsolete TLS defaults from .NET.
[Net.ServicePointManager]::SecurityProtocol=[Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
function Download-AssetOnce([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    $uri=[Uri]$Url
    for($r=0;$r -lt 6;$r++){
        if($uri.Scheme -ne 'https' -or $uri.Host -notin @('github.com','release-assets.githubusercontent.com','objects.githubusercontent.com')){throw 'Unexpected download host'}
        $req=[Net.HttpWebRequest]::Create($uri)
        $req.AllowAutoRedirect=$false;$req.Timeout=60000;$req.ReadWriteTimeout=60000;$req.UserAgent='DasteUpdater/2'
        $resp=$req.GetResponse()
        try{
            if([int]$resp.StatusCode -in @(301,302,303,307,308)){$uri=[Uri]::new($uri,$resp.Headers['Location']);continue}
            if([int]$resp.StatusCode -ne 200 -or $resp.ContentLength -gt $Limit){throw 'Invalid download response'}
            $stream=$resp.GetResponseStream();$output=[IO.File]::Open($Dest,[IO.FileMode]::CreateNew)
            try{
                $buf=New-Object byte[] 65536;$total=0L;$timer=[Diagnostics.Stopwatch]::StartNew();$lastReport=-1000L
                while(($n=$stream.Read($buf,0,$buf.Length)) -gt 0){
                    $total+=$n
                    if($total -gt $Limit -or $timer.Elapsed.TotalMinutes -gt 15){throw 'Download limit exceeded'}
                    $output.Write($buf,0,$n)
                    if(-not $Embedded -and $resp.ContentLength -gt 0){$bar.Style='Continuous';$bar.Value=[int][Math]::Min(100,[Math]::Floor(100*$total/$resp.ContentLength))}
                    if($timer.ElapsedMilliseconds-$lastReport -ge 150){Report $Phase $total ([Math]::Max(0L,$resp.ContentLength));$lastReport=$timer.ElapsedMilliseconds}
                    Show-State ("Downloading: {0:N1} MiB" -f ($total/1MB))
                }
                if($total -le 0 -or ($resp.ContentLength -ge 0 -and $total -ne $resp.ContentLength)){throw 'Incomplete download'}
                $output.Flush();Report $Phase $total ([Math]::Max(0L,$resp.ContentLength))
            }finally{$output.Dispose();$stream.Dispose()}
            return
        }finally{$resp.Dispose()}
    }
    throw 'Too many redirects'
}
function Download-Asset([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    for($attempt=1;$attempt -le 3;$attempt++){
        try{
            Report $Phase
            Download-AssetOnce $Url $Dest $Limit $Phase
            return
        }catch{
            $failure=$_.Exception.GetBaseException().Message
            Remove-Item -LiteralPath $Dest -Force -ErrorAction SilentlyContinue
            if($attempt -eq 3){throw "Download failed after 3 attempts: $failure"}
            Show-State "Download interrupted; retrying ($attempt/3)..."
            Start-Sleep -Seconds (2*$attempt)
        }
    }
}
$work=$null;$mutex=$null;$locked=$false;$restart=$false;$changes=@()
try{
    if($Current -lt 21 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0){throw 'Invalid version request'}
    $root=[IO.Path]::GetFullPath($PSScriptRoot)
    $exe=Join-Path $root 'Daste.exe'
    if(-not (Test-Path -LiteralPath (Join-Path $root 'portable') -PathType Leaf) -or (Get-Content -LiteralPath (Join-Path $root 'Daste-native-version.txt') -Raw).Trim() -ne "DASTE-NATIVE $Current"){throw 'Only a packaged portable Daste installation can be updated'}
    if(([IO.File]::GetAttributes($root) -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw 'Reparse-point install root refused'}
    $parent=[Diagnostics.Process]::GetProcessById($ParentId)
    if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected parent executable'}
    [uint32]$pidCheck=0
    if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$pidCheck) -eq 0 -or $pidCheck -ne $ParentId){throw 'Invalid Daste main window'}
    $mutex=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate')
    try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(-not $locked){throw 'Another Daste update is running'}
    $work=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    $stage=Join-Path $work 'stage';$backup=Join-Path $work 'backup'
    [void][IO.Directory]::CreateDirectory($stage);[void][IO.Directory]::CreateDirectory($backup)
    if(-not $Embedded){$form.Show()}
    $tag="v0.1.0-alpha.$Target";$name=if(Test-Path -LiteralPath (Join-Path $root 'Daste-installed.txt') -PathType Leaf){"Daste-$tag-installed-update-x64.zip"}else{"Daste-$tag-win-x64.zip"}
    $url="https://github.com/davidkane0526/Daste/releases/download/$tag"
    $sum=Join-Path $work 'SHA256SUMS.txt';$zip=Join-Path $work $name
    Show-State 'Downloading release checksum...'
    Report 1;Download-Asset "$url/SHA256SUMS.txt" $sum 65536 1
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText($sum)) $name
    Report 2;Download-Asset "$url/$name" $zip 536870912 2
    Report 3;Show-State 'Verifying SHA-256 and preparing files...'
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Release checksum mismatch'}
    $names=@(Expand-Managed $zip $stage)
    if([IO.File]::ReadAllText((Join-Path $stage 'Daste-native-version.txt')).Trim() -ne "DASTE-NATIVE $Target"){throw 'Release version marker mismatch'}
    $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
    Assert-InstalledExe $stage $exeHash $Target
    foreach($n in $names){[void](Safe-Path $root $n)}
    if(-not $Embedded){$bar.Style='Continuous';$bar.Value=100}
    Show-State 'Verified. Ready to install.'
    if(-not $Embedded -and [Windows.Forms.MessageBox]::Show($form,"Install Alpha $Target and restart Daste? Clipboard history and settings will be kept.","Daste update",'YesNo','Question') -ne 'Yes'){return}
    Report 4;Show-State 'Closing Daste normally...'
    if(-not $parent.HasExited){
        [uint32]$ownerPid=0
        if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$ownerPid) -eq 0 -or $ownerPid -ne $ParentId -or -not [DasteUpdateWindow]::PostMessage([IntPtr]$HostHandle,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Cannot request normal shutdown'}
        if(-not $parent.WaitForExit(60000)){throw 'Daste did not exit; no files changed'}
    }
    foreach($running in @(Get-Process -Name Daste -ErrorAction SilentlyContinue)){
        try{$runningPath=$running.MainModule.FileName}catch{continue}
        if([string]::Equals($runningPath,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Another Daste process is still running; no files changed'}
    }
    $restart=$true
    Show-State 'Installing program files...'
    $changes=@(Apply-Managed $root $stage $backup $names)
    try{
        Assert-InstalledExe $root $exeHash $Target
        # Relaunch only the verified executable at the original installation path.
        $env:DASTE_NATIVE_PANEL='1';$env:DASTE_OPEN_ON_START='1';$env:DASTE_DEBUG_SESSION=''
        $newProcess=Start-Process -FilePath $exe -WorkingDirectory $root -PassThru -ErrorAction Stop
    }catch{Undo-Managed $changes;$changes=@();throw}
    # Never roll back while a new process is alive. A failed readiness check is
    # reported, not silently treated as a successful update.
    $restart=$false
    $deadline=[DateTime]::UtcNow.AddSeconds(45)
    $ready=$false
    do{
        $newProcess.Refresh()
        if($newProcess.HasExited){break}
        if([DasteUpdateWindow]::Ready([uint32]$newProcess.Id,$Target)){$ready=$true;break}
        Start-Sleep -Milliseconds 200
    }while([DateTime]::UtcNow -lt $deadline)
    if(-not $ready){
        throw "New executable installed at $exe but Alpha $Target startup was not confirmed. Previous files retained at $backup."
    }
    Assert-InstalledExe $root $exeHash $Target
    $success='{0:o} Alpha {1} -> {2}; PID {3}; EXE {4}; SHA256 {5}' -f [DateTimeOffset]::Now,$Current,$Target,$newProcess.Id,$exe,$exeHash
    [IO.File]::WriteAllText((Join-Path $root 'DasteUpdate.last-success.txt'),$success)
    Remove-Item -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Force -ErrorAction SilentlyContinue
    Report 6;Show-State 'Update installed and verified.'
    # Keep the previous program files for manual recovery; remove only staging.
    Remove-Item -LiteralPath $zip,$sum -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    if(-not $Embedded){[Windows.Forms.MessageBox]::Show($form,"Alpha $Target installed. Previous files: $backup",'Daste update','OK','Information') | Out-Null}
}catch{
    $message=$_.Exception.GetBaseException().Message
    Write-Failure $message
    if($restart -and $message -notlike 'Rollback incomplete:*' -and (Test-Path -LiteralPath $exe)){try{Start-Process -FilePath $exe -WorkingDirectory $root}catch{}}
    Report 5
    if(-not $Embedded -or $restart -or $phase -eq 4){[Windows.Forms.MessageBox]::Show("Update failed: $message"+$(if($work){"\r\nRecovery files: $work"}else{''}),'Daste update','OK','Error') | Out-Null}
    if($Embedded){exit 1}
}finally{
    if($form){$form.Dispose()}
    # Failed installs with backup files are retained; never delete recovery data.
    if($work -and (Test-Path -LiteralPath $work) -and @(Get-ChildItem -LiteralPath (Join-Path $work 'backup') -File -Recurse -ErrorAction SilentlyContinue).Count -eq 0){Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
    if($locked){$mutex.ReleaseMutex()}
    if($mutex){$mutex.Dispose()}
}
){throw 'Invalid recovery record'}
        if($item.name -eq 'ui/Daste.ui.json' -and $item.old){throw 'Recovery plan may not replace existing UI configuration'}
        [void](Safe-Path $Root $item.name)
        [void](Safe-Path (Join-Path $Work 'stage') $item.name)
        [void](Rollback-Path (Join-Path $Work 'backup') $item.name)
    }
    if(-not $seen.Contains('Daste.exe') -or -not $seen.Contains('Daste-native-version.txt')){throw 'Incomplete recovery plan'}
    return $plan
}
function New-Intent([string]$Root,[string]$Work,[string[]]$Names){
    Assert-Workspace $Root $Work
    $records=New-Object 'System.Collections.Generic.List[object]'
    foreach($name in @($Names | Sort-Object @{Expression={if($_ -eq 'Daste-native-version.txt'){2}elseif($_ -eq 'Daste.exe'){1}else{0}}},@{Expression={$_}})){
        $dest=Safe-Path $Root $name
        $oldHash=File-HashOrAbsent $dest
        if($name -eq 'ui/Daste.ui.json' -and $oldHash){continue}
        $newHash=File-HashOrAbsent (Safe-Path (Join-Path $Work 'stage') $name)
        if(-not $newHash -or (File-HashOrAbsent (Rollback-Path (Join-Path $Work 'backup') $name))){throw 'Invalid staged or backup file'}
        $records.Add([pscustomobject]@{name=$name;old=$oldHash;new=$newHash})
    }
    # A separate script survives even if the root updater is absent mid-rename.
    [IO.File]::Copy($PSCommandPath,(Join-Path $Work 'Recover-DasteUpdate.ps1'),$false)
    Write-DurableNew (Join-Path $Work 'intent.json') (ConvertTo-Json -InputObject @($records.ToArray()) -Compress -Depth 4)
    return @(Read-Intent $Root $Work)
}
function Assert-NoRunningDaste([string]$Root){
    $exe=Join-Path $Root 'Daste.exe'
    foreach($running in @(Get-Process -Name Daste -ErrorAction SilentlyContinue)){
        try{$runningPath=$running.MainModule.FileName}catch{throw 'Cannot verify another Daste process; close Daste before recovery'}
        if(-not $runningPath -or [string]::Equals($runningPath,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Close all Daste processes at this installation before recovery'}
    }
}
function Install-Intent([string]$Root,[string]$Work){
    $plan=@(Read-Intent $Root $Work)
    foreach($item in $plan){
        $dest=Safe-Path $Root $item.name
        $source=Safe-Path (Join-Path $Work 'stage') $item.name
        $old=Rollback-Path (Join-Path $Work 'backup') $item.name
        if((File-HashOrAbsent $dest) -ne $item.old -or (File-HashOrAbsent $source) -ne $item.new -or (File-HashOrAbsent $old)){throw 'Managed bytes changed after journal creation'}
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
        if($item.old){
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($old))
            [IO.File]::Move($dest,$old)
        }
        [IO.File]::Move($source,$dest)
    }
}
function Undo-Intent([string]$Root,[string]$Work){
    Assert-NoRunningDaste $Root
    $plan=@(Read-Intent $Root $Work)
    # Validate every file first. An externally changed file is never deleted.
    foreach($item in $plan){
        $dest=Safe-Path $Root $item.name
        $old=Rollback-Path (Join-Path $Work 'backup') $item.name
        $actual=File-HashOrAbsent $dest
        $saved=File-HashOrAbsent $old
        if($saved){
            if(-not $item.old -or $saved -ne $item.old -or ($actual -and $actual -ne $item.new -and $actual -ne $item.old)){throw 'Rollback incomplete: conflicting managed bytes; retained recovery data'}
        }elseif($item.old){
            if($actual -ne $item.old){throw 'Rollback incomplete: original managed file missing or changed'}
        }elseif($actual -and $actual -ne $item.new){throw 'Rollback incomplete: unexpected new managed file'}
    }
    for($i=$plan.Count-1;$i -ge 0;--$i){
        $item=$plan[$i]
        $dest=Safe-Path $Root $item.name
        $old=Rollback-Path (Join-Path $Work 'backup') $item.name
        $actual=File-HashOrAbsent $dest
        $saved=File-HashOrAbsent $old
        if($saved){
            if($saved -ne $item.old -or ($actual -and $actual -ne $item.new -and $actual -ne $item.old)){throw 'Rollback incomplete: conflicting managed bytes'}
            if($actual){[IO.File]::Delete($dest)}
            [IO.File]::Move($old,$dest)
        }elseif($item.old){
            if($actual -ne $item.old){throw 'Rollback incomplete: original missing'}
        }elseif($actual){
            if($actual -ne $item.new){throw 'Rollback incomplete: new file changed'}
            [IO.File]::Delete($dest)
        }
        if((File-HashOrAbsent $dest) -ne $item.old){throw 'Rollback incomplete: restored hash differs'}
    }
    if(-not (Test-Path -LiteralPath (Join-Path $Work 'rolled-back'))){
        Remove-Item -LiteralPath (Join-Path $Work 'rolled-back.writing') -Force -ErrorAction SilentlyContinue
        Write-DurableNew (Join-Path $Work 'rolled-back') 'restored'
    }
}
function Pending-Intent([string]$Root){
    foreach($dir in @(Get-ChildItem -LiteralPath $Root -Directory -Force -Filter '.daste-update-*')){
        if($dir.Name -notmatch '^\.daste-update-[a-f0-9]{32}
    if($Target -le 0 -or -not $PackagePath -or -not $ChecksumPath){throw 'VerifyPackage requires Target, PackagePath and ChecksumPath'}
    $zip=(Resolve-Path -LiteralPath $PackagePath).Path
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText((Resolve-Path -LiteralPath $ChecksumPath).Path)) ([IO.Path]::GetFileName($zip))
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Real release ZIP checksum mismatch'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DastePackageCheck-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        $names=@(Expand-Managed $zip $stage)
        $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
        Assert-InstalledExe $stage $exeHash $Target
        if($zip -like '*-win-x64.zip'){
            foreach($required in @('AcrylicRuntime/DasteAcrylicBridge.dll','AcrylicRuntime/Microsoft.WindowsAppRuntime.dll')){
                if($required -notin $names){throw "Portable release missing managed runtime: $required"}
            }
        }
        foreach($file in @('Daste.exe','Daste.Settings','Daste.db','Ditto.db','portable')){
            [IO.File]::WriteAllText((Join-Path $root $file),"fixture:$file")
        }
        $changed=@(Apply-Managed $root $stage $backup $names)
        Assert-InstalledExe $root $exeHash $Target
        foreach($file in @('Daste.Settings','Daste.db','Ditto.db','portable')){
            if([IO.File]::ReadAllText((Join-Path $root $file)) -ne "fixture:$file"){throw "Real package changed user data: $file"}
        }
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'fixture:Daste.exe'){throw 'Real package rollback failed'}
        Write-Host "PASS: real release archive verification, replacement and rollback: $zip"
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    exit 0
}
if($SelfTest){
    foreach($bad in @('../Daste.exe','C:/Daste.exe','/Daste.exe','Ditto.db','Daste.db','Ditto.Settings','Daste.Settings','ui/Daste.previous.json','foo/../Daste.exe','CON.exe','Language/NUL.xml','ui//README.md')){if(Is-Managed $bad){throw "Accepted unsafe path $bad"}}
    if(-not (Is-Managed 'Daste.exe') -or -not (Is-Managed 'Language/Chinese Simplified.xml') -or -not (Is-Managed 'AcrylicRuntime/Microsoft.WindowsAppRuntime.dll') -or -not (Is-Managed 'AcrylicRuntime/en-US/resources.pri')){throw 'Valid payload rejected'}
    foreach($bad in @('AcrylicRuntime/Daste.db','AcrylicRuntime/../Daste.exe','AcrylicRuntime/Daste.Settings','AcrylicRuntime/test.ps1')){if(Is-Managed $bad){throw "Accepted unmanaged runtime path $bad"}}
    $h='a'*64
    if((Get-ExpectedHash "$h  Daste-v0.1.0-alpha.22-win-x64.zip" 'Daste-v0.1.0-alpha.22-win-x64.zip') -ne $h){throw 'Hash parser failed'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DasteUpdaterTest-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        [IO.File]::WriteAllText((Join-Path $root 'Daste.exe'),'old')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.db'),'database')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.Settings'),'settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.Settings'),'daste settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.db'),'daste database')
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $failed=$false;try{Apply-Managed $root $stage $backup @('Daste.exe') 1}catch{$failed=$true}
        if(-not $failed -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Rollback failed'}
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $changed=@(Apply-Managed $root $stage $backup @('Daste.exe'))
        if(-not (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe.rollback') -PathType Leaf) -or (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe'))){throw 'Old executable is still launchable by its original name'}
        if($changed.Count -ne 1 -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'new' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.db')) -ne 'database' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.Settings')) -ne 'settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.Settings')) -ne 'daste settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.db')) -ne 'daste database'){throw 'Update preservation test failed'}
        $expectedExe=(Get-FileHash -LiteralPath (Join-Path $root 'Daste.exe') -Algorithm SHA256).Hash.ToLowerInvariant()
        $manifest="Algorithm : SHA256`r`nHash : $expectedExe`r`nPath : ignored"
        if((Get-ExeManifestHash $manifest) -ne $expectedExe){throw 'Executable hash parser failed'}
        [IO.File]::WriteAllText((Join-Path $root 'Daste-native-version.txt'),'DASTE-NATIVE 42')
        Assert-InstalledExe $root $expectedExe 42
        $rejected=$false;try{Assert-InstalledExe $root ('0'*64) 42}catch{$rejected=$true}
        if(-not $rejected){throw 'Wrong executable accepted'}
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Manual rollback failed'}
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    Write-Host 'PASS: update path allowlist, hash parsing, file replacement and rollback'
    exit 0
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class DasteUpdateWindow {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern IntPtr GetProp(IntPtr hwnd,string name);
 public static bool Ready(uint pid,int version){
  bool found=false;EnumWindows(delegate(IntPtr hwnd,IntPtr arg){
    uint owner;GetWindowThreadProcessId(hwnd,out owner);
    if(owner==pid&&GetProp(hwnd,"Daste.ProgramVersion").ToInt64()==version){found=true;return false;}
    return true;
  },IntPtr.Zero);return found;
 }
}
'@
# Use English in the source file for Windows PowerShell 5.1 compatibility.
# The native Daste menu itself is localized.
$form=$null;$label=$null;$bar=$null
if(-not $Embedded){
$form=New-Object Windows.Forms.Form
$form.Text="Daste - Alpha $Target"
$form.Width=440;$form.Height=148;$form.StartPosition='CenterScreen'
$form.FormBorderStyle='FixedDialog';$form.MaximizeBox=$false;$form.MinimizeBox=$false;$form.ControlBox=$false
$label=New-Object Windows.Forms.Label
$label.Left=18;$label.Top=15;$label.Width=392;$label.Height=38
$bar=New-Object Windows.Forms.ProgressBar
$bar.Left=18;$bar.Top=61;$bar.Width=392;$bar.Height=20;$bar.Style='Marquee'
$form.Controls.Add($label);$form.Controls.Add($bar)
}
function Show-State([string]$Message){if(-not $Embedded){$label.Text=$Message;[Windows.Forms.Application]::DoEvents()}}
$phase=0
function Report([int]$Phase,[long]$Done=0,[long]$Total=0){
    $script:phase=$Phase
    if($Embedded){try{[Console]::WriteLine("P $Phase $Done $Total");[Console]::Out.Flush()}catch{}}
}
# Windows PowerShell 5.1 can inherit obsolete TLS defaults from .NET.
[Net.ServicePointManager]::SecurityProtocol=[Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
function Download-AssetOnce([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    $uri=[Uri]$Url
    for($r=0;$r -lt 6;$r++){
        if($uri.Scheme -ne 'https' -or $uri.Host -notin @('github.com','release-assets.githubusercontent.com','objects.githubusercontent.com')){throw 'Unexpected download host'}
        $req=[Net.HttpWebRequest]::Create($uri)
        $req.AllowAutoRedirect=$false;$req.Timeout=60000;$req.ReadWriteTimeout=60000;$req.UserAgent='DasteUpdater/2'
        $resp=$req.GetResponse()
        try{
            if([int]$resp.StatusCode -in @(301,302,303,307,308)){$uri=[Uri]::new($uri,$resp.Headers['Location']);continue}
            if([int]$resp.StatusCode -ne 200 -or $resp.ContentLength -gt $Limit){throw 'Invalid download response'}
            $stream=$resp.GetResponseStream();$output=[IO.File]::Open($Dest,[IO.FileMode]::CreateNew)
            try{
                $buf=New-Object byte[] 65536;$total=0L;$timer=[Diagnostics.Stopwatch]::StartNew();$lastReport=-1000L
                while(($n=$stream.Read($buf,0,$buf.Length)) -gt 0){
                    $total+=$n
                    if($total -gt $Limit -or $timer.Elapsed.TotalMinutes -gt 15){throw 'Download limit exceeded'}
                    $output.Write($buf,0,$n)
                    if(-not $Embedded -and $resp.ContentLength -gt 0){$bar.Style='Continuous';$bar.Value=[int][Math]::Min(100,[Math]::Floor(100*$total/$resp.ContentLength))}
                    if($timer.ElapsedMilliseconds-$lastReport -ge 150){Report $Phase $total ([Math]::Max(0L,$resp.ContentLength));$lastReport=$timer.ElapsedMilliseconds}
                    Show-State ("Downloading: {0:N1} MiB" -f ($total/1MB))
                }
                if($total -le 0 -or ($resp.ContentLength -ge 0 -and $total -ne $resp.ContentLength)){throw 'Incomplete download'}
                $output.Flush();Report $Phase $total ([Math]::Max(0L,$resp.ContentLength))
            }finally{$output.Dispose();$stream.Dispose()}
            return
        }finally{$resp.Dispose()}
    }
    throw 'Too many redirects'
}
function Download-Asset([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    for($attempt=1;$attempt -le 3;$attempt++){
        try{
            Report $Phase
            Download-AssetOnce $Url $Dest $Limit $Phase
            return
        }catch{
            $failure=$_.Exception.GetBaseException().Message
            Remove-Item -LiteralPath $Dest -Force -ErrorAction SilentlyContinue
            if($attempt -eq 3){throw "Download failed after 3 attempts: $failure"}
            Show-State "Download interrupted; retrying ($attempt/3)..."
            Start-Sleep -Seconds (2*$attempt)
        }
    }
}
$work=$null;$mutex=$null;$locked=$false;$restart=$false;$changes=@()
try{
    if($Current -lt 21 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0){throw 'Invalid version request'}
    $root=[IO.Path]::GetFullPath($PSScriptRoot)
    $exe=Join-Path $root 'Daste.exe'
    if(-not (Test-Path -LiteralPath (Join-Path $root 'portable') -PathType Leaf) -or (Get-Content -LiteralPath (Join-Path $root 'Daste-native-version.txt') -Raw).Trim() -ne "DASTE-NATIVE $Current"){throw 'Only a packaged portable Daste installation can be updated'}
    if(([IO.File]::GetAttributes($root) -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw 'Reparse-point install root refused'}
    $parent=[Diagnostics.Process]::GetProcessById($ParentId)
    if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected parent executable'}
    [uint32]$pidCheck=0
    if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$pidCheck) -eq 0 -or $pidCheck -ne $ParentId){throw 'Invalid Daste main window'}
    $mutex=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate')
    try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(-not $locked){throw 'Another Daste update is running'}
    $work=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    $stage=Join-Path $work 'stage';$backup=Join-Path $work 'backup'
    [void][IO.Directory]::CreateDirectory($stage);[void][IO.Directory]::CreateDirectory($backup)
    if(-not $Embedded){$form.Show()}
    $tag="v0.1.0-alpha.$Target";$name=if(Test-Path -LiteralPath (Join-Path $root 'Daste-installed.txt') -PathType Leaf){"Daste-$tag-installed-update-x64.zip"}else{"Daste-$tag-win-x64.zip"}
    $url="https://github.com/davidkane0526/Daste/releases/download/$tag"
    $sum=Join-Path $work 'SHA256SUMS.txt';$zip=Join-Path $work $name
    Show-State 'Downloading release checksum...'
    Report 1;Download-Asset "$url/SHA256SUMS.txt" $sum 65536 1
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText($sum)) $name
    Report 2;Download-Asset "$url/$name" $zip 536870912 2
    Report 3;Show-State 'Verifying SHA-256 and preparing files...'
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Release checksum mismatch'}
    $names=@(Expand-Managed $zip $stage)
    if([IO.File]::ReadAllText((Join-Path $stage 'Daste-native-version.txt')).Trim() -ne "DASTE-NATIVE $Target"){throw 'Release version marker mismatch'}
    $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
    Assert-InstalledExe $stage $exeHash $Target
    foreach($n in $names){[void](Safe-Path $root $n)}
    if(-not $Embedded){$bar.Style='Continuous';$bar.Value=100}
    Show-State 'Verified. Ready to install.'
    if(-not $Embedded -and [Windows.Forms.MessageBox]::Show($form,"Install Alpha $Target and restart Daste? Clipboard history and settings will be kept.","Daste update",'YesNo','Question') -ne 'Yes'){return}
    Report 4;Show-State 'Closing Daste normally...'
    if(-not $parent.HasExited){
        [uint32]$ownerPid=0
        if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$ownerPid) -eq 0 -or $ownerPid -ne $ParentId -or -not [DasteUpdateWindow]::PostMessage([IntPtr]$HostHandle,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Cannot request normal shutdown'}
        if(-not $parent.WaitForExit(60000)){throw 'Daste did not exit; no files changed'}
    }
    foreach($running in @(Get-Process -Name Daste -ErrorAction SilentlyContinue)){
        try{$runningPath=$running.MainModule.FileName}catch{continue}
        if([string]::Equals($runningPath,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Another Daste process is still running; no files changed'}
    }
    $restart=$true
    Show-State 'Installing program files...'
    $changes=@(Apply-Managed $root $stage $backup $names)
    try{
        Assert-InstalledExe $root $exeHash $Target
        # Relaunch only the verified executable at the original installation path.
        $env:DASTE_NATIVE_PANEL='1';$env:DASTE_OPEN_ON_START='1';$env:DASTE_DEBUG_SESSION=''
        $newProcess=Start-Process -FilePath $exe -WorkingDirectory $root -PassThru -ErrorAction Stop
    }catch{Undo-Managed $changes;$changes=@();throw}
    # Never roll back while a new process is alive. A failed readiness check is
    # reported, not silently treated as a successful update.
    $restart=$false
    $deadline=[DateTime]::UtcNow.AddSeconds(45)
    $ready=$false
    do{
        $newProcess.Refresh()
        if($newProcess.HasExited){break}
        if([DasteUpdateWindow]::Ready([uint32]$newProcess.Id,$Target)){$ready=$true;break}
        Start-Sleep -Milliseconds 200
    }while([DateTime]::UtcNow -lt $deadline)
    if(-not $ready){
        throw "New executable installed at $exe but Alpha $Target startup was not confirmed. Previous files retained at $backup."
    }
    Assert-InstalledExe $root $exeHash $Target
    $success='{0:o} Alpha {1} -> {2}; PID {3}; EXE {4}; SHA256 {5}' -f [DateTimeOffset]::Now,$Current,$Target,$newProcess.Id,$exe,$exeHash
    [IO.File]::WriteAllText((Join-Path $root 'DasteUpdate.last-success.txt'),$success)
    Remove-Item -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Force -ErrorAction SilentlyContinue
    Report 6;Show-State 'Update installed and verified.'
    # Keep the previous program files for manual recovery; remove only staging.
    Remove-Item -LiteralPath $zip,$sum -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    if(-not $Embedded){[Windows.Forms.MessageBox]::Show($form,"Alpha $Target installed. Previous files: $backup",'Daste update','OK','Information') | Out-Null}
}catch{
    $message=$_.Exception.GetBaseException().Message
    Write-Failure $message
    if($restart -and $message -notlike 'Rollback incomplete:*' -and (Test-Path -LiteralPath $exe)){try{Start-Process -FilePath $exe -WorkingDirectory $root}catch{}}
    Report 5
    if(-not $Embedded -or $restart -or $phase -eq 4){[Windows.Forms.MessageBox]::Show("Update failed: $message"+$(if($work){"\r\nRecovery files: $work"}else{''}),'Daste update','OK','Error') | Out-Null}
    if($Embedded){exit 1}
}finally{
    if($form){$form.Dispose()}
    # Failed installs with backup files are retained; never delete recovery data.
    if($work -and (Test-Path -LiteralPath $work) -and @(Get-ChildItem -LiteralPath (Join-Path $work 'backup') -File -Recurse -ErrorAction SilentlyContinue).Count -eq 0){Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
    if($locked){$mutex.ReleaseMutex()}
    if($mutex){$mutex.Dispose()}
}
){continue}
        if(Test-Path -LiteralPath (Join-Path $dir.FullName 'intent.json')){
            Assert-Workspace $Root $dir.FullName
            if(-not (File-HashOrAbsent (Join-Path $dir.FullName 'committed')) -and -not (File-HashOrAbsent (Join-Path $dir.FullName 'rolled-back'))){$dir.FullName}
        }
    }
}
if($RecoverPending){
    $root=[IO.Path]::GetFullPath($PSScriptRoot)
    if([IO.Path]::GetFileName($root) -match '^\.daste-update-[a-f0-9]{32}
    if($Target -le 0 -or -not $PackagePath -or -not $ChecksumPath){throw 'VerifyPackage requires Target, PackagePath and ChecksumPath'}
    $zip=(Resolve-Path -LiteralPath $PackagePath).Path
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText((Resolve-Path -LiteralPath $ChecksumPath).Path)) ([IO.Path]::GetFileName($zip))
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Real release ZIP checksum mismatch'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DastePackageCheck-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        $names=@(Expand-Managed $zip $stage)
        $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
        Assert-InstalledExe $stage $exeHash $Target
        if($zip -like '*-win-x64.zip'){
            foreach($required in @('AcrylicRuntime/DasteAcrylicBridge.dll','AcrylicRuntime/Microsoft.WindowsAppRuntime.dll')){
                if($required -notin $names){throw "Portable release missing managed runtime: $required"}
            }
        }
        foreach($file in @('Daste.exe','Daste.Settings','Daste.db','Ditto.db','portable')){
            [IO.File]::WriteAllText((Join-Path $root $file),"fixture:$file")
        }
        $changed=@(Apply-Managed $root $stage $backup $names)
        Assert-InstalledExe $root $exeHash $Target
        foreach($file in @('Daste.Settings','Daste.db','Ditto.db','portable')){
            if([IO.File]::ReadAllText((Join-Path $root $file)) -ne "fixture:$file"){throw "Real package changed user data: $file"}
        }
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'fixture:Daste.exe'){throw 'Real package rollback failed'}
        Write-Host "PASS: real release archive verification, replacement and rollback: $zip"
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    exit 0
}
if($SelfTest){
    foreach($bad in @('../Daste.exe','C:/Daste.exe','/Daste.exe','Ditto.db','Daste.db','Ditto.Settings','Daste.Settings','ui/Daste.previous.json','foo/../Daste.exe','CON.exe','Language/NUL.xml','ui//README.md')){if(Is-Managed $bad){throw "Accepted unsafe path $bad"}}
    if(-not (Is-Managed 'Daste.exe') -or -not (Is-Managed 'Language/Chinese Simplified.xml') -or -not (Is-Managed 'AcrylicRuntime/Microsoft.WindowsAppRuntime.dll') -or -not (Is-Managed 'AcrylicRuntime/en-US/resources.pri')){throw 'Valid payload rejected'}
    foreach($bad in @('AcrylicRuntime/Daste.db','AcrylicRuntime/../Daste.exe','AcrylicRuntime/Daste.Settings','AcrylicRuntime/test.ps1')){if(Is-Managed $bad){throw "Accepted unmanaged runtime path $bad"}}
    $h='a'*64
    if((Get-ExpectedHash "$h  Daste-v0.1.0-alpha.22-win-x64.zip" 'Daste-v0.1.0-alpha.22-win-x64.zip') -ne $h){throw 'Hash parser failed'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DasteUpdaterTest-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        [IO.File]::WriteAllText((Join-Path $root 'Daste.exe'),'old')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.db'),'database')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.Settings'),'settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.Settings'),'daste settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.db'),'daste database')
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $failed=$false;try{Apply-Managed $root $stage $backup @('Daste.exe') 1}catch{$failed=$true}
        if(-not $failed -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Rollback failed'}
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $changed=@(Apply-Managed $root $stage $backup @('Daste.exe'))
        if(-not (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe.rollback') -PathType Leaf) -or (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe'))){throw 'Old executable is still launchable by its original name'}
        if($changed.Count -ne 1 -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'new' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.db')) -ne 'database' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.Settings')) -ne 'settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.Settings')) -ne 'daste settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.db')) -ne 'daste database'){throw 'Update preservation test failed'}
        $expectedExe=(Get-FileHash -LiteralPath (Join-Path $root 'Daste.exe') -Algorithm SHA256).Hash.ToLowerInvariant()
        $manifest="Algorithm : SHA256`r`nHash : $expectedExe`r`nPath : ignored"
        if((Get-ExeManifestHash $manifest) -ne $expectedExe){throw 'Executable hash parser failed'}
        [IO.File]::WriteAllText((Join-Path $root 'Daste-native-version.txt'),'DASTE-NATIVE 42')
        Assert-InstalledExe $root $expectedExe 42
        $rejected=$false;try{Assert-InstalledExe $root ('0'*64) 42}catch{$rejected=$true}
        if(-not $rejected){throw 'Wrong executable accepted'}
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Manual rollback failed'}
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    Write-Host 'PASS: update path allowlist, hash parsing, file replacement and rollback'
    exit 0
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class DasteUpdateWindow {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern IntPtr GetProp(IntPtr hwnd,string name);
 public static bool Ready(uint pid,int version){
  bool found=false;EnumWindows(delegate(IntPtr hwnd,IntPtr arg){
    uint owner;GetWindowThreadProcessId(hwnd,out owner);
    if(owner==pid&&GetProp(hwnd,"Daste.ProgramVersion").ToInt64()==version){found=true;return false;}
    return true;
  },IntPtr.Zero);return found;
 }
}
'@
# Use English in the source file for Windows PowerShell 5.1 compatibility.
# The native Daste menu itself is localized.
$form=$null;$label=$null;$bar=$null
if(-not $Embedded){
$form=New-Object Windows.Forms.Form
$form.Text="Daste - Alpha $Target"
$form.Width=440;$form.Height=148;$form.StartPosition='CenterScreen'
$form.FormBorderStyle='FixedDialog';$form.MaximizeBox=$false;$form.MinimizeBox=$false;$form.ControlBox=$false
$label=New-Object Windows.Forms.Label
$label.Left=18;$label.Top=15;$label.Width=392;$label.Height=38
$bar=New-Object Windows.Forms.ProgressBar
$bar.Left=18;$bar.Top=61;$bar.Width=392;$bar.Height=20;$bar.Style='Marquee'
$form.Controls.Add($label);$form.Controls.Add($bar)
}
function Show-State([string]$Message){if(-not $Embedded){$label.Text=$Message;[Windows.Forms.Application]::DoEvents()}}
$phase=0
function Report([int]$Phase,[long]$Done=0,[long]$Total=0){
    $script:phase=$Phase
    if($Embedded){try{[Console]::WriteLine("P $Phase $Done $Total");[Console]::Out.Flush()}catch{}}
}
# Windows PowerShell 5.1 can inherit obsolete TLS defaults from .NET.
[Net.ServicePointManager]::SecurityProtocol=[Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
function Download-AssetOnce([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    $uri=[Uri]$Url
    for($r=0;$r -lt 6;$r++){
        if($uri.Scheme -ne 'https' -or $uri.Host -notin @('github.com','release-assets.githubusercontent.com','objects.githubusercontent.com')){throw 'Unexpected download host'}
        $req=[Net.HttpWebRequest]::Create($uri)
        $req.AllowAutoRedirect=$false;$req.Timeout=60000;$req.ReadWriteTimeout=60000;$req.UserAgent='DasteUpdater/2'
        $resp=$req.GetResponse()
        try{
            if([int]$resp.StatusCode -in @(301,302,303,307,308)){$uri=[Uri]::new($uri,$resp.Headers['Location']);continue}
            if([int]$resp.StatusCode -ne 200 -or $resp.ContentLength -gt $Limit){throw 'Invalid download response'}
            $stream=$resp.GetResponseStream();$output=[IO.File]::Open($Dest,[IO.FileMode]::CreateNew)
            try{
                $buf=New-Object byte[] 65536;$total=0L;$timer=[Diagnostics.Stopwatch]::StartNew();$lastReport=-1000L
                while(($n=$stream.Read($buf,0,$buf.Length)) -gt 0){
                    $total+=$n
                    if($total -gt $Limit -or $timer.Elapsed.TotalMinutes -gt 15){throw 'Download limit exceeded'}
                    $output.Write($buf,0,$n)
                    if(-not $Embedded -and $resp.ContentLength -gt 0){$bar.Style='Continuous';$bar.Value=[int][Math]::Min(100,[Math]::Floor(100*$total/$resp.ContentLength))}
                    if($timer.ElapsedMilliseconds-$lastReport -ge 150){Report $Phase $total ([Math]::Max(0L,$resp.ContentLength));$lastReport=$timer.ElapsedMilliseconds}
                    Show-State ("Downloading: {0:N1} MiB" -f ($total/1MB))
                }
                if($total -le 0 -or ($resp.ContentLength -ge 0 -and $total -ne $resp.ContentLength)){throw 'Incomplete download'}
                $output.Flush();Report $Phase $total ([Math]::Max(0L,$resp.ContentLength))
            }finally{$output.Dispose();$stream.Dispose()}
            return
        }finally{$resp.Dispose()}
    }
    throw 'Too many redirects'
}
function Download-Asset([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    for($attempt=1;$attempt -le 3;$attempt++){
        try{
            Report $Phase
            Download-AssetOnce $Url $Dest $Limit $Phase
            return
        }catch{
            $failure=$_.Exception.GetBaseException().Message
            Remove-Item -LiteralPath $Dest -Force -ErrorAction SilentlyContinue
            if($attempt -eq 3){throw "Download failed after 3 attempts: $failure"}
            Show-State "Download interrupted; retrying ($attempt/3)..."
            Start-Sleep -Seconds (2*$attempt)
        }
    }
}
$work=$null;$mutex=$null;$locked=$false;$restart=$false;$changes=@()
try{
    if($Current -lt 21 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0){throw 'Invalid version request'}
    $root=[IO.Path]::GetFullPath($PSScriptRoot)
    $exe=Join-Path $root 'Daste.exe'
    if(-not (Test-Path -LiteralPath (Join-Path $root 'portable') -PathType Leaf) -or (Get-Content -LiteralPath (Join-Path $root 'Daste-native-version.txt') -Raw).Trim() -ne "DASTE-NATIVE $Current"){throw 'Only a packaged portable Daste installation can be updated'}
    if(([IO.File]::GetAttributes($root) -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw 'Reparse-point install root refused'}
    $parent=[Diagnostics.Process]::GetProcessById($ParentId)
    if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected parent executable'}
    [uint32]$pidCheck=0
    if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$pidCheck) -eq 0 -or $pidCheck -ne $ParentId){throw 'Invalid Daste main window'}
    $mutex=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate')
    try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(-not $locked){throw 'Another Daste update is running'}
    $work=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    $stage=Join-Path $work 'stage';$backup=Join-Path $work 'backup'
    [void][IO.Directory]::CreateDirectory($stage);[void][IO.Directory]::CreateDirectory($backup)
    if(-not $Embedded){$form.Show()}
    $tag="v0.1.0-alpha.$Target";$name=if(Test-Path -LiteralPath (Join-Path $root 'Daste-installed.txt') -PathType Leaf){"Daste-$tag-installed-update-x64.zip"}else{"Daste-$tag-win-x64.zip"}
    $url="https://github.com/davidkane0526/Daste/releases/download/$tag"
    $sum=Join-Path $work 'SHA256SUMS.txt';$zip=Join-Path $work $name
    Show-State 'Downloading release checksum...'
    Report 1;Download-Asset "$url/SHA256SUMS.txt" $sum 65536 1
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText($sum)) $name
    Report 2;Download-Asset "$url/$name" $zip 536870912 2
    Report 3;Show-State 'Verifying SHA-256 and preparing files...'
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Release checksum mismatch'}
    $names=@(Expand-Managed $zip $stage)
    if([IO.File]::ReadAllText((Join-Path $stage 'Daste-native-version.txt')).Trim() -ne "DASTE-NATIVE $Target"){throw 'Release version marker mismatch'}
    $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
    Assert-InstalledExe $stage $exeHash $Target
    foreach($n in $names){[void](Safe-Path $root $n)}
    if(-not $Embedded){$bar.Style='Continuous';$bar.Value=100}
    Show-State 'Verified. Ready to install.'
    if(-not $Embedded -and [Windows.Forms.MessageBox]::Show($form,"Install Alpha $Target and restart Daste? Clipboard history and settings will be kept.","Daste update",'YesNo','Question') -ne 'Yes'){return}
    Report 4;Show-State 'Closing Daste normally...'
    if(-not $parent.HasExited){
        [uint32]$ownerPid=0
        if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$ownerPid) -eq 0 -or $ownerPid -ne $ParentId -or -not [DasteUpdateWindow]::PostMessage([IntPtr]$HostHandle,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Cannot request normal shutdown'}
        if(-not $parent.WaitForExit(60000)){throw 'Daste did not exit; no files changed'}
    }
    foreach($running in @(Get-Process -Name Daste -ErrorAction SilentlyContinue)){
        try{$runningPath=$running.MainModule.FileName}catch{continue}
        if([string]::Equals($runningPath,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Another Daste process is still running; no files changed'}
    }
    $restart=$true
    Show-State 'Installing program files...'
    $changes=@(Apply-Managed $root $stage $backup $names)
    try{
        Assert-InstalledExe $root $exeHash $Target
        # Relaunch only the verified executable at the original installation path.
        $env:DASTE_NATIVE_PANEL='1';$env:DASTE_OPEN_ON_START='1';$env:DASTE_DEBUG_SESSION=''
        $newProcess=Start-Process -FilePath $exe -WorkingDirectory $root -PassThru -ErrorAction Stop
    }catch{Undo-Managed $changes;$changes=@();throw}
    # Never roll back while a new process is alive. A failed readiness check is
    # reported, not silently treated as a successful update.
    $restart=$false
    $deadline=[DateTime]::UtcNow.AddSeconds(45)
    $ready=$false
    do{
        $newProcess.Refresh()
        if($newProcess.HasExited){break}
        if([DasteUpdateWindow]::Ready([uint32]$newProcess.Id,$Target)){$ready=$true;break}
        Start-Sleep -Milliseconds 200
    }while([DateTime]::UtcNow -lt $deadline)
    if(-not $ready){
        throw "New executable installed at $exe but Alpha $Target startup was not confirmed. Previous files retained at $backup."
    }
    Assert-InstalledExe $root $exeHash $Target
    $success='{0:o} Alpha {1} -> {2}; PID {3}; EXE {4}; SHA256 {5}' -f [DateTimeOffset]::Now,$Current,$Target,$newProcess.Id,$exe,$exeHash
    [IO.File]::WriteAllText((Join-Path $root 'DasteUpdate.last-success.txt'),$success)
    Remove-Item -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Force -ErrorAction SilentlyContinue
    Report 6;Show-State 'Update installed and verified.'
    # Keep the previous program files for manual recovery; remove only staging.
    Remove-Item -LiteralPath $zip,$sum -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    if(-not $Embedded){[Windows.Forms.MessageBox]::Show($form,"Alpha $Target installed. Previous files: $backup",'Daste update','OK','Information') | Out-Null}
}catch{
    $message=$_.Exception.GetBaseException().Message
    Write-Failure $message
    if($restart -and $message -notlike 'Rollback incomplete:*' -and (Test-Path -LiteralPath $exe)){try{Start-Process -FilePath $exe -WorkingDirectory $root}catch{}}
    Report 5
    if(-not $Embedded -or $restart -or $phase -eq 4){[Windows.Forms.MessageBox]::Show("Update failed: $message"+$(if($work){"\r\nRecovery files: $work"}else{''}),'Daste update','OK','Error') | Out-Null}
    if($Embedded){exit 1}
}finally{
    if($form){$form.Dispose()}
    # Failed installs with backup files are retained; never delete recovery data.
    if($work -and (Test-Path -LiteralPath $work) -and @(Get-ChildItem -LiteralPath (Join-Path $work 'backup') -File -Recurse -ErrorAction SilentlyContinue).Count -eq 0){Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
    if($locked){$mutex.ReleaseMutex()}
    if($mutex){$mutex.Dispose()}
}
){$root=[IO.Path]::GetDirectoryName($root)}
    Assert-PlainDirectory $root
    $guard=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate')
    $held=$false
    try{
        try{$held=$guard.WaitOne(0)}catch [Threading.AbandonedMutexException]{$held=$true}
        if(-not $held){throw 'Another updater is running'}
        Assert-NoRunningDaste $root
        $pending=@(Pending-Intent $root)
        if($pending.Count -gt 1){throw 'Multiple pending journals: retain all recovery data and seek assistance'}
        if($pending.Count -eq 1){Undo-Intent $root $pending[0];Write-Host 'Previous managed program files restored and verified.'}
        else{Write-Host 'No pending update recovery.'}
    }finally{if($held){$guard.ReleaseMutex()};$guard.Dispose()}
    exit 0
}

if($VerifyPackage){
    if($Target -le 0 -or -not $PackagePath -or -not $ChecksumPath){throw 'VerifyPackage requires Target, PackagePath and ChecksumPath'}
    $zip=(Resolve-Path -LiteralPath $PackagePath).Path
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText((Resolve-Path -LiteralPath $ChecksumPath).Path)) ([IO.Path]::GetFileName($zip))
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Real release ZIP checksum mismatch'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DastePackageCheck-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        $names=@(Expand-Managed $zip $stage)
        $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
        Assert-InstalledExe $stage $exeHash $Target
        if($zip -like '*-win-x64.zip'){
            foreach($required in @('AcrylicRuntime/DasteAcrylicBridge.dll','AcrylicRuntime/Microsoft.WindowsAppRuntime.dll')){
                if($required -notin $names){throw "Portable release missing managed runtime: $required"}
            }
        }
        foreach($file in @('Daste.exe','Daste.Settings','Daste.db','Ditto.db','portable')){
            [IO.File]::WriteAllText((Join-Path $root $file),"fixture:$file")
        }
        $changed=@(Apply-Managed $root $stage $backup $names)
        Assert-InstalledExe $root $exeHash $Target
        foreach($file in @('Daste.Settings','Daste.db','Ditto.db','portable')){
            if([IO.File]::ReadAllText((Join-Path $root $file)) -ne "fixture:$file"){throw "Real package changed user data: $file"}
        }
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'fixture:Daste.exe'){throw 'Real package rollback failed'}
        Write-Host "PASS: real release archive verification, replacement and rollback: $zip"
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    exit 0
}
if($SelfTest){
    foreach($bad in @('../Daste.exe','C:/Daste.exe','/Daste.exe','Ditto.db','Daste.db','Ditto.Settings','Daste.Settings','ui/Daste.previous.json','foo/../Daste.exe','CON.exe','Language/NUL.xml','ui//README.md')){if(Is-Managed $bad){throw "Accepted unsafe path $bad"}}
    if(-not (Is-Managed 'Daste.exe') -or -not (Is-Managed 'Language/Chinese Simplified.xml') -or -not (Is-Managed 'AcrylicRuntime/Microsoft.WindowsAppRuntime.dll') -or -not (Is-Managed 'AcrylicRuntime/en-US/resources.pri')){throw 'Valid payload rejected'}
    foreach($bad in @('AcrylicRuntime/Daste.db','AcrylicRuntime/../Daste.exe','AcrylicRuntime/Daste.Settings','AcrylicRuntime/test.ps1')){if(Is-Managed $bad){throw "Accepted unmanaged runtime path $bad"}}
    $h='a'*64
    if((Get-ExpectedHash "$h  Daste-v0.1.0-alpha.22-win-x64.zip" 'Daste-v0.1.0-alpha.22-win-x64.zip') -ne $h){throw 'Hash parser failed'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('DasteUpdaterTest-'+[Guid]::NewGuid().ToString('N'))
    try{
        foreach($sub in @('root','stage','backup')){[void][IO.Directory]::CreateDirectory((Join-Path $tmp $sub))}
        $root=Join-Path $tmp 'root';$stage=Join-Path $tmp 'stage';$backup=Join-Path $tmp 'backup'
        [IO.File]::WriteAllText((Join-Path $root 'Daste.exe'),'old')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.db'),'database')
        [IO.File]::WriteAllText((Join-Path $root 'Ditto.Settings'),'settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.Settings'),'daste settings')
        [IO.File]::WriteAllText((Join-Path $root 'Daste.db'),'daste database')
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $failed=$false;try{Apply-Managed $root $stage $backup @('Daste.exe') 1}catch{$failed=$true}
        if(-not $failed -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Rollback failed'}
        [IO.File]::WriteAllText((Join-Path $stage 'Daste.exe'),'new')
        $changed=@(Apply-Managed $root $stage $backup @('Daste.exe'))
        if(-not (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe.rollback') -PathType Leaf) -or (Test-Path -LiteralPath (Join-Path $backup 'Daste.exe'))){throw 'Old executable is still launchable by its original name'}
        if($changed.Count -ne 1 -or [IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'new' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.db')) -ne 'database' -or [IO.File]::ReadAllText((Join-Path $root 'Ditto.Settings')) -ne 'settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.Settings')) -ne 'daste settings' -or [IO.File]::ReadAllText((Join-Path $root 'Daste.db')) -ne 'daste database'){throw 'Update preservation test failed'}
        $expectedExe=(Get-FileHash -LiteralPath (Join-Path $root 'Daste.exe') -Algorithm SHA256).Hash.ToLowerInvariant()
        $manifest="Algorithm : SHA256`r`nHash : $expectedExe`r`nPath : ignored"
        if((Get-ExeManifestHash $manifest) -ne $expectedExe){throw 'Executable hash parser failed'}
        [IO.File]::WriteAllText((Join-Path $root 'Daste-native-version.txt'),'DASTE-NATIVE 42')
        Assert-InstalledExe $root $expectedExe 42
        $rejected=$false;try{Assert-InstalledExe $root ('0'*64) 42}catch{$rejected=$true}
        if(-not $rejected){throw 'Wrong executable accepted'}
        Undo-Managed $changed
        if([IO.File]::ReadAllText((Join-Path $root 'Daste.exe')) -ne 'old'){throw 'Manual rollback failed'}
    }finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
    Write-Host 'PASS: update path allowlist, hash parsing, file replacement and rollback'
    exit 0
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class DasteUpdateWindow {
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr wp,IntPtr lp);
 private delegate bool EnumProc(IntPtr hwnd,IntPtr arg);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback,IntPtr arg);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern IntPtr GetProp(IntPtr hwnd,string name);
 public static bool Ready(uint pid,int version){
  bool found=false;EnumWindows(delegate(IntPtr hwnd,IntPtr arg){
    uint owner;GetWindowThreadProcessId(hwnd,out owner);
    if(owner==pid&&GetProp(hwnd,"Daste.ProgramVersion").ToInt64()==version){found=true;return false;}
    return true;
  },IntPtr.Zero);return found;
 }
}
'@
# Use English in the source file for Windows PowerShell 5.1 compatibility.
# The native Daste menu itself is localized.
$form=$null;$label=$null;$bar=$null
if(-not $Embedded){
$form=New-Object Windows.Forms.Form
$form.Text="Daste - Alpha $Target"
$form.Width=440;$form.Height=148;$form.StartPosition='CenterScreen'
$form.FormBorderStyle='FixedDialog';$form.MaximizeBox=$false;$form.MinimizeBox=$false;$form.ControlBox=$false
$label=New-Object Windows.Forms.Label
$label.Left=18;$label.Top=15;$label.Width=392;$label.Height=38
$bar=New-Object Windows.Forms.ProgressBar
$bar.Left=18;$bar.Top=61;$bar.Width=392;$bar.Height=20;$bar.Style='Marquee'
$form.Controls.Add($label);$form.Controls.Add($bar)
}
function Show-State([string]$Message){if(-not $Embedded){$label.Text=$Message;[Windows.Forms.Application]::DoEvents()}}
$phase=0
function Report([int]$Phase,[long]$Done=0,[long]$Total=0){
    $script:phase=$Phase
    if($Embedded){try{[Console]::WriteLine("P $Phase $Done $Total");[Console]::Out.Flush()}catch{}}
}
# Windows PowerShell 5.1 can inherit obsolete TLS defaults from .NET.
[Net.ServicePointManager]::SecurityProtocol=[Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
function Download-AssetOnce([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    $uri=[Uri]$Url
    for($r=0;$r -lt 6;$r++){
        if($uri.Scheme -ne 'https' -or $uri.Host -notin @('github.com','release-assets.githubusercontent.com','objects.githubusercontent.com')){throw 'Unexpected download host'}
        $req=[Net.HttpWebRequest]::Create($uri)
        $req.AllowAutoRedirect=$false;$req.Timeout=60000;$req.ReadWriteTimeout=60000;$req.UserAgent='DasteUpdater/2'
        $resp=$req.GetResponse()
        try{
            if([int]$resp.StatusCode -in @(301,302,303,307,308)){$uri=[Uri]::new($uri,$resp.Headers['Location']);continue}
            if([int]$resp.StatusCode -ne 200 -or $resp.ContentLength -gt $Limit){throw 'Invalid download response'}
            $stream=$resp.GetResponseStream();$output=[IO.File]::Open($Dest,[IO.FileMode]::CreateNew)
            try{
                $buf=New-Object byte[] 65536;$total=0L;$timer=[Diagnostics.Stopwatch]::StartNew();$lastReport=-1000L
                while(($n=$stream.Read($buf,0,$buf.Length)) -gt 0){
                    $total+=$n
                    if($total -gt $Limit -or $timer.Elapsed.TotalMinutes -gt 15){throw 'Download limit exceeded'}
                    $output.Write($buf,0,$n)
                    if(-not $Embedded -and $resp.ContentLength -gt 0){$bar.Style='Continuous';$bar.Value=[int][Math]::Min(100,[Math]::Floor(100*$total/$resp.ContentLength))}
                    if($timer.ElapsedMilliseconds-$lastReport -ge 150){Report $Phase $total ([Math]::Max(0L,$resp.ContentLength));$lastReport=$timer.ElapsedMilliseconds}
                    Show-State ("Downloading: {0:N1} MiB" -f ($total/1MB))
                }
                if($total -le 0 -or ($resp.ContentLength -ge 0 -and $total -ne $resp.ContentLength)){throw 'Incomplete download'}
                $output.Flush();Report $Phase $total ([Math]::Max(0L,$resp.ContentLength))
            }finally{$output.Dispose();$stream.Dispose()}
            return
        }finally{$resp.Dispose()}
    }
    throw 'Too many redirects'
}
function Download-Asset([string]$Url,[string]$Dest,[long]$Limit,[int]$Phase){
    for($attempt=1;$attempt -le 3;$attempt++){
        try{
            Report $Phase
            Download-AssetOnce $Url $Dest $Limit $Phase
            return
        }catch{
            $failure=$_.Exception.GetBaseException().Message
            Remove-Item -LiteralPath $Dest -Force -ErrorAction SilentlyContinue
            if($attempt -eq 3){throw "Download failed after 3 attempts: $failure"}
            Show-State "Download interrupted; retrying ($attempt/3)..."
            Start-Sleep -Seconds (2*$attempt)
        }
    }
}
$work=$null;$mutex=$null;$locked=$false;$restart=$false;$changes=@()
try{
    if($Current -lt 21 -or $Target -le $Current -or $Target -gt 9999 -or $ParentId -le 0){throw 'Invalid version request'}
    $root=[IO.Path]::GetFullPath($PSScriptRoot)
    $exe=Join-Path $root 'Daste.exe'
    if(-not (Test-Path -LiteralPath (Join-Path $root 'portable') -PathType Leaf) -or (Get-Content -LiteralPath (Join-Path $root 'Daste-native-version.txt') -Raw).Trim() -ne "DASTE-NATIVE $Current"){throw 'Only a packaged portable Daste installation can be updated'}
    if(([IO.File]::GetAttributes($root) -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw 'Reparse-point install root refused'}
    $parent=[Diagnostics.Process]::GetProcessById($ParentId)
    if(-not [string]::Equals($parent.MainModule.FileName,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected parent executable'}
    [uint32]$pidCheck=0
    if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$pidCheck) -eq 0 -or $pidCheck -ne $ParentId){throw 'Invalid Daste main window'}
    $mutex=[Threading.Mutex]::new($false,'Local\DasteNativeUpdate')
    try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(-not $locked){throw 'Another Daste update is running'}
    $work=Join-Path $root ('.daste-update-'+[Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    $stage=Join-Path $work 'stage';$backup=Join-Path $work 'backup'
    [void][IO.Directory]::CreateDirectory($stage);[void][IO.Directory]::CreateDirectory($backup)
    if(-not $Embedded){$form.Show()}
    $tag="v0.1.0-alpha.$Target";$name=if(Test-Path -LiteralPath (Join-Path $root 'Daste-installed.txt') -PathType Leaf){"Daste-$tag-installed-update-x64.zip"}else{"Daste-$tag-win-x64.zip"}
    $url="https://github.com/davidkane0526/Daste/releases/download/$tag"
    $sum=Join-Path $work 'SHA256SUMS.txt';$zip=Join-Path $work $name
    Show-State 'Downloading release checksum...'
    Report 1;Download-Asset "$url/SHA256SUMS.txt" $sum 65536 1
    $expected=Get-ExpectedHash ([IO.File]::ReadAllText($sum)) $name
    Report 2;Download-Asset "$url/$name" $zip 536870912 2
    Report 3;Show-State 'Verifying SHA-256 and preparing files...'
    if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected){throw 'Release checksum mismatch'}
    $names=@(Expand-Managed $zip $stage)
    if([IO.File]::ReadAllText((Join-Path $stage 'Daste-native-version.txt')).Trim() -ne "DASTE-NATIVE $Target"){throw 'Release version marker mismatch'}
    $exeHash=Get-ExeManifestHash ([IO.File]::ReadAllText((Join-Path $stage 'exe-sha256.txt')))
    Assert-InstalledExe $stage $exeHash $Target
    foreach($n in $names){[void](Safe-Path $root $n)}
    if(-not $Embedded){$bar.Style='Continuous';$bar.Value=100}
    Show-State 'Verified. Ready to install.'
    if(-not $Embedded -and [Windows.Forms.MessageBox]::Show($form,"Install Alpha $Target and restart Daste? Clipboard history and settings will be kept.","Daste update",'YesNo','Question') -ne 'Yes'){return}
    Report 4;Show-State 'Closing Daste normally...'
    if(-not $parent.HasExited){
        [uint32]$ownerPid=0
        if([DasteUpdateWindow]::GetWindowThreadProcessId([IntPtr]$HostHandle,[ref]$ownerPid) -eq 0 -or $ownerPid -ne $ParentId -or -not [DasteUpdateWindow]::PostMessage([IntPtr]$HostHandle,0x10,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Cannot request normal shutdown'}
        if(-not $parent.WaitForExit(60000)){throw 'Daste did not exit; no files changed'}
    }
    foreach($running in @(Get-Process -Name Daste -ErrorAction SilentlyContinue)){
        try{$runningPath=$running.MainModule.FileName}catch{continue}
        if([string]::Equals($runningPath,$exe,[StringComparison]::OrdinalIgnoreCase)){throw 'Another Daste process is still running; no files changed'}
    }
    $restart=$true
    Show-State 'Installing program files...'
    $changes=@(Apply-Managed $root $stage $backup $names)
    try{
        Assert-InstalledExe $root $exeHash $Target
        # Relaunch only the verified executable at the original installation path.
        $env:DASTE_NATIVE_PANEL='1';$env:DASTE_OPEN_ON_START='1';$env:DASTE_DEBUG_SESSION=''
        $newProcess=Start-Process -FilePath $exe -WorkingDirectory $root -PassThru -ErrorAction Stop
    }catch{Undo-Managed $changes;$changes=@();throw}
    # Never roll back while a new process is alive. A failed readiness check is
    # reported, not silently treated as a successful update.
    $restart=$false
    $deadline=[DateTime]::UtcNow.AddSeconds(45)
    $ready=$false
    do{
        $newProcess.Refresh()
        if($newProcess.HasExited){break}
        if([DasteUpdateWindow]::Ready([uint32]$newProcess.Id,$Target)){$ready=$true;break}
        Start-Sleep -Milliseconds 200
    }while([DateTime]::UtcNow -lt $deadline)
    if(-not $ready){
        throw "New executable installed at $exe but Alpha $Target startup was not confirmed. Previous files retained at $backup."
    }
    Assert-InstalledExe $root $exeHash $Target
    $success='{0:o} Alpha {1} -> {2}; PID {3}; EXE {4}; SHA256 {5}' -f [DateTimeOffset]::Now,$Current,$Target,$newProcess.Id,$exe,$exeHash
    [IO.File]::WriteAllText((Join-Path $root 'DasteUpdate.last-success.txt'),$success)
    Remove-Item -LiteralPath (Join-Path $root 'DasteUpdate.last-error.txt') -Force -ErrorAction SilentlyContinue
    Report 6;Show-State 'Update installed and verified.'
    # Keep the previous program files for manual recovery; remove only staging.
    Remove-Item -LiteralPath $zip,$sum -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    if(-not $Embedded){[Windows.Forms.MessageBox]::Show($form,"Alpha $Target installed. Previous files: $backup",'Daste update','OK','Information') | Out-Null}
}catch{
    $message=$_.Exception.GetBaseException().Message
    Write-Failure $message
    if($restart -and $message -notlike 'Rollback incomplete:*' -and (Test-Path -LiteralPath $exe)){try{Start-Process -FilePath $exe -WorkingDirectory $root}catch{}}
    Report 5
    if(-not $Embedded -or $restart -or $phase -eq 4){[Windows.Forms.MessageBox]::Show("Update failed: $message"+$(if($work){"\r\nRecovery files: $work"}else{''}),'Daste update','OK','Error') | Out-Null}
    if($Embedded){exit 1}
}finally{
    if($form){$form.Dispose()}
    # Failed installs with backup files are retained; never delete recovery data.
    if($work -and (Test-Path -LiteralPath $work) -and @(Get-ChildItem -LiteralPath (Join-Path $work 'backup') -File -Recurse -ErrorAction SilentlyContinue).Count -eq 0){Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
    if($locked){$mutex.ReleaseMutex()}
    if($mutex){$mutex.Dispose()}
}
