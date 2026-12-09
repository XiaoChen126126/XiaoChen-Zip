; XiaoChen Zip 安装包脚本（Inno Setup 6）
; 编译：ISCC.exe "XiaoChen Zip 安装包.iss"
; v1.4：安装界面可选 简体中文 / 繁體中文 / English / 日本語，
;       所选语言会写进 HKCU\Software\XiaoChen Zip 的 Lang 和 settings.ini 的 general/lang

#define AppName "XiaoChen Zip"
#define AppVersion "1.4"
#define AppPublisher "XiaoChen"
#define AppExeName "XiaoChen Zip.exe"

[Setup]
AppId={{DC745778-082C-4E80-9E52-91E668519490}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
VersionInfoVersion=1.4.0.0
VersionInfoDescription={#AppName} 安装程序
VersionInfoProductName={#AppName}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
DisableWelcomePage=no
UninstallDisplayIcon={app}\{#AppExeName}
UninstallDisplayName={#AppName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ShowLanguageDialog=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=..\XiaoChen Zip\app.ico
OutputDir={#SourcePath}
OutputBaseFilename=XiaoChen Zip v{#AppVersion} 安装包
SetupLogging=yes

[Languages]
Name: "chinesesimplified"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "chinesetrad"; MessagesFile: "compiler:Languages\ChineseTraditional.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"

[CustomMessages]
; ---- 简体中文
chinesesimplified.TaskGroup=附加任务：
chinesesimplified.DesktopIcon=创建桌面快捷方式(&D)
chinesesimplified.UserGuide=使用说明
chinesesimplified.Uninstall=卸载 {#AppName}
chinesesimplified.LaunchApp=立即启动 {#AppName}
; ---- 繁體中文
chinesetrad.TaskGroup=附加工作：
chinesetrad.DesktopIcon=建立桌面捷徑(&D)
chinesetrad.UserGuide=使用說明
chinesetrad.Uninstall=解除安裝 {#AppName}
chinesetrad.LaunchApp=立即啟動 {#AppName}
; ---- English
english.TaskGroup=Additional tasks:
english.DesktopIcon=Create a desktop shortcut
english.UserGuide=User guide
english.Uninstall=Uninstall {#AppName}
english.LaunchApp=Launch {#AppName} now
; ---- 日本語
japanese.TaskGroup=追加タスク:
japanese.DesktopIcon=デスクトップにショートカットを作成(&D)
japanese.UserGuide=使い方
japanese.Uninstall={#AppName} をアンインストール
japanese.LaunchApp={#AppName} を今すぐ起動

[Tasks]
Name: "desktopicon"; Description: "{cm:DesktopIcon}"; GroupDescription: "{cm:TaskGroup}"; Flags: unchecked

[Files]
Source: "..\XiaoChen Zip\x64\Release\XiaoChen Zip.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "使用说明.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExeName}"
Name: "{group}\{cm:UserGuide}"; Filename: "{app}\使用说明.txt"
Name: "{group}\{cm:Uninstall}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Tasks: desktopicon

[Registry]
; 安装时选的界面语言留给程序首次启动用（程序读不到 ini 时会读这里）
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "zhcn"; Flags: uninsdeletekey; Languages: chinesesimplified
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "zhtw"; Flags: uninsdeletekey; Languages: chinesetrad
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "en";   Flags: uninsdeletekey; Languages: english
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "ja";   Flags: uninsdeletekey; Languages: japanese

[INI]
; 老用户机器上已经有 settings.ini，这里把语言键直接改掉，避免它盖过安装时选的语言
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "0"; Languages: chinesesimplified
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "1"; Languages: chinesetrad
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "2"; Languages: english
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "3"; Languages: japanese

[Run]
Filename: "{app}\{#AppExeName}"; Description: "{cm:LaunchApp}"; Flags: nowait postinstall skipifsilent
