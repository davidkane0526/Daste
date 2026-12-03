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
OutputBaseFilename=Daste-v{#AppVersion}-setup-x64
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
Source: "{#RuntimeInstaller}"; DestName: "WindowsAppRuntimeInstall.exe"; Flags: dontcopy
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
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ExitCode: Integer;
begin
  Result := '';
  ExtractTemporaryFile('WindowsAppRuntimeInstall.exe');
  if not Exec(ExpandConstant('{tmp}\WindowsAppRuntimeInstall.exe'), '--quiet', '', SW_HIDE, ewWaitUntilTerminated, ExitCode) then
  begin
    Result := 'Could not start the bundled Windows App Runtime installer.';
    exit;
  end;
  if (ExitCode = 3010) then
    NeedsRestart := True
  else if (ExitCode <> 0) then
    Result := 'Windows App Runtime installation failed (code ' + IntToStr(ExitCode) + ').';
end;
