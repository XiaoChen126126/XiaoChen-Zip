// XiaoChen Zip.cpp : XiaoChen Zip —— 轻量压缩工具（图形界面版）
//
// 双击打开图形窗口；带参数运行时仍可在命令行里使用。
//
// 功能：
//   1. 压缩：把一个文件或整个文件夹打包成 .zip
//   2. 解压：把 .zip 展开到指定目录
//   3. 查看：读取 zip 目录，列出每个文件的原始大小和压缩后大小
//
// 压缩/解压底层用 Windows 自带的 bsdtar（libarchive），不依赖任何第三方库。
// zip 目录解析、压缩率统计、界面绘制全部由本程序实现。

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <algorithm>
#include <functional>
#include <thread>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "dwmapi.lib")

namespace fs = std::filesystem;
using std::wstring;
using std::vector;
using u64 = unsigned long long;

// ---------------------------------------------------------------- 多语言
//
// 界面上的中文文案都以原文作为 key，运行时按当前语言查表换成对应文字。
// 查不到就原样返回中文，不至于出现空白按钮。

enum Lang { LANG_ZH_CN = 0, LANG_ZH_TW, LANG_EN, LANG_JA, LANG_COUNT };

struct TrRow
{
    const wchar_t* zh;   // 简体中文原句（key）
    const wchar_t* tw;   // 繁體中文
    const wchar_t* en;   // English
    const wchar_t* ja;   // 日本語
};

static const TrRow kTr[] =
{
    // ---- 主窗口
    { L"轻量压缩工具 · 拖进来就能压", L"輕量壓縮工具 · 拖進來就能壓", L"Lightweight archiver · just drop it in", L"軽量アーカイバ · ドロップして圧縮" },
    { L"设置", L"設定", L"Settings", L"設定" },
    { L"把文件或文件夹拖到这里", L"把檔案或資料夾拖到這裡", L"Drop files or folders here", L"ここにファイルやフォルダをドロップ" },
    { L"zip / 7z / rar / tar / gz / xz / exe 自解压包都能拖进来", L"zip / 7z / rar / tar / gz / xz / exe 自解壓包都能拖進來", L"zip / 7z / rar / tar / gz / xz / self-extracting exe all work", L"zip / 7z / rar / tar / gz / xz / 自己解凍 exe も対応" },
    { L"已选择文件夹：", L"已選擇資料夾：", L"Folder selected: ", L"選択中のフォルダ: " },
    { L"已选择文件：", L"已選擇檔案：", L"File selected: ", L"選択中のファイル: " },
    { L"＋ 选择文件", L"＋ 選擇檔案", L"＋ Choose file", L"＋ ファイルを選択" },
    { L"＋ 选择文件夹", L"＋ 選擇資料夾", L"＋ Choose folder", L"＋ フォルダを選択" },
    { L"压缩为 ", L"壓縮為 ", L"Compress to ", L"圧縮: " },
    { L"解压到文件夹", L"解壓到資料夾", L"Extract", L"展開" },
    { L"查看内容", L"檢視內容", L"Contents", L"内容を見る" },
    { L"修复压缩包", L"修復壓縮包", L"Repair", L"修復" },
    { L"打开位置", L"開啟位置", L"Open folder", L"場所を開く" },
    { L"把文件或文件夹拖到窗口里，或点下面的按钮开始", L"把檔案或資料夾拖到視窗裡，或點下面的按鈕開始", L"Drop a file or folder into the window, or use a button below", L"ファイルやフォルダをドロップするか、下のボタンから始めてください" },
    { L"已选择：", L"已選擇：", L"Selected: ", L"選択: " },
    { L"请先选择或拖入一个文件／文件夹", L"請先選擇或拖入一個檔案／資料夾", L"Pick or drop a file / folder first", L"先にファイルかフォルダを選択してください" },
    { L"正在压缩（%s）...", L"正在壓縮（%s）...", L"Compressing (%s)...", L"圧縮中（%s）..." },
    { L"正在解压...", L"正在解壓...", L"Extracting...", L"展開中..." },
    { L"正在修复...", L"正在修復...", L"Repairing...", L"修復中..." },
    { L"正在读取压缩包...", L"正在讀取壓縮包...", L"Reading archive...", L"アーカイブを読み込み中..." },
    { L"压缩格式已设为 %s，点蓝色按钮开始压缩", L"壓縮格式已設為 %s，點藍色按鈕開始壓縮", L"Format set to %s — press the blue button to start", L"形式を %s に設定。青いボタンで圧縮します" },
    { L"还没有结果，先压缩或解压一次吧", L"還沒有結果，先壓縮或解壓一次吧", L"No result yet — compress or extract something first", L"まだ結果がありません。まず圧縮か展開を行ってください" },
    { L"，点上面的按钮开始", L"，點上面的按鈕開始", L", press a button above to start", L"。上のボタンで開始してください" },
    { L"完成，点「打开位置」就能找到结果", L"完成，點「開啟位置」就能找到結果", L"Done — use \"Open folder\" to find the result", L"完了。「場所を開く」で結果を確認できます" },
    { L"出错了，详情见下方日志", L"出錯了，詳情見下方日誌", L"Something went wrong — see the log below", L"エラーが発生しました。下のログを確認してください" },
    { L"就绪。拖入文件或文件夹，或用上面的按钮选择，然后点「压缩为 %s」。", L"就緒。拖入檔案或資料夾，或用上面的按鈕選擇，然後點「壓縮為 %s」。", L"Ready. Drop a file or folder, or use the buttons above, then press \"Compress to %s\".", L"準備完了。ファイルをドロップするか上のボタンで選び、「圧縮: %s」を押してください。" },

    // ---- 文件对话框
    { L"压缩包", L"壓縮包", L"Archives", L"アーカイブ" },
    { L"所有文件", L"所有檔案", L"All files", L"すべてのファイル" },
    { L"选择要处理的文件", L"選擇要處理的檔案", L"Choose a file", L"処理するファイルを選択" },
    { L"选择要压缩的文件夹", L"選擇要壓縮的資料夾", L"Choose a folder to compress", L"圧縮するフォルダを選択" },
    { L"选择压缩包的保存文件夹", L"選擇壓縮包的儲存資料夾", L"Choose the output folder", L"保存先フォルダを選択" },

    // ---- 设置窗口
    { L"这些选项保存在本机，下次打开依然有效", L"這些選項儲存在本機，下次開啟依然有效", L"Saved on this PC and remembered next time", L"この設定はこの PC に保存されます" },
    { L"压缩", L"壓縮", L"Compression", L"圧縮" },
    { L"输出", L"輸出", L"Output", L"出力" },
    { L"语言", L"語言", L"Language", L"言語" },
    { L"压缩强度", L"壓縮強度", L"Level", L"圧縮レベル" },
    { L"存储", L"存儲", L"Store", L"無圧縮" },
    { L"标准", L"標準", L"Standard", L"標準" },
    { L"最大", L"最大", L"Maximum", L"最大" },
    { L"压缩包保存位置", L"壓縮包儲存位置", L"Save archive to", L"保存先" },
    { L"与源文件同目录", L"與來源檔案同目錄", L"Source folder", L"元と同じ場所" },
    { L"指定文件夹", L"指定資料夾", L"Custom folder", L"指定フォルダ" },
    { L"还没有选择文件夹，点右边「更改」", L"還沒有選擇資料夾，點右邊「更改」", L"No folder chosen yet — click \"Change\"", L"フォルダ未選択。「変更」を押してください" },
    { L"更改", L"更改", L"Change", L"変更" },
    { L"完成后自动打开结果位置", L"完成後自動開啟結果位置", L"Open the result when done", L"完了後に結果を開く" },
    { L"恢复默认", L"恢復預設", L"Reset", L"初期化" },
    { L"取消", L"取消", L"Cancel", L"キャンセル" },
    { L"保存", L"儲存", L"Save", L"保存" },

    // ---- zip 解析错误
    { L"打不开这个文件：%s", L"打不開這個檔案：%s", L"Cannot open this file: %s", L"このファイルを開けません: %s" },
    { L"文件太小，不是有效的 zip 压缩包。", L"檔案太小，不是有效的 zip 壓縮包。", L"File is too small to be a valid zip archive.", L"ファイルが小さすぎて有効な ZIP ではありません。" },
    { L"没有找到 zip 目录结构，可能不是 zip 压缩包。", L"找不到 zip 目錄結構，可能不是 zip 壓縮包。", L"No zip directory found — this may not be a zip archive.", L"ZIP のディレクトリ構造が見つかりません。ZIP ではない可能性があります。" },
    { L"这是 ZIP64 格式的压缩包，暂不支持查看目录。", L"這是 ZIP64 格式的壓縮包，暫不支援檢視目錄。", L"ZIP64 archives cannot be listed yet.", L"ZIP64 形式のため一覧表示は未対応です。" },
    { L"压缩包是空的（没有任何文件）。", L"壓縮包是空的（沒有任何檔案）。", L"The archive is empty (no files).", L"アーカイブは空です（ファイルなし）。" },

    // ---- 格式说明
    { L"通用格式：Windows、手机、各种解压软件都能直接打开", L"通用格式：Windows、手機、各種解壓軟體都能直接開啟", L"Universal: opens on Windows, phones and most tools", L"汎用形式：Windows・スマホ・主要な解凍ソフトで開けます" },
    { L"压缩率最高，同内容体积最小，主流解压工具都支持", L"壓縮率最高，同內容體積最小，主流解壓工具都支援", L"Best ratio, smallest size, widely supported", L"圧縮率が最高、最小サイズ。主要ツールが対応" },
    { L"只打包不压缩，体积等于原文件，Linux/Mac 通用", L"只打包不壓縮，體積等於原檔案，Linux/Mac 通用", L"Packs only; size unchanged; common on Linux/macOS", L"圧縮せずにまとめるだけ。Linux/macOS で一般的" },
    { L"Linux 上最常见，压缩率不错、速度快", L"Linux 上最常見，壓縮率不錯、速度快", L"Most common on Linux; good ratio and speed", L"Linux で最も一般的。圧縮率も速度も良好" },
    { L"比 GZ 再小一点，压缩慢一点", L"比 GZ 再小一點，壓縮慢一點", L"Slightly smaller than GZ, a bit slower", L"GZ より少し小さく、少し遅い" },
    { L"体积最小，压得最狠也最慢", L"體積最小，壓得最狠也最慢", L"Smallest output, strongest and slowest", L"最小サイズ。最も強く、最も遅い" },
    { L"又快又小，新式格式，适合大文件", L"又快又小，新式格式，適合大檔案", L"Fast and small; modern choice for big files", L"速くて小さく、大きなファイル向き" },
    { L"自解压 EXE", L"自解壓 EXE", L"Self-extracting EXE", L"自己解凍 EXE" },
    { L"未知", L"未知", L"Unknown", L"不明" },

    // ---- 压缩
    { L"找不到这个路径：%s", L"找不到這個路徑：%s", L"Path not found: %s", L"パスが見つかりません: %s" },
    { L"系统里找不到 tar.exe（Windows 10 1803 及以上才有），无法压缩。", L"系統裡找不到 tar.exe（Windows 10 1803 以上才有），無法壓縮。", L"tar.exe not found (needs Windows 10 1803 or newer) — cannot compress.", L"tar.exe が見つかりません（Windows 10 1803 以降が必要）。圧縮できません。" },
    { L"正在压缩：%s", L"正在壓縮：%s", L"Compressing: %s", L"圧縮中: %s" },
    { L"格式：%s    共 %s 个文件，%s", L"格式：%s    共 %s 個檔案，%s", L"Format: %s    %s files, %s", L"形式: %s    %s 個のファイル、%s" },
    { L"提示：TAR 系列格式自带压缩，不支持「存储」档，已按标准强度压缩", L"提示：TAR 系列格式自帶壓縮，不支援「存儲」檔，已按標準強度壓縮", L"Note: TAR formats always compress; \"Store\" is ignored and Standard is used", L"注：TAR 系は常に圧縮されます。「無圧縮」は使えず標準で圧縮しました" },
    { L"启动压缩引擎失败。", L"啟動壓縮引擎失敗。", L"Could not start the compression engine.", L"圧縮エンジンを起動できません。" },
    { L"压缩失败，引擎返回码：%s", L"壓縮失敗，引擎傳回碼：%s", L"Compression failed, engine code: %s", L"圧縮に失敗しました。コード: %s" },
    { L"压缩完成", L"壓縮完成", L"Compression done", L"圧縮完了" },
    { L"输出：%s", L"輸出：%s", L"Output: %s", L"出力: %s" },
    { L"原始 %s  →  压缩后 %s    耗时 %s", L"原始 %s  →  壓縮後 %s    耗時 %s", L"%s  →  %s    took %s", L"%s  →  %s    所要時間 %s" },
    { L"节省了 %.1f%% 的空间", L"節省了 %.1f%% 的空間", L"Saved %.1f%% of the size", L"%.1f%% の容量を削減" },
    { L"内容本身已高度压缩，体积几乎不变", L"內容本身已高度壓縮，體積幾乎不變", L"Content was already compressed — size barely changes", L"内容が既に圧縮済みのため、サイズはほとんど変わりません" },
    { L"包内共 %s 个文件", L"包內共 %s 個檔案", L"%s files inside", L"中身は %s 個のファイル" },

    // ---- 解压
    { L"找不到这个压缩包：%s", L"找不到這個壓縮包：%s", L"Archive not found: %s", L"アーカイブが見つかりません: %s" },
    { L"系统里找不到 tar.exe（Windows 10 1803 及以上才有），无法解压。", L"系統裡找不到 tar.exe（Windows 10 1803 以上才有），無法解壓。", L"tar.exe not found (needs Windows 10 1803 or newer) — cannot extract.", L"tar.exe が見つかりません（Windows 10 1803 以降が必要）。展開できません。" },
    { L"正在解压：%s（%s）", L"正在解壓：%s（%s）", L"Extracting: %s (%s)", L"展開中: %s（%s）" },
    { L"启动解压引擎失败。", L"啟動解壓引擎失敗。", L"Could not start the extraction engine.", L"展開エンジンを起動できません。" },
    { L"解压失败，引擎返回码：%s", L"解壓失敗，引擎傳回碼：%s", L"Extraction failed, engine code: %s", L"展開に失敗しました。コード: %s" },
    { L"解压完成", L"解壓完成", L"Extraction done", L"展開完了" },
    { L"输出目录：%s", L"輸出目錄：%s", L"Output folder: %s", L"出力先: %s" },
    { L"已展开 %s 个文件", L"已展開 %s 個檔案", L"%s files extracted", L"%s 個のファイルを展開しました" },
    { L"耗时 %.2f 秒", L"耗時 %.2f 秒", L"took %.2f s", L"所要時間 %.2f 秒" },
    { L"%.2f 秒", L"%.2f 秒", L"%.2f s", L"%.2f 秒" },

    // ---- 查看
    { L"系统里找不到 tar.exe，无法读取这个格式。", L"系統裡找不到 tar.exe，無法讀取這個格式。", L"tar.exe not found — cannot read this format.", L"tar.exe が見つかりません。この形式は読めません。" },
    { L"读不出来：这个包可能已经损坏，或者格式不被支持。", L"讀不出來：這個包可能已經損壞，或者格式不被支援。", L"Cannot read it: the archive may be damaged or unsupported.", L"読み取れません。破損しているか、未対応の形式です。" },
    { L"可以试试「修复压缩包」，把还能读出来的内容抢救出来。", L"可以試試「修復壓縮包」，把還能讀出來的內容搶救出來。", L"Try \"Repair\" to rescue whatever is still readable.", L"「修復」で読み出せる内容を救出できます。" },
    { L"压缩包：%s（%s）", L"壓縮包：%s（%s）", L"Archive: %s (%s)", L"アーカイブ: %s（%s）" },
    { L"%s 个文件、%s 个目录", L"%s 個檔案、%s 個目錄", L"%s files, %s folders", L"%s 個のファイル、%s 個のフォルダ" },
    { L"... 还有 %s 项未显示", L"... 還有 %s 項未顯示", L"... %s more not shown", L"... 他に %s 件あります" },
    { L"   [目录]", L"   [目錄]", L"   [folder]", L"   [フォルダ]" },
    { L"压缩后合计 %s    （该格式不记录逐项大小，只有 ZIP 能算压缩率）", L"壓縮後合計 %s    （該格式不記錄逐項大小，只有 ZIP 能算壓縮率）", L"Packed total %s    (this format stores no per-file sizes)", L"圧縮後合計 %s    （この形式は個別サイズを記録しません）" },
    { L"压缩包：%s", L"壓縮包：%s", L"Archive: %s", L"アーカイブ: %s" },
    { L"  %-40s   [目录]", L"  %-40s   [目錄]", L"  %-40s   [folder]", L"  %-40s   [フォルダ]" },
    { L"原始合计 %s    压缩后合计 %s", L"原始合計 %s    壓縮後合計 %s", L"Original %s    packed %s", L"元 %s    圧縮後 %s" },
    { L"压缩率：节省 %.1f%% 的空间", L"壓縮率：節省 %.1f%% 的空間", L"Ratio: saved %.1f%% of the size", L"圧縮率: %.1f%% の容量を削減" },
    { L"压缩率：体积几乎不变", L"壓縮率：體積幾乎不變", L"Ratio: size barely changes", L"圧縮率: サイズはほぼ変わらず" },

    // ---- 修复
    { L"这是个文件夹，不是压缩包。", L"這是個資料夾，不是壓縮包。", L"That is a folder, not an archive.", L"これはフォルダで、アーカイブではありません。" },
    { L"系统里找不到 tar.exe，无法修复。", L"系統裡找不到 tar.exe，無法修復。", L"tar.exe not found — cannot repair.", L"tar.exe が見つかりません。修復できません。" },
    { L"正在扫描：%s（%s）", L"正在掃描：%s（%s）", L"Scanning: %s (%s)", L"スキャン中: %s（%s）" },
    { L"能读出来的内容会被重新打包成一个新的 ZIP", L"能讀出來的內容會被重新打包成一個新的 ZIP", L"Whatever is readable will be packed into a new ZIP", L"読み出せた内容は新しい ZIP にまとめます" },
    { L"启动解包引擎失败。", L"啟動解包引擎失敗。", L"Could not start the unwrapping engine.", L"取り出しエンジンを起動できません。" },
    { L"这个包里没有任何能读出来的内容", L"這個包裡沒有任何能讀出來的內容", L"Nothing readable inside this archive", L"このアーカイブから読み出せる内容がありません" },
    { L"可能是包损坏得太厉害，或者它是加密压缩包（加密内容无法这样抢救）", L"可能是包損壞得太厲害，或者它是加密壓縮包（加密內容無法這樣搶救）", L"It may be badly damaged, or it is encrypted (encrypted data cannot be rescued this way)", L"破損が激しいか、暗号化されています（暗号化内容は救出できません）" },
    { L"抢救出的内容没法重新打包（可能磁盘空间不足）", L"搶救出的內容沒法重新打包（可能磁碟空間不足）", L"Could not repack the rescued data (maybe out of disk space)", L"救出した内容を再パックできません（空き容量不足の可能性）" },
    { L"修复完成", L"修復完成", L"Repair done", L"修復完了" },
    { L"救回 %s 个文件，合计 %s    用时 %s", L"救回 %s 個檔案，合計 %s    用時 %s", L"%s files rescued, %s    took %s", L"%s 個のファイルを救出、%s    所要時間 %s" },
    { L"新压缩包：%s", L"新壓縮包：%s", L"New archive: %s", L"新しいアーカイブ: %s" },
    { L"新包里共 %s 个文件", L"新包裡共 %s 個檔案", L"%s files in the new archive", L"新しいアーカイブに %s 個のファイル" },
    { L"原包里有损坏的片段，读不出来的部分已跳过", L"原包裡有損壞的片段，讀不出來的部分已跳過", L"Parts of the source archive were damaged and skipped", L"元のアーカイブに破損箇所があり、読めない部分は飛ばしました" },
    { L" 修复.zip", L" 修復.zip", L" (repaired).zip", L" 修復.zip" },

    // ---- 命令行
    { L"  XiaoChen Zip —— 多格式压缩工具", L"  XiaoChen Zip —— 多格式壓縮工具", L"  XiaoChen Zip — multi-format archiver", L"  XiaoChen Zip — マルチ形式アーカイバ" },
    { L"  用法：", L"  用法：", L"  Usage:", L"  使い方:" },
    { L"    XiaoChen Zip.exe                              打开图形界面", L"    XiaoChen Zip.exe                              開啟圖形介面", L"    XiaoChen Zip.exe                              open the window", L"    XiaoChen Zip.exe                              画面を開く" },
    { L"    XiaoChen Zip.exe <文件或文件夹> [输出包]        直接压缩", L"    XiaoChen Zip.exe <檔案或資料夾> [輸出包]        直接壓縮", L"    XiaoChen Zip.exe <file or folder> [output]     compress", L"    XiaoChen Zip.exe <ファイルかフォルダ> [出力]  圧縮" },
    { L"    XiaoChen Zip.exe -f <格式> <文件或文件夹>       指定格式压缩", L"    XiaoChen Zip.exe -f <格式> <檔案或資料夾>       指定格式壓縮", L"    XiaoChen Zip.exe -f <format> <file or folder>  compress with a format", L"    XiaoChen Zip.exe -f <形式> <ファイルかフォルダ>  形式を指定して圧縮" },
    { L"    XiaoChen Zip.exe -x <压缩包> [目标目录]        直接解压", L"    XiaoChen Zip.exe -x <壓縮包> [目標目錄]        直接解壓", L"    XiaoChen Zip.exe -x <archive> [target folder]  extract", L"    XiaoChen Zip.exe -x <アーカイブ> [出力先]      展開" },
    { L"    XiaoChen Zip.exe -l <压缩包>                  查看内容", L"    XiaoChen Zip.exe -l <壓縮包>                  檢視內容", L"    XiaoChen Zip.exe -l <archive>                 list contents", L"    XiaoChen Zip.exe -l <アーカイブ>              内容を見る" },
    { L"    XiaoChen Zip.exe -r <压缩包>                  修复损坏的压缩包", L"    XiaoChen Zip.exe -r <壓縮包>                  修復損壞的壓縮包", L"    XiaoChen Zip.exe -r <archive>                 repair a damaged archive", L"    XiaoChen Zip.exe -r <アーカイブ>              破損アーカイブを修復" },
    { L"  格式：zip 7z tar tgz(tar.gz) tbz2(tar.bz2) txz(tar.xz) tzst(tar.zst)", L"  格式：zip 7z tar tgz(tar.gz) tbz2(tar.bz2) txz(tar.xz) tzst(tar.zst)", L"  Formats: zip 7z tar tgz(tar.gz) tbz2(tar.bz2) txz(tar.xz) tzst(tar.zst)", L"  形式: zip 7z tar tgz(tar.gz) tbz2(tar.bz2) txz(tar.xz) tzst(tar.zst)" },
    { L"不认识的格式：%s", L"不認識的格式：%s", L"Unknown format: %s", L"不明な形式: %s" },

    // ---- 内部日志
    { L"[设置] 已保存到 %s（回读 level=%s）", L"[設定] 已儲存到 %s（回讀 level=%s）", L"[settings] saved to %s (read back level=%s)", L"[設定] %s に保存（level=%s を確認）" },
};
static const int kTrCount = (int)(sizeof(kTr) / sizeof(kTr[0]));

