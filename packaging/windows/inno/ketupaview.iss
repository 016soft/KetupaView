#ifndef KETUPAVIEW_PACKAGE_DIR
  #define KETUPAVIEW_PACKAGE_DIR GetEnv("KETUPAVIEW_PACKAGE_DIR")
#endif
#if KETUPAVIEW_PACKAGE_DIR == ""
  #error Set KETUPAVIEW_PACKAGE_DIR to the output of package-release.ps1
#endif
#define PackageDirectory KETUPAVIEW_PACKAGE_DIR

#ifndef KETUPAVIEW_VERSION
  #error Build with build-installer.ps1 to read the packaged application version
#endif
#define AppVersion KETUPAVIEW_VERSION

[Setup]
AppId={{B454A651-783F-4A39-8AF1-043EA3C08721}
AppName=KetupaView
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}.0
AppPublisher=016soft
; A running KetupaView process holds this Win32 mutex until exit.
; Inno Setup checks it before both install and uninstall, prompting users
; to close KetupaView or cancel. It never forcibly terminates the process.
AppMutex=Local\KetupaView.Running.B454A651-783F-4A39-8AF1-043EA3C08721
ChangesAssociations=yes
DefaultDirName={autopf}\KetupaView
DefaultGroupName=KetupaView
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
; This installer is tested for native Windows x64 (Windows 10/11).
; Use the current Inno architecture identifier, not deprecated x64 alias.
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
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
english.CreateStartMenuShortcut=Create a Start Menu shortcut
english.RegisterAsViewer=Register in Open with (do not change default apps)
english.InstallingVCRuntime=Installing Microsoft Visual C++ Runtime...
hungarian.CreateStartMenuShortcut=Start menü parancsikon létrehozása
hungarian.RegisterAsViewer=Megnyitás ezzel regisztráció (nem alapértelmezett)
hungarian.InstallingVCRuntime=Microsoft Visual C++ futtatókörnyezet telepítése...
japanese.CreateStartMenuShortcut=スタートメニューにショートカットを作成
japanese.RegisterAsViewer=「プログラムから開く」に登録（既定にはしない）
japanese.InstallingVCRuntime=Microsoft Visual C++ ランタイムをインストールしています...
german.CreateStartMenuShortcut=Startmenü-Verknüpfung erstellen
german.RegisterAsViewer=Bei Öffnen mit registrieren (nicht als Standard)
german.InstallingVCRuntime=Microsoft Visual C++-Laufzeit wird installiert...
italian.CreateStartMenuShortcut=Crea un collegamento nel menu Start
italian.RegisterAsViewer=Registra in Apri con (non come predefinito)
italian.InstallingVCRuntime=Installazione runtime Microsoft Visual C++...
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
; The file type name Explorer shows; the app writes the same text, from its
; catalogs, for portable registrations (OsIntegration "KetupaView image viewer").
english.ImageViewerDescription=KetupaView image viewer
hungarian.ImageViewerDescription=KetupaView képnézegető
japanese.ImageViewerDescription=KetupaView 画像ビューアー
german.ImageViewerDescription=KetupaView-Bildbetrachter
italian.ImageViewerDescription=Visualizzatore di immagini KetupaView

[InstallDelete]
; Files of earlier KetupaView builds that the current package no longer
; ships. Inno Setup only adds and replaces files, so an upgrade would keep
; them; each is named exactly.
Type: files; Name: "{app}\libmpv-2.dll"
Type: files; Name: "{app}\Qt6OpenGL.dll"
Type: files; Name: "{app}\Qt6OpenGLWidgets.dll"
; Per-component licence files, replaced by THIRD-PARTY-NOTICES.txt.
Type: filesandordirs; Name: "{app}\licenses"

[Files]
Source: "{#PackageDirectory}\*"; DestDir: "{app}"; Excludes: "vc_redist.x64.exe"; Flags: ignoreversion recursesubdirs createallsubdirs
; VC++ runtime is a shared Windows prerequisite, not a KetupaView program file.
Source: "{#PackageDirectory}\vc_redist.x64.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall

[Icons]
Name: "{autoprograms}\KetupaView"; Filename: "{app}\ketupaview.exe"; Tasks: startmenu
Name: "{autodesktop}\KetupaView"; Filename: "{app}\ketupaview.exe"; Tasks: desktopicon

[Tasks]
Name: "startmenu"; Description: "{cm:CreateStartMenuShortcut}"
Name: "registerimages"; Description: "{cm:RegisterAsViewer}"
Name: "desktopicon"; Description: "{cm:CreateDesktopShortcut}"; Flags: unchecked

[Registry]
; Install-scope Open With capabilities. These entries advertise the app but do
; not set extension defaults or touch the protected UserChoice locations.
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "KetupaView"; ValueData: "Software\KetupaView\Capabilities\Installed"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Installations\Installed"; ValueType: string; ValueName: "InstallPath"; ValueData: "{app}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".jpg"; ValueData: "KetupaView.Image.jpg"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".jpeg"; ValueData: "KetupaView.Image.jpeg"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".png"; ValueData: "KetupaView.Image.png"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".gif"; ValueData: "KetupaView.Image.gif"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".webp"; ValueData: "KetupaView.Image.webp"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".bmp"; ValueData: "KetupaView.Image.bmp"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".tif"; ValueData: "KetupaView.Image.tif"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".tiff"; ValueData: "KetupaView.Image.tiff"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".heic"; ValueData: "KetupaView.Image.heic"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".heif"; ValueData: "KetupaView.Image.heif"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".hif"; ValueData: "KetupaView.Image.hif"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".cbz"; ValueData: "KetupaView.Image.cbz"; Tasks: registerimages
Root: HKA; Subkey: "Software\KetupaView\Capabilities\Installed\FileAssociations"; ValueType: string; ValueName: ".cbr"; ValueData: "KetupaView.Image.cbr"; Tasks: registerimages

