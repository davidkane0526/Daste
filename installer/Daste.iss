#ifndef AppVersion
#define AppVersion "0.1.0-alpha.37"
#endif
[Setup]
AppId={{55B0C898-049A-4F47-A3F5-C6A2E0AF613D}
AppName=Daste
AppVersion={#AppVersion}
AppPublisher=Daste
DefaultDirName={localappdata}\Programs\Daste
DefaultGroupName=Daste
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#Output}
#ifdef OfflineSetup
OutputBaseFilename=Daste-v{#AppVersion}-setup-offline-x64
#else
OutputBaseFilename=Daste-v{#AppVersion}-setup-x64
#endif
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=Daste.exe
RestartApplications=no
UninstallDisplayIcon={app}\Daste.exe
UsePreviousAppDir=yes
SetupLogging=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "{#RuntimeProbe}"; DestName: "DasteRuntimeProbe.exe"; Flags: dontcopy
Source: "{#Payload}\Microsoft.WindowsAppRuntime.Bootstrap.dll"; DestName: "DasteRuntimeProbeBootstrap.dll"; Flags: dontcopy
#ifdef OfflineSetup
Source: "{#RuntimeInstaller}"; DestName: "WindowsAppRuntimeInstall.exe"; Flags: dontcopy
#endif
Source: "{#Payload}\*"; DestDir: "{app}"; Excludes: "ui\Daste.ui.json,portable,Daste-installed.txt,*.db,*.Settings"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Payload}\ui\Daste.ui.json"; DestDir: "{app}\ui"; Flags: onlyifdoesntexist uninsneveruninstall
Source: "{#Payload}\portable"; DestDir: "{app}"; Flags: onlyifdoesntexist uninsneveruninstall
Source: "{#Payload}\Daste-installed.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Daste"; Filename: "{app}\Daste.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Daste"; Filename: "{app}\Daste.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\Daste.exe"; Description: "Launch Daste"; Flags: nowait postinstall skipifsilent

[Code]
function RuntimeAvailable(): Boolean;
var
  ProbeCode: Integer;
begin
  Result := False;
  if not Exec(ExpandConstant('{tmp}\DasteRuntimeProbe.exe'), '',
    ExpandConstant('{tmp}'), SW_HIDE, ewWaitUntilTerminated, ProbeCode) then
  begin
    Log('Runtime probe could not start: ' + IntToStr(ProbeCode));
    exit;
  end;
  Log('Runtime bootstrap probe exit code: ' + IntToStr(ProbeCode));
  Result := ProbeCode = 0;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ExitCode: Integer;
  RuntimePath: String;
begin
  Result := '';
  try
    ExtractTemporaryFile('DasteRuntimeProbe.exe');
    ExtractTemporaryFile('DasteRuntimeProbeBootstrap.dll');
    if RuntimeAvailable() then
    begin
      Log('Compatible Windows App Runtime detected; skipping deployment');
      exit;
    end;
    Log('Compatible Windows App Runtime unavailable; deploying Microsoft runtime');
    RuntimePath := ExpandConstant('{tmp}\WindowsAppRuntimeInstall.exe');
#ifdef OfflineSetup
    ExtractTemporaryFile('WindowsAppRuntimeInstall.exe');
#else
    DownloadTemporaryFile('https://aka.ms/windowsappsdk/1.8/1.8.260921001/windowsappruntimeinstall-x64.exe',
      'WindowsAppRuntimeInstall.exe', '{#RuntimeHash}', nil);
#endif
    if CompareText(GetSHA256OfFile(RuntimePath), '{#RuntimeHash}') <> 0 then
    begin
      Result := 'Microsoft runtime integrity check failed. Download the latest Daste setup or use the portable ZIP.';
      exit;
    end;
    if not Exec(RuntimePath, '--quiet', ExpandConstant('{tmp}'), SW_HIDE,
      ewWaitUntilTerminated, ExitCode) then
    begin
      Result := 'Could not start the Microsoft runtime installer (system error ' + IntToStr(ExitCode) + '). See setup log.';
      exit;
    end;
    Log('Microsoft runtime installer exit code: ' + IntToStr(ExitCode));
    { The probe is authoritative, even if provisioning an already-installed package reports an error. }
    if RuntimeAvailable() then
    begin
      Log('Windows App Runtime verified after deployment');
      exit;
    end;
    if ExitCode = 3010 then
    begin
      Result := 'Windows App Runtime requires a restart. Restart Windows and run Daste setup again.';
      exit;
    end;
    Result := 'Windows App Runtime is not usable after installation (code ' + IntToStr(ExitCode) +
      '). See the setup log. You can use the portable ZIP instead.';
  except
    Log(GetExceptionMessage);
    Result := 'Windows App Runtime setup failed: ' + GetExceptionMessage +
      '. Try the offline Daste setup or portable ZIP.';
  end;
end;
