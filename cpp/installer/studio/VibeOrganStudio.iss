; VibeOrgan Studio (C++) installer - Windows x64.
; Build from the repository root after building build-studio-release:
;   ISCC.exe cpp\installer\studio\VibeOrganStudio.iss
; Output: build\installer\VibeOrgan-Studio-Setup-<version>-Windows-x64.exe
;
; At start-up the user chooses all users (administrator) or the current user only:
;   all users    : {autopf} = C:\Program Files
;   current user : {autopf} = %LOCALAPPDATA%\Programs
; Studio only reads its install folder (Tcl scripts, lib, factory-voices);
; audio preferences are written to %APPDATA%\VibeOrgan\Studio.

#define AppName "VibeOrgan Studio"
#define AppVersion "0.1.0"
#define AppPublisher "VibeOrgan"
#define AppGuid "{10113C79-F485-4BD6-964A-0A5E9D2FD18C}"
#define AppExe "vibeorgan_studio.exe"
#define PreviousFiles "<app>\" + AppExe
#ifndef BuildDir
  #define BuildDir "..\..\..\build-studio-release"
#endif

[Setup]
; "{{" escapes the brace of the GUID for Inno Setup.
AppId={#"{" + AppGuid}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\..\..\build\installer
OutputBaseFilename=VibeOrgan-Studio-Setup-{#AppVersion}-Windows-x64
SetupIconFile={#BuildDir}\VibeOrgan.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName} {#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ShowLanguageDialog=auto
CloseApplications=yes
VersionInfoVersion={#AppVersion}
VersionInfoProductName={#AppName}

[Languages]
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
french.ReadMe=Lisez-moi
english.ReadMe=Read me

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#BuildDir}\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\studio.tcl"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\editors.tcl"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\VibeOrgan.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\libportaudio64bit.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\tcl86t.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\tk86t.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\zlib1.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\vcruntime140.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\lib\*"; DestDir: "{app}\lib"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\factory-voices\*"; DestDir: "{app}\factory-voices"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "Lisez-moi.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; IconFilename: "{app}\VibeOrgan.ico"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; IconFilename: "{app}\VibeOrgan.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent unchecked
Filename: "{app}\Lisez-moi.txt"; Description: "{cm:ReadMe}"; Flags: postinstall shellexec skipifsilent unchecked

#include "..\UninstallPrevious.iss"
