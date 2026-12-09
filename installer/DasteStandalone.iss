#ifndef AppVersion
#error AppVersion must be supplied
#endif
#ifndef Payload
#error Payload must be supplied
#endif
#ifndef Output
#error Output must be supplied
#endif
[Setup]
AppId={{D6814BAA-6D09-4661-A540-C2647D74AF61}
AppName=Daste Standalone
AppVersion={#AppVersion}
AppPublisher=Daste
DefaultDirName={localappdata}\Programs\Daste Standalone
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#Output}
OutputBaseFilename=Daste-v{#AppVersion}-standalone-setup-x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=DasteStandalone.exe
RestartApplications=no
UninstallDisplayIcon={app}\DasteStandalone.exe
SetupLogging=yes

[Files]
Source: "{#Payload}\DasteStandalone.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\DasteStandaloneUpdate.ps1"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\DasteStandalone-version.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\SOURCE.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Daste Standalone"; Filename: "{app}\DasteStandalone.exe"; WorkingDir: "{app}"

[Registry]
Root: HKCU; Subkey: "Software\Daste\Standalone"; ValueType: string; ValueName: "InstallPath"; ValueData: "{app}"; Flags: uninsdeletevalue

[Run]
Filename: "{app}\DasteStandalone.exe"; Parameters: "--open"; Description: "Launch Daste Standalone"; Flags: nowait postinstall skipifsilent
