#define Output "..\build\Release\"
#define Version GetStringFileInfo(Output + "sashbar.exe", "ProductVersion")

[Setup]
AppId={{6E0B0D5C-3C0E-4B0C-9C57-5A7E8B1D2F46}
AppName=Sashbar
AppVersion={#Version}
AppPublisher=Roger
AppPublisherURL=https://github.com/roger-y-zhu/sashbar
PrivilegesRequired=lowest
MinVersion=10.0.22000
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
DefaultDirName={autopf}\Sashbar
DisableDirPage=yes
DisableProgramGroupPage=yes
WizardStyle=modern
SetupIconFile=..\src\app\app.ico
UninstallDisplayIcon={app}\sashbar.exe
OutputDir=..\build\installer
OutputBaseFilename=sashbar-{#Version}-setup
CloseApplications=yes
RestartApplications=yes

[Files]
Source: "{#Output}sashbar.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Output}sashbar-hook.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"

[Registry]
Root: HKCU; Subkey: "Software\Sashbar\Notices"; Flags: dontcreatekey uninsdeletekey

[Icons]
Name: "{autoprograms}\Sashbar"; Filename: "{app}\sashbar.exe"

[Run]
Filename: "{app}\sashbar.exe"; Description: "Open Sashbar and choose settings"; Flags: postinstall nowait skipifsilent

[Code]
const
  WM_COMMAND = $0111;
  ExitCommand = 101;

function StopSashbar(): Boolean;
var
  Window: HWND;
  Attempt: Integer;
begin
  for Attempt := 1 to 50 do begin
    Window := FindWindowByClassName('Sashbar.App');
    Result := Window = 0;
    if Result then exit;
    if Attempt = 1 then PostMessage(Window, WM_COMMAND, ExitCommand, 0);
    Sleep(200);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  if not StopSashbar() then
    Result := 'Sashbar is still running. Right-click its tray icon, choose Exit, then try again.';
end;

procedure MoveLoadedLibraryAway();
var
  Library_: String;
begin
  Library_ := ExpandConstant('{app}\sashbar-hook.dll');
  if not DeleteFile(Library_) then
    RenameFile(Library_, GenerateUniqueName(GetEnv('TEMP'), '.dll'));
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