static Lang g_lang = LANG_ZH_CN;

static const wchar_t* Tr(const wchar_t* zh)
{
    if (g_lang == LANG_ZH_CN || zh == nullptr) return zh;
    for (int i = 0; i < kTrCount; ++i)
        if (wcscmp(kTr[i].zh, zh) == 0)
        {
            if (g_lang == LANG_ZH_TW) return kTr[i].tw;
            if (g_lang == LANG_EN)    return kTr[i].en;
            return kTr[i].ja;
        }
    return zh;   // 没翻译就退回中文，总比空白好
}

// 把 %s 依次替换成参数，用来拼「格式：X 共 Y 个文件」这类句子
static wstring FmtS(const wstring& fmt, const std::vector<wstring>& args)
{
    wstring out;
    size_t a = 0;
    for (size_t i = 0; i < fmt.size(); ++i)
    {
        if (fmt[i] == L'%' && i + 1 < fmt.size() && fmt[i + 1] == L's' && a < args.size())
        {
            out += args[a++];
            ++i;
        }
        else out += fmt[i];
    }
    return out;
}

// ---------------------------------------------------------------- 输出通道

static HANDLE gOut = INVALID_HANDLE_VALUE;
static HANDLE gIn = INVALID_HANDLE_VALUE;
static std::function<void(const wstring&)> gLog;   // 图形界面日志回调；为空时走控制台

static void Out(const wstring& s)
{
    if (gOut == INVALID_HANDLE_VALUE)
        gOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (gOut == INVALID_HANDLE_VALUE || gOut == nullptr || s.empty())
        return;

    DWORD mode = 0;
    if (GetConsoleMode(gOut, &mode))
    {
        WriteConsoleW(gOut, s.c_str(), (DWORD)s.size(), nullptr, nullptr);
        return;
    }

    int len = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return;
    std::string buf((size_t)len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), buf.data(), len, nullptr, nullptr);
    DWORD written = 0;
    WriteFile(gOut, buf.data(), (DWORD)buf.size(), &written, nullptr);
}

