; SnapXP 1.0 full edition. Compile with Inno Setup 5.6.1 Unicode.
; Optional: ISCC.exe /DPayloadDir="C:\path\to\files" installer\SnapXP.iss

#define AppVersion "1.0"
#define AppFileVersion "1.0.0.0"
#ifndef PayloadDir
  #define PayloadDir AddBackslash(SourcePath) + "..\build"
#endif
#if !FileExists(PayloadDir + "\SnapXP.exe")
  #error SnapXP.exe is missing from PayloadDir.
#endif

[Setup]
AppId={{F6F5E257-A6F0-4D47-825C-7722535CA983}
AppName=SnapXP
AppVersion={#AppVersion}
AppPublisher=Daniel Myslivets
DefaultDirName={localappdata}\SnapXP
DefaultGroupName=SnapXP
DisableProgramGroupPage=yes
DisableWelcomePage=no
ShowLanguageDialog=no
LanguageDetectionMethod=uilanguage
PrivilegesRequired=lowest
MinVersion=5.1sp3
ArchitecturesAllowed=x86
AppMutex=Local\SnapXP
OutputDir=output
OutputBaseFilename=SnapXP-1.0-Full-Setup
SetupIconFile=..\src\snapxp.ico
UninstallDisplayIcon={app}\SnapXP.exe
VersionInfoVersion={#AppFileVersion}
Compression=lzma
SolidCompression=yes
WizardImageFile=wizardshotxp.bmp
WizardImageStretch=no
WizardSmallImageFile=minshotxp.bmp

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"; InfoBeforeFile: "licenses\notices_en.txt"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"; InfoBeforeFile: "licenses\notices_ru.txt"

[Files]
Source: "{#PayloadDir}\SnapXP.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\third_party\win32xx\LICENSE.txt"; DestDir: "{app}"; DestName: "Win32xx-LICENSE.txt"

[Icons]
Name: "{userprograms}\SnapXP"; Filename: "{app}\SnapXP.exe"; WorkingDir: "{app}"

[Run]
Filename: "{app}\SnapXP.exe"; Description: "{cm:LaunchProgram,SnapXP}"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent

[Messages]
ru.WelcomeLabel1=Установка SnapXP {#AppVersion}
ru.WelcomeLabel2=SnapXP снимает окна, элементы интерфейса и области экрана.%n%nПосле установки можно сделать снимок сочетанием Ctrl+Print Screen или кнопкой «Создать».
en.WelcomeLabel1=Welcome to SnapXP {#AppVersion} Setup
en.WelcomeLabel2=SnapXP captures windows, interface elements, and screen regions.%n%nAfter setup, press Ctrl+Print Screen or click New to take a screenshot.

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  StartupCommand: String;
  InstalledCommand: String;
  RunKey: String;
begin
  if CurUninstallStep <> usUninstall then
    Exit;
  RunKey := 'Software\Microsoft\Windows\CurrentVersion\Run';
  InstalledCommand := '"' + ExpandConstant('{app}\SnapXP.exe') + '" --background';
  if RegQueryStringValue(HKCU, RunKey, 'SnapXP', StartupCommand) then
    if CompareText(StartupCommand, InstalledCommand) = 0 then
      RegDeleteValue(HKCU, RunKey, 'SnapXP');
end;