; ProgIDs and OpenWithProgids are additive. No extension default value is set.
; Keep these explicit registry items in sync with the file-type catalog and
; check-os-integration-metadata.py.
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpg"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpg\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpg\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.jpg\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.jpg"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpeg"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpeg\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.jpeg\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.jpeg\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.jpeg"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.png"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.png\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.png\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.png\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.png"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.gif"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.gif\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.gif\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.gif\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.gif"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.webp"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.webp\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.webp\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.webp\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.webp"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.bmp"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.bmp\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.bmp\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.bmp\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.bmp"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tif"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tif\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tif\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.tif\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.tif"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tiff"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tiff\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.tiff\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.tiff\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.tiff"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.heic"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.heic\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.heic\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.heic\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.heic"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.heif"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.heif\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.heif\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.heif\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.heif"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.hif"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.hif\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.hif\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.hif\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.hif"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbz"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbz\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbz\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.cbz\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.cbz"; Flags: uninsdeletevalue; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbr"; ValueType: string; ValueName: ""; ValueData: "{cm:ImageViewerDescription}"; Flags: uninsdeletekey; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbr\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\ketupaview.exe,0"; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\KetupaView.Image.cbr\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\ketupaview.exe"" -- ""%1"""; Tasks: registerimages
Root: HKA; Subkey: "Software\Classes\.cbr\OpenWithProgids"; ValueType: none; ValueName: "KetupaView.Image.cbr"; Flags: uninsdeletevalue; Tasks: registerimages

[Run]
; Only install when required. Unlike the portable ZIP, the setup handles VC++
; prerequisites automatically, without changing Windows default associations.
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "{cm:InstallingVCRuntime}"; Check: NeedsVCRuntime
; A self-update restarts KetupaView from DeinitializeSetup instead.
Filename: "{app}\ketupaview.exe"; Description: "{cm:LaunchKetupaView}"; Flags: postinstall nowait skipifsilent; Check: not IsSelfUpdate

[Code]
// KetupaView's self-update (src/update/package_installer.cpp) starts this
// setup with /KETUPAVIEWUPDATE=1 and /KETUPAVIEWRELAUNCH=<ketupaview.exe>,
// then exits. The KetupaView process holds SelfUpdateMutex until it has
// exited (src/platform/installer_app_mutex.cpp), so no file is replaced while
// it still runs. Successful or not, the setup starts KetupaView again when it
// ends; KetupaView then reports whether its version changed.
const
  SelfUpdateMutex = 'Local\KetupaView.SelfUpdate.B454A651-783F-4A39-8AF1-043EA3C08721';
  SelfUpdateWaitMilliseconds = 60000;
  SelfUpdatePollMilliseconds = 250;

function IsSelfUpdate: Boolean;
begin
  Result := ExpandConstant('{param:KETUPAVIEWUPDATE|}') <> '';
end;

function InitializeSetup: Boolean;
var
  Waited: Integer;
begin
  Result := True;
  if not IsSelfUpdate then
    Exit;
  Log('Self-update: waiting for KetupaView to exit.');
  Waited := 0;
  while CheckForMutexes(SelfUpdateMutex) and (Waited < SelfUpdateWaitMilliseconds) do
  begin
    Sleep(SelfUpdatePollMilliseconds);
    Waited := Waited + SelfUpdatePollMilliseconds;
  end;
end;

procedure DeinitializeSetup;
var
  Executable: String;
  ResultCode: Integer;
begin
  if not IsSelfUpdate then
    Exit;
  Executable := ExpandConstant('{param:KETUPAVIEWRELAUNCH|}');
  // Only ever KetupaView itself, and as the user who started the update even
  // when this setup runs with administrator rights.
  if (Executable <> '') and FileExists(Executable) and
     (CompareText(ExtractFileName(Executable), 'ketupaview.exe') = 0) then
  begin
    Log('Self-update: starting ' + Executable);
    ExecAsOriginalUser(Executable, '', '', SW_SHOWNORMAL, ewNoWait, ResultCode);
  end;
end;

function NeedsVCRuntime: Boolean;
var
  Installed, Major, Minor, Build, Revision: Cardinal;
  RequiredMS, RequiredLS: Cardinal;
  RequiredMajor, RequiredMinor, RequiredBuild, RequiredRevision: Cardinal;
  Key: String;
begin
  Result := True;
  Key := 'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64';
  if not RegQueryDWordValue(HKLM64, Key, 'Installed', Installed) then Exit;
  if Installed <> 1 then Exit;
  if not RegQueryDWordValue(HKLM64, Key, 'Major', Major) then Exit;
  if not RegQueryDWordValue(HKLM64, Key, 'Minor', Minor) then Exit;
  if not RegQueryDWordValue(HKLM64, Key, 'Bld', Build) then Exit;
  if not RegQueryDWordValue(HKLM64, Key, 'Rbld', Revision) then Exit;
  if not GetVersionNumbers(ExpandConstant('{tmp}\vc_redist.x64.exe'), RequiredMS, RequiredLS) then Exit;
  RequiredMajor := RequiredMS shr 16;
  RequiredMinor := RequiredMS and $FFFF;
  RequiredBuild := RequiredLS shr 16;
  RequiredRevision := RequiredLS and $FFFF;
  Result := (Major < RequiredMajor) or
    ((Major = RequiredMajor) and (Minor < RequiredMinor)) or
    ((Major = RequiredMajor) and (Minor = RequiredMinor) and (Build < RequiredBuild)) or
    ((Major = RequiredMajor) and (Minor = RequiredMinor) and (Build = RequiredBuild) and
     (Revision < RequiredRevision));
end;

