#define Output "..\build\Release\"
#define Version GetStringFileInfo(Output + "sashbar.exe", "ProductVersion")

[Setup]
AppId={{6E0B0D5C-3C0E-4B0C-9C57-5A7E8B1D2F46}
AppName=Sashbar
AppVersion={#Version}
AppPublisher=Roger
AppPublisherURL=https://github.com/roger-y-zhu/sashbar
AppSupportURL=https://github.com/roger-y-zhu/sashbar/issues
AppUpdatesURL=https://github.com/roger-y-zhu/sashbar/releases
AppCopyright=Copyright (c) 2026 roger-y-zhu and contributors
VersionInfoVersion={#Version}
VersionInfoProductTextVersion={#Version}
TouchDate=2026-01-01
TouchTime=00:00
PrivilegesRequired=lowest
MinVersion=10.0.22000
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
DefaultDirName={autopf}\Sashbar
DisableDirPage=auto
DirExistsWarning=no
DisableProgramGroupPage=yes
WizardStyle=modern
SetupIconFile=..\src\app\app.ico
UninstallDisplayIcon={app}\sashbar.exe
OutputDir=..\build\installer
OutputBaseFilename=sashbar-{#Version}-setup
CloseApplications=yes
RestartApplications=yes

[Files]
Source: "{#Output}sashbar.exe"; DestDir: "{app}"; Flags: ignoreversion touch
Source: "{#Output}sashbar-hook.dll"; DestDir: "{app}"; Flags: ignoreversion touch
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: touch

[Icons]
Name: "{autoprograms}\Sashbar"; Filename: "{app}\sashbar.exe"

[Run]
Filename: "{app}\sashbar.exe"; Description: "Open Sashbar and choose settings"; Flags: postinstall nowait skipifsilent

[Code]
const
  WM_COMMAND = $0111;
  ExitCommand = 101;
  DriveRemovable = 2;
  DriveRemote = 4;

function GetDriveType(Root: String): Integer;
  external 'GetDriveTypeW@kernel32.dll stdcall';

function FolderProblem(Dir: String): String;
var
  Base, Probe: String;
  Tries: Integer;
begin
  Result := '';
  if Copy(Dir, 1, 2) = '\\' then begin
    Result := 'Sashbar cannot be installed on a network location. Choose a folder on this PC.';
    exit;
  end;
  case GetDriveType(ExtractFileDrive(Dir) + '\') of
    DriveRemovable, DriveRemote: begin
      Result := 'Sashbar cannot be installed on a network or removable drive. Choose a folder on this PC.';
      exit;
    end;
  end;
  if FileExists(AddBackslash(Dir) + 'LICENSE.txt') and not FileExists(AddBackslash(Dir) + 'sashbar.exe')
    and not FileExists(AddBackslash(Dir) + 'unins000.exe') then begin
    Result := 'That folder holds another program''s LICENSE.txt, which installing would replace. Choose a different folder.';
    exit;
  end;
  Base := Dir;
  Tries := 0;
  while (not DirExists(Base)) and (Tries < 64) do begin
    Base := RemoveBackslash(ExtractFileDir(Base));
    Tries := Tries + 1;
  end;
  Probe := AddBackslash(Base) + 'sashbar-write-test';
  if DirExists(Base) and CreateDir(Probe) then
    RemoveDir(Probe)
  else
    Result := 'Sashbar cannot write to that folder. Choose a folder you can write to, such as one in your user profile.';
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Problem: String;
begin
  Result := True;
  if CurPageID = wpSelectDir then begin
    Problem := FolderProblem(WizardDirValue);
    if Problem <> '' then begin
      SuppressibleMsgBox(Problem, mbError, MB_OK, IDOK);
      Result := False;
    end;
  end;
end;

function ExeInUse(): Boolean;
var
  Path: String;
  Stream: TFileStream;
begin
  Result := False;
  Path := ExpandConstant('{app}\sashbar.exe');
  if not FileExists(Path) then exit;
  try
    Stream := TFileStream.Create(Path, fmOpenReadWrite or fmShareDenyNone);
    Stream.Free;
  except
    Result := True;
  end;
end;

function StopSashbar(): Boolean;
var
  Window: HWND;
  Attempt: Integer;
  Asked: Boolean;
begin
  Asked := False;
  for Attempt := 1 to 50 do begin
    Window := FindWindowByClassName('Sashbar.App');
    Result := (Window = 0) and not CheckForMutexes('Sashbar.Running') and not ExeInUse();
    if Result then exit;
    if (Window <> 0) and not Asked then Asked := PostMessage(Window, WM_COMMAND, ExitCommand, 0);
    Sleep(200);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := FolderProblem(ExpandConstant('{app}'));
  if Result = '' then
    if not StopSashbar() then
      Result := 'Sashbar is still running. Right-click its tray icon, choose Exit, then try again.';
end;

procedure MoveLoadedLibraryAway();
var
  Library_, Renamed: String;
begin
  Library_ := ExpandConstant('{app}\sashbar-hook.dll');
  if DeleteFile(Library_) or not FileExists(Library_) then exit;
  Renamed := GenerateUniqueName(ExpandConstant('{app}'), '.dll');
  if not RenameFile(Library_, Renamed) then exit;
  RegWriteStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\RunOnce', ExtractFileName(Renamed),
    'cmd.exe /d /c del /f /q "' + Renamed + '"');
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  ExitCode: Integer;
begin
  if CurUninstallStep <> usUninstall then exit;
  if not StopSashbar() then
    RaiseException('Sashbar is still running. Right-click its tray icon, choose Exit, then uninstall again.');
  if not Exec(ExpandConstant('{app}\sashbar.exe'), 'restore', '', SW_HIDE, ewWaitUntilTerminated, ExitCode) or (ExitCode <> 0) then
    SuppressibleMsgBox('Some Windows taskbar settings could not be put back. You can change them in Settings > Personalisation > Taskbar.',
      mbError, MB_OK, IDOK);
  MoveLoadedLibraryAway();
end;