static void Line(const wstring& s = L"")
{
    if (gLog) { gLog(s); return; }
    Out(s + L"\n");
}

// ---------------------------------------------------------------- 小工具

static wstring SizeText(u64 bytes)
{
    static const wchar_t* units[] = { L"B", L"KB", L"MB", L"GB", L"TB" };
    double v = (double)bytes;
    int i = 0;
    while (v >= 1024.0 && i < 4) { v /= 1024.0; ++i; }
    wchar_t buf[64];
    if (i == 0)
        swprintf_s(buf, 64, L"%llu %s", bytes, units[i]);
    else
        swprintf_s(buf, 64, L"%.1f %s", v, units[i]);
    return wstring(buf);
}

static wstring Quote(const wstring& s)
{
    if (s.find_first_of(L" \t\"") == wstring::npos)
        return s;
    wstring r;
    r.push_back(L'"');
    for (size_t i = 0; i < s.size(); ++i)
    {
        int bs = 0;
        while (i < s.size() && s[i] == L'\\') { ++bs; ++i; }
        if (i == s.size()) { r.append((size_t)bs * 2, L'\\'); break; }
        if (s[i] == L'"') { r.append((size_t)bs * 2 + 1, L'\\'); r.push_back(L'"'); }
        else { r.append((size_t)bs, L'\\'); r.push_back(s[i]); }
    }
    r.push_back(L'"');
    return r;
}

static wstring CleanPath(const wstring& raw)
{
    wstring s = raw;
    while (!s.empty() && (s.front() == L' ' || s.front() == L'\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == L' ' || s.back() == L'\t')) s.pop_back();
    if (s.size() >= 2 && s.front() == L'"' && s.back() == L'"')
        s = s.substr(1, s.size() - 2);
    return s;
}

static wstring FindTar()
{
    const wchar_t* cands[] = {
        L"C:\\Windows\\System32\\tar.exe",
        L"C:\\Windows\\Sysnative\\tar.exe"
    };
    for (auto c : cands)
        if (GetFileAttributesW(c) != INVALID_FILE_ATTRIBUTES)
            return wstring(c);

    wchar_t found[MAX_PATH] = {};
    if (SearchPathW(nullptr, L"tar.exe", nullptr, MAX_PATH, found, nullptr) > 0)
        return wstring(found);
    return wstring();
}

static bool RunHidden(const wstring& cmdline, int& exitCode, wstring& output)
{
    exitCode = -1;
    output.clear();

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE rd = INVALID_HANDLE_VALUE;
    HANDLE wr = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&rd, &wr, &sa, 0))
        return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = INVALID_HANDLE_VALUE;

    PROCESS_INFORMATION pi{};
    wstring cl = cmdline;
    BOOL ok = CreateProcessW(nullptr, cl.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(wr);
    if (!ok)
    {
        CloseHandle(rd);
        return false;
    }

    std::string raw;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(rd, buf, sizeof(buf), &got, nullptr) && got > 0)
        raw.append(buf, (size_t)got);

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    exitCode = (int)code;

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(rd);

    if (!raw.empty())
    {
        // tar.exe 有中文路径时按 GBK 输出，先按 UTF-8 严格试，失败再按本地代码页
        int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                      raw.c_str(), (int)raw.size(), nullptr, 0);
        if (len > 0)
        {
            wstring w((size_t)len, L'\0');
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                raw.c_str(), (int)raw.size(), w.data(), len);
            output = w;
        }
        else
        {
            len = MultiByteToWideChar(CP_ACP, 0, raw.c_str(), (int)raw.size(), nullptr, 0);
            if (len > 0)
            {
                wstring w((size_t)len, L'\0');
                MultiByteToWideChar(CP_ACP, 0, raw.c_str(), (int)raw.size(), w.data(), len);
                output = w;
            }
        }
    }
    return true;
}

static bool Exists(const fs::path& p)
{
    std::error_code ec;
    return fs::exists(p, ec);
}

static bool IsFolder(const fs::path& p)
{
    std::error_code ec;
    return fs::is_directory(p, ec);
}

static u64 FolderStats(const fs::path& p, u64& fileCount)
{
    u64 total = 0;
    fileCount = 0;
    std::error_code ec;
    fs::recursive_directory_iterator it(p, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec))
    {
        std::error_code fec;
        if (it->is_regular_file(fec))
        {
            total += (u64)it->file_size(fec);
            ++fileCount;
        }
    }
    return total;
}

static fs::path UniquePath(const fs::path& desired)
{
    if (!Exists(desired))
        return desired;
    wstring stem = desired.stem().wstring();
    wstring ext = desired.extension().wstring();
    fs::path dir = desired.parent_path();
    for (int i = 1; i < 1000; ++i)
    {
        wstring name = stem + L"(" + std::to_wstring(i) + L")" + ext;
        fs::path cand = dir / name;
        if (!Exists(cand))
            return cand;
    }
    return desired;
}

// ---------------------------------------------------------------- ZIP 目录解析

struct ZipEntry
{
    wstring name;
    u64 compressed = 0;
    u64 original = 0;
};

struct ZipInfo
{
    vector<ZipEntry> entries;
    u64 totalOriginal = 0;
    u64 totalCompressed = 0;
};

static uint16_t Rd16(const std::vector<unsigned char>& b, size_t off)
{
    if (off + 2 > b.size()) return 0;
    return (uint16_t)(b[off] | (b[off + 1] << 8));
}

static uint32_t Rd32(const std::vector<unsigned char>& b, size_t off)
{
    if (off + 4 > b.size()) return 0;
    return (uint32_t)b[off] | ((uint32_t)b[off + 1] << 8) |
           ((uint32_t)b[off + 2] << 16) | ((uint32_t)b[off + 3] << 24);
}

static wstring BytesToWide(const std::vector<unsigned char>& b, size_t off, size_t count)
{
    if (count == 0 || off + count > b.size())
        return wstring();
    std::string raw(reinterpret_cast<const char*>(b.data()) + off, count);

    int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.c_str(), (int)raw.size(), nullptr, 0);
    if (len > 0)
    {
        wstring w((size_t)len, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.c_str(), (int)raw.size(), w.data(), len);
        return w;
    }
    len = MultiByteToWideChar(CP_ACP, 0, raw.c_str(), (int)raw.size(), nullptr, 0);
    if (len > 0)
    {
        wstring w((size_t)len, L'\0');
        MultiByteToWideChar(CP_ACP, 0, raw.c_str(), (int)raw.size(), w.data(), len);
        return w;
    }
    return wstring(raw.begin(), raw.end());
}

static bool ReadZipInfo(const fs::path& zip, ZipInfo& info, wstring& err)
{
    info.entries.clear();
    info.totalOriginal = 0;
    info.totalCompressed = 0;

    std::ifstream f(zip.wstring(), std::ios::binary);
    if (!f)
    {
        err = FmtS(Tr(L"打不开这个文件：%s"), { zip.wstring() });
        return false;
    }

    f.seekg(0, std::ios::end);
    std::streamoff endPos = f.tellg();
    if (endPos < 22)
    {
        err = Tr(L"文件太小，不是有效的 zip 压缩包。");
        return false;
    }
    u64 total = (u64)endPos;

    u64 tailLen = total < 66560 ? total : 66560;
    f.seekg((std::streamoff)(total - tailLen));
    std::vector<unsigned char> tail((size_t)tailLen);
    f.read(reinterpret_cast<char*>(tail.data()), (std::streamsize)tailLen);

    size_t eocd = 0;
    bool found = false;
    for (long long i = (long long)tail.size() - 22; i >= 0; --i)
    {
        if (tail[(size_t)i] == 0x50 && tail[(size_t)i + 1] == 0x4B &&
            tail[(size_t)i + 2] == 0x05 && tail[(size_t)i + 3] == 0x06)
        {
            eocd = (size_t)i;
            found = true;
            break;
        }
    }
    if (!found)
    {
        err = Tr(L"没有找到 zip 目录结构，可能不是 zip 压缩包。");
        return false;
    }

    uint32_t cdSize = Rd32(tail, eocd + 12);
    uint32_t cdOffset = Rd32(tail, eocd + 16);

    if (cdOffset == 0xFFFFFFFFu)
    {
        err = Tr(L"这是 ZIP64 格式的压缩包，暂不支持查看目录。");
        return false;
    }
    if (cdSize == 0 || cdOffset >= total)
    {
        err = Tr(L"压缩包是空的（没有任何文件）。");
        return false;
    }

    u64 avail = total - (u64)cdOffset;
    u64 readLen = cdSize < avail ? cdSize : avail;

    f.clear();
    f.seekg((std::streamoff)cdOffset);
    std::vector<unsigned char> cd((size_t)readLen);
    f.read(reinterpret_cast<char*>(cd.data()), (std::streamsize)readLen);

    size_t pos = 0;
    while (pos + 46 <= cd.size())
    {
        if (!(cd[pos] == 0x50 && cd[pos + 1] == 0x4B && cd[pos + 2] == 0x01 && cd[pos + 3] == 0x02))
            break;

        uint32_t comp = Rd32(cd, pos + 20);
        uint32_t rawSize = Rd32(cd, pos + 24);
        size_t nameLen = Rd16(cd, pos + 28);
        size_t extraLen = Rd16(cd, pos + 30);
        size_t commentLen = Rd16(cd, pos + 32);

        ZipEntry e;
        e.name = BytesToWide(cd, pos + 46, nameLen);
        e.compressed = comp == 0xFFFFFFFFu ? 0 : (u64)comp;
        e.original = rawSize == 0xFFFFFFFFu ? 0 : (u64)rawSize;

        info.entries.push_back(e);
        info.totalCompressed += e.compressed;
        info.totalOriginal += e.original;

        pos += 46 + nameLen + extraLen + commentLen;
    }

    if (info.entries.empty())
    {
        err = Tr(L"压缩包是空的（没有任何文件）。");
        return false;
    }
    return true;
}

static size_t CountFiles(const ZipInfo& info)
{
    size_t n = 0;
    for (const auto& e : info.entries)
        if (e.name.empty() || e.name.back() != L'/')
            ++n;
    return n;
}

// ---------------------------------------------------------------- 业务操作

// 用户设置（保存在 %APPDATA%\XiaoChen Zip\settings.ini）
struct AppSettings
{
    int     level = 1;          // 0 存储(不压缩)  1 标准  2 最大
    int     outMode = 0;        // 0 与源文件放一起  1 统一放到指定目录
    wstring outDir;
    bool    openAfter = true;   // 完成后自动打开结果位置
    int     format = 0;         // 默认压缩格式（kFmts 下标，0 是 ZIP）
    int     lang = 0;           // 界面语言（Lang 枚举）
};

static AppSettings g_cfg;
static bool g_guiMode = false;   // 图形界面模式（命令行模式下不自动弹资源管理器）

// 安装程序写在注册表里的语言代码 → Lang 枚举
static Lang LangFromCode(const wstring& code)
{
    if (code == L"zhtw") return LANG_ZH_TW;
    if (code == L"en")   return LANG_EN;
    if (code == L"ja")   return LANG_JA;
    if (code == L"zhcn") return LANG_ZH_CN;
    return LANG_ZH_CN;
}

// 没有安装信息时，按系统语言猜一个
static Lang DetectSystemLang()
{
    switch (PRIMARYLANGID(GetUserDefaultUILanguage()))
    {
    case LANG_CHINESE:
        return (SUBLANGID(GetUserDefaultUILanguage()) == SUBLANG_CHINESE_SIMPLIFIED
                || SUBLANGID(GetUserDefaultUILanguage()) == SUBLANG_CHINESE_SINGAPORE)
               ? LANG_ZH_CN : LANG_ZH_TW;
    case LANG_JAPANESE: return LANG_JA;
    default:            return LANG_EN;
    }
}

static wstring SettingsFile()
{
    PWSTR appdata = nullptr;
    wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appdata)) && appdata)
        dir = wstring(appdata) + L"\\XiaoChen Zip";
    if (appdata) CoTaskMemFree(appdata);
    if (dir.empty())
        dir = L"C:\\Users\\Public\\XiaoChen Zip";

    std::error_code ec;
    fs::create_directories(fs::path(dir), ec);
    return dir + L"\\settings.ini";
}

// 有些编辑器保存 ini 时会带 UTF-8 BOM，而 GetPrivateProfile* 认不出带 BOM 的
// 第一个节名（会把 "[general]" 读成 "\xEF\xBB\xBF[general]"），于是整份设置
// 全部回落到默认值。这里发现 BOM 就先把这三个字节去掉。
static void StripIniBom(const wstring& file)
{
    std::ifstream in(fs::path(file), std::ios::binary);
    if (!in) return;
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    if (data.size() < 3 || (unsigned char)data[0] != 0xEF
        || (unsigned char)data[1] != 0xBB || (unsigned char)data[2] != 0xBF)
        return;

    std::ofstream out(fs::path(file), std::ios::binary | std::ios::trunc);
    if (!out) return;
    out.write(data.data() + 3, (std::streamsize)data.size() - 3);
}

