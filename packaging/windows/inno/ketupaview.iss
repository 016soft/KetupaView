#ifndef KETUPAVIEW_PACKAGE_DIR
  #define KETUPAVIEW_PACKAGE_DIR GetEnv("KETUPAVIEW_PACKAGE_DIR")
#endif
#if KETUPAVIEW_PACKAGE_DIR == ""
  #error Set KETUPAVIEW_PACKAGE_DIR to the output of package-release.ps1
#endif
#define PackageDirectory KETUPAVIEW_PACKAGE_DIR

#define AppVersion "0.1.0"

[Setup]
AppId={{B454A651-783F-4A39-8AF1-043EA3C08721}
AppName=KetupaView
AppVersion={#AppVersion}
AppPublisher=KetupaView
DefaultDirName={autopf}\KetupaView
DefaultGroupName=KetupaView
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
OutputBaseFilename=KetupaView-Setup
UninstallDisplayIcon={app}\ketupaview.exe
SetupIconFile=..\..\..\resources\icons\windows\ketupaview.ico
WizardStyle=modern
Compression=lzma2
SolidCompression=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "hungarian"; MessagesFile: "compiler:Languages\Hungarian.isl"
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"
Name: "italian"; MessagesFile: "compiler:Languages\Italian.isl"

[CustomMessages]
english.CreateDesktopShortcut=Create a desktop shortcut
hungarian.CreateDesktopShortcut=Asztali parancsikon létrehozása
japanese.CreateDesktopShortcut=デスクトップにショートカットを作成
german.CreateDesktopShortcut=Desktopverknüpfung erstellen
italian.CreateDesktopShortcut=Crea un collegamento sul desktop
english.LaunchKetupaView=Launch KetupaView
hungarian.LaunchKetupaView=KetupaView indítása
japanese.LaunchKetupaView=KetupaViewを起動
german.LaunchKetupaView=KetupaView starten
italian.LaunchKetupaView=Avvia KetupaView

[Files]
Source: "{#PackageDirectory}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\KetupaView"; Filename: "{app}\ketupaview.exe"
Name: "{autodesktop}\KetupaView"; Filename: "{app}\ketupaview.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopShortcut}"; Flags: unchecked

[Registry]
; Install-scope Open With capabilities. These entries advertise the app but do
; not set extension defaults or touch the protected UserChoice locations.
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "KetupaView"; ValueData: "Software\KetupaView\Capabilities\Installed"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\KetupaView\Installations\Installed"; ValueType: string; ValueName: "InstallPath"; ValueData: "{app}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".jpg"; ValueData: "KetupaView.Image.jpg"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".jpeg"; ValueData: "KetupaView.Image.jpeg"
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".png"; ValueData: "KetupaView.Image.png"
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".gif"; ValueData: "KetupaView.Image.gif"
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".webp"; ValueData: "KetupaView.Image.webp"
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".bmp"; ValueData: "KetupaView.Image.bmp"
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".tif"; ValueData: "KetupaView.Image.tif"
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".tiff"; ValueData: "KetupaView.Image.tiff"
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".cbz"; ValueData: "KetupaView.Image.cbz"
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".cbr"; ValueData: "KetupaView.Image.cbr"

; ProgIDs and OpenWithProgids are additive. No extension default value is set.
; Keep these explicit registry items in sync with the file-type catalog and
; check-os-integration-metadata.py.
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpg"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpg\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpg\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.jpg\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.jpg"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpeg"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpeg\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpeg\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.jpeg\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.jpeg"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.png"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.png\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.png\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.png\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.png"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.gif"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.gif\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.gif\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.gif\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.gif"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.webp"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.webp\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.webp\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.webp\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.webp"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.bmp"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.bmp\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.bmp\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.bmp\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.bmp"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tif"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tif\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tif\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.tif\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.tif"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tiff"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tiff\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tiff\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.tiff\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.tiff"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbz"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbz\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbz\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.cbz\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.cbz"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbr"; ValueType: string; ValueName: ""; ValueData: "KetupaView image viewer"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbr\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbr\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""
Root: HKA; Subkey: "Software\Classes\.cbr\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.cbr"; Flags: uninsdeletevalue

[Run]
Filename: "{app}\ketupaview.exe"; Description: "{cm:LaunchKetupaView}"; Flags: postinstall nowait skipifsilent
