# XiaoChen Zip

一个用纯 Win32 API 手写的多格式压缩工具，深色扁平界面，不依赖任何第三方库。

面向日常办公场景做的（课件、试卷、作业打包），双击就开，拖进去就能压。

![主界面](docs/main.png)

![格式选择](docs/format-menu.png)

## 下载

不想自己编译的话，直接去 [Releases](https://github.com/XiaoChen126126/XiaoChen-Zip/releases/latest) 下载：

- `XiaoChen-Zip-v1.3-Setup.exe` —— 安装包，装到 `C:\Program Files\XiaoChen Zip`，带开始菜单快捷方式
- `XiaoChen-Zip-standalone.exe` —— 免安装单文件版，双击就能用
- `XiaoChen-Zip-UserGuide.txt` —— 中文使用说明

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

压缩强度、压缩包保存位置（同目录 / 指定目录）、完成后自动打开结果、默认压缩格式。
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

## 目录结构

```text
XiaoChen Zip/
├─ XiaoChen Zip.slnx               # VS 2026 解决方案
├─ XiaoChen Zip/
│  ├─ XiaoChen Zip.cpp             # 全部源码（约 1900 行）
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

需要 [Inno Setup 6](https://jrsoftware.org/isinfo.php)，并放入简体中文语言包 `ChineseSimplified.isl`。

```powershell
& "ISCC.exe" "安装包\XiaoChen Zip 安装包.iss"
```

安装包会读取 `x64\Release\XiaoChen Zip.exe`，所以先编译再打包。

## 兼容性

Windows 10 1803 及以上（依赖系统自带的 `tar.exe`）。已测：Windows 11 专业版 + VS 2026 18.12.1。

## 说明

这是给学校老师日常办公用的小工具，代码可以自由参考。如果要在自己机器上改，直接用 VS 打开工程即可。
