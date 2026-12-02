; Shared by the VibeOrgan installers: before installing, silently run the
; uninstaller of any previous installation of the same product (same AppGuid),
; for all users (HKLM) and for the current user (HKCU). This removes files that
; a newer version no longer ships and an install made in the other scope.
;
; The including script defines:
;   AppName, AppGuid (the GUID with its braces)
;   PreviousFiles: the previous version's executables, separated by "|", where
;     <app> is its install folder and <cf> its common files folder
;     (C:\Program Files\Common Files or %LOCALAPPDATA%\Programs\Common).
; If one of them is in use (the application is open, or a host has loaded a
; plug-in), Setup stops before uninstalling anything.

[CustomMessages]
french.UninstallPreviousFailed=La version précédente de %1 n'a pas pu être désinstallée (code %2). Désinstallez-la depuis les paramètres Windows, puis relancez l'installation.
english.UninstallPreviousFailed=The previous version of %1 could not be uninstalled (code %2). Uninstall it from Windows Settings, then run this setup again.
french.PreviousInUse=Ce fichier de la version précédente est en cours d'utilisation :%n%1%n%nFermez %2 et les logiciels hôtes qui utilisent ses plugins, puis relancez l'installation.
english.PreviousInUse=This file of the previous version is in use:%n%1%n%nClose %2 and any host that uses its plug-ins, then run this setup again.

[Code]
const
  PreviousUninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#AppGuid}_is1';

{ A running executable or a loaded plug-in cannot be opened for writing. }
function FileInUse(const Path: String): Boolean;
var
  Stream: TFileStream;
begin
  Result := False;
  if not FileExists(Path) then
    Exit;
  try
    Stream := TFileStream.Create(Path, fmOpenReadWrite or fmShareDenyNone);
    Stream.Free;
  except
    Result := True;
  end;
end;

function PreviousFileInUse(RootKey: Integer; const AppDir: String): String;
var
  Files, Path, CommonDir: String;
  Separator: Integer;
begin
  Result := '';
  if RootKey = HKCU then
    CommonDir := ExpandConstant('{usercf}')
  else
    CommonDir := ExpandConstant('{commoncf64}');
  Files := '{#PreviousFiles}' + '|';
  while Files <> '' do begin
    Separator := Pos('|', Files);
    Path := Copy(Files, 1, Separator - 1);
    Delete(Files, 1, Separator);
    StringChangeEx(Path, '<app>', RemoveBackslashUnlessRoot(AppDir), True);
    StringChangeEx(Path, '<cf>', CommonDir, True);
    if (Path <> '') and FileInUse(Path) then begin
      Result := Path;
      Exit;
    end;
  end;
end;

function UninstallPreviousIn(RootKey: Integer): String;
var
  Command, AppDir, Busy: String;
  ResultCode, Waited: Integer;
begin
  Result := '';
  if not RegQueryStringValue(RootKey, PreviousUninstallKey, 'UninstallString', Command) then
    Exit;
  Command := RemoveQuotes(Command);
  if not FileExists(Command) then
    Exit;  { Stale entry: nothing left to uninstall. }
  { A per-user setup cannot open all-users files for writing: skip the check there,
    the elevated uninstaller reports its own errors. }
  if (RootKey = HKCU) or IsAdminInstallMode then begin
    if not RegQueryStringValue(RootKey, PreviousUninstallKey, 'InstallLocation', AppDir) then
      AppDir := ExtractFileDir(Command);
    Busy := PreviousFileInUse(RootKey, AppDir);
    if Busy <> '' then begin
      Log('Previous version in use, nothing uninstalled: ' + Busy);
      Result := FmtMessage(CustomMessage('PreviousInUse'), [Busy, '{#AppName}']);
      Exit;
    end;
  end;
  Log('Uninstalling previous version: ' + Command);
  { ShellExec, not Exec, so that an all-users uninstaller can ask for elevation. }
  if not ShellExec('', Command, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '',
                   SW_HIDE, ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then begin
    Result := FmtMessage(CustomMessage('UninstallPreviousFailed'), ['{#AppName}', IntToStr(ResultCode)]);
    Exit;
  end;
  { The uninstaller deletes itself just after it returns: wait for it, so that the
    new installation reuses unins000.exe instead of creating unins001.exe. }
  Waited := 0;
  while FileExists(Command) and (Waited < 30000) do begin
    Sleep(250);
    Waited := Waited + 250;
  end;
  Log(Format('Previous version uninstalled (waited %d ms for its uninstaller).', [Waited]));
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := UninstallPreviousIn(HKLM64);
  if Result = '' then
    Result := UninstallPreviousIn(HKCU);
end;