static void LoadSettings()
{
    wstring file = SettingsFile();
    StripIniBom(file);

    g_cfg.level = (int)GetPrivateProfileIntW(L"general", L"level", 1, file.c_str());
    g_cfg.outMode = (int)GetPrivateProfileIntW(L"general", L"outMode", 0, file.c_str());
    g_cfg.openAfter = GetPrivateProfileIntW(L"general", L"openAfter", 1, file.c_str()) != 0;
    g_cfg.format = (int)GetPrivateProfileIntW(L"general", L"format", 0, file.c_str());

    wchar_t buf[MAX_PATH * 2] = {};
    GetPrivateProfileStringW(L"general", L"outDir", L"", buf, MAX_PATH * 2, file.c_str());
    g_cfg.outDir = buf;

    if (g_cfg.level < 0 || g_cfg.level > 2) g_cfg.level = 1;
    if (g_cfg.outMode < 0 || g_cfg.outMode > 1) g_cfg.outMode = 0;
    if (g_cfg.outDir.empty()) g_cfg.outMode = 0;
    if (g_cfg.format < 0 || g_cfg.format > 6) g_cfg.format = 0;

    // 语言：先用 ini 里存的；没有就问安装程序留下的注册表；再没有就看系统语言
    g_cfg.lang = (int)GetPrivateProfileIntW(L"general", L"lang", -1, file.c_str());
    if (g_cfg.lang < 0 || g_cfg.lang >= LANG_COUNT)
    {
        Lang detected = DetectSystemLang();
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\XiaoChen Zip", 0, KEY_READ, &key) == ERROR_SUCCESS)
        {
            wchar_t code[32] = {};
            DWORD size = sizeof(code), type = 0;
            if (RegQueryValueExW(key, L"Lang", nullptr, &type, (LPBYTE)code, &size) == ERROR_SUCCESS
                && type == REG_SZ && code[0])
                detected = LangFromCode(code);
            RegCloseKey(key);
        }
        g_cfg.lang = (int)detected;
    }
    g_lang = (Lang)g_cfg.lang;
}

static void SaveSettings()
{
    wstring file = SettingsFile();

    WritePrivateProfileStringW(L"general", L"level", std::to_wstring(g_cfg.level).c_str(), file.c_str());
    WritePrivateProfileStringW(L"general", L"outMode", std::to_wstring(g_cfg.outMode).c_str(), file.c_str());
    WritePrivateProfileStringW(L"general", L"outDir", g_cfg.outDir.c_str(), file.c_str());
    WritePrivateProfileStringW(L"general", L"openAfter", g_cfg.openAfter ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"general", L"format", std::to_wstring(g_cfg.format).c_str(), file.c_str());
    WritePrivateProfileStringW(L"general", L"lang", std::to_wstring(g_cfg.lang).c_str(), file.c_str());
}

// 打开某个文件或文件夹所在的资源管理器位置
static void OpenResult(const wstring& target)
{
    if (target.empty()) return;
    std::error_code ec;
    if (fs::is_directory(fs::path(target), ec))
        ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    else
    {
        wstring arg = L"/select,\"" + target + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
    }
}

static wstring g_lastOutput;   // 最近一次成功的输出位置，界面「打开位置」用

// ---------------------------------------------------------------- 支持的压缩格式

struct FmtDef
{
    const wchar_t* label;   // 界面显示的名字，如 ZIP / 7Z / TAR.GZ
    const wchar_t* ext;     // 扩展名
    const wchar_t* note;    // 一句话说明（下拉菜单里显示）
};

static const FmtDef kFmts[] =
{
    { L"ZIP",     L"zip",     L"通用格式：Windows、手机、各种解压软件都能直接打开" },
    { L"7Z",      L"7z",      L"压缩率最高，同内容体积最小，主流解压工具都支持" },
    { L"TAR",     L"tar",     L"只打包不压缩，体积等于原文件，Linux/Mac 通用" },
    { L"TAR.GZ",  L"tar.gz",  L"Linux 上最常见，压缩率不错、速度快" },
    { L"TAR.BZ2", L"tar.bz2", L"比 GZ 再小一点，压缩慢一点" },
    { L"TAR.XZ",  L"tar.xz",  L"体积最小，压得最狠也最慢" },
    { L"TAR.ZST", L"tar.zst", L"又快又小，新式格式，适合大文件" },
};
static const int kFmtCount = (int)(sizeof(kFmts) / sizeof(kFmts[0]));
static wstring FmtNote(int i) { return Tr(kFmts[i].note); }

static int ClampFmt(int i) { return (i < 0 || i >= kFmtCount) ? 0 : i; }
static const FmtDef& CurFmt() { return kFmts[ClampFmt(g_cfg.format)]; }

// 生成 bsdtar 创建压缩包需要的格式/过滤器参数
static wstring FmtCreateArgs(int fmtIndex, int level, bool& storeHonoured)
{
    storeHonoured = true;
    switch (ClampFmt(fmtIndex))
    {
    case 0:
        if (level == 0)
            return L"--format zip --options zip:hdrcharset=UTF-8,compression=store";
        return L"--format zip --options zip:hdrcharset=UTF-8,compression-level=" +
               wstring(level == 2 ? L"9" : L"6");
    case 1:
        if (level == 0)
            return L"--format 7zip --options 7zip:compression=copy";
        return L"--format 7zip --options 7zip:compression=lzma2";
    case 2:
        return L"--format pax";
    case 3:
        storeHonoured = (level != 0);
        return L"--format pax -z" + wstring(level == 2 ? L" --options gzip:compression-level=9" : L"");
    case 4:
        storeHonoured = (level != 0);
        return L"--format pax -j";
    case 5:
        storeHonoured = (level != 0);
        return L"--format pax -J" + wstring(level == 2 ? L" --options xz:compression-level=9" : L"");
    case 6:
        storeHonoured = (level != 0);
        return L"--format pax --zstd" + wstring(level == 2 ? L" --options zstd:compression-level=19" : L"");
    }
    return L"--format zip --options zip:hdrcharset=UTF-8";
}

// 按扩展名猜格式名，只用于日志里显示
static wstring GuessFormatName(const fs::path& p)
{
    wstring name = p.filename().wstring();
    for (auto& ch : name) ch = towlower(ch);
    auto ends = [&](const wchar_t* s) {
        size_t n = wcslen(s);
        return name.size() >= n && name.compare(name.size() - n, n, s) == 0;
    };
    if (ends(L".tar.gz") || ends(L".tgz"))   return L"TAR.GZ";
    if (ends(L".tar.bz2") || ends(L".tbz2")) return L"TAR.BZ2";
    if (ends(L".tar.xz") || ends(L".txz"))   return L"TAR.XZ";
    if (ends(L".tar.zst") || ends(L".tzst")) return L"TAR.ZST";
    if (ends(L".tar"))   return L"TAR";
    if (ends(L".7z"))    return L"7Z";
    if (ends(L".zip"))   return L"ZIP";
    if (ends(L".rar"))   return L"RAR";
    if (ends(L".iso"))   return L"ISO";
    if (ends(L".cab"))   return L"CAB";
    if (ends(L".exe"))   return Tr(L"自解压 EXE");
    if (ends(L".gz"))    return L"GZ";
    if (ends(L".bz2"))   return L"BZ2";
    if (ends(L".xz"))    return L"XZ";
    if (ends(L".zst"))   return L"ZST";
    return Tr(L"未知");
}

// 去掉压缩包的扩展名，用来给解压目录 / 修复包起名
static wstring StripArchiveExt(const wstring& filename)
{
    wstring low = filename;
    for (auto& ch : low) ch = towlower(ch);
    const wchar_t* kExts[] = {
        L".tar.gz", L".tar.bz2", L".tar.xz", L".tar.zst", L".tgz", L".tbz2", L".txz", L".tzst",
        L".tar", L".zip", L".7z", L".rar", L".exe", L".iso", L".cab", L".gz", L".bz2", L".xz", L".zst"
    };
    for (auto e : kExts)
    {
        size_t n = wcslen(e);
        if (low.size() > n && low.compare(low.size() - n, n, e) == 0)
            return filename.substr(0, filename.size() - n);
    }
    return filename;
}

static int Compress(const fs::path& src, fs::path out, bool autoUnique)

{
    std::error_code ec;
    if (!fs::exists(src, ec))
    {
        Line(FmtS(Tr(L"找不到这个路径：%s"), { src.wstring() }));
        return 1;
    }

    const FmtDef& fmt = CurFmt();
    wstring ext = fmt.ext;

    if (out.empty())
    {
        fs::path parent = src.parent_path();
        if (parent.empty()) parent = fs::current_path();
        wstring base = fs::is_directory(src, ec) ? src.filename().wstring() : src.stem().wstring();

        if (g_cfg.outMode == 1 && !g_cfg.outDir.empty())
        {
            std::error_code cdEc;
            fs::create_directories(fs::path(g_cfg.outDir), cdEc);
            out = fs::path(g_cfg.outDir) / (base + L"." + ext);
        }
        else
        {
            out = parent / (base + L"." + ext);
        }
    }
    else
    {
        // 用户指定了文件名，扩展名和格式对不上时，按格式纠正
        wstring name = out.filename().wstring();
        wstring low = name;
        for (auto& ch : low) ch = towlower(ch);
        wstring suffix = L"." + ext;
        bool match = low.size() > suffix.size() &&
                     low.compare(low.size() - suffix.size(), suffix.size(), suffix) == 0;
        if (!match)
        {
            wstring stem = name;
            size_t dot = stem.find_last_of(L'.');
            if (dot != wstring::npos) stem = stem.substr(0, dot);
            wstring lowStem = stem;
            for (auto& ch : lowStem) ch = towlower(ch);
            if (lowStem.size() > 4 && lowStem.compare(lowStem.size() - 4, 4, L".tar") == 0)
                stem = stem.substr(0, stem.size() - 4);
            out = out.parent_path() / (stem + suffix);
        }
    }
    if (autoUnique)
        out = UniquePath(out);

    wstring tar = FindTar();
    if (tar.empty())
    {
        Line(Tr(L"系统里找不到 tar.exe（Windows 10 1803 及以上才有），无法压缩。"));
        return 2;
    }

    fs::path parent = src.parent_path();
    if (parent.empty()) parent = fs::current_path();

    u64 files = 0;
    u64 original = 0;
    if (IsFolder(src))
        original = FolderStats(src, files);
    else
    {
        files = 1;
        original = (u64)fs::file_size(src, ec);
    }

    Line(FmtS(Tr(L"正在压缩：%s"), { src.filename().wstring() }));
    Line(FmtS(Tr(L"格式：%s    共 %s 个文件，%s"),
              { wstring(fmt.label), std::to_wstring(files), SizeText(original) }));
    if (g_cfg.level == 0 && ClampFmt(g_cfg.format) >= 3)
        Line(Tr(L"提示：TAR 系列格式自带压缩，不支持「存储」档，已按标准强度压缩"));

    auto begin = std::chrono::steady_clock::now();

    bool storeHonoured = true;
    wstring fmtArgs = FmtCreateArgs(g_cfg.format, g_cfg.level, storeHonoured);

    wstring cmd = Quote(tar) + L" " + fmtArgs + L" -c -f " + Quote(out.wstring()) +
                  L" -C " + Quote(parent.wstring()) + L" " + Quote(src.filename().wstring());

    int code = -1;
    wstring output;
    if (!RunHidden(cmd, code, output))
    {
        Line(Tr(L"启动压缩引擎失败。"));
        return 3;
        }

    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();

    if (code != 0)
    {
        Line(FmtS(Tr(L"压缩失败，引擎返回码：%s"), { std::to_wstring(code) }));
        if (!output.empty())
        {
            wstring tailMsg = output;
            if (tailMsg.size() > 600) tailMsg = tailMsg.substr(tailMsg.size() - 600);
            Line(tailMsg);
        }
        std::error_code delEc;
        fs::remove(out, delEc);
        return 4;
    }

    ZipInfo info;
    wstring err;
    bool indexed = ReadZipInfo(out, info, err);

    std::error_code sizeEc;
    u64 packed = (u64)fs::file_size(out, sizeEc);
    double ratio = original > 0 ? (1.0 - (double)packed / (double)original) * 100.0 : 0.0;

    wchar_t buf[200];
    wchar_t timeBuf[64];
    swprintf_s(timeBuf, 64, Tr(L"%.2f 秒"), seconds);

    Line(Tr(L"压缩完成"));
    Line(FmtS(Tr(L"输出：%s"), { out.wstring() }));
    Line(FmtS(Tr(L"原始 %s  →  压缩后 %s    耗时 %s"),
              { SizeText(original), SizeText(packed), wstring(timeBuf) }));
    if (ratio > 0.05)
    {
        swprintf_s(buf, 200, Tr(L"节省了 %.1f%% 的空间"), ratio);
        Line(wstring(buf));
    }
    else
    {
        Line(Tr(L"内容本身已高度压缩，体积几乎不变"));
    }
    if (indexed)
        Line(FmtS(Tr(L"包内共 %s 个文件"), { std::to_wstring(CountFiles(info)) }));

    g_lastOutput = out.wstring();
    if (g_guiMode && g_cfg.openAfter)
        OpenResult(out.wstring());
    return 0;
}

