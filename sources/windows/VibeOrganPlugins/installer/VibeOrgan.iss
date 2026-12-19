; VibeOrgan installer: standalone application, VST3 and CLAP plug-ins (Windows x64).
; Build from the repository root after building build\release:
;   ISCC.exe sources\windows\VibeOrganPlugins\installer\VibeOrgan.iss
; Output: build\installer\VibeOrgan-Setup-<version>-Windows-x64.exe
;
; At start-up the user chooses all users (administrator) or the current user only:
;   all users    : {autopf} = C:\Program Files, {autocf} = C:\Program Files\Common Files
;   current user : {autopf} = %LOCALAPPDATA%\Programs, {autocf} = %LOCALAPPDATA%\Programs\Common
; The plug-ins go to {autocf}\VST3 and {autocf}\CLAP, the folders that hosts scan.

#define AppName "VibeOrgan"
#define AppVersion "0.6.6"
#define AppPublisher "VibeOrgan"
#define AppGuid "{C9D42A0C-09FA-44CD-91A0-E4B7E80C91D2}"
#define PreviousFiles "<app>\VibeOrgan.exe|<cf>\VST3\VibeOrgan.vst3\Contents\x86_64-win\VibeOrgan.vst3|<cf>\CLAP\VibeOrgan.clap"
#ifndef BuildDir
  #define BuildDir "..\..\..\..\build\release\out"
#endif
; Testing only: ISCC /DPluginRoot=<folder> redirects the plug-in folders.
#ifndef OrgansDir
  #define OrgansDir "..\..\..\..\examples\organs"
#endif
#ifndef PluginRoot
  #define PluginRoot "{autocf}"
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
OutputDir=..\..\..\..\build\installer
OutputBaseFilename=VibeOrgan-Setup-{#AppVersion}-Windows-x64
SetupIconFile=..\resources\VibeOrgan.ico
UninstallDisplayIcon={app}\VibeOrgan.exe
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
french.CompStandalone=Application autonome (VibeOrgan.exe)
english.CompStandalone=Standalone application (VibeOrgan.exe)
french.CompVst3=Plugin VST3
english.CompVst3=VST3 plug-in
french.CompClap=Plugin CLAP
english.CompClap=CLAP plug-in
french.CompOrgans=Orgues d'exemple (.organ.json)
english.CompOrgans=Example organs (.organ.json)
french.OrgansFolder=VibeOrgan - Orgues d'exemple
english.OrgansFolder=VibeOrgan - Example organs
french.ReadMe=Lisez-moi
english.ReadMe=Read me

[Types]
Name: "full"; Description: "{cm:TypeFull}"
Name: "custom"; Description: "{cm:TypeCustom}"; Flags: iscustom

[Components]
Name: "standalone"; Description: "{cm:CompStandalone}"; Types: full custom
Name: "vst3"; Description: "{cm:CompVst3}"; Types: full custom
Name: "clap"; Description: "{cm:CompClap}"; Types: full custom
Name: "organs"; Description: "{cm:CompOrgans}"; Types: full custom

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Components: standalone; Flags: unchecked

[Dirs]
; The read-only attribute makes Explorer show the bundle icon from desktop.ini.
Name: "{#PluginRoot}\VST3\VibeOrgan.vst3"; Attribs: readonly; Components: vst3

[Files]
Source: "{#BuildDir}\VibeOrgan.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "{#BuildDir}\VibeOrgan.vst3\Contents\*"; DestDir: "{#PluginRoot}\VST3\VibeOrgan.vst3\Contents"; Components: vst3; Flags: ignoreversion overwritereadonly recursesubdirs createallsubdirs
Source: "{#BuildDir}\VibeOrgan.vst3\PlugIn.ico"; DestDir: "{#PluginRoot}\VST3\VibeOrgan.vst3"; Components: vst3; Flags: ignoreversion overwritereadonly
Source: "{#BuildDir}\VibeOrgan.vst3\desktop.ini"; DestDir: "{#PluginRoot}\VST3\VibeOrgan.vst3"; Attribs: hidden system; Components: vst3; Flags: ignoreversion overwritereadonly
Source: "{#BuildDir}\VibeOrgan.clap"; DestDir: "{#PluginRoot}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#OrgansDir}\*.organ.json"; DestDir: "{app}\Organs"; Components: organs; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "Lisez-moi.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "ReadMe.txt"; DestDir: "{app}"; Flags: ignoreversion
; ASIO_SDK.txt belongs to the PortAudio DLL of Studio and VPO; the plug-ins do not use it.
Source: "licenses\*"; DestDir: "{app}\licenses"; Excludes: "ASIO_SDK.txt"; Flags: ignoreversion

[Registry]
; The "Open organ" dialog starts in this folder until the user picks another one.
Root: HKA; Subkey: "Software\{#AppName}"; ValueType: string; ValueName: "OrgansDir"; ValueData: "{app}\Organs"; Components: organs; Flags: uninsdeletevalue uninsdeletekeyifempty

[Icons]
Name: "{autoprograms}\{cm:OrgansFolder}"; Filename: "{app}\Organs"; Components: organs
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\VibeOrgan.exe"; Components: standalone
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\VibeOrgan.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\VibeOrgan.exe"; Description: "{cm:LaunchProgram,{#AppName}}"; Components: standalone; Flags: nowait postinstall skipifsilent unchecked
Filename: "{app}\Lisez-moi.txt"; Description: "{cm:ReadMe}"; Languages: french; Flags: postinstall shellexec skipifsilent unchecked
Filename: "{app}\ReadMe.txt"; Description: "{cm:ReadMe}"; Languages: english; Flags: postinstall shellexec skipifsilent unchecked

#include "UninstallPrevious.iss"
