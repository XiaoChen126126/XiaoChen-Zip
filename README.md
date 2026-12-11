# XiaoChen Zip

一个用纯 Win32 API 手写的多格式压缩工具，深色扁平界面，不依赖任何第三方库。

面向日常办公场景做的（课件、试卷、作业打包），双击就开，拖进去就能压。

v1.5 加了四样东西：包内文件预览、右键「打开方式」的文件关联、用微软引擎扫毒、压缩包密码；
可写格式扩到 10 种，能读 30 多种；界面语言扩到 15 种，安装界面可选 13 种。

v1.6 把预览窗整块重做了一遍：左边点任意条目就先解出来、立刻用微软引擎扫一遍，
扫出威胁还坚持要打开会连问两次；列表和正文改成全部自绘（不再用系统的列表框和编辑框），
打开窗口、切换条目、滚轮和拖动滚动条都不会再闪。

v1.7 加了三件事：压缩强度多出「快」档并设为默认、可写格式从 10 种扩到 18 种、
「压缩为 EXE」直接生成双击就自己解压的自解压程序；压缩完成的日志里现在会写平均速度。

![主界面](docs/main.png)

![格式选择（v1.7 共 18 种可写格式）](docs/format-menu-v17.png)

## 下载

不想自己编译的话，直接去 [Releases](https://github.com/XiaoChen126126/XiaoChen-Zip/releases/latest) 下载。
同一份代码打了两套，功能完全一样，区别只在于有没有数字签名：

| 文件 | 说明 |
| --- | --- |
| `XiaoChen-Zip-v1.7-Setup-signed.exe` | 安装包，已签名 |
| `XiaoChen-Zip-standalone-signed.exe` | 免安装单文件版，已签名 |
| `XiaoChen-Zip-v1.7-Setup.exe` | 安装包，未签名 |
| `XiaoChen-Zip-standalone.exe` | 免安装单文件版，未签名 |
| `XiaoChen-Zip-UserGuide.txt` | 中文使用说明 |
| `XiaoChen-Zip-CodeSigning.cer` | 签名用的自签证书（可选装进信任列表） |

装到 `C:\Program Files\XiaoChen Zip`，带开始菜单快捷方式。

## 界面语言

安装界面第一页可以选 13 种：简体中文 / 繁體中文 / English / 日本語 / 한국어 / Français / Deutsch /
Español / Português / Русский / Italiano / العربية / Türkçe，安装向导本身和装好后的程序都跟着这个选择走。

装完想换：主窗口右上角「设置」→「语言」那一块 4×4 的按钮网格，一共 15 种（比安装程序多越南语、印尼语），
点一下立刻切换，点「保存」下次打开还是它。

语言选择存在两处，程序按「`settings.ini` → 注册表 `HKCU\Software\XiaoChen Zip` 的 `Lang` → 系统语言」的顺序取第一个有值的，
所以旧版本升级上来、或者 ini 被删掉，都不会丢掉语言设置。

![设置里的语言选择](docs/settings.png)

![韩文界面](docs/lang-ko.png)

## 功能

**压缩：18 种格式**

| 格式 | 扩展名 | 特点 |
| --- | --- | --- |
| ZIP | `.zip` | 通用格式，Windows / 手机 / 各类解压软件直接打开 |
| 7Z | `.7z` | 压缩率最高，同内容体积最小（lzma2） |
| 7Z 快 | `.7z` | 同一套 7Z 容器改用 deflate，实测快约 4 倍，体积略大 |
| TAR | `.tar` | 只打包不压缩，Linux / macOS 通用 |
| TAR.GZ | `.tar.gz` / `.tgz` | Linux 上最常见，压缩率与速度均衡 |
| TAR.BZ2 | `.tar.bz2` / `.tbz2` | 比 GZ 更小一点，压缩稍慢 |
| TAR.XZ | `.tar.xz` / `.txz` | 体积最小，压缩最慢 |
| TAR.ZST | `.tar.zst` / `.tzst` | 又快又小，适合大文件 |
| TAR.LZMA | `.tar.lzma` / `.tlzma` | lzma 压缩的 tar |
| TAR.Z | `.tar.Z` / `.taz` | 老 Unix compress 格式 |
| CPIO | `.cpio` | Unix 归档格式 |
| CPIO.GZ | `.cpio.gz` | cpio 再 gzip，嵌入式 / initramfs 常用 |
| JAR | `.jar` | Java 程序包，内层是 ZIP |
| CBZ | `.cbz` | 漫画电子书包，内层是 ZIP |
| ISO | `.iso` | 光盘镜像，Windows 双击就能挂载 |
| XAR | `.xar` | macOS 打包格式，带目录校验 |
| WARC | `.warc` | 网页存档格式，爬虫 / 档案馆用 |
| EXE | `.exe` | 自解压程序，双击就自己解压（见下） |

压缩强度分「存储 / 快 / 标准 / 最大」四档（v1.7 多出「快」，默认就是它）：
「存储」不压缩、最快；「快」用低压缩级；「标准」是速度与体积的平衡；「最大」压得最狠、最慢。
ZIP、7Z 全支持，TAR 系只认压缩级（它们本身必然压缩）。

速度这件事说清楚：ZIP 的 deflate 是单线程的，程序里没法再并行 **（Windows 自带的 `tar.exe` 只有单线程实现）**。
实测这台机器上：

| 内容 | 强度 | 110 MB 耗时 |
| --- | --- | --- |
| 照片 / 视频这类已经压过的数据 | 存储 | 约 1.3 秒 |
| 同上 | 标准 | 约 14 秒 |
| 纯文本、Office 文档 | 快 | 比「标准」快 1.5～2 倍，体积大一点点 |

所以打包相片、视频、已经压过的 PDF 时，选「存储」能快十倍以上；打包文档、源码才值得用「标准 / 最大」。

**解压与查看：自动识别格式**

zip、7z、rar、tar、tar.gz、tar.bz2、tar.xz、tar.zst、tar.lzma、tar.Z、cpio、cpio.gz、cpio.bz2、
gz、bz2、xz、zst、lzma、lz、lz4、z、cab、iso、deb、rpm、ar、a、lib、xar、lzh、lha、apk、jar、epub，
以及 **exe 自解压包**，都不用手动指格式（按内容判断，不看扩展名）。

**文件预览**

点「文件预览」另开一个窗口：左边是包内条目列表，右边是内容 —— 文本直接显示文字，
图片（png/jpg/jpeg/gif/bmp/ico/tif/tiff/webp）等比缩放显示，二进制文件显示前 4 KB 的十六进制。
非图片单文件超过 24 MB 不预览，免得卡；底部可以「用系统程序打开」。临时文件放在 `%TEMP%`，关窗即清。

v1.6 起，点中列表里任一条目就先把它解出来、立刻交给微软引擎（`MpCmdRun.exe`）扫一遍，
结果显示在底部：绿色「未发现威胁」、红色「发现威胁」、灰色「微软引擎不可用」（Defender 没开时就是灰的）。
扫出威胁还点「用系统程序打开」，会连问两次，第二次也点「是」才真的启动外部程序，点「否」什么都不发生。

窗口里的列表和正文不再用系统的列表框／编辑框，改成全部自绘、画进一张内存位图再整体贴上，
所以打开窗口、切换条目、滚轮和拖动滚动条都没有擦背景那一下的闪烁。

![预览与扫描结果](docs/preview-scan.png)

图片条目按比例缩放，底部同样带扫描结论：

![图片预览](docs/preview-image.png)

扫到威胁时的两道确认：

![第一次确认](docs/threat-confirm-1.png)

![第二次确认](docs/threat-confirm-2.png)

**压缩成 exe（自解压程序，v1.7 新增）**

选好文件以后，点「压缩为 XXX」右边的小三角，把格式换成 EXE，再点蓝色按钮就行：

![格式选成 EXE，点蓝色按钮开始](docs/sfx-entry.png)

生成的 exe 就是**本程序自己**再追加了一大段数据，末尾留 32 字节尾标记（魔数 + 内层 zip 的偏移和长度）。
双击它时，程序先读自己末尾，发现有标记就把内层 zip 落到 `%TEMP%`，然后走正常解压流程，
解到「exe 所在文件夹 / 与 exe 同名的文件夹」，窗口标题也会变成「XiaoChen Zip · 自解压」。

- 对方电脑上不用装本软件，双击就能拿到文件；
- 内层用的是快档 ZIP，生成过程本身也快（37 MB 目录约 1 秒）；
- 改名就改名：exe 叫什么，解出来的文件夹就叫什么；
- 追加数据会让原来的数字签名失效，Windows 可能提示「未知发布者」，点「仍要运行」即可 ——
  所有自解压工具都躲不开这一点，所以 v1.7 的自解压 exe 一律不签名，也就不会有「签名损坏」的红字。

**压缩包密码**

设置里有一行「压缩密码」：留空就是不加密；填了就用 ZIP（AES-256）封装。

为什么统一成 ZIP：7Z / TAR 这些容器本身没有加密能力，硬塞密码只能在外面套壳，兼容性差。
ZIP 的 AES-256 是 WinZip 标准（AE-2），7-Zip、WinRAR、macOS 归档工具、Linux `bsdtar` 都能直接解开。
所以选了别的格式又填了密码时，程序会把输出改成 `.zip` 并在日志里写明，不会偷偷换格式。

密码只在本次使用，不写进设置文件。解压遇到加密包会弹密码框，回车确定、ESC 取消，密码错了可以重来。

**病毒扫描（微软引擎）**

点「病毒扫描」调用本机 Windows Defender 的 `MpCmdRun.exe`，不额外下载病毒库、不占体积。
引擎是否可用先看服务状态：装了第三方杀软（火绒/卡巴/360 等）时 Defender 通常被系统停掉，
程序会直说「本机 Windows Defender 没在运行，微软引擎调不动」，而不是假装扫完了。

**文件关联（打开方式）**

设置最下面的「文件关联」开关，把 30 多种压缩格式登记到当前用户的「打开方式」（只写 HKCU，不需要管理员）：

- 右键压缩包 →「打开方式」→「用 XiaoChen Zip 打开」
- 右键压缩包 →「解压到当前文件夹」（一键解压，静默执行）
- 不会抢系统默认程序；要不要设成默认由你在系统里点

命令行等价：`-assoc` / `-unassoc`。

**修复：抢救损坏的压缩包**

- 把坏包里还能读出来的条目流式解出，重新打包成 `<原名> 修复.zip`
- 原文件不做任何修改，也不会删除
- exe 自解压包同样适用
- 加密包无法抢救（内容是密文）

实测：一个 5 文件的 zip 截断到 30% 救回 2 个、60% 救回 4 个、90% 全部救回。

**设置**

压缩强度、压缩包保存位置（同目录 / 指定目录）、完成后自动打开结果、默认压缩格式、压缩密码、界面语言、文件关联。
配置落在 `%APPDATA%\XiaoChen Zip\settings.ini`，不上传、不联网（密码不落盘）。

**命令行**

```text
XiaoChen Zip.exe  <文件或文件夹> [输出包]     直接压缩
XiaoChen Zip.exe  -f 7z <文件或文件夹>        指定格式压缩
XiaoChen Zip.exe  -x  <压缩包> [目标目录]     解压
XiaoChen Zip.exe  -p  <密码> -x <压缩包>      带密码解压
XiaoChen Zip.exe  -l  <压缩包>                查看内容
XiaoChen Zip.exe  -r  <压缩包>                修复损坏的压缩包
XiaoChen Zip.exe  -s  <文件或文件夹>          用 Defender 扫描
XiaoChen Zip.exe  -assoc | -unassoc           注册 / 取消文件关联
XiaoChen Zip.exe  -q                          安静模式
```

格式名：`zip` `7z` `tar` `tgz` `tbz2` `txz` `tzst` `tlzma` `taz` `cpio`

## 技术实现

- **界面**：纯 Win32（`CreateWindowEx` + 自绘），GDI 圆角绘制，`Microsoft YaHei UI`，全部坐标按 DPI 缩放（`MulDiv(v, dpi, 96)`），深色标题栏走 `DwmSetWindowAttribute`
- **压缩/解压底层**：调用 Windows 自带的 `bsdtar`（`C:\Windows\System32\tar.exe`，libarchive 3.8.9），进程隐藏启动、管道回读输出，不额外引第三方库
- **加密 ZIP 写入**：自己实现的 WinZip AES（AE-2）—— 每文件随机 16 字节 salt，PBKDF2-HMAC-SHA1（1000 轮）派生 AES-256 key / HMAC key / 校验值；
  主体用 **AES-256-CTR**（`BCrypt` 生成密钥流后异或，无填充），尾部附 10 字节 HMAC-SHA1 截断值。
  踩过的坑：最初按 CBC + PKCS7 写，7-Zip 报 CRC Failed、bsdtar 报 "data larger than declared"，改成 CTR 无填充后双向通过
- **文件名编码**：创建 ZIP 时加 `--options zip:hdrcharset=UTF-8`，中文名在 Windows / 手机 / 其他工具里都不乱码；读取 `tar.exe` 输出时先按 UTF-8 严格解析，失败再回退本地代码页（GBK）
- **ZIP 目录解析**：自实现（EOCD 反向搜索 + 中央目录遍历），用于统计每项原始大小、压缩后大小和整体压缩率
- **预览**：`tar -tf` 列表 + 单项 `tar -xf` 到 `%TEMP%`，图片走 GDI+ 等比缩放，文本按 BOM/UTF-8/本地代码页三级解码
- **多语言**：不做资源文件或 DLL 拆分。简体中文原句当 key，查四列对照表（简 / 繁 / EN / JA）；
  其余 11 种语言再走一张「英文原句 → 各语言」的扩展表，两级回落（本语言 → 英文 → 中文）。
  带变量的句子走 `FmtS()` 逐个替换 `%s`，所以排版宽度不用重算。全部在本进程内切换，不重启窗口
- **设置持久化**：`GetPrivateProfile*` / `WritePrivateProfileString*`

## 目录结构

```text
XiaoChen Zip/
├─ XiaoChen Zip.slnx               # VS 2026 解决方案
├─ XiaoChen Zip/
│  ├─ XiaoChen Zip.cpp             # 全部源码（约 4400 行）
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

注意：`XiaoChen Zip.cpp` 必须保持 **UTF-8 带 BOM**，否则 MSVC 会按本地代码页读，中文字面量全成乱码。

## 打安装包

需要 [Inno Setup 6](https://jrsoftware.org/isinfo.php)，并确认它的 `Languages` 目录里有
`ChineseSimplified.isl`、`ChineseTraditional.isl`（日/韩/法/德/西/葡/俄/意/阿/土都是自带的，英文用 `Default.isl`）。

```powershell
& "ISCC.exe" "安装包\XiaoChen Zip 安装包.iss"
```

安装包会读取 `x64\Release\XiaoChen Zip.exe`，所以先编译再打包。

## 数字签名

`Release` 里的安装包、单文件版、安装助手都带 Authenticode 签名，签名者 `CN=XiaoChen Zip`，SHA256 + DigiCert 时间戳。

这是**自签名证书**：签名本身可以验证文件没被改动，但 Windows 默认不信任自签根，所以属性里会写「无法验证发布者」。
想在本机看到「已验证发布者 XiaoChen Zip」，把 `XiaoChen-Zip-CodeSigning.cer` 装进「受信任的根证书颁发机构」即可（只需一次）。
要彻底消除提示，需要购买商业 OV / EV 代码签名证书。

## 兼容性

Windows 10 1803 及以上（依赖系统自带的 `tar.exe`）。已测：Windows 11 专业版 + VS 2026（MSBuild 18.12.3）。

## 说明

这是给学校老师日常办公用的小工具，代码可以自由参考。如果要在自己机器上改，直接用 VS 打开工程即可。
