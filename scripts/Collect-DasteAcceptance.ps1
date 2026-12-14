# Read-only physical acceptance sampler. Run with the same Windows privilege
# level as Daste. No clipboard read, clipboard write, screenshots, network
# endpoints, names, private keys, tokens, or automatic uploads.
[CmdletBinding()]
param(
 [ValidateRange(1,600)][int]$Seconds=60,
 [string]$Label='local',
 [string]$Output=''
)
$ErrorActionPreference='Stop'
if(-not ('DasteAcceptanceProbe' -as [type])){
 Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class DasteAcceptanceProbe {
 public delegate bool EnumProc(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc cb,IntPtr l);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr GetProp(IntPtr h,string n);
 public static List<Dictionary<string,long>> Read(uint[] pids,string[] props) {
  var rows=new List<Dictionary<string,long>>();
  EnumWindows((h,l)=>{
   uint p;GetWindowThreadProcessId(h,out p);
   if(Array.IndexOf(pids,p)<0 || (!IsWindowVisible(h) && GetProp(h,"Daste.SyncWorkers")==IntPtr.Zero))return true;
   var row=new Dictionary<string,long>();
   foreach(string name in props){long n=GetProp(h,name).ToInt64();if(n!=0)row[name]=n;}
   if(row.Count>0){row["processId"]=p;rows.Add(row);}
   return true;
  },IntPtr.Zero);
  return rows;
 }
}
'@
}
# The three background-host Sync* values below encode count/state + 1.
# No peer identity, endpoint or clipboard payload is sampled.
$props=@('Daste.SyncWorkers','Daste.SyncOnline','Daste.SyncStatus',
 'Daste.HdrPreference','Daste.HdrRequested','Daste.HdrOutput','Daste.HdrWhiteLevel',
 'Daste.HdrDisplayState','Daste.HdrImageOutput','Daste.MenuHdrOutput','Daste.DialogHdrOutput','Daste.RenderGeneration',
 'Daste.FrameRecovery','Daste.SyncOnlineCount','Daste.SyncWorkerCount','Daste.SyncSentCount',
 'Daste.SyncReceivedCount','Daste.SyncPendingCount','Daste.SyncEnabledState','Daste.ReceiveClipboardState')
$report=[ordered]@{schema=1;label=$Label;startedUtc=[DateTime]::UtcNow.ToString('o');samples=@()}
$session=[Diagnostics.Process]::GetCurrentProcess().SessionId
for($i=0;$i -lt $Seconds;$i++){
 [uint[]]$ids=@(Get-Process -Name Daste -ErrorAction SilentlyContinue|Where-Object SessionId -eq $session|ForEach-Object{[uint32]$_.Id})
 $rows=@([DasteAcceptanceProbe]::Read($ids,[string[]]$props))
 $report.samples+=@([ordered]@{utc=[DateTime]::UtcNow.ToString('o');processCount=$ids.Count;surfaces=$rows})
 if($i -lt $Seconds-1){Start-Sleep -Seconds 1}
}
$report.finishedUtc=[DateTime]::UtcNow.ToString('o')
$json=$report|ConvertTo-Json -Depth 8
if($Output){$json|Set-Content -LiteralPath $Output -Encoding UTF8}
else{$json}
