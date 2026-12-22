# XiaoChen Zip 一键构建（v2.3 起：安装包交给 Inno Setup）
#
# 顺序很重要：先编卸载器和程序本体 → 都签好名 → 再让 Inno 把签名后的本体打包
# → 最后签安装包。反过来的话，装进去的就是没签名的旧 exe。
#
# 用法（在项目根目录）：
#   .\build.ps1                 # 全部：卸载器 + 本体 + 安装包
#   .\build.ps1 -SkipUninst     # 卸载器没改，跳过
#   .\build.ps1 -NoOut          # 只编，不往交付目录拷

param(
    [string]$MsBuild  = "F:\Visual Studio 应用\MSBuild\Current\Bin\amd64\MSBuild.exe",
    [string]$Signtool = "C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\signtool.exe",
    [string]$Iscc     = "C:\Users\xiaoc\AppData\Local\Programs\Inno Setup 6\ISCC.exe",
    [string]$CertSha1 = "29CA53BEE00D0F6F49ABAAACF30D64752BF153E9",
    [string]$OutDir   = "C:\Users\xiaoc\DoubaoWork\chats\2026-12-09\new-chat",
    [string]$Version  = "2.3",
    [switch]$SkipUninst,
    [switch]$NoOut
)

$ErrorActionPreference = "Stop"
$root  = $PSScriptRoot
$proj  = Join-Path $root "XiaoChen Zip\XiaoChen Zip.vcxproj"
$exe   = Join-Path $root "XiaoChen Zip\x64\Release\XiaoChen Zip.exe"
$unexe = Join-Path $root "Uninst\x64\Release\uninst.exe"
$flag  = Join-Path $root "XiaoChen Zip\setup.build"
$iss   = Join-Path $root "安装包\XiaoChen Zip 安装包.iss"
$setup = Join-Path $root "安装包\XiaoChen Zip v$Version 安装包.exe"

function Build($projPath) {
    & $MsBuild $projPath /t:Rebuild /p:Configuration=Release /p:Platform=x64 /v:m /nologo
    if ($LASTEXITCODE -ne 0) { throw "编译失败：$projPath" }
}

function Sign($file) {
    & $Signtool sign /sha1 $CertSha1 /fd sha256 /tr http://timestamp.digicert.com /td sha256 $file | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "签名失败：$file" }
}

# 0) 老的自研安装器开关不能留，留着会编出安装器版
if (Test-Path $flag) { Remove-Item $flag -Force }

# 1) 卸载器（体积小，改了才需要重编）
if (-not $SkipUninst) {
    Build (Join-Path $root "Uninst\Uninst.vcxproj")
    Sign $unexe
}

# 2) 程序本体（拉链压缩包图标）
Build $proj
Sign $exe

# 3) Inno Setup 打安装包（箱套箱图标，内含上面那份已签名本体 + uninst.exe）
& $Iscc $iss | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Inno Setup 打包失败" }
Sign $setup

# 4) 拷到交付目录
if (-not $NoOut) {
    Copy-Item $setup (Join-Path $OutDir "XiaoChen Zip v$Version 安装包.exe") -Force
    Copy-Item $exe   (Join-Path $OutDir "XiaoChen Zip v$Version 绿色版.exe") -Force
}

Write-Host ""
Write-Host ("安装包 {0:N0} 字节  {1}" -f (Get-Item $setup).Length, (Get-FileHash $setup -Algorithm SHA256).Hash.ToLower())
Write-Host ("绿色版 {0:N0} 字节  {1}" -f (Get-Item $exe).Length, (Get-FileHash $exe -Algorithm SHA256).Hash.ToLower())