static int Extract(const fs::path& zip, fs::path dest)
{
    std::error_code ec;
    if (!fs::exists(zip, ec))
    {
        Line(FmtS(Tr(L"找不到这个压缩包：%s"), { zip.wstring() }));
        return 1;
    }

    ZipInfo info;
    wstring err;
    bool indexed = ReadZipInfo(zip, info, err);

    if (dest.empty())
    {
        fs::path parent = zip.parent_path();
        if (parent.empty()) parent = fs::current_path();
        dest = parent / StripArchiveExt(zip.filename().wstring());
    }
    dest = UniquePath(dest);
    fs::create_directories(dest, ec);

    wstring tar = FindTar();
    if (tar.empty())
    {
        Line(Tr(L"系统里找不到 tar.exe（Windows 10 1803 及以上才有），无法解压。"));
        return 2;
    }

    Line(FmtS(Tr(L"正在解压：%s（%s）"), { zip.filename().wstring(), GuessFormatName(zip) }));

    auto begin = std::chrono::steady_clock::now();
    wstring cmd = Quote(tar) + L" -x -f " + Quote(zip.wstring()) + L" -C " + Quote(dest.wstring());

    int code = -1;
    wstring output;
    if (!RunHidden(cmd, code, output))
    {
        Line(Tr(L"启动解压引擎失败。"));
        return 3;
    }
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();

    if (code != 0)
    {
        Line(FmtS(Tr(L"解压失败，引擎返回码：%s"), { std::to_wstring(code) }));
        if (!output.empty())
        {
            wstring tailMsg = output;
            if (tailMsg.size() > 600) tailMsg = tailMsg.substr(tailMsg.size() - 600);
            Line(tailMsg);
        }
        return 4;
    }

    Line(Tr(L"解压完成"));
    Line(FmtS(Tr(L"输出目录：%s"), { dest.wstring() }));
    if (indexed)
        Line(FmtS(Tr(L"已展开 %s 个文件"), { std::to_wstring(CountFiles(info)) }));
    wchar_t buf[80];
    swprintf_s(buf, 80, Tr(L"耗时 %.2f 秒"), seconds);
    Line(wstring(buf));

    g_lastOutput = dest.wstring();
    if (g_guiMode && g_cfg.openAfter)
        OpenResult(dest.wstring());
    return 0;
}

static int ListContent(const fs::path& zip)
{
    std::error_code ec;
    if (!fs::exists(zip, ec))
    {
        Line(FmtS(Tr(L"找不到这个压缩包：%s"), { zip.wstring() }));
        return 1;
    }

    ZipInfo info;
    wstring err;
    if (!ReadZipInfo(zip, info, err))
    {
        // 不是标准 ZIP（7z / rar / tar 系 / 自解压 exe 等），改用引擎列表
        wstring tar = FindTar();
        if (tar.empty())
        {
            Line(Tr(L"系统里找不到 tar.exe，无法读取这个格式。"));
            return 2;
        }

        int code = -1;
        wstring output;
        wstring cmd = Quote(tar) + L" -tf " + Quote(zip.wstring());
        if (!RunHidden(cmd, code, output) || output.empty())
        {
            Line(Tr(L"读不出来：这个包可能已经损坏，或者格式不被支持。"));
            Line(Tr(L"可以试试「修复压缩包」，把还能读出来的内容抢救出来。"));
            return 3;
        }

        vector<wstring> names;
        {
            wstring cur;
            for (wchar_t ch : output)
            {
                if (ch == L'\n') { if (!cur.empty()) { names.push_back(cur); cur.clear(); } }
                else if (ch != L'\r') cur += ch;
            }
            if (!cur.empty()) names.push_back(cur);
        }

        size_t dirCount = 0;
        for (const auto& n : names)
            if (!n.empty() && (n.back() == L'/' || n.back() == L'\\')) ++dirCount;

        Line(FmtS(Tr(L"压缩包：%s（%s）"), { zip.filename().wstring(), GuessFormatName(zip) }));
        Line(FmtS(Tr(L"%s 个文件、%s 个目录"), { std::to_wstring(names.size() - dirCount), std::to_wstring(dirCount) }));
        Line(L"");

        size_t shown = 0;
        for (const auto& n : names)
        {
            if (shown++ >= 60)
            {
                Line(FmtS(Tr(L"... 还有 %s 项未显示"), { std::to_wstring(names.size() - 60) }));
                break;
            }
            wstring name = n;
            if (name.size() > 56)
                name = name.substr(0, 20) + L"..." + name.substr(name.size() - 30);
            bool isDir = !n.empty() && (n.back() == L'/' || n.back() == L'\\');
            Line(L"  " + name + (isDir ? Tr(L"   [目录]") : wstring()));
        }

        Line(L"");
        std::error_code sizeEc;
        u64 packed = (u64)fs::file_size(zip, sizeEc);
        Line(FmtS(Tr(L"压缩后合计 %s    （该格式不记录逐项大小，只有 ZIP 能算压缩率）"), { SizeText(packed) }));
        return 0;
    }

    size_t fileCount = 0, dirCount = 0;
    for (const auto& e : info.entries)
    {
        if (!e.name.empty() && e.name.back() == L'/') ++dirCount;
        else ++fileCount;
    }

    Line(FmtS(Tr(L"压缩包：%s"), { zip.filename().wstring() }));
    Line(FmtS(Tr(L"%s 个文件、%s 个目录"), { std::to_wstring(fileCount), std::to_wstring(dirCount) }));
    Line(L"");

    size_t shown = 0;
    for (const auto& e : info.entries)
    {
        if (shown++ >= 60)
        {
            Line(FmtS(Tr(L"... 还有 %s 项未显示"), { std::to_wstring(info.entries.size() - 60) }));
            break;
        }
        bool isDir = !e.name.empty() && e.name.back() == L'/';
        wstring name = e.name;
        if (name.size() > 40)
            name = name.substr(0, 14) + L"..." + name.substr(name.size() - 22);
        wchar_t buf[240];
        if (isDir)
            swprintf_s(buf, 240, Tr(L"  %-40s   [目录]"), name.c_str());
        else
            swprintf_s(buf, 240, L"  %-40s %10s -> %10s", name.c_str(),
                       SizeText(e.original).c_str(), SizeText(e.compressed).c_str());
        Line(wstring(buf));
    }

    Line(L"");
    Line(FmtS(Tr(L"原始合计 %s    压缩后合计 %s"), { SizeText(info.totalOriginal), SizeText(info.totalCompressed) }));

    std::error_code sizeEc;
    u64 packed = (u64)fs::file_size(zip, sizeEc);
    if (packed > 0 && info.totalOriginal > 0)
    {
        double ratio = (1.0 - (double)packed / (double)info.totalOriginal) * 100.0;
        wchar_t buf[120];
        if (ratio > 0.05)
        {
            swprintf_s(buf, 120, Tr(L"压缩率：节省 %.1f%% 的空间"), ratio);
            Line(wstring(buf));
        }
        else
        {
            Line(Tr(L"压缩率：体积几乎不变"));
        }
    }
    return 0;
}

// ---------------------------------------------------------------- 修复压缩包

static int Repair(const fs::path& archive)
{
    std::error_code ec;
    if (!fs::exists(archive, ec))
    {
        Line(FmtS(Tr(L"找不到这个压缩包：%s"), { archive.wstring() }));
        return 1;
    }
    if (IsFolder(archive))
    {
        Line(Tr(L"这是个文件夹，不是压缩包。"));
        return 1;
    }

    wstring tar = FindTar();
    if (tar.empty())
    {
        Line(Tr(L"系统里找不到 tar.exe，无法修复。"));
        return 2;
    }

    fs::path parent = archive.parent_path();
    if (parent.empty()) parent = fs::current_path();

    wchar_t tmp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp);
    fs::path work = fs::path(tmp) / (L"XiaoChenZip-repair-" + std::to_wstring(GetTickCount64()));
    fs::create_directories(work, ec);

    Line(FmtS(Tr(L"正在扫描：%s（%s）"), { archive.filename().wstring(), GuessFormatName(archive) }));
    Line(Tr(L"能读出来的内容会被重新打包成一个新的 ZIP"));

    auto begin = std::chrono::steady_clock::now();

    int code = -1;
    wstring output;
    wstring cmd = Quote(tar) + L" -x -f " + Quote(archive.wstring()) +
                  L" -C " + Quote(work.wstring()) + L" --ignore-zeros";
    if (!RunHidden(cmd, code, output))
    {
        fs::remove_all(work, ec);
        Line(Tr(L"启动解包引擎失败。"));
        return 3;
    }

    // 统计抢救出来的内容
    u64 files = 0, bytes = 0;
    std::error_code recEc;
    for (fs::recursive_directory_iterator it(work, recEc), end; it != end; it.increment(recEc))
    {
        if (recEc) break;
        if (it->is_regular_file(recEc))
        {
            ++files;
            bytes += (u64)fs::file_size(it->path(), recEc);
        }
    }

    if (files == 0)
    {
        fs::remove_all(work, ec);
        Line(Tr(L"这个包里没有任何能读出来的内容"));
        Line(Tr(L"可能是包损坏得太厉害，或者它是加密压缩包（加密内容无法这样抢救）"));
        return 4;
    }

    vector<fs::path> tops;
    std::error_code itEc;
    for (fs::directory_iterator it(work, itEc), end; !itEc && it != end; it.increment(itEc))
        tops.push_back(it->path());

    fs::path out = UniquePath(parent / (StripArchiveExt(archive.filename().wstring()) + Tr(L" 修复.zip")));
    bool dummy = true;
    wstring fmtArgs = FmtCreateArgs(0, 1, dummy);   // 修复件统一用标准强度的 ZIP，兼容性最好

    wstring namesList;
    for (auto& t : tops) namesList += L" " + Quote(t.filename().wstring());

    int code2 = -1;
    wstring out2;
    wstring make = Quote(tar) + L" " + fmtArgs + L" -c -f " + Quote(out.wstring()) +
                   L" -C " + Quote(work.wstring()) + namesList;
    if (!RunHidden(make, code2, out2) || code2 != 0)
    {
        fs::remove_all(work, ec);
        Line(Tr(L"抢救出的内容没法重新打包（可能磁盘空间不足）"));
        return 5;
    }

    fs::remove_all(work, ec);

    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    wchar_t timeBuf[64];
    swprintf_s(timeBuf, 64, Tr(L"%.2f 秒"), seconds);

    Line(Tr(L"修复完成"));
    Line(FmtS(Tr(L"救回 %s 个文件，合计 %s    用时 %s"),
              { std::to_wstring(files), SizeText(bytes), wstring(timeBuf) }));
    Line(FmtS(Tr(L"新压缩包：%s"), { out.wstring() }));

    ZipInfo info;
    wstring err2;
    if (ReadZipInfo(out, info, err2))
        Line(FmtS(Tr(L"新包里共 %s 个文件"), { std::to_wstring(CountFiles(info)) }));
    if (code != 0)
        Line(Tr(L"原包里有损坏的片段，读不出来的部分已跳过"));

    g_lastOutput = out.wstring();
    if (g_guiMode && g_cfg.openAfter)
        OpenResult(out.wstring());
    return 0;
}

// ---------------------------------------------------------------- 控制台用法

static void Usage()
{
    Line(L"");
    Line(Tr(L"  XiaoChen Zip —— 多格式压缩工具"));
    Line(L"");
    Line(Tr(L"  用法："));
    Line(Tr(L"    XiaoChen Zip.exe                              打开图形界面"));
    Line(Tr(L"    XiaoChen Zip.exe <文件或文件夹> [输出包]        直接压缩"));
    Line(Tr(L"    XiaoChen Zip.exe -f <格式> <文件或文件夹>       指定格式压缩"));
    Line(Tr(L"    XiaoChen Zip.exe -x <压缩包> [目标目录]        直接解压"));
    Line(Tr(L"    XiaoChen Zip.exe -l <压缩包>                  查看内容"));
    Line(Tr(L"    XiaoChen Zip.exe -r <压缩包>                  修复损坏的压缩包"));
    Line(L"");
    Line(Tr(L"  格式：zip 7z tar tgz(tar.gz) tbz2(tar.bz2) txz(tar.xz) tzst(tar.zst)"));
    Line(L"");
}

