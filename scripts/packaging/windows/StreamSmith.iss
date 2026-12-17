#ifndef MyAppVersion
  #define MyAppVersion "1.0.0"
#endif
#ifndef DistDir
  #define DistDir "..\..\..\dist"
#endif
#ifndef OutDir
  #define OutDir "..\..\.."
#endif

[Setup]
AppId={{8D6B4F92-2C9E-4B18-9F53-8E7B2C0A41E9}
AppName=StreamSmith
AppVersion={#MyAppVersion}
AppPublisher=Madusanka Jayarathna
AppPublisherURL=https://github.com/Madusanka-Jayarathna/StreamSmith
AppSupportURL=https://github.com/Madusanka-Jayarathna/StreamSmith/issues
AppUpdatesURL=https://github.com/Madusanka-Jayarathna/StreamSmith/releases
DefaultDirName={autopf}\StreamSmith
DefaultGroupName=StreamSmith
AllowNoIcons=yes
LicenseFile=..\..\..\LICENSE
OutputDir={#OutDir}
OutputBaseFilename=StreamSmith-Windows-x64-Setup
SetupIconFile=..\..\..\gui\ui\assets\StreamSmith.ico
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\StreamSmith.exe

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#DistDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\StreamSmith"; Filename: "{app}\StreamSmith.exe"
Name: "{group}\{cm:UninstallProgram,StreamSmith}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\StreamSmith"; Filename: "{app}\StreamSmith.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\StreamSmith.exe"; Description: "{cm:LaunchProgram,StreamSmith}"; Flags: nowait postinstall skipifsilent
