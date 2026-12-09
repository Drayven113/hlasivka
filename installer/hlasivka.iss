; Hlasivka installer (Inno Setup 6). Build: iscc /DAppVersion=1.0.0 /DSourceExe=..\build\app\Hlasivka_artefacts\Release\Hlasivka.exe installer\hlasivka.iss
#ifndef AppVersion
#define AppVersion "1.0.0"
#endif
#ifndef SourceExe
#define SourceExe "..\build\app\Hlasivka_artefacts\Release\Hlasivka.exe"
#endif

[Setup]
AppId={{6B1E2C7A-4F1D-4C2B-9A55-48C1D0A1E7B3}
AppName=Hlasivka
AppVersion={#AppVersion}
AppPublisher=Filip Odvody
DefaultDirName={autopf}\Hlasivka
DefaultGroupName=Hlasivka
UninstallDisplayIcon={app}\Hlasivka.exe
OutputDir=Output
OutputBaseFilename=Hlasivka-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
SetupIconFile=..\app\resources\icon.ico
PrivilegesRequiredOverridesAllowed=dialog
CloseApplications=yes
ShowLanguageDialog=auto

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "czech"; MessagesFile: "compiler:Languages\Czech.isl"

[CustomMessages]
english.DesktopIcon=Create a desktop shortcut
czech.DesktopIcon=Vytvořit zástupce na ploše
english.Autostart=Start Hlasivka with Windows (hidden in the tray)
czech.Autostart=Spouštět Hlasivku s Windows (skrytě v liště)
english.RunApp=Launch Hlasivka
czech.RunApp=Spustit Hlasivku

[Tasks]
Name: "desktopicon"; Description: "{cm:DesktopIcon}"; Flags: unchecked
Name: "autostart"; Description: "{cm:Autostart}"; Flags: unchecked
#if FileExists(AddBackslash(SourcePath) + "vbcable\VBCABLE_Setup_x64.exe")
#define WithCable
Name: "vbcable"; Description: "Nainstalovat VB-CABLE (virtuální mikrofon; donationware od VB-Audio, vb-cable.com)"
#endif

[Files]
Source: "{#SourceExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}\licence"; DestName: "Hlasivka-AGPLv3.txt"
Source: "..\third_party\rnnoise\COPYING"; DestDir: "{app}\licence"; DestName: "RNNoise.txt"
Source: "..\third_party\libebur128\COPYING"; DestDir: "{app}\licence"; DestName: "libebur128.txt"; Flags: skipifsourcedoesntexist
Source: "..\third_party\signalsmith-stretch\LICENSE.txt"; DestDir: "{app}\licence"; DestName: "signalsmith-stretch.txt"; Flags: skipifsourcedoesntexist
Source: "..\ui\fonts\*.txt"; DestDir: "{app}\licence"
; VB-CABLE is not redistributed in git: put the official VBCABLE_Driver_Pack folder contents into installer\vbcable\ before building.
#ifdef WithCable
Source: "vbcable\*"; Excludes: "README.txt"; DestDir: "{tmp}\vbcable"; Flags: recursesubdirs deleteafterinstall; Tasks: vbcable
#endif

[Icons]
Name: "{group}\Hlasivka"; Filename: "{app}\Hlasivka.exe"
Name: "{autodesktop}\Hlasivka"; Filename: "{app}\Hlasivka.exe"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Hlasivka"; ValueData: """{app}\Hlasivka.exe"" --minimized"; Tasks: autostart; Flags: uninsdeletevalue

[Run]
#ifdef WithCable
Filename: "{tmp}\vbcable\VBCABLE_Setup_x64.exe"; Parameters: "-i -h"; StatusMsg: "Instaluji VB-CABLE…"; Tasks: vbcable; Flags: waituntilterminated
#endif
Filename: "{app}\Hlasivka.exe"; Description: "{cm:RunApp}"; Flags: nowait postinstall skipifsilent
; In-app updates run this installer silently: start the new version again afterwards.
Filename: "{app}\Hlasivka.exe"; Flags: nowait; Check: WizardSilent

