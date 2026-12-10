#ifndef Payload
#error Payload required
#endif
#ifndef Output
#error Output required
#endif
#ifndef NativeVersion
#define NativeVersion "185"
#endif
[Setup]
AppId={{8B2D26BD-B7F3-4CE0-9C30-40B7E7880D04}
AppName=Daste Native
AppVersion=0.1.0-alpha.{#NativeVersion}
AppPublisher=Daste
DefaultDirName={localappdata}\Programs\DasteNative
DefaultGroupName=Daste Native
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#Output}
OutputBaseFilename=DasteNative-alpha{#NativeVersion}-setup-x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=DasteNativeCandidate.exe
RestartApplications=no
UninstallDisplayIcon={app}\DasteNativeCandidate.exe
UsePreviousAppDir=yes
SetupLogging=yes
[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked
[Files]
Source: "{#Payload}\DasteNativeUpdate.ps1"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\DasteNative-installed.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\DasteNativeCandidate.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\DasteNative-version.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\source-commit.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\READ-FIRST.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\AcrylicRuntime\*"; DestDir: "{app}\AcrylicRuntime"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Payload}\ui\Daste.ui.json"; DestDir: "{app}\ui"; Flags: onlyifdoesntexist uninsneveruninstall
[Icons]
Name: "{autoprograms}\Daste Native"; Filename: "{app}\DasteNativeCandidate.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Daste Native"; Filename: "{app}\DasteNativeCandidate.exe"; WorkingDir: "{app}"; Tasks: desktopicon
Name: "{autoprograms}\Daste Native - Import legacy history"; Filename: "{app}\DasteNativeCandidate.exe"; Parameters: "--import-dialog"; WorkingDir: "{app}"
[Run]
Filename: "{app}\DasteNativeCandidate.exe"; Description: "Launch Daste Native"; Flags: nowait postinstall skipifsilent
[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Root, Marker, Value: String;
  Text: AnsiString;
  Previous: Integer;
  FindRec: TFindRec;
begin
  Result := '';
  Root := ExpandConstant('{app}');
  if CompareText(Root, ExpandConstant('{localappdata}\DasteNative')) = 0 then
  begin
    Result := 'The history directory is not an installation directory.';
    exit;
  end;
  if FileExists(Root + '\Daste.exe') or FileExists(Root + '\Ditto.exe') or FileExists(Root + '\History.db') or FileExists(Root + '\Ditto.db') then
  begin
    Result := 'Choose a separate directory. Existing Daste, Ditto or history files will not be replaced.';
    exit;
  end;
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
          Result := 'Select an empty directory for a new native installation.';
          exit;
        end;
      until not FindNext(FindRec);
    finally
      FindClose(FindRec);
    end;
  end;
end;
