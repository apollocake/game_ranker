; Windows installer, built with Inno Setup 6 from a folder made by `cmake --install`:
;   iscc /DAppVersion=0.1.0 /DSourceDir=<folder> /DOutputDir=<folder> packaging\gameranker.iss
; It installs for the current user, so it needs no administrator rights.
#ifndef AppVersion
  #error Pass /DAppVersion=x.y.z
#endif
#ifndef SourceDir
  #error Pass /DSourceDir=folder
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

[Setup]
; Identifies the app to later versions of the installer. Never change it.
AppId={{14E0E565-5397-4177-BFBD-3736E92E50DF}
AppName=Game Ranker
AppVersion={#AppVersion}
AppPublisher=apollocake
AppPublisherURL=https://github.com/apollocake/game_ranker
DefaultDirName={autopf}\Game Ranker
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
SetupIconFile=gameranker.ico
UninstallDisplayIcon={app}\bin\gameranker.exe
OutputDir={#OutputDir}
OutputBaseFilename=GameRanker-{#AppVersion}-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[InstallDelete]
; Leave no libraries of an older version behind.
Type: filesandordirs; Name: "{app}\bin"
Type: filesandordirs; Name: "{app}\plugins"
Type: filesandordirs; Name: "{app}\qml"
Type: filesandordirs; Name: "{app}\resources"
Type: filesandordirs; Name: "{app}\translations"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{autoprograms}\Game Ranker"; Filename: "{app}\bin\gameranker.exe"
Name: "{autodesktop}\Game Ranker"; Filename: "{app}\bin\gameranker.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\bin\gameranker.exe"; Description: "{cm:LaunchProgram,Game Ranker}"; Flags: nowait postinstall skipifsilent
