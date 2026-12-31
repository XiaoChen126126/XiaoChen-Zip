; XiaoChen Zip 安装包脚本（Inno Setup 6）
; 编译：ISCC.exe "XiaoChen Zip 安装包.iss"
; v1.7：压缩强度多了「快」档（默认），新增 8 种可写格式（7Z 快 / CPIO.GZ / JAR / CBZ / ISO / XAR / WARC / EXE），
;       「EXE」直接生成双击即解压的自解压程序，解压时显示平均速度；
;       安装界面可选 13 种语言（简体/繁體/英/日/韩/法/德/西/葡/俄/意/阿/土），
;       所选语言会写进 HKCU\Software\XiaoChen Zip 的 Lang 和 settings.ini 的 general/lang，
;       程序里还能在「设置」里切换全部 15 种界面语言（含越南语、印尼语）。

#define AppName "XiaoChen Zip"
#define AppVersion "3.0"
#define AppPublisher "xiaochenky.com"
#define AppExeName "XiaoChen Zip.exe"
; 卸载走程序自己的 -uninstall，不再生成 4 MB 的 unins000.exe
#define UninstKey "Software\Microsoft\Windows\CurrentVersion\Uninstall\{{DC745778-082C-4E80-9E52-91E668519490}_is1"

[Setup]
AppId={{DC745778-082C-4E80-9E52-91E668519490}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
VersionInfoVersion={#AppVersion}.0.0
VersionInfoDescription={#AppName} 安装程序
VersionInfoProductName={#AppName}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
DisableWelcomePage=no
Uninstallable=no
UninstallDisplayName={#AppName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ShowLanguageDialog=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=..\XiaoChen Zip\setup.ico
OutputDir={#SourcePath}
OutputBaseFilename=XiaoChen Zip v{#AppVersion} 安装包
SetupLogging=yes

[Languages]
Name: "chinesesimplified"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "chinesetrad";       MessagesFile: "compiler:Languages\ChineseTraditional.isl"
Name: "english";           MessagesFile: "compiler:Default.isl"
Name: "japanese";          MessagesFile: "compiler:Languages\Japanese.isl"
Name: "korean";            MessagesFile: "compiler:Languages\Korean.isl"
Name: "french";            MessagesFile: "compiler:Languages\French.isl"
Name: "german";            MessagesFile: "compiler:Languages\German.isl"
Name: "spanish";           MessagesFile: "compiler:Languages\Spanish.isl"
Name: "portuguese";        MessagesFile: "compiler:Languages\Portuguese.isl"
Name: "russian";           MessagesFile: "compiler:Languages\Russian.isl"
Name: "italian";           MessagesFile: "compiler:Languages\Italian.isl"
Name: "arabic";            MessagesFile: "compiler:Languages\Arabic.isl"
Name: "turkish";           MessagesFile: "compiler:Languages\Turkish.isl"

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
; ---- 한국어
korean.TaskGroup=추가 작업:
korean.DesktopIcon=바탕 화면 바로 가기 만들기(&D)
korean.UserGuide=사용 설명서
korean.Uninstall={#AppName} 제거
korean.LaunchApp={#AppName} 지금 실행
; ---- Français
french.TaskGroup=Tâches supplémentaires :
french.DesktopIcon=Créer un raccourci sur le Bureau
french.UserGuide=Guide d'utilisation
french.Uninstall=Désinstaller {#AppName}
french.LaunchApp=Lancer {#AppName} maintenant
; ---- Deutsch
german.TaskGroup=Zusätzliche Aufgaben:
german.DesktopIcon=Desktop-Verknüpfung erstellen(&D)
german.UserGuide=Bedienungsanleitung
german.Uninstall={#AppName} deinstallieren
german.LaunchApp={#AppName} jetzt starten
; ---- Español
spanish.TaskGroup=Tareas adicionales:
spanish.DesktopIcon=Crear un acceso directo en el escritorio
spanish.UserGuide=Guía de uso
spanish.Uninstall=Desinstalar {#AppName}
spanish.LaunchApp=Iniciar {#AppName} ahora
; ---- Português
portuguese.TaskGroup=Tarefas adicionais:
portuguese.DesktopIcon=Criar atalho na área de trabalho
portuguese.UserGuide=Guia de uso
portuguese.Uninstall=Desinstalar {#AppName}
portuguese.LaunchApp=Iniciar {#AppName} agora
; ---- Русский
russian.TaskGroup=Дополнительные задачи:
russian.DesktopIcon=Создать ярлык на рабочем столе(&D)
russian.UserGuide=Руководство пользователя
russian.Uninstall=Удалить {#AppName}
russian.LaunchApp=Запустить {#AppName}
; ---- Italiano
italian.TaskGroup=Attività aggiuntive:
italian.DesktopIcon=Crea un collegamento sul desktop
italian.UserGuide=Guida all'uso
italian.Uninstall=Disinstalla {#AppName}
italian.LaunchApp=Avvia {#AppName} ora
; ---- العربية
arabic.TaskGroup=مهام إضافية:
arabic.DesktopIcon=إنشاء اختصار على سطح المكتب
arabic.UserGuide=دليل الاستخدام
arabic.Uninstall=إزالة تثبيت {#AppName}
arabic.LaunchApp=تشغيل {#AppName} الآن
; ---- Türkçe
turkish.TaskGroup=Ek görevler:
turkish.DesktopIcon=Masaüstü kısayolu oluştur(&D)
turkish.UserGuide=Kullanım kılavuzu
turkish.Uninstall={#AppName} kaldır
turkish.LaunchApp={#AppName} şimdi başlat

[Tasks]
Name: "desktopicon"; Description: "{cm:DesktopIcon}"; GroupDescription: "{cm:TaskGroup}"; Flags: unchecked

[Files]
Source: "..\XiaoChen Zip\x64\Release\XiaoChen Zip.exe"; DestDir: "{app}"; Flags: ignoreversion
; 卸载程序是自研的小 exe（211 KB，带垃圾桶图标），Inno 自己的 unins000 有 4 MB 多，不用它
Source: "..\Uninst\x64\Release\uninst.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "使用说明.txt"; DestDir: "{app}"; Flags: ignoreversion
; 发布者证书：安装时装进系统的「受信任根」和「受信任发布者」，
; 这样属性页和 UAC 里显示的就是 xiaochenky.com，而不是「未知发布者」
Source: "..\XiaoChen Zip\xiaochenky.cer"; DestDir: "{app}"; Flags: ignoreversion

[InstallDelete]
; 老版本留下的 Inno 卸载程序，装新版本时清掉（4 MB 多，用不着了）
Type: files; Name: "{app}\unins000.exe"
Type: files; Name: "{app}\unins000.dat"
Type: files; Name: "{app}\unins000.msg"
Type: files; Name: "{app}\unins001.exe"

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExeName}"
Name: "{group}\{cm:UserGuide}"; Filename: "{app}\使用说明.txt"
Name: "{group}\{cm:Uninstall}"; Filename: "{app}\uninst.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Tasks: desktopicon

[Registry]
; 控制面板「应用和功能」里的卸载条目（指向程序自己，不再有 unins000.exe）
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: string; ValueName: "DisplayName";     ValueData: "{#AppName}";                    Flags: uninsdeletekey
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: string; ValueName: "DisplayVersion";  ValueData: "{#AppVersion}"
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: string; ValueName: "Publisher";       ValueData: "{#AppPublisher}"
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: string; ValueName: "DisplayIcon";     ValueData: "{app}\{#AppExeName},0"
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: string; ValueName: "InstallLocation"; ValueData: "{app}"
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: string; ValueName: "UninstallString"; ValueData: """{app}\uninst.exe"""
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: string; ValueName: "QuietUninstallString"; ValueData: """{app}\uninst.exe"" -quiet"
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: dword;  ValueName: "NoModify";       ValueData: "1"
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: dword;  ValueName: "NoRepair";       ValueData: "1"
Root: HKLM; Subkey: "{#UninstKey}"; ValueType: dword;  ValueName: "EstimatedSize";  ValueData: "700"

; 安装时选的界面语言留给程序首次启动用（程序读不到 ini 时会读这里）
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "zhcn"; Flags: uninsdeletekey; Languages: chinesesimplified
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "zhtw"; Flags: uninsdeletekey; Languages: chinesetrad
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "en";   Flags: uninsdeletekey; Languages: english
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "ja";   Flags: uninsdeletekey; Languages: japanese
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "ko";   Flags: uninsdeletekey; Languages: korean
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "fr";   Flags: uninsdeletekey; Languages: french
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "de";   Flags: uninsdeletekey; Languages: german
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "es";   Flags: uninsdeletekey; Languages: spanish
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "pt";   Flags: uninsdeletekey; Languages: portuguese
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "ru";   Flags: uninsdeletekey; Languages: russian
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "it";   Flags: uninsdeletekey; Languages: italian
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "ar";   Flags: uninsdeletekey; Languages: arabic
Root: HKCU; Subkey: "Software\XiaoChen Zip"; ValueType: string; ValueName: "Lang"; ValueData: "tr";   Flags: uninsdeletekey; Languages: turkish

[INI]
; 老用户机器上已经有 settings.ini，这里把语言键直接改掉，避免它盖过安装时选的语言
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "0";  Languages: chinesesimplified
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "1";  Languages: chinesetrad
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "2";  Languages: english
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "3";  Languages: japanese
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "4";  Languages: korean
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "5";  Languages: french
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "6";  Languages: german
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "7";  Languages: spanish
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "8";  Languages: portuguese
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "9";  Languages: russian
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "10"; Languages: italian
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "11"; Languages: arabic
Filename: "{userappdata}\XiaoChen Zip\settings.ini"; Section: "general"; Key: "lang"; String: "14"; Languages: turkish

[Run]
; 先让程序把「打开方式」注册成安装目录里的这个程序（不是安装包自己），否则双击压缩包会弹安装向导
Filename: "{app}\{#AppExeName}"; Parameters: "-assoc"; Flags: runhidden waituntilterminated
; 装发布者证书（安装过程本身已经是管理员，直接静默装，不额外弹窗）
Filename: "certutil.exe"; Parameters: "-addstore -f Root ""{app}\xiaochenky.cer"""; Flags: runhidden
Filename: "certutil.exe"; Parameters: "-addstore -f TrustedPublisher ""{app}\xiaochenky.cer"""; Flags: runhidden
Filename: "{app}\{#AppExeName}"; Description: "{cm:LaunchApp}"; Flags: nowait postinstall skipifsilent

[End of file.]