// ---------------------------------------------------------------- 图形界面

#define C_BG        RGB(20, 22, 26)
#define C_PANEL     RGB(30, 34, 41)
#define C_PANEL2    RGB(22, 25, 31)
#define C_BORDER    RGB(50, 56, 67)
#define C_ACCENT    RGB(59, 130, 246)
#define C_ACCENT_HI RGB(96, 165, 250)
#define C_TEXT      RGB(232, 235, 241)
#define C_SUB       RGB(140, 148, 163)
#define C_OK        RGB(52, 211, 153)

enum
{
    HID_NONE = 0,
    HID_FILE = 101,
    HID_FOLDER,
    HID_COMPRESS,
    HID_FORMAT,
    HID_EXTRACT,
    HID_LIST,
    HID_REPAIR,
    HID_OPEN,
    HID_SETTINGS
};

struct Hotzone
{
    RECT r;
    int id;
};

static HWND   g_hwnd = nullptr;
static HWND   g_edit = nullptr;
static HFONT  g_fTitle = nullptr, g_fSub = nullptr, g_fCard = nullptr;
static HFONT  g_fCardSub = nullptr, g_fBtn = nullptr, g_fStatus = nullptr, g_fLog = nullptr;
static HFONT  g_fSetTitle = nullptr, g_fLabel = nullptr;
static HBRUSH g_brBg = nullptr, g_brPanel = nullptr, g_brPanel2 = nullptr;
static vector<Hotzone> g_hot;
static wstring g_path;
static bool    g_busy = false;
static int     g_hover = HID_NONE;
static int     g_progress = 0;
static wstring g_status;   // 文案在 RunGui 里按当前语言填入
static bool    g_hasResult = false;
static int     g_dpi = 96;
static const int CLIENT_W = 780;
static const int CLIENT_H = 630;

#define WM_APP_LOG  (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)

static int S(int v) { return MulDiv(v, g_dpi, 96); }

static void ShowSettings();

static bool g_fmtOpen = false;   // 格式选择浮层是否展开
static int  g_fmtChip = -1;      // 浮层里悬停的格子
static void PaintFmtPanel(HDC dc);

static void LogToUi(const wstring& line)
{
    if (!g_hwnd) return;
    wstring* copy = new wstring(line + L"\r\n");
    PostMessageW(g_hwnd, WM_APP_LOG, 0, reinterpret_cast<LPARAM>(copy));
}

static void FillRound(HDC dc, RECT r, int radius, COLORREF color)
{
    HBRUSH br = CreateSolidBrush(color);
    HGDIOBJ oldBr = SelectObject(dc, br);
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBr);
    DeleteObject(pen);
    DeleteObject(br);
}

static void StrokeRound(HDC dc, RECT r, int radius, COLORREF color, int width)
{
    HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBr);
    DeleteObject(pen);
}

static void DrawTextIn(HDC dc, const wstring& text, RECT r, HFONT font, COLORREF color, UINT flags)
{
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text.c_str(), (int)text.size(), &r, flags | DT_NOPREFIX);
    SelectObject(dc, old);
}

static int HitTest(POINT pt)
{
    for (const auto& h : g_hot)
        if (pt.x >= h.r.left && pt.x < h.r.right && pt.y >= h.r.top && pt.y < h.r.bottom)
            return h.id;
    return HID_NONE;
}

static wstring ShortName(const wstring& full, size_t maxLen)
{
    if (full.size() <= maxLen) return full;
    size_t head = maxLen / 2 - 2;
    size_t tail = maxLen / 2 - 1;
    return full.substr(0, head) + L"..." + full.substr(full.size() - tail);
}

static void LayoutZones()
{
    g_hot.clear();
    int m = 44;
    int y1 = 318, y2 = 364;

    Hotzone a{ { S(250), S(248), S(380), S(288) }, HID_FILE };
    Hotzone b{ { S(395), S(248), S(545), S(288) }, HID_FOLDER };
    Hotzone c{ { S(m), y1, S(m + 168), y2 }, HID_COMPRESS };
    Hotzone c2{ { S(m + 172), y1, S(m + 206), y2 }, HID_FORMAT };
    Hotzone d{ { S(m + 216), y1, S(m + 356), y2 }, HID_EXTRACT };
    Hotzone e{ { S(m + 366), y1, S(m + 466), y2 }, HID_LIST };
    Hotzone r{ { S(m + 476), y1, S(m + 576), y2 }, HID_REPAIR };
    Hotzone f{ { S(CLIENT_W - 140), y1, S(CLIENT_W - 44), y2 }, HID_OPEN };
    Hotzone g{ { S(CLIENT_W - 144), S(24), S(CLIENT_W - 44), S(62) }, HID_SETTINGS };

    g_hot.push_back(a);
    g_hot.push_back(b);
    g_hot.push_back(c);
    g_hot.push_back(c2);
    g_hot.push_back(d);
    g_hot.push_back(e);
    g_hot.push_back(r);
    g_hot.push_back(f);
    g_hot.push_back(g);
}

