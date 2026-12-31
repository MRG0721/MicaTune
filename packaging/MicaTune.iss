; Copyright 2026 MRG0721
; SPDX-License-Identifier: Apache-2.0
;
; Tracked installer source. Before compiling, copy this file to
; artifacts\InstallerProject\MicaTune.iss and run ISCC from that directory.

#define MyAppName "MicaTune"
#define MyAppVersion "0.1.0-rc.2"
#define MyAppPublisher "MRG0721"
#define MyAppExeName "MicaTune.exe"
#define MyAppId "D7C39F12-8B61-4B43-AE21-2E9C6F35B810"

#define PublishDir "publish\MicaTune-0.1.0-rc.2-win-x64"
#define InstallerLicenseFile "..\..\THIRD-PARTY-NOTICES\Microsoft.WindowsAppSDK-2.7.2-license.txt"

#if !FileExists(PublishDir + "\MicaTune.exe")
  #error "MicaTune.exe not found. Check PublishDir."
#endif

#if !FileExists(InstallerLicenseFile)
  #error "Microsoft Windows App SDK license text not found."
#endif

[Setup]
; Keep this AppId unchanged in future releases.
AppId={#MyAppId}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppCopyright=Copyright 2026 MRG0721

; Default installation directory.
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
UsePreviousAppDir=yes

; Installer output
OutputDir=Output
OutputBaseFilename={#MyAppName}-Setup-{#MyAppVersion}-win-x64

; Installer appearance
WizardStyle=modern
DisableProgramGroupPage=yes
SetupIconFile=..\..\res\MicaTune.ico

; Embed the license text for the custom viewer; the built-in page is skipped in code.
LicenseFile={#InstallerLicenseFile}

; Windows x64 installer.
SetupArchitecture=x64
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041

; Install to Program Files.
PrivilegesRequired=admin

; Compression settings.
Compression=lzma2
SolidCompression=yes

; Close the application when upgrading.
CloseApplications=yes
RestartApplications=no

; Uninstaller metadata.
Uninstallable=yes
UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExeName}

; Installer file metadata. Prerelease revisions increase monotonically across series.
VersionInfoVersion=0.1.0.7
VersionInfoCompany={#MyAppPublisher}
VersionInfoCopyright=Copyright 2026 MRG0721
VersionInfoDescription={#MyAppName} Setup
VersionInfoProductName={#MyAppName}
VersionInfoProductTextVersion={#MyAppVersion}
VersionInfoTextVersion={#MyAppVersion}

[Languages]
Name: "chinesesimp"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
chinesesimp.OpenDefaultApps=打开 Windows“默认应用”设置
english.OpenDefaultApps=Open Windows Default Apps settings
chinesesimp.AcceptLicensePrefix=我同意
english.AcceptLicensePrefix=I agree to the
chinesesimp.WindowsAppSdkLicenseLink=Microsoft Windows App SDK 许可协议
english.WindowsAppSdkLicenseLink=Microsoft Windows App SDK License Agreement
chinesesimp.LicenseDialogCaption=Microsoft Windows App SDK 许可协议
english.LicenseDialogCaption=Microsoft Windows App SDK License Agreement
chinesesimp.LicenseDialogClose=关闭
english.LicenseDialogClose=Close
chinesesimp.LicenseAgreementRequired=请先阅读并同意 Microsoft Windows App SDK 许可协议，再继续安装。
english.LicenseAgreementRequired=Please read and accept the Microsoft Windows App SDK License Agreement before continuing.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Copy the complete self-contained publish output.
Source: "{#PublishDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Registry]
; Register stable, versionless ProgIDs and open commands.
Root: HKLM; Subkey: "Software\Classes\MicaTune.mp3"; ValueType: string; ValueName: ""; ValueData: "MicaTune MP3 Audio"; Flags: uninsdeletekey; Check: HklmStringValueNeedsWrite('Software\Classes\MicaTune.mp3', '', 'MicaTune MP3 Audio')
Root: HKLM; Subkey: "Software\Classes\MicaTune.mp3\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"",0"; Check: HklmIconPathValueNeedsWrite('Software\Classes\MicaTune.mp3\DefaultIcon', '')
Root: HKLM; Subkey: "Software\Classes\MicaTune.mp3\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Check: HklmOpenCommandValueNeedsWrite('Software\Classes\MicaTune.mp3\shell\open\command')

Root: HKLM; Subkey: "Software\Classes\MicaTune.flac"; ValueType: string; ValueName: ""; ValueData: "MicaTune FLAC Audio"; Flags: uninsdeletekey; Check: HklmStringValueNeedsWrite('Software\Classes\MicaTune.flac', '', 'MicaTune FLAC Audio')
Root: HKLM; Subkey: "Software\Classes\MicaTune.flac\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"",0"; Check: HklmIconPathValueNeedsWrite('Software\Classes\MicaTune.flac\DefaultIcon', '')
Root: HKLM; Subkey: "Software\Classes\MicaTune.flac\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Check: HklmOpenCommandValueNeedsWrite('Software\Classes\MicaTune.flac\shell\open\command')

Root: HKLM; Subkey: "Software\Classes\MicaTune.wav"; ValueType: string; ValueName: ""; ValueData: "MicaTune WAV Audio"; Flags: uninsdeletekey; Check: HklmStringValueNeedsWrite('Software\Classes\MicaTune.wav', '', 'MicaTune WAV Audio')
Root: HKLM; Subkey: "Software\Classes\MicaTune.wav\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"",0"; Check: HklmIconPathValueNeedsWrite('Software\Classes\MicaTune.wav\DefaultIcon', '')
Root: HKLM; Subkey: "Software\Classes\MicaTune.wav\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Check: HklmOpenCommandValueNeedsWrite('Software\Classes\MicaTune.wav\shell\open\command')

Root: HKLM; Subkey: "Software\Classes\MicaTune.m4a"; ValueType: string; ValueName: ""; ValueData: "MicaTune M4A Audio"; Flags: uninsdeletekey; Check: HklmStringValueNeedsWrite('Software\Classes\MicaTune.m4a', '', 'MicaTune M4A Audio')
Root: HKLM; Subkey: "Software\Classes\MicaTune.m4a\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"",0"; Check: HklmIconPathValueNeedsWrite('Software\Classes\MicaTune.m4a\DefaultIcon', '')
Root: HKLM; Subkey: "Software\Classes\MicaTune.m4a\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Check: HklmOpenCommandValueNeedsWrite('Software\Classes\MicaTune.m4a\shell\open\command')

Root: HKLM; Subkey: "Software\Classes\MicaTune.aac"; ValueType: string; ValueName: ""; ValueData: "MicaTune AAC Audio"; Flags: uninsdeletekey; Check: HklmStringValueNeedsWrite('Software\Classes\MicaTune.aac', '', 'MicaTune AAC Audio')
Root: HKLM; Subkey: "Software\Classes\MicaTune.aac\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"",0"; Check: HklmIconPathValueNeedsWrite('Software\Classes\MicaTune.aac\DefaultIcon', '')
Root: HKLM; Subkey: "Software\Classes\MicaTune.aac\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Check: HklmOpenCommandValueNeedsWrite('Software\Classes\MicaTune.aac\shell\open\command')

; Add MicaTune to Open With without changing the user's default association.
Root: HKLM; Subkey: "Software\Classes\.mp3\OpenWithProgids"; ValueType: string; ValueName: "MicaTune.mp3"; ValueData: ""; Flags: uninsdeletevalue; Check: HklmStringValueNeedsWrite('Software\Classes\.mp3\OpenWithProgids', 'MicaTune.mp3', '')
Root: HKLM; Subkey: "Software\Classes\.flac\OpenWithProgids"; ValueType: string; ValueName: "MicaTune.flac"; ValueData: ""; Flags: uninsdeletevalue; Check: HklmStringValueNeedsWrite('Software\Classes\.flac\OpenWithProgids', 'MicaTune.flac', '')
Root: HKLM; Subkey: "Software\Classes\.wav\OpenWithProgids"; ValueType: string; ValueName: "MicaTune.wav"; ValueData: ""; Flags: uninsdeletevalue; Check: HklmStringValueNeedsWrite('Software\Classes\.wav\OpenWithProgids', 'MicaTune.wav', '')
Root: HKLM; Subkey: "Software\Classes\.m4a\OpenWithProgids"; ValueType: string; ValueName: "MicaTune.m4a"; ValueData: ""; Flags: uninsdeletevalue; Check: HklmStringValueNeedsWrite('Software\Classes\.m4a\OpenWithProgids', 'MicaTune.m4a', '')
Root: HKLM; Subkey: "Software\Classes\.aac\OpenWithProgids"; ValueType: string; ValueName: "MicaTune.aac"; ValueData: ""; Flags: uninsdeletevalue; Check: HklmStringValueNeedsWrite('Software\Classes\.aac\OpenWithProgids', 'MicaTune.aac', '')

; Declare application capabilities for Windows Default Apps.
Root: HKLM; Subkey: "Software\MicaTune\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "{#MyAppName}"; Flags: uninsdeletekey; Check: HklmStringValueNeedsWrite('Software\MicaTune\Capabilities', 'ApplicationName', '{#MyAppName}')
Root: HKLM; Subkey: "Software\MicaTune\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Local audio player"; Check: HklmStringValueNeedsWrite('Software\MicaTune\Capabilities', 'ApplicationDescription', 'Local audio player')
Root: HKLM; Subkey: "Software\MicaTune\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: """{app}\{#MyAppExeName}"",0"; Check: HklmIconPathValueNeedsWrite('Software\MicaTune\Capabilities', 'ApplicationIcon')
Root: HKLM; Subkey: "Software\MicaTune\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mp3"; ValueData: "MicaTune.mp3"; Check: HklmStringValueNeedsWrite('Software\MicaTune\Capabilities\FileAssociations', '.mp3', 'MicaTune.mp3')
Root: HKLM; Subkey: "Software\MicaTune\Capabilities\FileAssociations"; ValueType: string; ValueName: ".flac"; ValueData: "MicaTune.flac"; Check: HklmStringValueNeedsWrite('Software\MicaTune\Capabilities\FileAssociations', '.flac', 'MicaTune.flac')
Root: HKLM; Subkey: "Software\MicaTune\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wav"; ValueData: "MicaTune.wav"; Check: HklmStringValueNeedsWrite('Software\MicaTune\Capabilities\FileAssociations', '.wav', 'MicaTune.wav')
Root: HKLM; Subkey: "Software\MicaTune\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m4a"; ValueData: "MicaTune.m4a"; Check: HklmStringValueNeedsWrite('Software\MicaTune\Capabilities\FileAssociations', '.m4a', 'MicaTune.m4a')
Root: HKLM; Subkey: "Software\MicaTune\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aac"; ValueData: "MicaTune.aac"; Check: HklmStringValueNeedsWrite('Software\MicaTune\Capabilities\FileAssociations', '.aac', 'MicaTune.aac')
Root: HKLM; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "MicaTune"; ValueData: "Software\MicaTune\Capabilities"; Flags: uninsdeletevalue; Check: HklmStringValueNeedsWrite('Software\RegisteredApplications', 'MicaTune', 'Software\MicaTune\Capabilities')

[Icons]
; Start Menu shortcut.
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"

; Optional desktop shortcut.
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
; Launch the application as the original user after installation.
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; WorkingDir: "{app}"; Flags: postinstall nowait skipifsilent runasoriginaluser

; Offer to open Windows Default Apps settings without changing the user's choice.
Filename: "{win}\explorer.exe"; Parameters: "ms-settings:defaultapps"; Description: "{cm:OpenDefaultApps}"; Flags: postinstall nowait skipifsilent runasoriginaluser

[Code]
var
  LicenseAgreementCheckBox: TNewCheckBox;
  LicenseAgreementLink: TNewLinkLabel;

function HklmStringValueNeedsWrite(
  const SubKeyName, ValueName, ExpectedValue: String): Boolean;
var
  CurrentValue: String;
begin
  Result :=
    not RegQueryStringValue(
      HKLM, SubKeyName, ValueName, CurrentValue) or
    (CurrentValue <> ExpectedValue);
end;

function HklmIconPathValueNeedsWrite(
  const SubKeyName, ValueName: String): Boolean;
begin
  Result := HklmStringValueNeedsWrite(
    SubKeyName,
    ValueName,
    '"' + ExpandConstant('{app}\{#MyAppExeName}') + '",0');
end;

function HklmOpenCommandValueNeedsWrite(
  const SubKeyName: String): Boolean;
begin
  Result := HklmStringValueNeedsWrite(
    SubKeyName,
    '',
    '"' + ExpandConstant('{app}\{#MyAppExeName}') + '" "%1"');
end;

procedure ShowLicenseAgreement;
var
  Form: TSetupForm;
  LicenseMemo: TNewMemo;
  CloseButton: TNewButton;
  ButtonWidth: Integer;
begin
  Form := CreateCustomForm(720, 560, False, False);
  try
    Form.Caption := ExpandConstant('{cm:LicenseDialogCaption}');

    LicenseMemo := TNewMemo.Create(Form);
    LicenseMemo.Parent := Form;
    LicenseMemo.Left := ScaleX(12);
    LicenseMemo.Top := ScaleY(12);
    LicenseMemo.Width := Form.ClientWidth - ScaleX(24);
    LicenseMemo.Height := Form.ClientHeight - ScaleY(56);
    LicenseMemo.ReadOnly := True;
    LicenseMemo.WordWrap := True;
    LicenseMemo.ScrollBars := ssVertical;
    LicenseMemo.Lines.Text := WizardForm.LicenseMemo.Lines.Text;

    CloseButton := TNewButton.Create(Form);
    CloseButton.Parent := Form;
    CloseButton.Caption := ExpandConstant('{cm:LicenseDialogClose}');
    CloseButton.ModalResult := mrOk;
    CloseButton.Default := True;
    CloseButton.Cancel := True;
    CloseButton.Height := ScaleY(23);
    CloseButton.Top := Form.ClientHeight - ScaleY(35);
    ButtonWidth := Form.CalculateButtonWidth([CloseButton.Caption]);
    CloseButton.Width := ButtonWidth;
    CloseButton.Left := Form.ClientWidth - ButtonWidth - ScaleX(12);

    Form.ActiveControl := LicenseMemo;
    Form.FlipAndCenterIfNeeded(True, WizardForm, False);
    Form.ShowModal;
  finally
    Form.Free;
  end;
end;

procedure LicenseAgreementLinkOnLinkClick(
  Sender: TObject;
  const Link: String;
  LinkType: TSysLinkType);
begin
  ShowLicenseAgreement;
end;

procedure InitializeWizard;
begin
  LicenseAgreementCheckBox := TNewCheckBox.Create(WizardForm.SelectDirPage);
  LicenseAgreementCheckBox.Parent := WizardForm.SelectDirPage;
  LicenseAgreementCheckBox.Left := WizardForm.DirEdit.Left;
  LicenseAgreementCheckBox.Top :=
    WizardForm.DirEdit.Top + WizardForm.DirEdit.Height + ScaleY(18);
  LicenseAgreementCheckBox.Height := ScaleY(18);
  LicenseAgreementCheckBox.Caption := ExpandConstant('{cm:AcceptLicensePrefix}');
  LicenseAgreementCheckBox.Checked := False;
  if ActiveLanguage = 'chinesesimp' then
    LicenseAgreementCheckBox.Width := ScaleX(68)
  else
    LicenseAgreementCheckBox.Width := ScaleX(108);

  LicenseAgreementLink := TNewLinkLabel.Create(WizardForm.SelectDirPage);
  LicenseAgreementLink.Parent := WizardForm.SelectDirPage;
  LicenseAgreementLink.Caption :=
    '<a id="license">' +
    ExpandConstant('{cm:WindowsAppSdkLicenseLink}') +
    '</a>';
  LicenseAgreementLink.Left :=
    LicenseAgreementCheckBox.Left + LicenseAgreementCheckBox.Width + ScaleX(2);
  LicenseAgreementLink.Top := LicenseAgreementCheckBox.Top;
  LicenseAgreementLink.UseVisualStyle := True;
  LicenseAgreementLink.OnLinkClick := @LicenseAgreementLinkOnLinkClick;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := PageID = wpLicense;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = wpSelectDir) and not LicenseAgreementCheckBox.Checked then
  begin
    SuppressibleMsgBox(
      ExpandConstant('{cm:LicenseAgreementRequired}'),
      mbInformation,
      MB_OK,
      IDOK);
    WizardForm.ActiveControl := LicenseAgreementCheckBox;
    Result := False;
  end;
end;
