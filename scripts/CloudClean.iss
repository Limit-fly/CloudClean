; SPDX-License-Identifier: GPL-3.0-only
; Build only from the verified portable payload. Keep a stable ID for in-place upgrades.
#define Site "https://github.com/Limit-fly/CloudClean"
[Setup]
AppId=Limit-fly.CloudClean
AppName=CloudClean
AppVersion={#Version}
AppPublisher=Limit-fly
AppPublisherURL={#Site}
AppSupportURL={#Site}/issues
AppUpdatesURL={#Site}/releases
VersionInfoVersion={#Version}.0
VersionInfoProductName=CloudClean
VersionInfoProductVersion={#Version}.0
VersionInfoProductTextVersion={#Version}.0
DefaultDirName={localappdata}\Programs\CloudClean
DefaultGroupName=CloudClean
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
DisableProgramGroupPage=yes
DisableDirPage=no
UninstallDisplayIcon={app}\CloudClean.exe
SetupIconFile=..\assets\cloudclean.ico
OutputBaseFilename=CloudClean-{#Version}-win64-setup
OutputDir=..\dist
WizardStyle=modern dynamic
Compression=lzma2/normal
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
AllowNoIcons=yes
; Never recursively remove the install folder. Inno tracks each installed file.
[Languages]
Name: "zh"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
zh.Launch=运行云净清理
en.Launch=Launch CloudClean
zh.Older=已安装更新的版本。请下载最新安装包。
en.Older=A newer version is installed. Please download the latest installer.

[Tasks]
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Files]
Source: "{#Payload}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\CloudClean"; Filename: "{app}\CloudClean.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\CloudClean"; Filename: "{app}\CloudClean.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\CloudClean.exe"; WorkingDir: "{app}"; Description: "{cm:Launch}"; Flags: nowait postinstall skipifsilent

[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Previous, Current: Int64;
  Exe: String;
begin
  Result := '';
  Exe := ExpandConstant('{app}\CloudClean.exe');
  if FileExists(Exe) then begin
    if GetPackedVersion(Exe, Previous) and StrToVersion('{#Version}.0', Current) and
        (ComparePackedVersion(Previous, Current) > 0) then
      Result := CustomMessage('Older');
  end;
end;