static void PaintUi(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);

    RECT rc;
    GetClientRect(hwnd, &rc);

    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    RECT rTitle{ S(44), S(30), rc.right - S(44), S(70) };
    DrawTextIn(dc, L"XiaoChen Zip", rTitle, g_fTitle, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    RECT rSub{ S(44), S(74), rc.right - S(44), S(98) };
    DrawTextIn(dc, Tr(L"轻量压缩工具 · 拖进来就能压"), rSub, g_fSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT rSet{ S(CLIENT_W - 144), S(24), S(CLIENT_W - 44), S(62) };
    DrawTextIn(dc, Tr(L"设置"), rSet, g_fBtn, g_hover == HID_SETTINGS ? C_ACCENT : C_SUB,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    RECT card{ S(44), S(116), rc.right - S(44), S(296) };
    FillRound(dc, card, S(16), C_PANEL);
    StrokeRound(dc, card, S(16), C_BORDER, 1);

    if (g_path.empty())
    {
        RECT r1{ card.left, S(162), card.right, S(192) };
        DrawTextIn(dc, Tr(L"把文件或文件夹拖到这里"), r1, g_fCard, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        RECT r2{ card.left + S(20), S(200), card.right - S(20), S(224) };
        DrawTextIn(dc, Tr(L"zip / 7z / rar / tar / gz / xz / exe 自解压包都能拖进来"), r2, g_fCardSub, C_SUB,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }
    else
    {
        fs::path p(g_path);
        std::error_code ec;
        bool folder = fs::is_directory(p, ec);
        RECT r1{ card.left + S(20), S(156), card.right - S(20), S(188) };
        DrawTextIn(dc, (folder ? Tr(L"已选择文件夹：") : Tr(L"已选择文件：")) + p.filename().wstring(),
                   r1, g_fCard, C_ACCENT_HI, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        RECT r2{ card.left + S(20), S(194), card.right - S(20), S(218) };
        DrawTextIn(dc, ShortName(g_path, 74), r2, g_fCardSub, C_SUB, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }

    RECT rf{ S(250), S(248), S(380), S(288) };
    DrawTextIn(dc, Tr(L"＋ 选择文件"), rf, g_fCardSub, C_ACCENT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    RECT rd{ S(395), S(248), S(545), S(288) };
    DrawTextIn(dc, Tr(L"＋ 选择文件夹"), rd, g_fCardSub, C_ACCENT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    // 压缩按钮：左边是动作，右边那一段是格式下拉
    RECT rComp{ S(44), S(318), S(250), S(364) };
    RECT rArrow{ S(216), S(318), S(250), S(364) };
    bool hotMain = (g_hover == HID_COMPRESS) && !g_busy;
    bool hotArrow = (g_hover == HID_FORMAT) && !g_busy;
    FillRound(dc, rComp, S(10), hotMain && !hotArrow ? C_ACCENT_HI : C_ACCENT);
    if (hotArrow)
    {
        FillRound(dc, rArrow, S(10), RGB(37, 99, 235));
        HBRUSH br = CreateSolidBrush(RGB(37, 99, 235));
        HGDIOBJ oldr = SelectObject(dc, br);
        RECT mid{ rArrow.left, rArrow.top, rArrow.left + S(10), rArrow.bottom };
        FillRect(dc, &mid, br);
        SelectObject(dc, oldr);
        DeleteObject(br);
    }

    {
        RECT rt{ S(44), S(318), S(216), S(364) };
        DrawTextIn(dc, Tr(L"压缩为 ") + wstring(CurFmt().label), rt, g_fBtn, RGB(255, 255, 255),
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        // 分隔线 + 向下的三角
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
        HGDIOBJ oldPen = SelectObject(dc, pen);
        MoveToEx(dc, S(222), S(330), nullptr);
        LineTo(dc, S(222), S(352));
        SelectObject(dc, oldPen);
        DeleteObject(pen);

        POINT tri[3] = { { S(230), S(338) }, { S(242), S(338) }, { S(236), S(346) } };
        HBRUSH tb = CreateSolidBrush(RGB(255, 255, 255));
        HGDIOBJ oldB = SelectObject(dc, tb);
        Polygon(dc, tri, 3);
        SelectObject(dc, oldB);
        DeleteObject(tb);
    }

    struct BtnInfo { RECT r; int id; };
    BtnInfo btns[] = {
        { { S(260), S(318), S(400), S(364) }, HID_EXTRACT },
        { { S(410), S(318), S(510), S(364) }, HID_LIST },
        { { S(520), S(318), S(620), S(364) }, HID_REPAIR },
    };

    for (const auto& btn : btns)
    {
        bool hot = (g_hover == btn.id) && !g_busy;
        COLORREF fill = hot ? RGB(45, 51, 60) : C_PANEL;
        FillRound(dc, btn.r, S(10), fill);
        StrokeRound(dc, btn.r, S(10), C_BORDER, 1);
    }
    DrawTextIn(dc, Tr(L"解压到文件夹"), RECT{ S(260), S(318), S(400), S(364) }, g_fBtn, C_TEXT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"查看内容"), RECT{ S(410), S(318), S(510), S(364) }, g_fBtn, C_TEXT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"修复压缩包"), RECT{ S(520), S(318), S(620), S(364) }, g_fBtn, C_TEXT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    RECT ropen{ S(CLIENT_W - 140), S(318), S(CLIENT_W - 44), S(364) };
    DrawTextIn(dc, Tr(L"打开位置"), ropen, g_fBtn,
               g_hasResult ? C_ACCENT : RGB(80, 86, 96), DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    RECT rStatus{ S(44), S(378), rc.right - S(44), S(404) };
    DrawTextIn(dc, g_status, rStatus, g_fStatus, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT track{ S(44), S(414), rc.right - S(44), S(420) };
    FillRound(dc, track, S(3), RGB(38, 43, 51));
    if (g_busy)
    {
        int totalW = track.right - track.left;
        int w = totalW / 4;
        int x = track.left + (totalW - w) * g_progress / 100;
        RECT fillBar{ x, track.top, x + w, track.bottom };
        FillRound(dc, fillBar, S(3), C_ACCENT);
    }
    else if (g_hasResult)
    {
        FillRound(dc, track, S(3), C_OK);
    }

    RECT logPanel{ S(44), S(436), rc.right - S(44), rc.bottom - S(24) };
    FillRound(dc, logPanel, S(12), C_PANEL2);
    StrokeRound(dc, logPanel, S(12), C_BORDER, 1);

    if (g_fmtOpen)
        PaintFmtPanel(dc);

    EndPaint(hwnd, &ps);
}

static void UpdateEditPosition(HWND hwnd)
{
    if (!g_edit) return;
    RECT rc;
    GetClientRect(hwnd, &rc);
    SetWindowPos(g_edit, nullptr, S(56), S(448),
                 rc.right - S(112), rc.bottom - S(460) - S(24), SWP_NOZORDER);
}

static void AppendLog(const wstring& text)
{
    if (!g_edit) return;
    int len = GetWindowTextLengthW(g_edit);
    SendMessageW(g_edit, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(g_edit, EM_REPLACESEL, FALSE, (LPARAM)text.c_str());
    SendMessageW(g_edit, EM_SCROLLCARET, 0, 0);
}

static void SetStatus(const wstring& s)
{
    g_status = s;
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// 文件对话框的类型下拉，按当前语言拼（带嵌入的 \0，只能手工拼）
static wstring BuildFilter()
{
    wstring f;
    f += Tr(L"压缩包");
    f += L" (*.zip;*.7z;*.rar;*.tar;*.gz;*.bz2;*.xz;*.zst;*.exe)";
    f.push_back(L'\0');
    f += L"*.zip;*.7z;*.rar;*.tar;*.gz;*.bz2;*.xz;*.zst;*.exe;*.tgz;*.tbz2;*.txz;*.tzst";
    f.push_back(L'\0');
    f += Tr(L"所有文件");
    f.push_back(L'\0');
    f += L"*.*";
    f.push_back(L'\0');
    f.push_back(L'\0');
    return f;
}

static void PickFile()
{
    static wchar_t buf[MAX_PATH * 4];
    static wstring filter = BuildFilter();
    ZeroMemory(buf, sizeof(buf));

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH * 4;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = Tr(L"选择要处理的文件");
    if (GetOpenFileNameW(&ofn))
    {
        g_path = buf;
        SetStatus(Tr(L"已选择：") + fs::path(g_path).filename().wstring());
    }
}

static void PickFolder()
{
    BROWSEINFOW bi{};
    bi.hwndOwner = g_hwnd;
    bi.lpszTitle = Tr(L"选择要压缩的文件夹");
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (idl)
    {
        wchar_t buf[MAX_PATH] = {};
        if (SHGetPathFromIDListW(idl, buf))
        {
            g_path = buf;
            SetStatus(Tr(L"已选择文件夹：") + fs::path(g_path).filename().wstring());
        }
        CoTaskMemFree(idl);
    }
}

static void StartWork(int mode)
{
    if (g_busy) return;
    g_fmtOpen = false;
    g_fmtChip = -1;
    if (g_path.empty())
    {
        SetStatus(Tr(L"请先选择或拖入一个文件／文件夹"));
        return;
    }

    g_busy = true;
    g_hasResult = false;
    g_progress = 0;
    SetTimer(g_hwnd, 1, 30, nullptr);

    wstring path = g_path;
    gLog = [](const wstring& s) { LogToUi(s); };

    if (mode == 0) SetStatus(FmtS(Tr(L"正在压缩（%s）..."), { wstring(CurFmt().label) }));
    else if (mode == 1) SetStatus(Tr(L"正在解压..."));
    else if (mode == 3) SetStatus(Tr(L"正在修复..."));
    else SetStatus(Tr(L"正在读取压缩包..."));

    std::thread([mode, path]()
    {
        int rc = 1;
        if (mode == 0) rc = Compress(fs::path(path), fs::path(), true);
        else if (mode == 1) rc = Extract(fs::path(path), fs::path());
        else if (mode == 3) rc = Repair(fs::path(path));
        else rc = ListContent(fs::path(path));
        PostMessageW(g_hwnd, WM_APP_DONE, rc == 0 ? 1 : 0, 0);
    }).detach();
}

// ---------------------------------------------------------------- 格式选择浮层

static RECT FmtPanelRect()
{
    // 向上展开：按钮行上方，避免被下面的日志编辑框挡住
    return RECT{ S(208), S(196), S(208) + S(376), S(196) + S(112) };
}

static RECT FmtChipRect(int i)
{
    int col = i % 4, row = i / 4;
    int cw = S(85), ch = S(42), gap = S(6);
    int x = S(208) + S(10) + col * (cw + gap);
    int y = S(196) + S(10) + row * (ch + gap);
    return RECT{ x, y, x + cw, y + ch };
}

static void PaintFmtPanel(HDC dc)
{
    RECT panel = FmtPanelRect();
    FillRound(dc, panel, S(10), C_PANEL);
    StrokeRound(dc, panel, S(10), C_BORDER, 1);

    for (int i = 0; i < kFmtCount; ++i)
    {
        RECT r = FmtChipRect(i);
        bool sel = (i == g_cfg.format);
        bool hot = (i == g_fmtChip);
        FillRound(dc, r, S(8), sel ? C_ACCENT : (hot ? RGB(45, 51, 60) : C_PANEL2));
        if (!sel)
            StrokeRound(dc, r, S(8), hot ? C_ACCENT : C_BORDER, 1);
        DrawTextIn(dc, kFmts[i].label, r, g_fCardSub, sel ? RGB(255, 255, 255) : C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
        DragAcceptFiles(hwnd, TRUE);
        return 0;

    case WM_PAINT:
        PaintUi(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL2);
        return (LRESULT)g_brPanel2;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (g_fmtOpen)
        {
            int chip = -1;
            for (int i = 0; i < kFmtCount; ++i)
            {
                RECT r = FmtChipRect(i);
                if (PtInRect(&r, pt)) { chip = i; break; }
            }
            if (chip != g_fmtChip)
            {
                g_fmtChip = chip;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            SetCursor(LoadCursorW(nullptr, chip >= 0 ? IDC_HAND : IDC_ARROW));
            TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            return 0;
        }

        int hit = HitTest(pt);
        if (hit != g_hover)
        {
            g_hover = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, hit != HID_NONE ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_MOUSELEAVE:
        g_hover = HID_NONE;
        if (g_fmtChip != -1) g_fmtChip = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };

        if (g_fmtOpen)
        {
            for (int i = 0; i < kFmtCount; ++i)
            {
                RECT r = FmtChipRect(i);
                if (PtInRect(&r, pt))
                {
                    g_cfg.format = i;
                    SaveSettings();
                    g_fmtOpen = false;
                    g_fmtChip = -1;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    SetStatus(FmtS(Tr(L"压缩格式已设为 %s，点蓝色按钮开始压缩"), { wstring(kFmts[i].label) }));
                    return 0;
                }
            }
            g_fmtOpen = false;
            g_fmtChip = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        int hit = HitTest(pt);
        if (hit == HID_FILE) PickFile();
        else if (hit == HID_FOLDER) PickFolder();
        else if (hit == HID_COMPRESS) StartWork(0);
        else if (hit == HID_FORMAT)
        {
            g_fmtOpen = true;
            g_fmtChip = g_cfg.format;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        else if (hit == HID_EXTRACT) StartWork(1);
        else if (hit == HID_LIST) StartWork(2);
        else if (hit == HID_REPAIR) StartWork(3);
        else if (hit == HID_SETTINGS) ShowSettings();
        else if (hit == HID_OPEN)
        {
            std::error_code ec;
            if (g_lastOutput.empty())
            {
                SetStatus(Tr(L"还没有结果，先压缩或解压一次吧"));
            }
            else if (fs::is_directory(fs::path(g_lastOutput), ec))
            {
                ShellExecuteW(nullptr, L"open", g_lastOutput.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            else
            {
                wstring arg = L"/select,\"" + g_lastOutput + L"\"";
                ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
            }
        }
        return 0;
    }

    case WM_DROPFILES:
    {
        HDROP drop = (HDROP)wp;
        wchar_t buf[1024] = {};
        if (DragQueryFileW(drop, 0, buf, 1024) > 0)
        {
            g_path = buf;
            std::error_code ec;
            bool folder = fs::is_directory(fs::path(g_path), ec);
            SetStatus((folder ? Tr(L"已选择文件夹：") : Tr(L"已选择文件：")) +
                      fs::path(g_path).filename().wstring() + Tr(L"，点上面的按钮开始"));
        }
        DragFinish(drop);
        return 0;
    }

    case WM_APP_LOG:
    {
        wstring* s = reinterpret_cast<wstring*>(lp);
        if (s)
        {
            AppendLog(*s);
            delete s;
        }
        return 0;
    }

    case WM_APP_DONE:
        g_busy = false;
        KillTimer(hwnd, 1);
        g_hasResult = (wp == 1);
        g_progress = 100;
        SetStatus(g_hasResult ? Tr(L"完成，点「打开位置」就能找到结果") : Tr(L"出错了，详情见下方日志"));
        return 0;

    case WM_TIMER:
        if (wp == 1 && g_busy)
        {
            g_progress = (g_progress + 6) % 100;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_DESTROY:
        DragAcceptFiles(hwnd, FALSE);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void CreateFonts()
{
    auto mk = [](int px, int weight) {
        return CreateFontW(-S(px), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    };
    g_fTitle = mk(26, FW_BOLD);
    g_fSub = mk(13, FW_NORMAL);
    g_fCard = mk(18, FW_SEMIBOLD);
    g_fCardSub = mk(13, FW_NORMAL);
    g_fBtn = mk(14, FW_SEMIBOLD);
    g_fStatus = mk(13, FW_NORMAL);
    g_fLog = mk(12, FW_NORMAL);
    g_fSetTitle = mk(20, FW_BOLD);
    g_fLabel = mk(14, FW_NORMAL);
}

// ---------------------------------------------------------------- 设置窗口

enum
{
    SID_LEVEL0 = 201, SID_LEVEL1, SID_LEVEL2,
    SID_OUT0, SID_OUT1, SID_CHANGE,
    SID_AUTOOPEN, SID_SAVE, SID_CANCEL, SID_RESET,
    SID_LANG0, SID_LANG1, SID_LANG2, SID_LANG3
};

// 语言选择条上显示的名字（各用自己语言写，不翻译）
static const wchar_t* kLangLabel[LANG_COUNT] =
{
    L"简体中文", L"繁體中文", L"English", L"日本語"
};

static const int SET_W = 600;
static const int SET_H = 520;

static HWND g_setWnd = nullptr;
static AppSettings g_cfgEdit;
static vector<Hotzone> g_setHot;
static int g_setHover = HID_NONE;
static bool g_setClassReady = false;

static void DrawSeg(HDC dc, RECT r, const wstring& text, bool selected)
{
    FillRound(dc, r, S(8), selected ? C_ACCENT : C_PANEL);
    if (!selected)
        StrokeRound(dc, r, S(8), C_BORDER, 1);
    DrawTextIn(dc, text, r, g_fCardSub, selected ? RGB(255, 255, 255) : C_TEXT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);
}

static void DrawSwitch(HDC dc, RECT r, bool on)
{
    int radius = (r.bottom - r.top) / 2;
    FillRound(dc, r, radius, on ? C_ACCENT : RGB(58, 64, 74));
    int d = (r.bottom - r.top) - S(6);
    int cy = (r.top + r.bottom) / 2 - d / 2;
    int cx = on ? (r.right - S(3) - d) : (r.left + S(3));
    RECT knob{ cx, cy, cx + d, cy + d };
    FillRound(dc, knob, d / 2, RGB(255, 255, 255));
}

static void BuildSetZones()
{
    g_setHot.clear();
    auto add = [](int l, int t, int rr, int b, int id)
    {
        Hotzone h;
        h.r = RECT{ S(l), S(t), S(rr), S(b) };
        h.id = id;
        g_setHot.push_back(h);
    };

    add(300, 126, 386, 158, SID_LEVEL0);
    add(390, 126, 476, 158, SID_LEVEL1);
    add(480, 126, 558, 158, SID_LEVEL2);

    add(300, 212, 426, 244, SID_OUT0);
    add(430, 212, 558, 244, SID_OUT1);

    add(512, 252, 558, 280, SID_CHANGE);
    add(508, 296, 568, 322, SID_AUTOOPEN);

    add(156, 356, 270, 390, SID_LANG0);
    add(274, 356, 388, 390, SID_LANG1);
    add(392, 356, 486, 390, SID_LANG2);
    add(490, 356, 564, 390, SID_LANG3);

    add(36, 470, 130, 506, SID_RESET);
    add(356, 470, 448, 506, SID_CANCEL);
    add(456, 470, 564, 506, SID_SAVE);
}

static int SetHitTest(POINT pt)
{
    for (const auto& h : g_setHot)
        if (pt.x >= h.r.left && pt.x < h.r.right && pt.y >= h.r.top && pt.y < h.r.bottom)
            return h.id;
    return HID_NONE;
}

static void PaintSet(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);

    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    DrawTextIn(dc, Tr(L"设置"), RECT{ S(36), S(16), rc.right - S(36), S(54) }, g_fSetTitle, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"这些选项保存在本机，下次打开依然有效"), RECT{ S(36), S(56), rc.right - S(36), S(80) },
               g_fSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    DrawTextIn(dc, Tr(L"压缩"), RECT{ S(36), S(90), rc.right - S(36), S(112) }, g_fLabel, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    FillRound(dc, RECT{ S(36), S(118), rc.right - S(36), S(120) }, 1, C_BORDER);

    DrawTextIn(dc, Tr(L"压缩强度"), RECT{ S(36), S(126), S(292), S(158) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawSeg(dc, RECT{ S(300), S(126), S(386), S(158) }, Tr(L"存储"), g_cfgEdit.level == 0);
    DrawSeg(dc, RECT{ S(390), S(126), S(476), S(158) }, Tr(L"标准"), g_cfgEdit.level == 1);
    DrawSeg(dc, RECT{ S(480), S(126), S(558), S(158) }, Tr(L"最大"), g_cfgEdit.level == 2);

    DrawTextIn(dc, Tr(L"输出"), RECT{ S(36), S(174), rc.right - S(36), S(196) }, g_fLabel, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    FillRound(dc, RECT{ S(36), S(200), rc.right - S(36), S(202) }, 1, C_BORDER);

    DrawTextIn(dc, Tr(L"压缩包保存位置"), RECT{ S(36), S(212), S(292), S(244) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawSeg(dc, RECT{ S(300), S(212), S(426), S(244) }, Tr(L"与源文件同目录"), g_cfgEdit.outMode == 0);
    DrawSeg(dc, RECT{ S(430), S(212), S(558), S(244) }, Tr(L"指定文件夹"), g_cfgEdit.outMode == 1);

    if (g_cfgEdit.outMode == 1)
    {
        wstring hint = g_cfgEdit.outDir.empty() ? Tr(L"还没有选择文件夹，点右边「更改」") : g_cfgEdit.outDir;
        DrawTextIn(dc, ShortName(hint, 54), RECT{ S(36), S(252), S(500), S(280) }, g_fCardSub, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        DrawTextIn(dc, Tr(L"更改"), RECT{ S(512), S(252), S(558), S(280) }, g_fCardSub,
                   g_setHover == SID_CHANGE ? C_ACCENT_HI : C_ACCENT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }

    DrawTextIn(dc, Tr(L"完成后自动打开结果位置"), RECT{ S(36), S(296), S(500), S(328) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawSwitch(dc, RECT{ S(508), S(298), S(568), S(324) }, g_cfgEdit.openAfter);

    // ---- 语言
    FillRound(dc, RECT{ S(36), S(344), rc.right - S(36), S(346) }, 1, C_BORDER);
    DrawTextIn(dc, Tr(L"语言"), RECT{ S(36), S(356), S(150), S(378) }, g_fLabel, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawSeg(dc, RECT{ S(156), S(356), S(270), S(390) }, kLangLabel[LANG_ZH_CN], g_cfgEdit.lang == LANG_ZH_CN);
    DrawSeg(dc, RECT{ S(274), S(356), S(388), S(390) }, kLangLabel[LANG_ZH_TW], g_cfgEdit.lang == LANG_ZH_TW);
    DrawSeg(dc, RECT{ S(392), S(356), S(486), S(390) }, kLangLabel[LANG_EN],    g_cfgEdit.lang == LANG_EN);
    DrawSeg(dc, RECT{ S(490), S(356), S(564), S(390) }, kLangLabel[LANG_JA],    g_cfgEdit.lang == LANG_JA);

    FillRound(dc, RECT{ S(36), S(446), rc.right - S(36), S(448) }, 1, C_BORDER);

    DrawTextIn(dc, Tr(L"恢复默认"), RECT{ S(36), S(470), S(150), S(506) }, g_fCardSub,
               g_setHover == SID_RESET ? C_ACCENT : C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT rCancel{ S(356), S(470), S(448), S(506) };
    FillRound(dc, rCancel, S(8), g_setHover == SID_CANCEL ? RGB(45, 51, 60) : C_PANEL);
    StrokeRound(dc, rCancel, S(8), C_BORDER, 1);
    DrawTextIn(dc, Tr(L"取消"), rCancel, g_fBtn, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    RECT rSave{ S(456), S(470), S(564), S(506) };
    FillRound(dc, rSave, S(8), g_setHover == SID_SAVE ? C_ACCENT_HI : C_ACCENT);
    DrawTextIn(dc, Tr(L"保存"), rSave, g_fBtn, RGB(255, 255, 255), DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    EndPaint(hwnd, &ps);
}

static void ChooseOutDir(HWND owner)
{
    BROWSEINFOW bi{};
    bi.hwndOwner = owner;
    bi.lpszTitle = Tr(L"选择压缩包的保存文件夹");
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (idl)
    {
        wchar_t buf[MAX_PATH] = {};
        if (SHGetPathFromIDListW(idl, buf))
        {
            g_cfgEdit.outDir = buf;
            g_cfgEdit.outMode = 1;
        }
        CoTaskMemFree(idl);
    }
}

static LRESULT CALLBACK SetProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
        PaintSet(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = SetHitTest(pt);
        if (hit != g_setHover)
        {
            g_setHover = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, hit != HID_NONE ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_MOUSELEAVE:
        g_setHover = HID_NONE;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = SetHitTest(pt);

        switch (hit)
        {
        case SID_LEVEL0: g_cfgEdit.level = 0; break;
        case SID_LEVEL1: g_cfgEdit.level = 1; break;
        case SID_LEVEL2: g_cfgEdit.level = 2; break;
        case SID_OUT0: g_cfgEdit.outMode = 0; break;
        case SID_OUT1:
            g_cfgEdit.outMode = 1;
            if (g_cfgEdit.outDir.empty())
                ChooseOutDir(hwnd);
            break;
        case SID_CHANGE: ChooseOutDir(hwnd); break;
        case SID_AUTOOPEN: g_cfgEdit.openAfter = !g_cfgEdit.openAfter; break;
        case SID_LANG0: g_cfgEdit.lang = LANG_ZH_CN; g_lang = LANG_ZH_CN; break;
        case SID_LANG1: g_cfgEdit.lang = LANG_ZH_TW; g_lang = LANG_ZH_TW; break;
        case SID_LANG2: g_cfgEdit.lang = LANG_EN;    g_lang = LANG_EN;    break;
        case SID_LANG3: g_cfgEdit.lang = LANG_JA;    g_lang = LANG_JA;    break;
        case SID_RESET:
        {
            int keepLang = g_cfg.lang;      // 恢复默认不把语言重置掉
            g_cfgEdit = AppSettings{};
            g_cfgEdit.lang = keepLang;
            g_lang = (Lang)keepLang;
            break;
        }
        case SID_CANCEL:
            g_lang = (Lang)g_cfg.lang;
            InvalidateRect(g_hwnd, nullptr, FALSE);
            DestroyWindow(hwnd);
            return 0;
        case SID_SAVE:
        {
            int oldLang = g_cfg.lang;
            g_cfg = g_cfgEdit;
            g_cfg.lang = g_cfgEdit.lang;
            g_lang = (Lang)g_cfg.lang;
            if (g_cfg.outMode == 1 && g_cfg.outDir.empty())
                g_cfg.outMode = 0;
            SaveSettings();
            {
                wchar_t tmp[16] = {};
                GetPrivateProfileStringW(L"general", L"level", L"?", tmp, 16, SettingsFile().c_str());
                Out(FmtS(Tr(L"[设置] 已保存到 %s（回读 level=%s）"),
                         { SettingsFile(), wstring(tmp) }));
            }
            // 换了语言：底栏状态行和设置窗标题要跟着变，日志里已经写下的旧语言内容保持原样
            if (oldLang != g_cfg.lang)
            {
                if (!g_busy)
                    g_status = g_hasResult ? Tr(L"完成，点「打开位置」就能找到结果")
                                           : Tr(L"把文件或文件夹拖到窗口里，或点下面的按钮开始");
                SetWindowTextW(hwnd, Tr(L"设置"));
            }
            InvalidateRect(g_hwnd, nullptr, FALSE);
            DestroyWindow(hwnd);
            return 0;
        }
        }

        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        g_setWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ShowSettings()
{
    if (g_setWnd)
    {
        SetForegroundWindow(g_setWnd);
        return;
    }

    g_cfgEdit = g_cfg;
    g_setHover = HID_NONE;
    BuildSetZones();

    HINSTANCE hinst = GetModuleHandleW(nullptr);

    if (!g_setClassReady)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = SetProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipSettings";
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        g_setClassReady = true;
    }

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT wr{ 0, 0, S(SET_W), S(SET_H) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;

    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    g_setWnd = CreateWindowExW(0, L"XiaoChenZipSettings", Tr(L"设置"), style, x, y, w, h,
                               g_hwnd, nullptr, hinst, nullptr);
    if (!g_setWnd)
        return;

    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(g_setWnd, 20, &darkTitle, sizeof(darkTitle));

    ShowWindow(g_setWnd, SW_SHOW);
    UpdateWindow(g_setWnd);

    EnableWindow(g_hwnd, FALSE);

    MSG msg;
    while (g_setWnd && GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
}

static int RunGui(const wchar_t* initialPath)
{
    g_guiMode = true;
    HINSTANCE hinst = GetModuleHandleW(nullptr);

    g_brBg = CreateSolidBrush(C_BG);
    g_brPanel = CreateSolidBrush(C_PANEL);
    g_brPanel2 = CreateSolidBrush(C_PANEL2);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = g_brBg;
    wc.lpszClassName = L"XiaoChenZipWindow";
    HICON appIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
    wc.hIcon = appIcon ? appIcon : LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr{ 0, 0, S(CLIENT_W), S(CLIENT_H) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);

    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    g_hwnd = CreateWindowExW(0, L"XiaoChenZipWindow", L"XiaoChen Zip",
                             style, x, y, w, h, nullptr, nullptr, hinst, nullptr);
    if (!g_hwnd) return 1;

    // 让标题栏跟随深色主题（Windows 10 2004 及以上支持）
    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(g_hwnd, 20, &darkTitle, sizeof(darkTitle));

    CreateFonts();
    LayoutZones();

    g_status = Tr(L"把文件或文件夹拖到窗口里，或点下面的按钮开始");

    g_edit = CreateWindowExW(0, L"EDIT", L"",
                             WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                             0, 0, 0, 0, g_hwnd, (HMENU)1, hinst, nullptr);
    SendMessageW(g_edit, WM_SETFONT, (WPARAM)g_fLog, TRUE);
    UpdateEditPosition(g_hwnd);
    AppendLog(FmtS(Tr(L"就绪。拖入文件或文件夹，或用上面的按钮选择，然后点「压缩为 %s」。"),
                   { wstring(CurFmt().label) }));

    if (initialPath && *initialPath)
    {
        g_path = initialPath;
        SetStatus(Tr(L"已选择：") + fs::path(g_path).filename().wstring());
    }

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

// ---------------------------------------------------------------- 入口

static bool ConsoleAvailable()
{
    if (AttachConsole(ATTACH_PARENT_PROCESS))
    {
        gOut = GetStdHandle(STD_OUTPUT_HANDLE);
        gIn = GetStdHandle(STD_INPUT_HANDLE);
        return true;
    }
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN)
    {
        gOut = h;
        return true;   // 输出被重定向到管道或文件，同样当作命令行模式
    }
    return false;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    LoadSettings();

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return 1;

    bool cli = (argc > 1) && ConsoleAvailable();

    if (!cli)
    {
        wstring init = (argc > 1) ? CleanPath(wstring(argv[1])) : wstring();
        LocalFree(argv);
        return RunGui(init.empty() ? nullptr : init.c_str());
    }

    // 先挑出 -f <格式>，剩下的都当普通位置参数
    wstring fmtArg;
    vector<wstring> pos;
    for (int i = 1; i < argc; ++i)
    {
        wstring a = CleanPath(wstring(argv[i]));
        if (a == L"-f" || a == L"--format")
        {
            if (i + 1 < argc) fmtArg = CleanPath(wstring(argv[++i]));
            continue;
        }
        pos.push_back(a);
    }

    if (!fmtArg.empty())
    {
        wstring low = fmtArg;
        for (auto& ch : low) ch = towlower(ch);
        int idx = -1;
        if (low == L"zip") idx = 0;
        else if (low == L"7z") idx = 1;
        else if (low == L"tar") idx = 2;
        else if (low == L"tgz" || low == L"tar.gz") idx = 3;
        else if (low == L"tbz2" || low == L"tar.bz2") idx = 4;
        else if (low == L"txz" || low == L"tar.xz") idx = 5;
        else if (low == L"tzst" || low == L"tar.zst") idx = 6;
        if (idx < 0)
        {
            Line(FmtS(Tr(L"不认识的格式：%s"), { fmtArg }));
            Usage();
            LocalFree(argv);
            return 1;
        }
        g_cfg.format = idx;
    }

    if (pos.empty())
    {
        Usage();
        LocalFree(argv);
        return 1;
    }

    wstring first = pos[0];

    if (first == L"-h" || first == L"--help" || first == L"/?")
    {
        Usage();
        LocalFree(argv);
        return 0;
    }

    if (first == L"-l")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = ListContent(fs::path(pos[1]));
        LocalFree(argv);
        return rc;
    }

    if (first == L"-x")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else
        {
            fs::path dest;
            if (pos.size() >= 3)
                dest = fs::path(pos[2]);
            rc = Extract(fs::path(pos[1]), dest);
        }
        LocalFree(argv);
        return rc;
    }

    if (first == L"-r")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = Repair(fs::path(pos[1]));
        LocalFree(argv);
        return rc;
    }

    fs::path out;
    if (pos.size() >= 2)
        out = fs::path(pos[1]);
    int rc = Compress(fs::path(first), out, true);
    LocalFree(argv);
    return rc;
}
