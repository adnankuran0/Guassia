; Guassia Inno Setup 6 Installer Script
; Run Scripts/Package-Dist.ps1 first to populate Dist\Guassia-v1.0.0-win64

#define MyAppName "Guassia"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Guassia"
#define MyAppExeName "Guassia.exe"
#define StageDir "..\Dist\Guassia-v1.0.0-win64"

[Setup]
AppId={{7A9B4C21-5E38-4F62-B81D-9C4E2F10A301}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\Dist
OutputBaseFilename=Guassia-v{#MyAppVersion}-Setup
SetupIconFile=..\Guassia\Resources\Guassia.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "assoc_guassia"; Description: "Associate .guassia project files with Guassia"; GroupDescription: "File Associations:"
Name: "assoc_ply"; Description: "Associate .ply 3D Gaussian Splatting files with Guassia"; GroupDescription: "File Associations:"; Flags: unchecked

[Files]
Source: "{#StageDir}\Guassia.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\Shaders\*.spv"; DestDir: "{app}\Shaders"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
; .guassia association
Root: HKA; Subkey: "Software\Classes\.guassia"; ValueType: string; ValueName: ""; ValueData: "Guassia.Project"; Flags: uninsdeletevalue; Tasks: assoc_guassia
Root: HKA; Subkey: "Software\Classes\Guassia.Project"; ValueType: string; ValueName: ""; ValueData: "Guassia Project File"; Flags: uninsdeletekey; Tasks: assoc_guassia
Root: HKA; Subkey: "Software\Classes\Guassia.Project\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"; Tasks: assoc_guassia
Root: HKA; Subkey: "Software\Classes\Guassia.Project\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Tasks: assoc_guassia

; .ply association
Root: HKA; Subkey: "Software\Classes\.ply"; ValueType: string; ValueName: ""; ValueData: "Guassia.PLYFile"; Flags: uninsdeletevalue; Tasks: assoc_ply
Root: HKA; Subkey: "Software\Classes\Guassia.PLYFile"; ValueType: string; ValueName: ""; ValueData: "3D Gaussian Splatting PLY File"; Flags: uninsdeletekey; Tasks: assoc_ply
Root: HKA; Subkey: "Software\Classes\Guassia.PLYFile\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"; Tasks: assoc_ply
Root: HKA; Subkey: "Software\Classes\Guassia.PLYFile\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Tasks: assoc_ply

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
