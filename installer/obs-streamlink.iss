; Inno Setup script for the OBS 33 build of obs-streamlink.
;
; Build with:
;   ISCC.exe /DMyAppVersion=<version> installer\obs-streamlink.iss
;
; The payload directory (package\plugins\obs-streamlink) is produced by
; .github/workflows/build-windows.yml.

#ifndef MyAppVersion
  #define MyAppVersion "0.5.0"
#endif

#define MyAppName "OBS Streamlink Source"
#define MyAppPublisher "dd-center"
#define MyAppURL "https://github.com/dd-center/obs-streamlink"

[Setup]
AppId={{6E5D2F0B-0F7B-4C2A-9A4E-2B6C3D8F1A77}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={code:GetDefaultOBSDir}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
OutputDir=..\dist
OutputBaseFilename=obs-streamlink-installer
UninstallDisplayName={#MyAppName}
UninstallFilesDir={code:GetPluginDir}

[Files]
Source: "..\package\plugins\obs-streamlink\*"; DestDir: "{code:GetPluginDir}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Code]
var
  DetectedOBSDir: String;

function AddBS(Path: String): String;
begin
  if (Path <> '') and (Path[Length(Path)] <> '\') then
    Result := Path + '\'
  else
    Result := Path;
end;

function LooksLikeOBS(Dir: String): Boolean;
begin
  Result := FileExists(AddBS(Dir) + 'bin\64bit\obs64.exe');
end;

function IsPortableOBS(Dir: String): Boolean;
var
  Base: String;
begin
  Base := AddBS(Dir);
  Result :=
    FileExists(Base + 'portable_mode') or
    FileExists(Base + 'obs_portable_mode') or
    FileExists(Base + 'portable_mode.txt') or
    FileExists(Base + 'obs_portable_mode.txt');
end;

function TryDir(Dir: String): Boolean;
begin
  Result := False;
  if (Dir <> '') and LooksLikeOBS(Dir) then
  begin
    DetectedOBSDir := Dir;
    Result := True;
  end;
end;

procedure FindOBSDir;
var
  S: String;
begin
  DetectedOBSDir := '';

  { Installed OBS (64-bit registry view because of ArchitecturesInstallIn64BitMode). }
  { Official OBS NSIS installer writes the install path to the (Default) value ''. }
  if RegQueryStringValue(HKLM, 'SOFTWARE\OBS Studio', '', S) and TryDir(S) then exit;
  if RegQueryStringValue(HKLM, 'SOFTWARE\OBS Studio', 'InstallLocation', S) and TryDir(S) then exit;
  if RegQueryStringValue(HKLM, 'SOFTWARE\WOW6432Node\OBS Studio', '', S) and TryDir(S) then exit;
  if RegQueryStringValue(HKLM, 'SOFTWARE\WOW6432Node\OBS Studio', 'InstallLocation', S) and TryDir(S) then exit;
  if RegQueryStringValue(HKCU, 'SOFTWARE\OBS Studio', '', S) and TryDir(S) then exit;
  if RegQueryStringValue(HKCU, 'SOFTWARE\OBS Studio', 'InstallLocation', S) and TryDir(S) then exit;

  { Common install locations, including portable folders. }
  if TryDir(ExpandConstant('{autopf}\obs-studio')) then exit;
  if TryDir(ExpandConstant('{autopf}\OBS Studio')) then exit;
  if TryDir(ExpandConstant('{sd}\obs-studio')) then exit;
  if TryDir(ExpandConstant('{sd}\OBS Studio')) then exit;
end;

function GetDefaultOBSDir(Param: String): String;
begin
  if DetectedOBSDir = '' then
    FindOBSDir;
  if DetectedOBSDir <> '' then
    Result := DetectedOBSDir
  else
    Result := ExpandConstant('{autopf}\obs-studio');
end;

function GetPluginDir(Param: String): String;
var
  OBSDir: String;
begin
  OBSDir := WizardDirValue;
  if IsPortableOBS(OBSDir) then
    { OBS 33 portable: <OBS root>\plugins\<name>\<name>.dll + data. }
    Result := AddBS(OBSDir) + 'plugins\obs-streamlink'
  else
    { OBS 33 installed: %ProgramData%\obs-studio\plugins\<name>. }
    Result := ExpandConstant('{commonappdata}\obs-studio\plugins\obs-streamlink');
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = wpSelectDir then
  begin
    if not LooksLikeOBS(WizardDirValue) then
    begin
      if MsgBox('The selected folder does not contain bin\64bit\obs64.exe.' + #13#10 +
                'It may not be an OBS Studio folder. Continue anyway?',
                mbConfirmation, MB_YESNO) = IDNO then
        Result := False;
    end;
  end;
end;
