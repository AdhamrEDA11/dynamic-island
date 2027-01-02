; The installer for Dynamic Island, built by Inno Setup 6.
;
; It installs for the current user only - no administrator prompt, no service,
; no machine-wide registry - because the program is a single window that runs
; from the user's own profile. The version comes in from the build workflow,
; which reads it out of CMakeLists.txt, so the installer and the executable can
; never disagree about which one they are.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

; Where the built executable is, relative to this script.
#ifndef BinaryDir
  #define BinaryDir "..\build\bin\Release"
#endif

#define AppName "Dynamic Island"
#define AppPublisher "Adham Reda"
#define AppExeName "DynamicIsland.exe"

; The identity Windows uses for the program's notifications and its place on the
; taskbar. It is written onto the Start menu shortcut, which is what lets a toast
; later say it came from Dynamic Island rather than from a nameless process.
#define AppUserModelId "AdhamReda.DynamicIsland"

[Setup]
AppId={{8E4E7C1A-5F3B-4B7E-9A21-3C6D5F0B2E41}
AppName={#AppName}
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}.0
VersionInfoProductVersion={#AppVersion}.0
VersionInfoTextVersion={#AppVersion}
VersionInfoProductTextVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL=https://github.com/AdhamrEDA11/dynamic-island
AppSupportURL=https://github.com/AdhamrEDA11/dynamic-island/issues
DefaultDirName={localappdata}\DynamicIsland
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
OutputDir=..\build\installer
OutputBaseFilename=DynamicIsland-{#AppVersion}-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\{#AppExeName}
LicenseFile=..\LICENSE
; The program holds a tray icon and a topmost window; the Restart Manager asks it
; to close politely before its files are replaced, instead of failing on a
; locked executable.
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#BinaryDir}\{#AppExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BinaryDir}\demos\*"; DestDir: "{app}\demos"; Flags: ignoreversion
Source: "..\packaging\sounds-readme.txt"; DestDir: "{app}\sounds"; DestName: "README.txt"; Flags: onlyifdoesntexist
; Keep user-supplied recordings separate from the bundled voices.
Source: "{#BinaryDir}\sounds\*"; DestDir: "{app}\sounds"; Excludes: "self-test.wav,self-test-fajr.wav"; Flags: skipifsourcedoesntexist onlyifdoesntexist recursesubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExeName}"; AppUserModelID: "{#AppUserModelId}"
Name: "{userdesktop}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Tasks: desktopicon; AppUserModelID: "{#AppUserModelId}"

[Run]
Filename: "{app}\{#AppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(AppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; The log the program writes lives in the user's roaming profile, which the
; uninstaller leaves alone: it is not this installer's to delete.
Type: dirifempty; Name: "{app}"
