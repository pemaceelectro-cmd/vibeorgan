; VibeOrgan Studio (C++) installer - Windows x64.
; Build from the repository root after building build\studio:
;   ISCC.exe sources\windows\VibeOrganPlugins\installer\studio\VibeOrganStudio.iss
; Output: build\installer\VibeOrgan-Studio-Setup-<version>-Windows-x64.exe
;
; At start-up the user chooses all users (administrator) or the current user only:
;   all users    : {autopf} = C:\Program Files
;   current user : {autopf} = %LOCALAPPDATA%\Programs
; Studio only reads its install folder (Tcl scripts, lib, factory-voices, examples);
; audio preferences are written to %APPDATA%\VibeOrgan\Studio.

#define AppName "VibeOrgan Studio"
#define AppVersion "0.7.4"
#define AppPublisher "VibeOrgan"
#define AppGuid "{10113C79-F485-4BD6-964A-0A5E9D2FD18C}"
#define AppExe "vibeorgan_studio.exe"
#define PreviousFiles "<app>\" + AppExe
#ifndef ExamplesDir
  #define ExamplesDir "..\..\..\..\..\examples"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\..\..\..\build\studio"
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
french.TypeFull=Installation complète
english.TypeFull=Full installation
french.TypeCustom=Installation personnalisée
english.TypeCustom=Custom installation
french.CompStudio=VibeOrgan Studio
english.CompStudio=VibeOrgan Studio
french.CompOrgans=Orgues d'exemple (.organ.json)
english.CompOrgans=Example organs (.organ.json)
french.CompVoices=Tuyaux d'exemple (.voice.organ)
english.CompVoices=Example pipes (.voice.organ)
french.CompStops=Jeux d'exemple (.stop.json)
english.CompStops=Example stops (.stop.json)
french.CompTonal=Variantes stylistiques des tuyaux et des jeux (classique, romantique)
english.CompTonal=Style variants of the pipes and stops (classical, romantic)
french.CompReverb=Presets de réverbération
english.CompReverb=Reverb presets
french.ExamplesFolder=VibeOrgan Studio - Exemples
english.ExamplesFolder=VibeOrgan Studio - Examples

[Types]
Name: "full"; Description: "{cm:TypeFull}"
Name: "custom"; Description: "{cm:TypeCustom}"; Flags: iscustom

[Components]
Name: "studio"; Description: "{cm:CompStudio}"; Types: full custom; Flags: fixed
Name: "organs"; Description: "{cm:CompOrgans}"; Types: full custom
Name: "voices"; Description: "{cm:CompVoices}"; Types: full custom
Name: "stops"; Description: "{cm:CompStops}"; Types: full custom
Name: "tonal"; Description: "{cm:CompTonal}"; Types: full custom
Name: "reverb"; Description: "{cm:CompReverb}"; Types: full custom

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
; Studio's file dialogs open in examples\organs, examples\voices, examples\stops and
; examples\presets\reverb; the layout matches the repository's examples folder.
Source: "{#ExamplesDir}\organs\*.organ.json"; DestDir: "{app}\examples\organs"; Components: organs; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#ExamplesDir}\voices\*.voice.organ"; DestDir: "{app}\examples\voices"; Components: voices; Flags: ignoreversion
Source: "{#ExamplesDir}\stops\*.stop.json"; DestDir: "{app}\examples\stops"; Components: stops; Flags: ignoreversion
Source: "{#ExamplesDir}\tonal\*.voice.organ"; DestDir: "{app}\examples\tonal"; Components: tonal; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#ExamplesDir}\tonal\*.stop.json"; DestDir: "{app}\examples\tonal"; Components: tonal; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#ExamplesDir}\presets\reverb\*.organ.json"; DestDir: "{app}\examples\presets\reverb"; Components: reverb; Flags: ignoreversion
Source: "Lisez-moi.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "ReadMe.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion
; libportaudio64bit.dll is built with the Steinberg ASIO SDK, used under GPLv3 like VibeOrgan.
Source: "..\licenses\ASIO_SDK.txt"; DestDir: "{app}\licenses"; Flags: ignoreversion
Source: "..\licenses\GPL-3.0.txt"; DestDir: "{app}\licenses"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; IconFilename: "{app}\VibeOrgan.ico"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; IconFilename: "{app}\VibeOrgan.ico"; Tasks: desktopicon
Name: "{autoprograms}\{cm:ExamplesFolder}"; Filename: "{app}\examples"; Components: organs voices stops tonal reverb

[Run]
Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent unchecked
Filename: "{app}\Lisez-moi.txt"; Description: "{cm:ReadMe}"; Languages: french; Flags: postinstall shellexec skipifsilent unchecked
Filename: "{app}\ReadMe.txt"; Description: "{cm:ReadMe}"; Languages: english; Flags: postinstall shellexec skipifsilent unchecked

#include "..\UninstallPrevious.iss"
