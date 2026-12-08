; SnapXP 1.0 full edition. Compile with Inno Setup 5.6.1 Unicode.
; Optional: ISCC.exe /DPayloadDir="C:\path\to\files" installer\SnapXP.iss

#define AppVersion "1.0"
#define AppFileVersion "1.0.0.0"
#define AppInstallDir "{win}\SnapXP"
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
DefaultDirName={#AppInstallDir}
DisableDirPage=yes
UsePreviousAppDir=no
DefaultGroupName=SnapXP
DisableProgramGroupPage=yes
DisableWelcomePage=no
DisableReadyPage=yes
DisableFinishedPage=yes
AllowCancelDuringInstall=no
ShowLanguageDialog=no
LanguageDetectionMethod=uilanguage
PrivilegesRequired=admin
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
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"

[Files]
Source: "licenses\notices_ru.txt"; Flags: dontcopy
Source: "licenses\notices_en.txt"; Flags: dontcopy
Source: "{#PayloadDir}\SnapXP.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\third_party\win32xx\LICENSE.txt"; DestDir: "{app}"; DestName: "Win32xx-LICENSE.txt"

[Icons]
Name: "{commonprograms}\SnapXP"; Filename: "{app}\SnapXP.exe"; WorkingDir: "{app}"

[Run]
Filename: "{app}\SnapXP.exe"; WorkingDir: "{app}"; Flags: nowait runasoriginaluser skipifsilent

[Messages]
ru.WelcomeLabel1=Спасибо за выбор SnapXP!
ru.WelcomeLabel2=Установим SnapXP {#AppVersion}. Программа снимает окна, элементы интерфейса и области экрана.%n%nПосле установки можно сделать снимок сочетанием Ctrl+Print Screen или кнопкой «Создать».
en.WelcomeLabel1=Thank you for choosing SnapXP!
en.WelcomeLabel2=Let’s install SnapXP {#AppVersion}. It captures windows, interface elements, and screen regions.%n%nAfter setup, press Ctrl+Print Screen or click New to take a screenshot.

ru.ClickNext=Готовы? Нажмите «Далее».
en.ClickNext=Ready? Click Next.

[Code]
var
  CustomLicensePage: TWizardPage;
  LicensePanel: TPanel;
  LicenseLogo: TBitmapImage;
  LicenseTitle: TNewStaticText;
  LicenseDescription: TNewStaticText;
  LicenseText: TNewMemo;
  AcceptRadio: TNewRadioButton;
  DeclineRadio: TNewRadioButton;

procedure LicenseChoiceChanged(Sender: TObject);
begin
  WizardForm.NextButton.Enabled := AcceptRadio.Checked;
end;

procedure InitializeWizard();
var
  X, W, PanelHeight, MemoHeight: Integer;
  IsRussian: Boolean;
  LicenseFileName: String;
begin
  WizardForm.BorderIcons := [];

  { Use the same fixed directory even if Setup was started with /DIR. }
  WizardForm.DirEdit.Text := ExpandConstant('{#AppInstallDir}');
  IsRussian := ActiveLanguage() = 'ru';
  CustomLicensePage := CreateCustomPage(wpWelcome, '', '');

  { A white, full-height surface covering the normal page header and body. }
  { The wizard navigation/buttons remain outside this panel. }
  LicensePanel := TPanel.Create(WizardForm);
  LicensePanel.Parent := WizardForm;
  LicensePanel.ParentBackground := False;
  LicensePanel.BevelOuter := bvNone;
  LicensePanel.Caption := '';
  LicensePanel.Color := clWhite;
  PanelHeight := WizardForm.Bevel.Top - WizardForm.MainPanel.Top;
  LicensePanel.SetBounds(0, WizardForm.MainPanel.Top,
    WizardForm.ClientWidth, PanelHeight);
  LicensePanel.Visible := False;

  { Copy the large graphic from the built-in welcome page. }
  LicenseLogo := TBitmapImage.Create(WizardForm);
  LicenseLogo.Parent := LicensePanel;
  LicenseLogo.SetBounds(0, 0,
    WizardForm.WizardBitmapImage.Width, PanelHeight);
  LicenseLogo.Bitmap.Assign(WizardForm.WizardBitmapImage.Bitmap);
  LicenseLogo.Stretch := False;

  X := LicenseLogo.Width + ScaleX(12);
  W := LicensePanel.ClientWidth - X - ScaleX(16);

  LicenseTitle := TNewStaticText.Create(WizardForm);
  LicenseTitle.Parent := LicensePanel;
  LicenseTitle.ParentColor := True;
  LicenseTitle.SetBounds(X, ScaleY(17), W, ScaleY(29));
  LicenseTitle.AutoSize := False;
  LicenseTitle.Font.Style := [fsBold];
  LicenseTitle.Font.Size := 12;

  LicenseDescription := TNewStaticText.Create(WizardForm);
  LicenseDescription.Parent := LicensePanel;
  LicenseDescription.ParentColor := True;
  LicenseDescription.SetBounds(X, ScaleY(55), W, ScaleY(34));
  LicenseDescription.AutoSize := False;
  LicenseDescription.WordWrap := True;

  LicenseText := TNewMemo.Create(WizardForm);
  LicenseText.Parent := LicensePanel;
  MemoHeight := PanelHeight - ScaleY(153);
  LicenseText.SetBounds(X, ScaleY(95), W, MemoHeight);
  LicenseText.ReadOnly := True;
  LicenseText.WordWrap := True;
  LicenseText.ScrollBars := ssVertical;

  AcceptRadio := TNewRadioButton.Create(WizardForm);
  AcceptRadio.Parent := LicensePanel;
  AcceptRadio.SetBounds(X, PanelHeight - ScaleY(50), W, ScaleY(21));
  AcceptRadio.OnClick := @LicenseChoiceChanged;

  DeclineRadio := TNewRadioButton.Create(WizardForm);
  DeclineRadio.Parent := LicensePanel;
  DeclineRadio.SetBounds(X, PanelHeight - ScaleY(27), W, ScaleY(21));
  DeclineRadio.OnClick := @LicenseChoiceChanged;
  DeclineRadio.Checked := True;

  if IsRussian then
  begin
    LicenseTitle.Caption := 'Лицензионные уведомления';
    LicenseDescription.Caption :=
      'Прочитайте уведомления и нажмите «Установить».';
    AcceptRadio.Caption := 'Я ознакомился с уведомлениями';
    DeclineRadio.Caption := 'Я не готов продолжить';
    LicenseFileName := 'notices_ru.txt';
  end
  else
  begin
    LicenseTitle.Caption := 'License Notices';
    LicenseDescription.Caption :=
      'Read and acknowledge the notices, then click Install.';
    AcceptRadio.Caption := 'I have read the notices';
    DeclineRadio.Caption := 'I am not ready to continue';
    LicenseFileName := 'notices_en.txt';
  end;

  ExtractTemporaryFile(LicenseFileName);
  LicenseText.Lines.LoadFromFile(
    ExpandConstant('{tmp}\') + LicenseFileName);
end;

procedure CurPageChanged(CurPageID: Integer);
var
  ShowLicense: Boolean;
begin
  ShowLicense := CurPageID = CustomLicensePage.ID;
  LicensePanel.Visible := ShowLicense;
  if ShowLicense then
  begin
    LicensePanel.BringToFront;
    WizardForm.NextButton.Caption := SetupMessage(msgButtonInstall);
    WizardForm.NextButton.Enabled := AcceptRadio.Checked;
  end;
  if CurPageID = wpInstalling then
    WizardForm.CancelButton.Visible := False;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = CustomLicensePage.ID then
    Result := AcceptRadio.Checked;
end;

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
