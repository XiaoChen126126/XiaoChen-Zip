# XiaoChen Zip

一个用纯 Win32 API 手写的多格式压缩工具，深色扁平界面，不依赖任何第三方库。

面向日常办公场景做的（课件、试卷、作业打包），双击就开，拖进去就能压。

v1.4 起支持四种界面语言：简体中文 / 繁體中文 / English / 日本語，安装时选，装完也能在设置里换。

![主界面](docs/main.png)

![格式选择](docs/format-menu.png)

## 下载

不想自己编译的话，直接去 [Releases](https://github.com/XiaoChen126126/XiaoChen-Zip/releases/latest) 下载。
同一份代码打了两套，功能完全一样，区别只在于有没有数字签名：

| 文件 | 说明 |
| --- | --- |
| `XiaoChen-Zip-v1.4-Setup-signed.exe` | 安装包，已签名 |
| `XiaoChen-Zip-standalone-signed.exe` | 免安装单文件版，已签名 |
| `XiaoChen-Zip-v1.4-Setup.exe` | 安装包，未签名 |
| `XiaoChen-Zip-standalone.exe` | 免安装单文件版，未签名 |
| `XiaoChen-Zip-v1.4-Install-Helper-signed.exe` | 一键安装助手，已签名（自动找本地安装包，没有就从镜像下载再装） |
| `XiaoChen-Zip-v1.4-Install-Helper.bat` | 安装助手的 bat 原文（bat 不能签名，见下） |
| `XiaoChen-Zip-UserGuide.txt` | 中文使用说明 |
| `XiaoChen-Zip-CodeSigning.cer` | 签名用的自签证书（可选装进信任列表） |

装到 `C:\Program Files\XiaoChen Zip`，带开始菜单快捷方式。

安装助手是给「Release 网页打不开、只想双击就跑」的场景用的：`.bat` 是纯文本脚本，Windows 的代码签名只支持 exe/dll 这类程序文件，
直接给 bat 签名会报 `0x80070032`，所以同一份脚本另做了一个把脚本原样嵌进去的小 exe 并签名，双击即可。
两个文件里的脚本内容逐字节相同，用 `-signed.exe` 的好处是能用签名确认脚本没被人改过。

## 界面语言

安装界面第一页可以选 简体中文 / 繁體中文 / English / 日本語，安装向导本身和装好后的程序都跟着这个选择走。
装完想换：主窗口右上角「设置」→「语言」那一行点另一种，界面立刻切换，点「保存」下次打开还是它。

语言选择存在两处，程序按「`settings.ini` → 注册表 `HKCU\Software\XiaoChen Zip` 的 `Lang` → 系统语言」的顺序取第一个有值的，
所以旧版本升级上来、或者 ini 被删掉，都不会丢掉语言设置。

![英文界面](docs/lang-en.png)

![设置里的语言选择](docs/lang-settings.png)

![日文界面](docs/lang-ja.png)


## 功能

**压缩：7 种格式**

| 格式 | 扩展名 | 特点 |
| --- | --- | --- |
| ZIP | `.zip` | 通用格式，Windows / 手机 / 各类解压软件直接打开 |
| 7Z | `.7z` | 压缩率最高，同内容体积最小 |
| TAR | `.tar` | 只打包不压缩，Linux / macOS 通用 |
| TAR.GZ | `.tar.gz` | Linux 上最常见，压缩率与速度均衡 |
| TAR.BZ2 | `.tar.bz2` | 比 GZ 更小一点，压缩稍慢 |
| TAR.XZ | `.tar.xz` | 体积最小，压缩最慢 |
| TAR.ZST | `.tar.zst` | 又快又小，适合大文件 |

压缩强度分「存储 / 标准 / 最大」三档，ZIP、7Z、TAR 系全部支持。

**解压与查看：自动识别格式**

zip、7z、rar、tar、tar.gz、tar.bz2、tar.xz、tar.zst、tgz、tbz2、txz、tzst、gz、bz2、xz、zst、iso、cab，以及 **exe 自解压包**，都不用手动指格式。

**修复：抢救损坏的压缩包**

- 把坏包里还能读出来的条目流式解出，重新打包成 `<原名> 修复.zip`
- 原文件不做任何修改，也不会删除
- exe 自解压包同样适用
- 加密包无法抢救（内容是密文）

实测：一个 5 文件的 zip 截断到 30% 救回 2 个、60% 救回 4 个、90% 全部救回。

**设置**

压缩强度、压缩包保存位置（同目录 / 指定目录）、完成后自动打开结果、默认压缩格式、界面语言。
配置落在 `%APPDATA%\XiaoChen Zip\settings.ini`，不上传、不联网。

**命令行**

```text
XiaoChen Zip.exe  <文件或文件夹>              直接压缩（用上次选的格式）
XiaoChen Zip.exe  -f 7z <文件或文件夹>        指定格式压缩
XiaoChen Zip.exe  -x  <压缩包> [目标目录]     解压
XiaoChen Zip.exe  -l  <压缩包>                查看内容
XiaoChen Zip.exe  -r  <压缩包>                修复损坏的压缩包
XiaoChen Zip.exe  -h                          帮助
```

格式名：`zip` `7z` `tar` `tgz` `tbz2` `txz` `tzst`

## 技术实现

- **界面**：纯 Win32（`CreateWindowEx` + 自绘），GDI 圆角绘制，`Microsoft YaHei UI`，全部坐标按 DPI 缩放（`MulDiv(v, dpi, 96)`），深色标题栏走 `DwmSetWindowAttribute`
- **压缩/解压底层**：调用 Windows 自带的 `bsdtar`（`C:\Windows\System32\tar.exe`，libarchive 3.8.9），进程隐藏启动、管道回读输出，不额外引第三方库
- **文件名编码**：创建 ZIP 时加 `--options zip:hdrcharset=UTF-8`，中文名在 Windows / 手机 / 其他工具里都不乱码；读取 `tar.exe` 输出时先按 UTF-8 严格解析，失败再回退本地代码页（GBK）
- **ZIP 目录解析**：自实现（EOCD 反向搜索 + 中央目录遍历），用于统计每项原始大小、压缩后大小和整体压缩率
- **设置持久化**：`GetPrivateProfile*` / `WritePrivateProfileString*`
- **多语言**：不做资源文件或 DLL 拆分，直接把简体中文原句当 key，查一张四列的对照表（简 / 繁 / EN / JA），查不到就回落到中文；
  带变量的句子走 `FmtS()` 逐个替换 `%s`，所以排版宽度不用重算。约 140 条文案，全部在本进程内切换，不重启窗口

## 目录结构

```text
XiaoChen Zip/
├─ XiaoChen Zip.slnx               # VS 2026 解决方案
├─ XiaoChen Zip/
│  ├─ XiaoChen Zip.cpp             # 全部源码（约 2400 行）
│  ├─ XiaoChen Zip.vcxproj
│  ├─ XiaoChen Zip.rc              # 图标资源
│  ├─ app.ico                      # 多尺寸图标
│  └─ icon-source.png              # 图标原图
├─ 安装包/
│  ├─ XiaoChen Zip 安装包.iss      # Inno Setup 脚本
│  └─ 使用说明.txt                 # 面向用户的说明书
└─ docs/                           # README 用的界面截图
```

## 构建

环境：Visual Studio 2026（C++ 桌面开发工作负载）、Windows SDK 10.0.26100、C++20、x64。

命令行构建：

```powershell
& "MSBuild.exe" "XiaoChen Zip\XiaoChen Zip.vcxproj" /p:Configuration=Release /p:Platform=x64
```

产物：`XiaoChen Zip\x64\Release\XiaoChen Zip.exe`

也可以直接用 Visual Studio 打开 `XiaoChen Zip.slnx`，选 Release / x64 生成。

## 打安装包

需要 [Inno Setup 6](https://jrsoftware.org/isinfo.php)，并把 `ChineseSimplified.isl`、`ChineseTraditional.isl` 放进 Inno 的 `Languages` 目录（`Japanese.isl` 自带，英文用自带的 `Default.isl`）。

```powershell
& "ISCC.exe" "安装包\XiaoChen Zip 安装包.iss"
```

安装包会读取 `x64\Release\XiaoChen Zip.exe`，所以先编译再打包。

## 数字签名

`Release` 里的安装包、单文件版都带 Authenticode 签名，签名者 `CN=XiaoChen Zip`，SHA256 + DigiCert 时间戳。

这是**自签名证书**：签名本身可以验证文件没被改动，但 Windows 默认不信任自签根，所以属性里会写「无法验证发布者」。
想在本机看到「已验证发布者 XiaoChen Zip」，把 `XiaoChen-Zip-CodeSigning.cer` 装进「受信任的根证书颁发机构」即可（只需一次）。
要彻底消除提示，需要购买商业 OV / EV 代码签名证书。

## 兼容性

Windows 10 1803 及以上（依赖系统自带的 `tar.exe`）。已测：Windows 11 专业版 + VS 2026 18.12.1。

## 说明

这是给学校老师日常办公用的小工具，代码可以自由参考。如果要在自己机器上改，直接用 VS 打开工程即可。
