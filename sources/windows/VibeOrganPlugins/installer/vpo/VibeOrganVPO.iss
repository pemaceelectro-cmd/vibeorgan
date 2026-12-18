; VibeOrgan VPO installer: desktop console, command-line tool and example organs (Windows x64).
; Build from the repository root after staging a Release build with PortAudio:
;   cmake --install <build tree> --config Release --component VibeOrganVPO --prefix build/stage/vpo
;   ISCC.exe sources\windows\VibeOrganPlugins\installer\vpo\VibeOrganVPO.iss
; Output: build\installer\VibeOrgan-VPO-Setup-<version>-Windows-x64.exe
;
; At start-up the user chooses all users (administrator) or the current user only:
;   all users    : {autopf} = C:\Program Files
;   current user : {autopf} = %LOCALAPPDATA%\Programs
; VPO only reads its install folder; the session is written to
; %LOCALAPPDATA%\VibeOrgan\VPO\last.vpo.json.

#define AppName "VibeOrgan VPO"
#define AppVersion "0.6.3"
#define AppPublisher "VibeOrgan"
#define AppGuid "{1596EC19-3BC8-42AE-8B62-D32075E74BB3}"
#define AppExe "VibeOrganVPOApp.exe"
#define PreviousFiles "<app>\VibeOrganVPOApp.exe|<app>\VibeOrganVPO.exe"
#ifndef BuildDir
  #define BuildDir "..\..\..\..\..\build\stage\vpo"
#endif
#ifndef OrgansDir
  #define OrgansDir "..\..\..\..\..\examples\organs"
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
OutputDir=..\..\..\..\..\build\installer
OutputBaseFilename=VibeOrgan-VPO-Setup-{#AppVersion}-Windows-x64
SetupIconFile=..\..\..\VibeOrganStudio\resources\VibeOrgan.ico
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
french.TypeFull=Installation complète
english.TypeFull=Full installation
french.TypeCustom=Installation personnalisée
english.TypeCustom=Custom installation
french.CompVpo=VibeOrgan VPO (console et outil en ligne de commande)
english.CompVpo=VibeOrgan VPO (console and command-line tool)
french.CompOrgans=Orgues d'exemple (.organ.json)
english.CompOrgans=Example organs (.organ.json)
french.OrgansFolder=VibeOrgan VPO - Orgues d'exemple
english.OrgansFolder=VibeOrgan VPO - Example organs
french.ReadMe=Lisez-moi
english.ReadMe=Read me

[Types]
Name: "full"; Description: "{cm:TypeFull}"
Name: "custom"; Description: "{cm:TypeCustom}"; Flags: iscustom

[Components]
Name: "vpo"; Description: "{cm:CompVpo}"; Types: full custom; Flags: fixed
Name: "organs"; Description: "{cm:CompOrgans}"; Types: full custom

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#BuildDir}\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\VibeOrganVPO.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\libportaudio64bit.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\Configuration\FORMATS.md"; DestDir: "{app}\Configuration"; Flags: ignoreversion
Source: "{#BuildDir}\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion
; The 3 example organs and, in compositions, the 8 composition templates.
Source: "{#OrgansDir}\*.organ.json"; DestDir: "{app}\Organs"; Components: organs; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "Lisez-moi.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "ReadMe.txt"; DestDir: "{app}"; Flags: ignoreversion

[Registry]
; The console's "Load organ" dialog starts in this folder until an organ is loaded.
; VPO has its own key so that it does not remove the plug-in installer's value.
Root: HKA; Subkey: "Software\VibeOrgan\VPO"; ValueType: string; ValueName: "OrgansDir"; ValueData: "{app}\Organs"; Components: organs; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\VibeOrgan"; Flags: uninsdeletekeyifempty; Components: organs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Tasks: desktopicon
Name: "{autoprograms}\{cm:OrgansFolder}"; Filename: "{app}\Organs"; Components: organs

[Run]
Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent unchecked
Filename: "{app}\Lisez-moi.txt"; Description: "{cm:ReadMe}"; Languages: french; Flags: postinstall shellexec skipifsilent unchecked
Filename: "{app}\ReadMe.txt"; Description: "{cm:ReadMe}"; Languages: english; Flags: postinstall shellexec skipifsilent unchecked

#include "..\UninstallPrevious.iss"
