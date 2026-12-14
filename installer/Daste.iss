#ifndef Payload
#error Payload required
#endif
#ifndef Output
#error Output required
#endif
#ifndef NativeVersion
#define NativeVersion "194"
#endif
[Setup]
AppId={{8B2D26BD-B7F3-4CE0-9C30-40B7E7880D04}
AppName=Daste
AppVersion=0.1.0-alpha.{#NativeVersion}
AppPublisher=Daste
DefaultDirName={localappdata}\Programs\Daste\App
DefaultGroupName=Daste
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#Output}
OutputBaseFilename=Daste-alpha{#NativeVersion}-setup-x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=Daste.exe
RestartApplications=no
UninstallDisplayIcon={app}\Daste.exe
UsePreviousAppDir=no
SetupLogging=yes
SetupMutex=Global\DasteStandaloneSetup
[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked
[Files]
; Publish the exact target byte inventory before changing a single live program file.
; Manual setup and older updaters do not opt into this protocol.
Source: "{#Output}\Daste-update-payload.json"; DestDir: "{app}\.daste-update-{param:DASTEUPDATE|manual}"; DestName: "payload.json"; Flags: ignoreversion uninsneveruninstall; Check: IsUpdateTransaction
Source: "{#Payload}\DasteUpdate.ps1"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\Daste-installed.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\Daste.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\Daste-version.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\source-commit.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\READ-FIRST.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\AcrylicRuntime\*"; DestDir: "{app}\AcrylicRuntime"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Payload}\ui\Daste.ui.json"; DestDir: "{app}\ui"; Flags: onlyifdoesntexist uninsneveruninstall
[Icons]
Name: "{autoprograms}\Daste"; Filename: "{app}\Daste.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Daste"; Filename: "{app}\Daste.exe"; WorkingDir: "{app}"; Tasks: desktopicon
Name: "{autoprograms}\Daste - Import legacy history"; Filename: "{app}\Daste.exe"; Parameters: "--import-dialog"; WorkingDir: "{app}"
[Run]
Filename: "{app}\Daste.exe"; Description: "Launch Daste"; Flags: nowait postinstall skipifsilent
[Code]
function IsUpdateTransaction: Boolean;
begin
  Result := ExpandConstant('{param:DASTEUPDATE|}') <> '';
end;

function ValidUpdateTransaction(const Root: String): Boolean;
var
  Id, Workspace: String;
  I: Integer;
begin
  Result := False;
  Id := ExpandConstant('{param:DASTEUPDATE|}');
  if Length(Id) <> 32 then exit;
  for I := 1 to Length(Id) do
    if Pos(Copy(Id, I, 1), '0123456789abcdef') = 0 then exit;
  Workspace := Root + '\.daste-update-' + Id;
  Result := FileExists(Workspace + '\transaction.json') and
    FileExists(Workspace + '\installing') and
    not FileExists(Workspace + '\payload.json') and
    not FileExists(Workspace + '\resolved');
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Root, Marker, Value: String;
  Text: AnsiString;
  Previous: Integer;
  FindRec: TFindRec;
begin
  Result := '';
  Root := ExpandConstant('{app}');
  if IsUpdateTransaction and not ValidUpdateTransaction(Root) then
  begin
    Result := 'Invalid update transaction. No program files have been replaced.';
    exit;
  end;
  if CompareText(Root, ExpandConstant('{localappdata}\Daste')) = 0 then
  begin
    Result := 'The history directory is not an installation directory.';
    exit;
  end;
  if FileExists(Root + '\Daste-native-version.txt') or FileExists(Root + '\Daste.db') or FileExists(Root + '\Ditto.exe') or FileExists(Root + '\History.db') or FileExists(Root + '\Ditto.db') then
  begin
    Result := 'Choose a separate directory. Existing Daste, Ditto or history files will not be replaced.';
    exit;
  end;
  Marker := Root + '\Daste-version.txt';
  if not FileExists(Marker) and not FileExists(Root + '\Daste.exe') then
    Marker := Root + '\DasteNative-version.txt';
  if FileExists(Marker) then
  begin
    if not LoadStringFromFile(Marker, Text) then
    begin
      Result := 'Cannot read the existing native version marker.';
      exit;
    end;
    Value := Trim(String(Text));
    if Pos('DASTE-STANDALONE ', Value) <> 1 then
    begin
      Result := 'Unrecognized installation marker.';
      exit;
    end;
    Previous := StrToIntDef(Copy(Value, 18, Length(Value)), -1);
    if (Previous < 180) or (Previous > {#NativeVersion}) then
    begin
      Result := 'Invalid installation marker or downgrade. Use the current or newer native installer.';
      exit;
    end;
  end
  else if FindFirst(Root + '\*', FindRec) then
  begin
    try
      repeat
        if (FindRec.Name <> '.') and (FindRec.Name <> '..') then
        begin
          Result := 'Select an empty directory for a new Daste installation.';
          exit;
        end;
      until not FindNext(FindRec);
    finally
      FindClose(FindRec);
    end;
  end;
end;
