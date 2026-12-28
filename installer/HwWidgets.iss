#define AppName "HwWidgets 1.0.0"
#define AppExe "HwWidgets.exe"
#define AppVersion "1.0.0"

[Setup]
AppId={{771F8E38-E284-4DD9-90CD-7A6850A1172C}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} C++
DefaultDirName={autopf}\HwWidgets-Cplus
DefaultGroupName=HwWidgets 1.0.0
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
PrivilegesRequired=admin
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
OutputDir={#OutputFolder}
OutputBaseFilename=HwWidgets-Cplus-Setup-{#AppVersion}
SetupIconFile=..\assets\HwWidgets-red.ico
UninstallDisplayIcon={app}\{#AppExe}
AppMutex=Local\HwWidgets.Cplus.Instance
CloseApplications=yes

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Files]
Source: "{#AppFiles}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\HwWidgets 1.0.0"; Filename: "{app}\{#AppExe}"

[Run]
Filename: "{app}\{#AppExe}"; Description: "Abrir HwWidgets"; Flags: nowait postinstall skipifsilent runasoriginaluser

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "HwWidgets-Cplus"; Flags: dontcreatekey uninsdeletevalue

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if (CurUninstallStep = usPostUninstall) and
    (SuppressibleMsgBox('¿Quieres eliminar también la configuración y los registros de HwWidgets 1.0.0?', mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES) then
  begin
    DelTree(ExpandConstant('{userappdata}\HwWidgets-Cplus'), True, True, True);
    DelTree(ExpandConstant('{localappdata}\HwWidgets-Cplus'), True, True, True);
  end;
end;
