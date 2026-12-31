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
#include <gdiplus.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <functional>
#include <thread>
#include <map>
#include <set>
#include <numeric>
#include <atomic>
#include <mutex>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "winhttp.lib")

namespace fs = std::filesystem;
using std::wstring;
using std::vector;
using u64 = unsigned long long;

// 源码目录里放一个 setup.build 空文件再编，就得到「安装包」版本；
// 删掉它编出来的是普通程序（绿色版）。同一个 cpp，两份产物。
#if __has_include("setup.build")
#  define XZ_SETUP 1
#endif

// ---------------------------------------------------------------- 多语言
//
// 界面上的中文文案都以原文作为 key，运行时按当前语言查表换成对应文字。
// 查不到就原样返回中文，不至于出现空白按钮。

enum Lang
{
    LANG_ZH_CN = 0, LANG_ZH_TW, LANG_EN, LANG_JA,
    LANG_KO, LANG_FR, LANG_DE, LANG_ES, LANG_PT, LANG_RU,
    LANG_IT, LANG_AR, LANG_VI, LANG_ID, LANG_TR,
    LANG_COUNT
};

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

    // ---- 添加到压缩包（多选 + 压缩设置）
    { L"添加到压缩包", L"加入壓縮包", L"Add to archive", L"アーカイブに追加" },
    { L"压缩格式", L"壓縮格式", L"Format", L"形式" },
    { L"共 %s 种", L"共 %s 種", L"%s formats", L"全 %s 種類" },
    { L"保存位置", L"儲存位置", L"Save to", L"保存先" },
    { L"开始压缩", L"開始壓縮", L"Start", L"開始" },
    { L"设置好了就点「开始压缩」", L"設定好就點「開始壓縮」", L"Choose the options, then press Start", L"設定したら「開始」を押してください" },
    { L"把选中的 %s 个项目打进一个包", L"把選中的 %s 個項目打進一個包", L"Pack the %s selected items into one archive", L"選択した %s 個を 1 つのアーカイブにまとめます" },
    { L"压缩包放到哪个文件夹", L"壓縮包放到哪個資料夾", L"Which folder for the archive?", L"アーカイブの保存先フォルダ" },
    { L"＋ 添加文件", L"＋ 加入檔案", L"＋ Add files", L"＋ ファイルを追加" },
    { L"＋ 添加文件夹", L"＋ 加入資料夾", L"＋ Add folder", L"＋ フォルダを追加" },
    { L"＋ 多选文件", L"＋ 多選檔案", L"＋ Multi-select", L"＋ 複数選択" },
    { L"已选择 %s 个项目", L"已選擇 %s 個項目", L"%s items selected", L"%s 個を選択中" },
    { L"已选择 %s 个项目，点「压缩」一起打包", L"已選擇 %s 個項目，點「壓縮」一起打包", L"%s items selected — press Compress to pack them", L"%s 個を選択中。「圧縮」でまとめます" },
    { L"会一起打进同一个压缩包，格式和密码在点「压缩」后选", L"會一起打進同一個壓縮包，格式和密碼在點「壓縮」後選", L"They will go into one archive — format and password are set after clicking Compress", L"1 つのアーカイブにまとめます。形式とパスワードは「圧縮」で設定します" },
    { L"留空＝不加密；填了统一用 ZIP（AES-256）封装，解压时要输这个密码", L"留空＝不加密；填了統一用 ZIP（AES-256）封裝，解壓時要輸這個密碼", L"Empty = no encryption; a password forces ZIP with AES-256", L"空欄＝暗号化なし。入力すると ZIP（AES-256）で暗号化します" },
    { L"有同名项目，包内已自动加序号区分（原文件不动）", L"有同名項目，包內已自動加序號區分（原檔案不動）", L"Duplicate names found — they were numbered inside the archive (original files untouched)", L"同名の項目はアーカイブ内で連番を付けました（元ファイルは変更しません）" },
    { L"正在压缩 %s 个项目到一个包", L"正在壓縮 %s 個項目到一個包", L"Compressing %s items into one archive", L"%s 個を 1 つのアーカイブに圧縮中" },

    // ---- 自解压小窗
    { L"XiaoChen Zip 自解压", L"XiaoChen Zip 自解壓", L"XiaoChen Zip self-extract", L"XiaoChen Zip 自己解凍" },
    { L"解压到：", L"解壓到：", L"Extract to: ", L"展開先: " },
    { L"浏览…", L"瀏覽…", L"Browse…", L"参照…" },
    { L"留空就解到它旁边的同名文件夹", L"留空就解到它旁邊的同名資料夾", L"Leave it empty to unpack next to the EXE", L"空欄なら EXE の隣の同名フォルダーに展開します" },
    { L"留空＝解到旁边的同名文件夹", L"留空＝解到旁邊的同名資料夾", L"Empty = next to the EXE", L"空欄＝EXE の隣" },
    { L"解压到哪个文件夹", L"解壓到哪個資料夾", L"Which folder to extract into?", L"展開先フォルダー" },
    { L"开始解压", L"開始解壓", L"Extract", L"展開" },
    { L"解压中...", L"解壓中...", L"Extracting...", L"展開中..." },
    { L"正在解压，请稍等...", L"正在解壓，請稍等...", L"Extracting, please wait...", L"展開中です。しばらくお待ちください..." },
    { L"解压完成，正在打开文件夹", L"解壓完成，正在開啟資料夾", L"Done — opening the folder", L"完了。フォルダーを開いています" },
    { L"解压失败", L"解壓失敗", L"Extraction failed", L"展開に失敗しました" },
    { L"这个文件夹建不出来，换一个吧。", L"這個資料夾建不出來，換一個吧。", L"Cannot create that folder — try another one.", L"そのフォルダーを作成できません。別の場所を選んでください。" },
    { L"这个格式固定生成在源文件旁边，不用选位置", L"這個格式固定產生在來源檔案旁邊，不用選位置", L"This format is always saved next to the source file", L"この形式は元ファイルと同じ場所に保存されます" },

    // ---- 检查更新
    { L"检查更新", L"檢查更新", L"Check for updates", L"アップデートを確認" },
    { L"更新通道", L"更新通道", L"Update channel", L"更新チャンネル" },
    { L"内测版 + 正式版", L"內測版 + 正式版", L"Beta + stable", L"ベータ版＋正式版" },
    { L"只检测正式版", L"只檢測正式版", L"Stable only", L"正式版のみ" },
    { L"内测版和正式版都检查，能最早拿到新功能（可能不太稳）", L"內測版和正式版都檢查，能最早拿到新功能（可能不太穩）", L"Check both beta and stable builds: newest features first, slightly riskier", L"ベータ版と正式版の両方を確認。新機能をいち早く入手できます（やや不安定）" },
    { L"只检查正式版，稳定优先", L"只檢查正式版，穩定優先", L"Check stable builds only: stability first", L"正式版のみ確認。安定性を優先します" },
    { L"立即检查更新", L"立即檢查更新", L"Check now", L"今すぐ確認" },
    { L"项目主页", L"專案首頁", L"Project page", L"プロジェクトページ" },
    { L"当前版本 v%s", L"目前版本 v%s", L"Current version v%s", L"現在のバージョン v%s" },
    { L"检查更新失败：%s", L"檢查更新失敗：%s", L"Update check failed: %s", L"アップデート確認に失敗しました: %s" },
    { L"仓库里还没有发布任何版本。", L"儲存庫裡還沒有發布任何版本。", L"No release has been published yet.", L"まだリリースが公開されていません。" },
    { L"这个通道里还没有可用的版本。", L"這個通道裡還沒有可用的版本。", L"No release in this channel yet.", L"このチャンネルには利用できる版がありません。" },
    { L"已经是最新版本 (v%s)。", L"已經是最新版本 (v%s)。", L"You are on the latest version (v%s).", L"最新バージョンです (v%s)。" },
    { L"内测版", L"內測版", L"beta", L"ベータ版" },
    { L"正式版", L"正式版", L"stable release", L"正式版" },
    { L"发现新%s %s，当前是 v%s。\n\n现在打开发布页吗？", L"發現新%s %s，目前是 v%s。\n\n現在開啟發佈頁嗎？", L"New %s %s found (you have v%s).\n\nOpen the release page now?", L"新しい%s %s があります（現在 v%s）。\n\nリリースページを開きますか？" },

    // ---- 静默更新
    { L"发现新版本 v%s（当前 v%s）。\n\n现在自动更新吗？程序会自己关一下，下好替换掉、再自动打开，不用你下一步下一步地点。",
      L"發現新版本 v%s（目前 v%s）。\n\n現在自動更新嗎？程式會自己關一下，下載好替換掉、再自動開啟，不用一步步點。",
      L"Version v%s is available (you have v%s).\n\nUpdate automatically now? The app closes briefly, replaces itself, then reopens on its own.",
      L"新しいバージョン v%s があります（現在 v%s）。\n\n今すぐ自動更新しますか？アプリが一度閉じ、置き換えて自動で再起動します。" },
    { L"正在下载更新包…", L"正在下載更新套件…", L"Downloading the update...", L"アップデートをダウンロード中…" },
    { L"更新包下载失败：%s", L"更新套件下載失敗：%s", L"Update download failed: %s", L"アップデートのダウンロードに失敗しました: %s" },
    { L"下载好了，程序马上重启完成更新。", L"下載完成，程式馬上重新啟動完成更新。", L"Downloaded. The app will restart now to finish updating.", L"ダウンロード完了。まもなく再起動して更新を完了します。" },
    { L"更新已经就绪，但替换程序失败：%s", L"更新已就緒，但替換程式失敗：%s", L"Update is ready but replacing the program failed: %s", L"更新の準備はできましたが、置き換えに失敗しました: %s" },
    { L"这个版本没有可下载的安装包。", L"這個版本沒有可下載的安裝套件。", L"No downloadable package for this version.", L"このバージョンにはダウンロードできるパッケージがありません。" },

    // ---- 按内容识别格式
    { L"直接解没成，看文件内容它其实是 %s 格式，换个方式再试一次...", L"直接解沒成，看檔案內容它其實是 %s 格式，換個方式再試一次...", L"Direct extraction failed — the file content is actually %s, retrying that way...", L"そのままでは展開できませんでした。中身は %s 形式です。方法を変えて再試行します…" },
    { L"按真实格式解开了（这个包的扩展名和内容对不上）", L"按真實格式解開了（這個壓縮檔的副檔名和內容對不上）", L"Extracted using its real format (the file extension did not match its content)", L"実際の形式で展開しました（拡張子と中身が一致していません）" },

    // ---- 外观（深色 / 浅色）
    { L"外观", L"外觀", L"Appearance", L"外観" },
    { L"跟随系统", L"跟隨系統", L"Follow system", L"システムに合わせる" },
    { L"深色", L"深色", L"Dark", L"ダーク" },
    { L"浅色", L"淺色", L"Light", L"ライト" },
    { L"跟着 Windows 的「应用模式」走，系统换深色它也换", L"跟著 Windows 的「應用模式」走，系統換深色它也換", L"Follow Windows app mode: switches when the system does", L"Windows の「アプリモード」に従います。システムが切り替われば追従します" },
    { L"一直用深色，白天晚上都一样", L"一直用深色，白天晚上都一樣", L"Always dark, day and night", L"常にダーク。昼夜を問わず同じ見た目" },
    { L"一直用浅色，白天看着更清楚", L"一直用淺色，白天看著更清楚", L"Always light, easier to read in daylight", L"常にライト。明るい場所で見やすい" },

    // ---- 卸载
    { L"确定要卸载 XiaoChen Zip 吗？\n\n程序文件、开始菜单和桌面快捷方式、文件关联都会清掉，设置文件也一起删除。",
      L"確定要解除安裝 XiaoChen Zip 嗎？\n\n程式檔案、開始功能表和桌面捷徑、檔案關聯都會清掉，設定檔也一起刪除。",
      L"Uninstall XiaoChen Zip?\n\nProgram files, shortcuts, file associations and your settings will all be removed.",
      L"XiaoChen Zip をアンインストールしますか？\n\nプログラム、ショートカット、ファイル関連付け、設定もすべて削除されます。" },
    { L"卸载完成。", L"解除安裝完成。", L"Uninstall finished.", L"アンインストールが完了しました。" },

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

    // ---- 添加到压缩包（多选 + 压缩设置）
    { L"添加到压缩包", L"加入壓縮包", L"Add to archive", L"アーカイブに追加" },
    { L"压缩格式", L"壓縮格式", L"Format", L"形式" },
    { L"共 %s 种", L"共 %s 種", L"%s formats", L"全 %s 種類" },
    { L"保存位置", L"儲存位置", L"Save to", L"保存先" },
    { L"开始压缩", L"開始壓縮", L"Start", L"開始" },
    { L"设置好了就点「开始压缩」", L"設定好就點「開始壓縮」", L"Choose the options, then press Start", L"設定したら「開始」を押してください" },
    { L"把选中的 %s 个项目打进一个包", L"把選中的 %s 個項目打進一個包", L"Pack the %s selected items into one archive", L"選択した %s 個を 1 つのアーカイブにまとめます" },
    { L"压缩包放到哪个文件夹", L"壓縮包放到哪個資料夾", L"Which folder for the archive?", L"アーカイブの保存先フォルダ" },
    { L"＋ 添加文件", L"＋ 加入檔案", L"＋ Add files", L"＋ ファイルを追加" },
    { L"＋ 添加文件夹", L"＋ 加入資料夾", L"＋ Add folder", L"＋ フォルダを追加" },
    { L"已选择 %s 个项目", L"已選擇 %s 個項目", L"%s items selected", L"%s 個を選択中" },
    { L"已选择 %s 个项目，点「压缩」一起打包", L"已選擇 %s 個項目，點「壓縮」一起打包", L"%s items selected — press Compress to pack them", L"%s 個を選択中。「圧縮」でまとめます" },
    { L"会一起打进同一个压缩包，格式和密码在点「压缩」后选", L"會一起打進同一個壓縮包，格式和密碼在點「壓縮」後選", L"They will go into one archive — format and password are set after clicking Compress", L"1 つのアーカイブにまとめます。形式とパスワードは「圧縮」で設定します" },
    { L"留空＝不加密；填了统一用 ZIP（AES-256）封装，解压时要输这个密码", L"留空＝不加密；填了統一用 ZIP（AES-256）封裝，解壓時要輸這個密碼", L"Empty = no encryption; a password forces ZIP with AES-256", L"空欄＝暗号化なし。入力すると ZIP（AES-256）で暗号化します" },
    { L"有同名项目，包内已自动加序号区分（原文件不动）", L"有同名項目，包內已自動加序號區分（原檔案不動）", L"Duplicate names found — numbered inside the archive (original files untouched)", L"同名の項目はアーカイブ内で連番を付けました（元ファイルは変更しません）" },
    { L"正在压缩 %s 个项目到一个包", L"正在壓縮 %s 個項目到一個包", L"Compressing %s items into one archive", L"%s 個を 1 つのアーカイブに圧縮中" },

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

    // ---- v1.5 新增界面
    { L"文件预览", L"檔案預覽", L"Preview", L"プレビュー" },
    { L"病毒扫描", L"病毒掃描", L"Virus scan", L"ウイルススキャン" },
    { L"文本文件", L"文字檔案", L"Text file", L"テキストファイル" },
    { L"用系统程序打开", L"用系統程式開啟", L"Open with default app", L"既定のアプリで開く" },
    { L"关闭", L"關閉", L"Close", L"閉じる" },
    { L"正在扫描…", L"正在掃描…", L"Scanning…", L"スキャン中…" },
    { L"尚未扫描", L"尚未掃描", L"Not scanned yet", L"未スキャン" },
    { L"未发现威胁", L"未發現威脅", L"No threat found", L"脅威は検出されませんでした" },
    { L"发现威胁", L"發現威脅", L"Threat found", L"脅威を検出" },
    { L"微软引擎不可用", L"微軟引擎不可用", L"Defender engine unavailable", L"Defender エンジンが使えません" },
    { L"扫描未完成", L"掃描未完成", L"Scan incomplete", L"スキャン未完了" },
    { L"这个文件可能有害，仍要打开吗？", L"這個檔案可能有害，仍要開啟嗎？", L"This file may be harmful. Open it anyway?", L"このファイルは有害かもしれません。それでも開きますか？" },
    { L"再确认一次：真的要用系统程序运行它吗？", L"再確認一次：真的要用系統程式執行它嗎？", L"Confirm again: really run it with the system program?", L"もう一度確認：本当に既定のアプリで実行しますか？" },
    { L"输入密码", L"輸入密碼", L"Enter password", L"パスワードを入力" },
    { L"确定", L"確定", L"OK", L"OK" },
    { L"文件关联", L"檔案關聯", L"File association", L"ファイルの関連付け" },
    { L"压缩密码", L"壓縮密碼", L"Password", L"パスワード" },
    { L"留空＝不加密；填了就用 ZIP（AES-256）加密", L"留空＝不加密；填了就用 ZIP（AES-256）加密", L"Blank = no encryption; any text encrypts with ZIP (AES-256)", L"空欄なら暗号化なし。入力すると ZIP（AES-256）で暗号化" },
    { L"密码只在本次使用，不会写进设置", L"密碼只在本次使用，不會寫進設定", L"Used this session only — not saved", L"今回のみ有効。設定には保存されません" },
    { L"已注册 %s 种格式：右键压缩包能选「用 XiaoChen Zip 打开」，也能「解压到当前文件夹」", L"已註冊 %s 種格式：右鍵壓縮包能選「用 XiaoChen Zip 開啟」，也能「解壓到目前資料夾」", L"%s formats registered — right-click an archive for \"Open with XiaoChen Zip\" or \"Extract here\"", L"%s 形式を登録済み。右クリックメニューに「XiaoChen Zip で開く」「現在のフォルダーに展開」が出ます" },
    { L"还没注册。打开后，右键压缩包会多出本程序的选项（不抢系统默认）", L"還沒註冊。開啟後，右鍵壓縮包會多出本程式的選項（不搶系統預設）", L"Not registered yet. Turn it on to add XiaoChen Zip to the right-click menu (it will not take over the default)", L"未登録。オンにすると右クリックメニューに追加されます（既定には設定しません）" },
    { L"二进制文件（%s），下面是开头 4 KB 的十六进制内容", L"二進位檔案（%s），下面是開頭 4 KB 的十六進位內容", L"Binary file (%s) — first 4 KB shown as hex", L"バイナリファイル（%s）。先頭 4 KB を 16 進で表示" },
    { L"文件太大（%s），预览只做文字和图片，这么大的请解压后再看", L"檔案太大（%s），預覽只做文字和圖片，這麼大的請解壓後再看", L"File is large (%s); preview covers text and images only — extract it to view", L"ファイルが大きすぎます（%s）。プレビューはテキストと画像のみ。展開してから確認してください" },
    { L"读不了这个文件。", L"讀不了這個檔案。", L"Cannot read this file.", L"このファイルを読み取れません。" },
    { L"目录项，没有内容可以预览", L"目錄項，沒有內容可以預覽", L"Folder entry — nothing to preview", L"フォルダ項目のためプレビューできません" },
    { L"太大了，预览只显示前 24 MB", L"太大了，預覽只顯示前 24 MB", L"Too large — preview shows the first 24 MB only", L"大きすぎるため先頭 24 MB のみ表示" },

    // ---- 压缩强度新档位、新增可写格式、自解压 exe
    { L"快", L"快", L"Fast", L"高速" },
    { L"7Z 的快速模式：用 deflate 压，速度约快 4 倍，体积略大", L"7Z 的快速模式：用 deflate 壓，速度約快 4 倍，體積略大", L"7Z fast mode: deflate — about 4x faster, slightly larger", L"7Z 高速モード：deflate で約 4 倍速く、サイズは少し大きい" },
    { L"cpio 打包再 gzip 压缩，Bootloader 和嵌入式常用", L"cpio 打包再 gzip 壓縮，Bootloader 和嵌入式常用", L"cpio packaged then gzipped — common for bootloaders and embedded", L"cpio を gzip で固めた形式。組み込みでよく使われます" },
    { L"Java 程序包：内层就是 ZIP，Java 环境可直接运行", L"Java 程式包：內層就是 ZIP，Java 環境可直接執行", L"Java package: a ZIP inside, runs directly in a Java environment", L"Java パッケージ。中身は ZIP で Java 環境から直接実行できます" },
    { L"漫画电子书包：内层就是 ZIP，各类阅读器都认", L"漫畫電子書包：內層就是 ZIP，各類閱讀器都認", L"Comic book archive: a ZIP inside, most readers accept it", L"漫画アーカイブ。中身は ZIP で多くのビューアが対応" },
    { L"光盘镜像：Windows 能直接双击挂载成一张光盘", L"光碟映像：Windows 能直接雙擊掛載成一張光碟", L"Disc image: Windows can mount it by double-clicking", L"ディスクイメージ。Windows でダブルクリックしてマウントできます" },
    { L"macOS 的打包格式，带目录校验，跨平台可解", L"macOS 的打包格式，帶目錄校驗，跨平台可解", L"macOS package format with a table of contents — extractable anywhere", L"macOS のパッケージ形式。目次付きで他 OS でも展開可能" },
    { L"网页存档格式，给爬虫和档案馆用，只打包不压缩", L"網頁存檔格式，給爬蟲和檔案館用，只打包不壓縮", L"Web archive format for crawlers and archives — stored, not compressed", L"ウェブアーカイブ形式。クローラー向けで無圧縮です" },
    { L"自解压程序：双击就自己解到旁边的同名文件夹，像 7z 自解压那样", L"自解壓程式：雙擊就自己解到旁邊的同名資料夾，像 7z 自解壓那樣", L"Self-extracting EXE: double-click and it unpacks next to itself, like 7z SFX", L"自己解凍 EXE。ダブルクリックで隣の同名フォルダーに展開（7z SFX 風）" },
    { L"平均 %.1f MB/s", L"平均 %.1f MB/s", L"avg %.1f MB/s", L"平均 %.1f MB/s" },
    { L"平均 %.0f KB/s", L"平均 %.0f KB/s", L"avg %.0f KB/s", L"平均 %.0f KB/s" },
    { L"原始 %s  →  压缩后 %s    耗时 %s（%s）", L"原始 %s  →  壓縮後 %s    耗時 %s（%s）", L"%s → %s    took %s (%s)", L"%s → %s    所要 %s（%s）" },
    { L"提示：这个格式自带压缩，不支持「存储」档，已按标准强度压缩", L"提示：這個格式自帶壓縮，不支援「存儲」檔，已按標準強度壓縮", L"Note: this format always compresses; \"Store\" is ignored and Standard is used", L"注：この形式は常に圧縮されます。「無圧縮」は使えず標準で圧縮しました" },
    { L"正在生成自解压程序：%s", L"正在產生自解壓程式：%s", L"Building self-extracting EXE: %s", L"自己解凍 EXE を作成中：%s" },
    { L"自解压程序已生成", L"自解壓程式已產生", L"Self-extracting EXE created", L"自己解凍 EXE を作成しました" },
    { L"原始 %s  →  程序 %s    耗时 %s（%s）", L"原始 %s  →  程式 %s    耗時 %s（%s）", L"%s → EXE %s    took %s (%s)", L"%s → EXE %s    所要 %s（%s）" },
    { L"双击这个 exe 就会解到它旁边的同名文件夹，解完自动打开", L"雙擊這個 exe 就會解到它旁邊的同名資料夾，解完自動開啟", L"Double-click the EXE: it unpacks into a folder next to itself and opens it", L"EXE をダブルクリックすると隣の同名フォルダーに展開し、開きます" },
    { L"提醒：追加数据后这个 exe 没有数字签名，Windows 可能提示「未知发布者」", L"提醒：附加資料後這個 exe 沒有數位簽章，Windows 可能提示「未知發行者」", L"Note: appended data clears the signature, so Windows may say \"Unknown publisher\"", L"注意：追記により署名は無効になります（「不明な発行元」と表示される場合があります）" },
    { L"检测到自解压数据，目标目录：", L"偵測到自解壓資料，目標目錄：", L"Self-extracting data found. Target folder: ", L"自己解凍データを検出。展開先: " },
    { L"这是自解压程序，正在解压到它的文件夹...", L"這是自解壓程式，正在解壓到它的資料夾...", L"Self-extracting EXE — unpacking into its own folder...", L"自己解凍 EXE です。同じフォルダーに展開中..." },

    // ---- 内部日志
    { L"[设置] 已保存到 %s（回读 level=%s）", L"[設定] 已儲存到 %s（回讀 level=%s）", L"[settings] saved to %s (read back level=%s)", L"[設定] %s に保存（level=%s を確認）" },
};
static const int kTrCount = (int)(sizeof(kTr) / sizeof(kTr[0]));

static Lang g_lang = LANG_ZH_CN;

// 第二张表：以英文原句为 key，装的是另外 12 种语言的界面文字。
// 只覆盖界面上看得见的那些句子；日志类的长句子查不到就退回英文，不至于空白。
struct TrXRow
{
    const wchar_t* en;
    const wchar_t* ko; const wchar_t* fr; const wchar_t* de; const wchar_t* es;
    const wchar_t* pt; const wchar_t* ru; const wchar_t* it; const wchar_t* ar;
    const wchar_t* vi; const wchar_t* id; const wchar_t* th; const wchar_t* tr;
};

static const TrXRow kTrX[] =
{
    // ---- 主窗口
    { L"Lightweight archiver · just drop it in",
      L"가벼운 압축 도구 · 끌어다 놓으면 끝", L"Compresseur léger · déposez et c'est parti",
      L"Leichter Packer · einfach ablegen", L"Compresor ligero · solo arrástralo",
      L"Compactador leve · basta arrastar", L"Лёгкий архиватор · просто перетащите",
      L"Compressore leggero · basta trascinare", L"أداة ضغط خفيفة · اسحب الملف فقط",
      L"Trình nén gọn nhẹ · thả vào là xong", L"Pengompres ringan · cukup seret",
      L"โปรแกรมบีบอัดขนาดเบา · ลากมาวางได้เลย", L"Hafif arşivleyici · sürükleyin yeter" },

    { L"Settings",
      L"설정", L"Paramètres", L"Einstellungen", L"Ajustes", L"Configurações",
      L"Настройки", L"Impostazioni", L"الإعدادات", L"Cài đặt", L"Pengaturan",
      L"การตั้งค่า", L"Ayarlar" },

    { L"Drop files or folders here",
      L"여기에 파일이나 폴더를 놓으세요", L"Déposez fichiers ou dossiers ici",
      L"Dateien oder Ordner hier ablegen", L"Suelta archivos o carpetas aquí",
      L"Solte arquivos ou pastas aqui", L"Перетащите файлы или папки сюда",
      L"Trascina file o cartelle qui", L"أفلت الملفات أو المجلدات هنا",
      L"Thả tệp hoặc thư mục vào đây", L"Letakkan berkas atau folder di sini",
      L"วางไฟล์หรือโฟลเดอร์ที่นี่", L"Dosyaları veya klasörleri buraya bırakın" },

    { L"zip / 7z / rar / tar / gz / xz / self-extracting exe all work",
      L"zip / 7z / rar / tar / gz / xz / 자동 풀기 exe 모두 지원",
      L"zip / 7z / rar / tar / gz / xz / exe auto-extractible : tout passe",
      L"zip / 7z / rar / tar / gz / xz / selbstentpackende exe gehen alle",
      L"zip / 7z / rar / tar / gz / xz / exe autoextraíble, todo vale",
      L"zip / 7z / rar / tar / gz / xz / exe autoextraível, tudo serve",
      L"zip / 7z / rar / tar / gz / xz / самораспаковывающийся exe — всё подойдёт",
      L"zip / 7z / rar / tar / gz / xz / exe autoestraente: va bene tutto",
      L"zip / 7z / rar / tar / gz / xz / exe ذاتي الاستخراج كلها مدعومة",
      L"zip / 7z / rar / tar / gz / xz / exe tự giải nén đều được",
      L"zip / 7z / rar / tar / gz / xz / exe bongkar-sendiri semua bisa",
      L"zip / 7z / rar / tar / gz / xz / exe แตกไฟล์อัตโนมัติ ใช้ได้หมด",
      L"zip / 7z / rar / tar / gz / xz / kendinden açılan exe hepsi olur" },

    { L"Folder selected: ",
      L"선택한 폴더: ", L"Dossier sélectionné : ", L"Ordner gewählt: ", L"Carpeta: ",
      L"Pasta selecionada: ", L"Выбрана папка: ", L"Cartella scelta: ", L"المجلد المحدد: ",
      L"Thư mục đã chọn: ", L"Folder dipilih: ", L"โฟลเดอร์ที่เลือก: ", L"Seçilen klasör: " },

    { L"File selected: ",
      L"선택한 파일: ", L"Fichier sélectionné : ", L"Datei gewählt: ", L"Archivo: ",
      L"Arquivo selecionado: ", L"Выбран файл: ", L"File scelto: ", L"الملف المحدد: ",
      L"Tệp đã chọn: ", L"Berkas dipilih: ", L"ไฟล์ที่เลือก: ", L"Seçilen dosya: " },

    { L"＋ Choose file",
      L"＋ 파일 선택", L"＋ Choisir un fichier", L"＋ Datei wählen", L"＋ Elegir archivo",
      L"＋ Escolher arquivo", L"＋ Выбрать файл", L"＋ Scegli file", L"＋ اختيار ملف",
      L"＋ Chọn tệp", L"＋ Pilih berkas", L"＋ เลือกไฟล์", L"＋ Dosya seç" },

    { L"＋ Choose folder",
      L"＋ 폴더 선택", L"＋ Choisir un dossier", L"＋ Ordner wählen", L"＋ Elegir carpeta",
      L"＋ Escolher pasta", L"＋ Выбрать папку", L"＋ Scegli cartella", L"＋ اختيار مجلد",
      L"＋ Chọn thư mục", L"＋ Pilih folder", L"＋ เลือกโฟลเดอร์", L"＋ Klasör seç" },

    { L"Compress to ",
      L"압축: ", L"Compresser en ", L"Packen als ", L"Comprimir en ", L"Compactar em ",
      L"Сжать в ", L"Comprimi in ", L"اضغط بصيغة ", L"Nén thành ", L"Kompres ke ",
      L"บีบอัดเป็น ", L"Sıkıştır: " },

    { L"Extract",
      L"압축 풀기", L"Extraire", L"Entpacken", L"Extraer", L"Extrair", L"Извлечь",
      L"Estrai", L"استخراج", L"Giải nén", L"Ekstrak", L"แตกไฟล์", L"Çıkar" },

    { L"Contents",
      L"내용 보기", L"Contenu", L"Inhalt", L"Contenido", L"Conteúdo", L"Содержимое",
      L"Contenuto", L"المحتويات", L"Nội dung", L"Isi", L"ดูเนื้อหา", L"İçerik" },

    { L"Repair",
      L"복구", L"Réparer", L"Reparieren", L"Reparar", L"Reparar", L"Восстановить",
      L"Ripara", L"إصلاح", L"Sửa chữa", L"Perbaiki", L"ซ่อมแซม", L"Onar" },

    { L"Open folder",
      L"폴더 열기", L"Ouvrir le dossier", L"Ordner öffnen", L"Abrir carpeta",
      L"Abrir pasta", L"Открыть папку", L"Apri cartella", L"فتح المجلد",
      L"Mở thư mục", L"Buka folder", L"เปิดโฟลเดอร์", L"Klasörü aç" },

    { L"Preview",
      L"미리보기", L"Aperçu", L"Vorschau", L"Vista previa", L"Pré-visualizar",
      L"Просмотр", L"Anteprima", L"معاينة", L"Xem trước", L"Pratinjau",
      L"ดูตัวอย่าง", L"Önizleme" },

    { L"Virus scan",
      L"바이러스 검사", L"Analyse antivirus", L"Virenscan", L"Análisis de virus",
      L"Verificar vírus", L"Проверка на вирусы", L"Scansione virus",
      L"فحص الفيروسات", L"Quét virus", L"Pindai virus", L"สแกนไวรัส", L"Virüs taraması" },

    { L"Text file",
      L"텍스트 파일", L"Fichier texte", L"Textdatei", L"Archivo de texto",
      L"Arquivo de texto", L"Текстовый файл", L"File di testo", L"ملف نصي",
      L"Tệp văn bản", L"Berkas teks", L"ไฟล์ข้อความ", L"Metin dosyası" },

    { L"Open with default app",
      L"기본 앱으로 열기", L"Ouvrir avec l'app par défaut", L"Mit Standard-App öffnen",
      L"Abrir con la app predeterminada", L"Abrir com o app padrão",
      L"Открыть в программе по умолчанию", L"Apri con l'app predefinita",
      L"فتح بالتطبيق الافتراضي", L"Mở bằng ứng dụng mặc định",
      L"Buka dengan aplikasi default", L"เปิดด้วยโปรแกรมเริ่มต้น",
      L"Varsayılan uygulamayla aç" },

    { L"Scanning…",
      L"검사 중…", L"Analyse en cours…", L"Wird geprüft…", L"Analizando…",
      L"Verificando…", L"Проверка…", L"Scansione…", L"جارٍ الفحص…",
      L"Đang quét…", L"Memindai…", L"กำลังสแกน…", L"Taranıyor…" },

    { L"Not scanned yet",
      L"아직 검사 안 함", L"Pas encore analysé", L"Noch nicht geprüft", L"Sin analizar",
      L"Ainda não verificado", L"Ещё не проверено", L"Non ancora analizzato", L"لم يُفحص بعد",
      L"Chưa quét", L"Belum dipindai", L"ยังไม่ได้สแกน", L"Henüz taranmadı" },

    { L"No threat found",
      L"위협 없음", L"Aucune menace", L"Keine Bedrohung gefunden", L"Sin amenazas",
      L"Nenhuma ameaça", L"Угроз не найдено", L"Nessuna minaccia", L"لا تهديدات",
      L"Không phát hiện mối đe dọa", L"Tidak ada ancaman", L"ไม่พบภัยคุกคาม", L"Tehdit bulunmadı" },

    { L"Threat found",
      L"위협 발견", L"Menace détectée", L"Bedrohung gefunden", L"Amenaza detectada",
      L"Ameaça detectada", L"Обнаружена угроза", L"Minaccia rilevata", L"تم العثور على تهديد",
      L"Phát hiện mối đe dọa", L"Ancaman ditemukan", L"พบภัยคุกคาม", L"Tehdit bulundu" },

    { L"Defender engine unavailable",
      L"Defender 엔진 사용 불가", L"Moteur Defender indisponible", L"Defender-Engine nicht verfügbar",
      L"Motor Defender no disponible", L"Mecanismo Defender indisponível",
      L"Движок Defender недоступен", L"Motore Defender non disponibile",
      L"محرك Defender غير متاح", L"Bộ quét Defender không dùng được",
      L"Mesin Defender tidak tersedia", L"เอนจิน Defender ใช้งานไม่ได้",
      L"Defender motoru kullanılamıyor" },

    { L"Scan incomplete",
      L"검사 미완료", L"Analyse incomplète", L"Prüfung unvollständig", L"Análisis incompleto",
      L"Verificação incompleta", L"Проверка не завершена", L"Scansione incompleta",
      L"الفحص غير مكتمل", L"Quét chưa xong", L"Pemindaian belum selesai",
      L"สแกนไม่เสร็จ", L"Tarama tamamlanmadı" },

    { L"This file may be harmful. Open it anyway?",
      L"이 파일은 위험할 수 있습니다. 그래도 여시겠습니까?",
      L"Ce fichier peut être dangereux. L'ouvrir quand même ?",
      L"Diese Datei kann schädlich sein. Trotzdem öffnen?",
      L"Este archivo puede ser peligroso. ¿Abrirlo igualmente?",
      L"Este arquivo pode ser perigoso. Abrir mesmo assim?",
      L"Этот файл может быть опасен. Всё равно открыть?",
      L"Questo file può essere dannoso. Aprire comunque?",
      L"قد يكون هذا الملف خطيرًا. هل تريد فتحه على أي حال؟",
      L"Tệp này có thể có hại. Vẫn mở chứ?", L"Berkas ini mungkin berbahaya. Tetap buka?",
      L"ไฟล์นี้อาจเป็นอันตราย เปิดต่อหรือไม่", L"Bu dosya zararlı olabilir. Yine de açılsın mı?" },

    { L"Confirm again: really run it with the system program?",
      L"다시 확인: 정말 시스템 프로그램으로 실행하시겠습니까?",
      L"Confirmer encore : vraiment l'exécuter avec le programme système ?",
      L"Nochmals bestätigen: wirklich mit dem Systemprogramm ausführen?",
      L"Confirmar otra vez: ¿ejecutarlo realmente con el programa del sistema?",
      L"Confirmar de novo: executar mesmo com o programa do sistema?",
      L"Подтвердите ещё раз: действительно запустить системной программой?",
      L"Conferma di nuovo: eseguirlo davvero con il programma di sistema?",
      L"تأكيد مرة أخرى: هل تريد تشغيله ببرنامج النظام حقًا؟",
      L"Xác nhận lần nữa: thật sự chạy bằng chương trình hệ thống?",
      L"Konfirmasi lagi: benar-benar jalankan dengan program sistem?",
      L"ยืนยันอีกครั้ง จะเปิดด้วยโปรแกรมของระบบจริงหรือ",
      L"Bir daha onayla: gerçekten sistem programıyla çalıştırılsın mı?" },

    { L"Close",
      L"닫기", L"Fermer", L"Schließen", L"Cerrar", L"Fechar", L"Закрыть",
      L"Chiudi", L"إغلاق", L"Đóng", L"Tutup", L"ปิด", L"Kapat" },

    { L"Enter password",
      L"암호 입력", L"Saisir le mot de passe", L"Passwort eingeben",
      L"Introduce la contraseña", L"Digite a senha", L"Введите пароль",
      L"Inserisci la password", L"أدخل كلمة المرور", L"Nhập mật khẩu",
      L"Masukkan sandi", L"ใส่รหัสผ่าน", L"Parolayı girin" },

    { L"OK",
      L"확인", L"Valider", L"OK", L"Aceptar", L"OK", L"ОК", L"OK", L"موافق",
      L"Đồng ý", L"OK", L"ตกลง", L"Tamam" },

    { L"Cancel",
      L"취소", L"Annuler", L"Abbrechen", L"Cancelar", L"Cancelar", L"Отмена",
      L"Annulla", L"إلغاء", L"Hủy", L"Batal", L"ยกเลิก", L"İptal" },

    { L"Save",
      L"저장", L"Enregistrer", L"Speichern", L"Guardar", L"Salvar", L"Сохранить",
      L"Salva", L"حفظ", L"Lưu", L"Simpan", L"บันทึก", L"Kaydet" },

    { L"Reset",
      L"기본값", L"Réinitialiser", L"Zurücksetzen", L"Restablecer", L"Restaurar",
      L"Сбросить", L"Ripristina", L"استعادة", L"Khôi phục", L"Atur ulang",
      L"รีเซ็ต", L"Sıfırla" },

    { L"Change",
      L"변경", L"Changer", L"Ändern", L"Cambiar", L"Alterar", L"Изменить",
      L"Cambia", L"تغيير", L"Đổi", L"Ubah", L"เปลี่ยน", L"Değiştir" },

    { L"Password",
      L"암호", L"Mot de passe", L"Passwort", L"Contraseña", L"Senha", L"Пароль",
      L"Password", L"كلمة المرور", L"Mật khẩu", L"Sandi", L"รหัสผ่าน", L"Parola" },

    { L"File association",
      L"파일 연결", L"Association de fichiers", L"Dateizuordnung",
      L"Asociación de archivos", L"Associação de arquivos", L"Связь файлов",
      L"Associazione file", L"ربط الملفات", L"Liên kết tệp", L"Asosiasi berkas",
      L"เชื่อมโยงไฟล์", L"Dosya ilişkilendirme" },

    // ---- 状态行 / 日志抬头
    { L"Drop a file or folder into the window, or use a button below",
      L"창에 파일이나 폴더를 끌어다 놓거나 아래 버튼을 누르세요",
      L"Déposez un fichier ou un dossier dans la fenêtre, ou utilisez un bouton ci-dessous",
      L"Datei oder Ordner ins Fenster ziehen oder einen Button unten nutzen",
      L"Arrastra un archivo o carpeta a la ventana o usa un botón abajo",
      L"Arraste um arquivo ou pasta para a janela ou use um botão abaixo",
      L"Перетащите файл или папку в окно либо нажмите кнопку ниже",
      L"Trascina un file o una cartella nella finestra, oppure usa un pulsante sotto",
      L"اسحب ملفًا أو مجلدًا إلى النافذة أو استخدم زرًا بالأسفل",
      L"Thả tệp hoặc thư mục vào cửa sổ, hoặc dùng nút bên dưới",
      L"Seret berkas atau folder ke jendela, atau pakai tombol di bawah",
      L"ลากไฟล์หรือโฟลเดอร์เข้าวินโดว์ หรือกดปุ่มด้านล่าง",
      L"Dosyayı veya klasörü pencereye bırakın ya da aşağıdaki düğmeyi kullanın" },

    { L"Selected: ",
      L"선택: ", L"Sélection : ", L"Gewählt: ", L"Elegido: ", L"Selecionado: ",
      L"Выбрано: ", L"Scelto: ", L"المحدد: ", L"Đã chọn: ", L"Dipilih: ",
      L"ที่เลือก: ", L"Seçilen: " },

    { L"Pick or drop a file / folder first",
      L"먼저 파일이나 폴더를 선택하거나 끌어다 놓으세요",
      L"Choisissez ou déposez d'abord un fichier / dossier",
      L"Bitte zuerst eine Datei oder einen Ordner wählen oder ablegen",
      L"Primero elige o arrastra un archivo / carpeta",
      L"Primeiro escolha ou arraste um arquivo / pasta",
      L"Сначала выберите или перетащите файл или папку",
      L"Prima scegli o trascina un file / cartella",
      L"اختر أو أفلت ملفًا أو مجلدًا أولًا",
      L"Hãy chọn hoặc thả tệp / thư mục trước",
      L"Pilih atau seret berkas / folder dulu",
      L"เลือกหรือลากไฟล์ / โฟลเดอร์ก่อน",
      L"Önce bir dosya / klasör seçin veya bırakın" },

    { L"Compressing (%s)...",
      L"압축 중 (%s)...", L"Compression (%s)...", L"Packen (%s)...",
      L"Comprimiendo (%s)...", L"Compactando (%s)...", L"Сжатие (%s)...",
      L"Compressione (%s)...", L"جارٍ الضغط (%s)...", L"Đang nén (%s)...",
      L"Mengompres (%s)...", L"กำลังบีบอัด (%s)...", L"Sıkıştırılıyor (%s)..." },

    { L"Extracting...",
      L"압축 푸는 중...", L"Extraction...", L"Entpacken...", L"Extrayendo...",
      L"Extraindo...", L"Извлечение...", L"Estrazione...", L"جارٍ الاستخراج...",
      L"Đang giải nén...", L"Mengekstrak...", L"กำลังแตกไฟล์...", L"Çıkarılıyor..." },

    { L"Repairing...",
      L"복구 중...", L"Réparation...", L"Reparieren...", L"Reparando...",
      L"Reparando...", L"Восстановление...", L"Riparazione...", L"جارٍ الإصلاح...",
      L"Đang sửa...", L"Memperbaiki...", L"กำลังซ่อมแซม...", L"Onarılıyor..." },

    { L"Reading archive...",
      L"압축 파일 읽는 중...", L"Lecture de l'archive...", L"Archiv wird gelesen...",
      L"Leyendo archivo...", L"Lendo arquivo...", L"Чтение архива...",
      L"Lettura archivio...", L"جارٍ قراءة الأرشيف...", L"Đang đọc tệp nén...",
      L"Membaca arsip...", L"กำลังอ่านไฟล์...", L"Arşiv okunuyor..." },

    { L"Format set to %s — press the blue button to start",
      L"%s(으)로 설정됨 — 파란 버튼을 누르세요", L"Format : %s — cliquez sur le bouton bleu",
      L"Format: %s — blauen Button drücken", L"Formato: %s — pulsa el botón azul",
      L"Formato: %s — clique no botão azul", L"Формат: %s — нажмите синюю кнопку",
      L"Formato: %s — premi il pulsante blu", L"الصيغة: %s — اضغط الزر الأزرق",
      L"Định dạng: %s — nhấn nút xanh", L"Format: %s — tekan tombol biru",
      L"รูปแบบ: %s — กดปุ่มสีน้ำเงิน", L"Biçim: %s — mavi düğmeye basın" },

    { L"No result yet — compress or extract something first",
      L"아직 결과가 없습니다. 먼저 압축이나 압축 풀기를 하세요",
      L"Aucun résultat — compressez ou extrayez d'abord",
      L"Noch kein Ergebnis — zuerst packen oder entpacken",
      L"Sin resultado: comprime o extrae algo primero",
      L"Sem resultado: compacte ou extraia algo primeiro",
      L"Результата пока нет — сначала сожмите или распакуйте",
      L"Nessun risultato: comprimi o estrai qualcosa prima",
      L"لا نتيجة بعد — اضغط أو استخرج شيئًا أولًا",
      L"Chưa có kết quả — hãy nén hoặc giải nén trước",
      L"Belum ada hasil — kompres atau ekstrak dulu",
      L"ยังไม่มีผลลัพธ์ — บีบอัดหรือแตกไฟล์ก่อน",
      L"Henüz sonuç yok — önce sıkıştırın veya çıkarın" },

    { L", press a button above to start",
      L", 위 버튼을 눌러 시작하세요", L", appuyez sur un bouton ci-dessus",
      L", oben einen Button drücken", L", pulsa un botón arriba",
      L", clique num botão acima", L", нажмите кнопку выше", L", premi un pulsante sopra",
      L"، اضغط زرًا بالأعلى", L", nhấn nút phía trên để bắt đầu",
      L", tekan tombol di atas", L", กดปุ่มด้านบนเพื่อเริ่ม",
      L", başlamak için yukarıdaki düğmeye basın" },

    { L"Done — use \"Open folder\" to find the result",
      L"완료 — 결과는 「폴더 열기」에서 확인하세요", L"Terminé — voir « Ouvrir le dossier »",
      L"Fertig — Ergebnis über „Ordner öffnen“", L"Listo — usa «Abrir carpeta»",
      L"Pronto — use «Abrir pasta»", L"Готово — результат в «Открыть папку»",
      L"Fatto — usa «Apri cartella»", L"تم — استخدم «فتح المجلد»",
      L"Xong — mở bằng «Mở thư mục»", L"Selesai — pakai «Buka folder»",
      L"เสร็จแล้ว — ใช้ «เปิดโฟลเดอร์»", L"Bitti — «Klasörü aç» ile bulun" },

    { L"Something went wrong — see the log below",
      L"문제가 발생했습니다 — 아래 로그를 보세요", L"Une erreur est survenue — voir le journal",
      L"Fehler aufgetreten — siehe Protokoll unten", L"Algo salió mal — mira el registro abajo",
      L"Algo deu errado — veja o log abaixo", L"Что-то пошло не так — см. журнал ниже",
      L"Qualcosa è andato storto — vedi il log", L"حدث خطأ — راجع السجل أدناه",
      L"Có lỗi — xem nhật ký bên dưới", L"Terjadi masalah — lihat log di bawah",
      L"เกิดข้อผิดพลาด — ดูบันทึกด้านล่าง", L"Bir sorun oluştu — aşağıdaki günlüğe bakın" },

    { L"Ready. Drop a file or folder, or use the buttons above, then press \"Compress to %s\".",
      L"준비됨. 파일이나 폴더를 끌어다 놓거나 위 버튼으로 고른 뒤 「압축: %s」를 누르세요.",
      L"Prêt. Déposez un fichier ou dossier, ou utilisez les boutons, puis « Compresser en %s ».",
      L"Bereit. Datei oder Ordner ablegen oder oben wählen, dann „Packen als %s“.",
      L"Listo. Suelta un archivo o carpeta, o usa los botones, y pulsa «Comprimir en %s».",
      L"Pronto. Solte um arquivo ou pasta, ou use os botões, e clique em «Compactar em %s».",
      L"Готово. Перетащите файл или папку либо выберите кнопками и нажмите «Сжать в %s».",
      L"Pronto. Trascina un file o cartella, o usa i pulsanti, poi «Comprimi in %s».",
      L"جاهز. أفلت ملفًا أو مجلدًا أو استخدم الأزرار ثم اضغط «اضغط بصيغة %s».",
      L"Sẵn sàng. Thả tệp hoặc thư mục, hoặc dùng nút, rồi nhấn «Nén thành %s».",
      L"Siap. Seret berkas atau folder, atau pakai tombol, lalu «Kompres ke %s».",
      L"พร้อมแล้ว ลากไฟล์หรือโฟลเดอร์ หรือใช้ปุ่มด้านบน แล้วกด «บีบอัดเป็น %s»",
      L"Hazır. Dosya veya klasör bırakın ya da düğmeleri kullanın, sonra «Sıkıştır: %s»." },

    // ---- 文件对话框
    { L"Archives",
      L"압축 파일", L"Archives", L"Archive", L"Archivos comprimidos", L"Arquivos",
      L"Архивы", L"Archivi", L"الملفات المضغوطة", L"Tệp nén", L"Arsip",
      L"ไฟล์บีบอัด", L"Arşivler" },

    { L"All files",
      L"모든 파일", L"Tous les fichiers", L"Alle Dateien", L"Todos los archivos",
      L"Todos os arquivos", L"Все файлы", L"Tutti i file", L"كل الملفات",
      L"Tất cả tệp", L"Semua berkas", L"ไฟล์ทั้งหมด", L"Tüm dosyalar" },

    { L"Choose a file",
      L"처리할 파일 선택", L"Choisir un fichier", L"Datei wählen", L"Elige un archivo",
      L"Escolha um arquivo", L"Выберите файл", L"Scegli un file", L"اختر ملفًا",
      L"Chọn tệp", L"Pilih berkas", L"เลือกไฟล์", L"Dosya seç" },

    { L"Choose a folder to compress",
      L"압축할 폴더 선택", L"Choisir un dossier à compresser", L"Zu packenden Ordner wählen",
      L"Elige una carpeta para comprimir", L"Escolha uma pasta para compactar",
      L"Выберите папку для сжатия", L"Scegli una cartella da comprimere",
      L"اختر مجلدًا للضغط", L"Chọn thư mục để nén", L"Pilih folder untuk dikompres",
      L"เลือกโฟลเดอร์ที่จะบีบอัด", L"Sıkıştırılacak klasörü seç" },

    { L"Choose the output folder",
      L"저장할 폴더 선택", L"Choisir le dossier de sortie", L"Zielordner wählen",
      L"Elige la carpeta de destino", L"Escolha a pasta de saída",
      L"Выберите папку для сохранения", L"Scegli la cartella di output",
      L"اختر مجلد الحفظ", L"Chọn thư mục lưu", L"Pilih folder tujuan",
      L"เลือกโฟลเดอร์บันทึก", L"Kayıt klasörünü seç" },

    // ---- 设置窗口
    { L"Saved on this PC and remembered next time",
      L"이 PC에 저장되어 다음에도 유지됩니다", L"Enregistré sur ce PC, conservé la prochaine fois",
      L"Auf diesem PC gespeichert, beim nächsten Mal wieder da",
      L"Guardado en este PC y se recuerda la próxima vez",
      L"Salvo neste PC e lembrado na próxima vez",
      L"Сохраняется на этом ПК и запоминается",
      L"Salvato su questo PC, ricordato la prossima volta",
      L"يُحفظ على هذا الجهاز ويُتذكر لاحقًا",
      L"Lưu trên máy này và nhớ cho lần sau", L"Disimpan di PC ini dan diingat lain kali",
      L"บันทึกในเครื่องนี้และจำไว้ครั้งหน้า", L"Bu PC'de saklanır, sonraki açılışta hatırlanır" },

    { L"Compression",
      L"압축", L"Compression", L"Komprimierung", L"Compresión", L"Compactação",
      L"Сжатие", L"Compressione", L"الضغط", L"Nén", L"Kompresi", L"การบีบอัด",
      L"Sıkıştırma" },

    { L"Output",
      L"출력", L"Sortie", L"Ausgabe", L"Salida", L"Saída", L"Вывод", L"Output",
      L"المخرجات", L"Đầu ra", L"Keluaran", L"เอาต์พุต", L"Çıktı" },

    { L"Language",
      L"언어", L"Langue", L"Sprache", L"Idioma", L"Idioma", L"Язык", L"Lingua",
      L"اللغة", L"Ngôn ngữ", L"Bahasa", L"ภาษา", L"Dil" },

    { L"Level",
      L"압축 수준", L"Niveau", L"Stufe", L"Nivel", L"Nível", L"Уровень", L"Livello",
      L"المستوى", L"Mức nén", L"Tingkat", L"ระดับ", L"Düzey" },

    { L"Store",
      L"무압축", L"Stocker", L"Speichern", L"Guardar", L"Armazenar", L"Без сжатия",
      L"Solo archivia", L"بلا ضغط", L"Chỉ lưu", L"Simpan", L"ไม่บีบอัด",
      L"Sadece paketle" },

    { L"Standard",
      L"표준", L"Standard", L"Standard", L"Estándar", L"Padrão", L"Стандарт",
      L"Standard", L"قياسي", L"Tiêu chuẩn", L"Standar", L"มาตรฐาน", L"Standart" },

    { L"Maximum",
      L"최대", L"Maximum", L"Maximum", L"Máximo", L"Máximo", L"Максимум",
      L"Massimo", L"أقصى", L"Tối đa", L"Maksimum", L"สูงสุด", L"Maksimum" },

    { L"Save archive to",
      L"저장 위치", L"Enregistrer sous", L"Speichern unter", L"Guardar en",
      L"Salvar em", L"Сохранять в", L"Salva in", L"حفظ في", L"Lưu vào",
      L"Simpan ke", L"บันทึกไปที่", L"Kaydet" },

    { L"Source folder",
      L"원본과 같은 곳", L"Dossier source", L"Quellordner", L"Carpeta de origen",
      L"Pasta de origem", L"Рядом с исходником", L"Cartella sorgente", L"مجلد المصدر",
      L"Cùng thư mục gốc", L"Folder asal", L"โฟลเดอร์ต้นทาง", L"Kaynak klasör" },

    { L"Custom folder",
      L"지정 폴더", L"Dossier choisi", L"Eigener Ordner", L"Carpeta elegida",
      L"Pasta escolhida", L"Своя папка", L"Cartella scelta", L"مجلد مخصص",
      L"Thư mục chỉ định", L"Folder pilihan", L"โฟลเดอร์ที่กำหนด", L"Seçili klasör" },

    { L"Open the result when done",
      L"완료 후 결과 열기", L"Ouvrir le résultat à la fin", L"Ergebnis danach öffnen",
      L"Abrir el resultado al terminar", L"Abrir o resultado ao terminar",
      L"Открывать результат по завершении", L"Apri il risultato alla fine",
      L"فتح النتيجة بعد الانتهاء", L"Mở kết quả khi xong", L"Buka hasil setelah selesai",
      L"เปิดผลลัพธ์เมื่อเสร็จ", L"Bitince sonucu aç" },
};
static const int kTrXCount = (int)(sizeof(kTrX) / sizeof(kTrX[0]));

static const wchar_t* Tr(const wchar_t* zh)
{
    if (zh == nullptr) return L"";
    if (g_lang == LANG_ZH_CN) return zh;

    for (int i = 0; i < kTrCount; ++i)
    {
        if (wcscmp(kTr[i].zh, zh) != 0) continue;

        if (g_lang == LANG_ZH_TW) return kTr[i].tw;
        if (g_lang == LANG_EN)    return kTr[i].en;
        if (g_lang == LANG_JA)    return kTr[i].ja;

        // 其余语言：先拿英文当桥，再查扩展表，查不到就显示英文
        const wchar_t* en = kTr[i].en;
        for (int j = 0; j < kTrXCount; ++j)
        {
            if (wcscmp(kTrX[j].en, en) != 0) continue;
            switch (g_lang)
            {
            case LANG_KO: return kTrX[j].ko;
            case LANG_FR: return kTrX[j].fr;
            case LANG_DE: return kTrX[j].de;
            case LANG_ES: return kTrX[j].es;
            case LANG_PT: return kTrX[j].pt;
            case LANG_RU: return kTrX[j].ru;
            case LANG_IT: return kTrX[j].it;
            case LANG_AR: return kTrX[j].ar;
            case LANG_VI: return kTrX[j].vi;
            case LANG_ID: return kTrX[j].id;
            default:      return kTrX[j].tr;
            }
        }
        return en;
    }
    return zh;   // 表里没有这句，原样显示中文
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

// 引擎往管道里一次性吐出来的一堆字节，可能 UTF-8 也可能 GBK（中文路径常见）
static wstring DecodeConsole(const std::string& raw)
{
    if (raw.empty()) return wstring();
    int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                  raw.c_str(), (int)raw.size(), nullptr, 0);
    if (len > 0)
    {
        wstring w((size_t)len, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                            raw.c_str(), (int)raw.size(), w.data(), len);
        return w;
    }
    len = MultiByteToWideChar(CP_ACP, 0, raw.c_str(), (int)raw.size(), nullptr, 0);
    if (len > 0)
    {
        wstring w((size_t)len, L'\0');
        MultiByteToWideChar(CP_ACP, 0, raw.c_str(), (int)raw.size(), w.data(), len);
        return w;
    }
    return wstring();
}

// 跑的同一个隐藏进程；cb 不为空时，每来一整行就回一次（压缩解压靠它数进度）
static bool RunHiddenEx(const wstring& cmdline, int& exitCode, wstring& output,
                        void (*cb)(const wstring&, void*), void* user)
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
    std::string pend;
    char buf[8192];
    DWORD got = 0;
    while (ReadFile(rd, buf, sizeof(buf), &got, nullptr) && got > 0)
    {
        raw.append(buf, (size_t)got);
        if (!cb) continue;
        pend.append(buf, (size_t)got);
        size_t cut = pend.find_last_of('\n');
        if (cut == std::string::npos) continue;
        std::string block = pend.substr(0, cut + 1);
        pend.erase(0, cut + 1);
        size_t i = 0;
        while (i < block.size())
        {
            size_t j = block.find('\n', i);
            if (j == std::string::npos) break;
            std::string ln = block.substr(i, j - i);
            i = j + 1;
            while (!ln.empty() && ln.back() == '\r') ln.pop_back();
            if (!ln.empty()) cb(DecodeConsole(ln), user);
        }
    }
    if (cb && !pend.empty())
    {
        while (!pend.empty() && pend.back() == '\r') pend.pop_back();
        if (!pend.empty()) cb(DecodeConsole(pend), user);
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    exitCode = (int)code;

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(rd);

    output = DecodeConsole(raw);
    return true;
}

static bool RunHidden(const wstring& cmdline, int& exitCode, wstring& output)
{
    return RunHiddenEx(cmdline, exitCode, output, nullptr, nullptr);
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

// 按扩展名猜这个文件好不好压（1.0 = 基本压不动）。压缩进度要靠它反推读了多少。
static double RatioForExt(const wstring& extIn)
{
    wstring e = extIn;
    for (auto& c : e) c = towlower(c);
    static const wchar_t* kPacked[] = {
        L".zip", L".7z", L".rar", L".gz", L".bz2", L".xz", L".zst", L".lz", L".lzma", L".cab",
        L".iso", L".img", L".jpg", L".jpeg", L".png", L".gif", L".webp", L".heic", L".avif",
        L".mp4", L".mkv", L".avi", L".mov", L".wmv", L".flv", L".webm", L".m4v", L".ts",
        L".mp3", L".aac", L".flac", L".m4a", L".ogg", L".opus", L".wma",
        L".docx", L".xlsx", L".pptx", L".pdf", L".apk", L".jar", L".epub", L".exe", L".dll",
        L".msi", L".woff", L".woff2", L".ttf", L".otf", L".psd"
    };
    static const wchar_t* kText[] = {
        L".txt", L".csv", L".log", L".json", L".xml", L".html", L".htm", L".md", L".c", L".cpp",
        L".h", L".hpp", L".py", L".js", L".css", L".sql", L".ini", L".bat", L".ps1", L".yml", L".yaml"
    };
    for (auto p : kPacked) if (e == p) return 1.0;
    for (auto p : kText)   if (e == p) return 0.30;
    if (e == L".bmp" || e == L".tif" || e == L".tiff" || e == L".wav" || e == L".aiff") return 0.80;
    return 0.62;
}

// 跟 FolderStats 一样量体积，顺便按扩展名估一个整体压缩比
static u64 FolderStatsX(const fs::path& p, u64& fileCount, double& rNum, double& rDen)
{
    u64 total = 0;
    std::error_code ec;
    fs::recursive_directory_iterator it(p, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec))
    {
        std::error_code fec;
        if (it->is_regular_file(fec))
        {
            u64 sz = (u64)it->file_size(fec);
            total += sz;
            ++fileCount;
            double r = RatioForExt(it->path().extension().wstring());
            rNum += (double)sz * r;
            rDen += (double)sz;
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
    unsigned flags = 0;     // 中央目录里的通用标志位（bit0 = 加密）
    unsigned crc = 0;       // 条目的 CRC32，用来判断两个条目内容是否可能相同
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
        e.flags = Rd16(cd, pos + 8);
        e.crc = Rd32(cd, pos + 16);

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
    int     level = 1;          // 0 存储(不压缩)  1 快  2 标准  3 最大
    int     outMode = 0;        // 0 与源文件放一起  1 统一放到指定目录
    wstring outDir;
    bool    openAfter = true;   // 完成后自动打开结果位置
    int     format = 0;         // 默认压缩格式（kFmts 下标，0 是 ZIP）
    int     lang = 0;           // 界面语言（Lang 枚举）
    int     updateChannel = 0;  // 0 内测版+正式版都检查  1 只检查正式版
    int     theme = 0;          // 0 跟随系统  1 深色  2 浅色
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
    if (code == L"ko")   return LANG_KO;
    if (code == L"fr")   return LANG_FR;
    if (code == L"de")   return LANG_DE;
    if (code == L"es")   return LANG_ES;
    if (code == L"pt")   return LANG_PT;
    if (code == L"ru")   return LANG_RU;
    if (code == L"it")   return LANG_IT;
    if (code == L"ar")   return LANG_AR;
    if (code == L"vi")   return LANG_VI;
    if (code == L"id")   return LANG_ID;
    if (code == L"tr")   return LANG_TR;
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
    case LANG_KOREAN:   return LANG_KO;
    case LANG_FRENCH:   return LANG_FR;
    case LANG_GERMAN:   return LANG_DE;
    case LANG_SPANISH:  return LANG_ES;
    case LANG_PORTUGUESE: return LANG_PT;
    case LANG_RUSSIAN:  return LANG_RU;
    case LANG_ITALIAN:  return LANG_IT;
    case LANG_ARABIC:   return LANG_AR;
    case LANG_VIETNAMESE: return LANG_VI;
    case LANG_INDONESIAN: return LANG_ID;
    case LANG_TURKISH:  return LANG_TR;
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

    bool freshFile = !fs::exists(fs::path(file));

    g_cfg.level = (int)GetPrivateProfileIntW(L"general", L"level", 1, file.c_str());
    g_cfg.outMode = (int)GetPrivateProfileIntW(L"general", L"outMode", 0, file.c_str());
    g_cfg.openAfter = GetPrivateProfileIntW(L"general", L"openAfter", 1, file.c_str()) != 0;
    g_cfg.format = (int)GetPrivateProfileIntW(L"general", L"format", 0, file.c_str());
    g_cfg.updateChannel = (int)GetPrivateProfileIntW(L"general", L"updateChannel", 0, file.c_str());
    if (g_cfg.updateChannel != 1) g_cfg.updateChannel = 0;
    g_cfg.theme = (int)GetPrivateProfileIntW(L"general", L"theme", 0, file.c_str());
    if (g_cfg.theme < 0 || g_cfg.theme > 2) g_cfg.theme = 0;

    wchar_t buf[MAX_PATH * 2] = {};
    GetPrivateProfileStringW(L"general", L"outDir", L"", buf, MAX_PATH * 2, file.c_str());
    g_cfg.outDir = buf;

    // 老版本的 level 只有 0 存储 / 1 标准 / 2 最大；现在多了「快」，变成 0/1/2/3。
    // 用 levelVer 区分，老配置自动换算成新档位，不然「标准」会变成「快」。
    int levelVer = (int)GetPrivateProfileIntW(L"general", L"levelVer", 0, file.c_str());
    if (!freshFile && levelVer < 1)
    {
        if (g_cfg.level <= 0) g_cfg.level = 0;        // 存储不变
        else if (g_cfg.level == 1) g_cfg.level = 2;   // 标准
        else g_cfg.level = 3;                          // 最大
    }

    if (g_cfg.level < 0 || g_cfg.level > 3) g_cfg.level = 1;
    if (g_cfg.outMode < 0 || g_cfg.outMode > 1) g_cfg.outMode = 0;
    if (g_cfg.outDir.empty()) g_cfg.outMode = 0;
    if (g_cfg.format < 0 || g_cfg.format >= 18) g_cfg.format = 0;   // 与 kFmts 数量保持一致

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
    WritePrivateProfileStringW(L"general", L"levelVer", L"1", file.c_str());
    WritePrivateProfileStringW(L"general", L"outMode", std::to_wstring(g_cfg.outMode).c_str(), file.c_str());
    WritePrivateProfileStringW(L"general", L"outDir", g_cfg.outDir.c_str(), file.c_str());
    WritePrivateProfileStringW(L"general", L"openAfter", g_cfg.openAfter ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"general", L"format", std::to_wstring(g_cfg.format).c_str(), file.c_str());
    WritePrivateProfileStringW(L"general", L"lang", std::to_wstring(g_cfg.lang).c_str(), file.c_str());
    WritePrivateProfileStringW(L"general", L"updateChannel", std::to_wstring(g_cfg.updateChannel).c_str(), file.c_str());
    WritePrivateProfileStringW(L"general", L"theme", std::to_wstring(g_cfg.theme).c_str(), file.c_str());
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

static HWND    g_hwnd;         // 图形界面主窗口（提前声明：解压线程和密码框要用）
#define WM_APP_LOG  (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)
#define WM_APP_ASKPASS (WM_APP + 3)
#define WM_APP_STATUS (WM_APP + 4)   // 工作线程推进度文案到状态栏

static wstring g_lastOutput;   // 最近一次成功的输出位置，界面「打开位置」用
static wstring g_password;     // 解压密码（界面里输了密码后沿用，命令行用 -p 指定）
static wstring g_passwordArchive; // 这个密码是给哪个包输的：换一个包就别接着用（v3.1）
static bool    g_quiet = false; // 从资源管理器右键调用时不打扰用户，装完自动打开目录

static bool PreparePasswordForArchive(const fs::path& ark);   // v3.1，定义在保险库那一节后面

// 引擎在报错里提到密码/加密时，认为这个包是加密的
static bool MentionsPassphrase(const wstring& s)
{
    wstring low = s;
    for (auto& c : low) c = towlower(c);
    return low.find(L"passphrase") != wstring::npos ||
           low.find(L"password") != wstring::npos ||
           low.find(L"encrypted") != wstring::npos;
}

// ---------------------------------------------------------------- 支持的压缩格式

struct FmtDef
{
    const wchar_t* label;   // 界面显示的名字，如 ZIP / 7Z / TAR.GZ
    const wchar_t* ext;     // 扩展名
    const wchar_t* note;    // 一句话说明（下拉菜单里显示）
};

// 注意：前 10 项的位置不能动 —— 用户设置文件里存的是下标，插在中间会让旧设置错位。
// 新格式一律往后追加。
static const FmtDef kFmts[] =
{
    { L"ZIP",      L"zip",      L"通用格式：Windows、手机、各种解压软件都能直接打开" },
    { L"7Z",       L"7z",       L"压缩率最高，同内容体积最小，主流解压工具都支持" },
    { L"TAR",      L"tar",      L"只打包不压缩，体积等于原文件，Linux/Mac 通用" },
    { L"TAR.GZ",   L"tar.gz",   L"Linux 上最常见，压缩率不错、速度快" },
    { L"TAR.BZ2",  L"tar.bz2",  L"比 GZ 再小一点，压缩慢一点" },
    { L"TAR.XZ",   L"tar.xz",   L"体积最小，压得最狠也最慢" },
    { L"TAR.ZST",  L"tar.zst",  L"又快又小，新式格式，适合大文件" },
    { L"TAR.LZMA", L"tar.lzma", L"老一点的 Linux 包常见，兼容性比 XZ 广" },
    { L"TAR.Z",    L"tar.Z",    L"Unix 老式 compress 压缩，很少见了但能压" },
    { L"CPIO",     L"cpio",     L"Linux 系统安装包（initramfs）常用格式" },

    // ---- 以下为追加的可写格式
    { L"7Z 快",    L"7z",       L"7Z 的快速模式：用 deflate 压，速度约快 4 倍，体积略大" },
    { L"CPIO.GZ",  L"cpio.gz",  L"cpio 打包再 gzip 压缩，Bootloader 和嵌入式常用" },
    { L"JAR",      L"jar",      L"Java 程序包：内层就是 ZIP，Java 环境可直接运行" },
    { L"CBZ",      L"cbz",      L"漫画电子书包：内层就是 ZIP，各类阅读器都认" },
    { L"ISO",      L"iso",      L"光盘镜像：Windows 能直接双击挂载成一张光盘" },
    { L"XAR",      L"xar",      L"macOS 的打包格式，带目录校验，跨平台可解" },
    { L"WARC",     L"warc",     L"网页存档格式，给爬虫和档案馆用，只打包不压缩" },
    { L"EXE",      L"exe",      L"自解压程序：双击就自己解到旁边的同名文件夹，像 7z 自解压那样" },
};
static const int kFmtCount = (int)(sizeof(kFmts) / sizeof(kFmts[0]));
static const int kFmtSfx = 17;          // EXE 自解压的下标
static wstring FmtNote(int i) { return Tr(kFmts[i].note); }

static int ClampFmt(int i) { return (i < 0 || i >= kFmtCount) ? 0 : i; }
static const FmtDef& CurFmt() { return kFmts[ClampFmt(g_cfg.format)]; }

// EXE 自解压 / ISO 这两种不给选保存位置：直接放源文件旁边，省得用户白选
static bool FmtFixedOutDir(int fmt)
{
    int i = ClampFmt(fmt);
    if (i == kFmtSfx) return true;
    wstring ext = kFmts[i].ext;
    for (auto& ch : ext) ch = towlower(ch);
    return ext == L"iso";
}

// 把耗时换算成「平均 xx MB/s」，太小的用 KB/s，避免显示成 0.0
static void SpeedText(wchar_t* buf, size_t n, u64 original, double secs)
{
    if (secs < 0.01 || original == 0)
    {
        wcscpy_s(buf, n, L"—");
        return;
    }
    double mbps = (double)original / 1048576.0 / secs;
    if (mbps >= 0.1)
        swprintf_s(buf, n, Tr(L"平均 %.1f MB/s"), mbps);
    else
        swprintf_s(buf, n, Tr(L"平均 %.0f KB/s"), (double)original / 1024.0 / secs);
}

// 这个格式是否自带压缩（选「存储」档没有意义，引擎仍会压缩）
static bool FmtSelfCompressed(int i)
{
    switch (ClampFmt(i))
    {
    case 3: case 4: case 5: case 6: case 7: case 8:
    case 10: case 11: case 15:
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- 真实进度（压缩 / 解压）
// 压缩解压都交给系统的 tar.exe，站外面看不见它干到哪一步。所以让它 -v 一条条报名字：
//  · 解压：按「目标文件已经写出去多少」算，字节是数的，不是猜的
//  · 压缩：包体积是随读随写的，用「包涨了多少 ÷ 这一批实测的压缩比」折回读了多少
// 工作线程只管往下面写，界面每 30ms 读一次；托盘提示文字和窗口标题也跟着它走。

static std::atomic<unsigned long long> g_prDone{ 0 };      // 已处理完的输入字节
static std::atomic<unsigned long long> g_prTotal{ 0 };     // 一共要处理多少字节（0 = 不知道）
static std::atomic<unsigned long long> g_prCurSize{ 0 };   // 手上这一条有多大
static std::atomic<unsigned long long> g_prOutAt{ 0 };     // 这一条开始时包多大
static std::atomic<int>                g_prEnts{ 0 };      // 已经过手几条
static std::atomic<bool>               g_prPack{ false };  // true = 压缩
static std::atomic<double>             g_prRate{ 0.55 };   // 压缩比（写出 / 读入）
static std::mutex                      g_prMu;
static wstring                         g_prCurName;       // 手上这条叫什么（显示）
static wstring                         g_prCurPath;       // 手上这条在本机的路径
static wstring                         g_prOutPath;       // 压缩时的输出包
static wstring                         g_prDestRoot;      // 解压时的目标目录
static std::chrono::steady_clock::time_point g_prT0{};
static std::chrono::steady_clock::time_point g_prScanT{};
static unsigned long long              g_prScanVal = 0;
static bool                            g_prScanOff = false;
static bool                            g_prHasCur  = false;

struct PrSnap
{
    bool  pack = false;
    int   pct = -1;          // -1 = 总量还说不准，画成走马灯
    u64   done = 0;
    u64   total = 0;
    int   ents = 0;
    double mbps = 0.0;
    wstring cur;
};

static u64 PathSize(const wstring& p)
{
    if (p.empty()) return 0;
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return 0;
    if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return 0;
    return ((u64)d.nFileSizeHigh << 32) | d.nFileSizeLow;
}

static void PrBegin(bool pack, const wstring& outPath, const wstring& destRoot = wstring(),
                    double rate = 0.55)
{
    std::lock_guard<std::mutex> lk(g_prMu);
    g_prPack = pack;
    g_prDone = 0;
    g_prTotal = 0;
    g_prCurSize = 0;
    g_prOutAt = 0;
    g_prEnts = 0;
    g_prRate = rate;
    g_prCurName.clear();
    g_prCurPath.clear();
    g_prOutPath = outPath;
    g_prDestRoot = destRoot;
    g_prT0 = std::chrono::steady_clock::now();
    g_prScanT = g_prT0;
    g_prScanVal = 0;
    g_prScanOff = false;
    g_prHasCur = false;
}

static void PrTotal(u64 total) { g_prTotal = total; }

// bsdtar 的 -v 会在名字前面加个动词前缀（"x 文件" / "a 文件"），进度用不上，先撕掉
static wstring StripTarVerb(const wstring& ln)
{
    wstring s = ln;
    while (!s.empty() && (s.back() == L'\r' || s.back() == L' ')) s.pop_back();
    if (s.size() > 2 && s[1] == L' ' &&
        (s[0] == L'x' || s[0] == L'a' || s[0] == L'd' || s[0] == L'c'))
        s = s.substr(2);
    return s;
}

static void PrSetName(const wstring& name)
{
    std::lock_guard<std::mutex> lk(g_prMu);
    g_prCurName = name;
}

static void PrSetDone(u64 done)
{
    std::lock_guard<std::mutex> lk(g_prMu);
    g_prDone = done;
}

static void PrAdvance(u64 bytes)
{
    std::lock_guard<std::mutex> lk(g_prMu);
    g_prDone += bytes;
}

// 引擎报来一个新条目：上一条按实际体积结账，然后切到这一条
static void PrNextEntry(const wstring& name, const wstring& abs, u64 size)
{
    std::lock_guard<std::mutex> lk(g_prMu);
    if (g_prHasCur)
    {
        u64 real = PathSize(g_prCurPath);
        if (real == 0) real = g_prCurSize;
        g_prDone += real;
        if (g_prPack)
        {
            u64 outNow = PathSize(g_prOutPath);
            u64 delta = outNow > g_prOutAt ? outNow - g_prOutAt : 0;
            if (real > 0 && delta > 4096)
                g_prRate = (double)delta / (double)real;
        }
    }
    ++g_prEnts;
    g_prCurName = name;
    g_prCurPath = abs;
    g_prCurSize = size;
    g_prHasCur = true;
    if (g_prPack) g_prOutAt = PathSize(g_prOutPath);
}

// 解压时万一引擎的名字报得晚（管道攒批），就自己量一下目标目录已经写出来多少
static u64 PrScanDest(int& ents)
{
    if (g_prDestRoot.empty() || g_prScanOff) return 0;
    auto now = std::chrono::steady_clock::now();
    if (now - g_prScanT < std::chrono::milliseconds(700)) return g_prScanVal;
    g_prScanT = now;
    auto b = std::chrono::steady_clock::now();
    u64 files = 0;
    u64 v = FolderStats(fs::path(g_prDestRoot), files);
    ents = (int)files;
    double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - b).count();
    if (ms > 320) g_prScanOff = true;      // 目录太大，量起来比自己解压还费劲，关掉
    g_prScanVal = v;
    return v;
}

static PrSnap PrGet()
{
    std::lock_guard<std::mutex> lk(g_prMu);
    PrSnap s;
    s.pack  = g_prPack.load();
    s.total = g_prTotal.load();
    s.ents  = g_prEnts.load();

    u64 partial = 0;
    bool counted = false;
    bool absDone = false;      // partial 本身就是「总共完成了多少」，不用再加 g_prDone

    if (s.pack)
    {
        // 压缩：包体积是随读随写的，用「包多大 ÷ 这批的压缩比」反推读了多少
        // 引擎的名字报得晚也没关系，这一条不指望它
        u64 outNow = PathSize(g_prOutPath);
        double rate = g_prRate.load();
        if (rate < 0.05) rate = 0.55;
        u64 fromOut = (u64)((double)outNow / rate);
        u64 byEnt = g_prDone.load();          // 名字报得上时，条目结算出来的字节
        partial = fromOut > byEnt ? fromOut : byEnt;
        if (s.total && partial > s.total) partial = s.total;
        counted = true;
        absDone = true;
    }
    else
    {
        // 解压：已经结账的 + 手上这一条写到多大；再拿「目标目录实际体积」兜底，谁大用谁
        u64 est = g_prDone.load();
        if (g_prHasCur && !g_prCurPath.empty())
        {
            u64 real = PathSize(g_prCurPath);
            u64 cap = g_prCurSize.load();
            if (cap && real > cap) real = cap;
            est += real;
        }
        int scEnts = 0;
        u64 scan = (s.total > 0) ? PrScanDest(scEnts) : 0;
        if (scEnts > s.ents) s.ents = scEnts;
        partial = est > scan ? est : scan;
        counted = true;
        absDone = true;
    }

    s.done = absDone ? partial : (g_prDone.load() + partial);
    if (s.total > 0)
    {
        double f = (double)s.done / (double)s.total;
        if (f > 1.0) f = 1.0;
        s.pct = (int)(f * 100.0);
        if (s.pct > 98) s.pct = 98;      // 差最后收尾那一下不给 100，真完了再给
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_prT0).count();
    if (secs > 0.8) s.mbps = (double)s.done / 1048576.0 / secs;
    s.cur = g_prCurName;

    // 调试用：设了 XZDBG=1 就把每次快照倒进 %TEMP%\xzdbg.txt，定位进度不动的原因
    static const bool dbgOn = []()
    {
        wchar_t v[16]{};
        return GetEnvironmentVariableW(L"XZDBG", v, 16) > 0;
    }();
    if (dbgOn)
    {
        static std::atomic<int> n{ 0 };
        int k = ++n;
        if (k <= 600 && (k % 6) == 1)
        {
            wchar_t tmp[MAX_PATH]{};
            GetTempPathW(MAX_PATH, tmp);
            wstring p = wstring(tmp) + L"xzdbg.txt";
            FILE* f = nullptr;
            _wfopen_s(&f, p.c_str(), L"a, ccs=UTF-8");
            if (f)
            {
                fwprintf(f, L"#%d pack=%d total=%llu done=%llu pct=%d ents=%d scanoff=%d cur=[%s] path=[%s] psz=%llu scan=%llu dest=[%s]\n",
                         k, (int)s.pack, (unsigned long long)s.total, (unsigned long long)s.done,
                         s.pct, s.ents, (int)g_prScanOff, s.cur.c_str(), g_prCurPath.c_str(),
                         (unsigned long long)PathSize(g_prCurPath),
                         (unsigned long long)g_prScanVal, g_prDestRoot.c_str());
                fclose(f);
            }
        }
    }
    return s;
}

// 一套进度显示用的字：42%  1.2 GB / 3.0 GB  18.4 MB/s  剩 1 分 20 秒
static wstring PrReadout(const PrSnap& s)
{
    if (s.total == 0 && s.done == 0 && s.ents == 0) return wstring();
    wstring t;
    if (s.pct >= 0)
        t += std::to_wstring(s.pct) + L"%";
    else
        t += L"…";
    if (s.total > 0)
        t += L"  " + SizeText(s.done) + L" / " + SizeText(s.total);
    else if (s.done > 0)
        t += L"  " + SizeText(s.done);
    if (s.total == 0 && s.ents > 0)
        t += L"  " + std::to_wstring(s.ents) + Tr(L" 个");
    if (s.mbps >= 0.05)
    {
        wchar_t buf[64];
        if (s.mbps >= 1.0)
            swprintf_s(buf, 64, L"  %.1f MB/s", s.mbps);
        else
            swprintf_s(buf, 64, L"  %.0f KB/s", s.mbps * 1024.0);
        t += buf;
        double left = s.total > s.done ? (double)(s.total - s.done) / (s.mbps * 1048576.0) : 0.0;
        if (left > 1.5 && s.pct >= 0 && s.pct < 99)
        {
            int sec = (int)(left + 0.5);
            if (sec >= 60)
                swprintf_s(buf, 64, Tr(L"  剩 %d 分 %d 秒"), sec / 60, sec % 60);
            else
                swprintf_s(buf, 64, Tr(L"  剩 %d 秒"), sec);
            t += buf;
        }
    }
    return t;
}

// gzip 的压缩级：快=1 / 标准=6 / 最大=9
static wstring GzLevelArg(int level)
{
    return L" --options gzip:compression-level=" +
           wstring(level <= 1 ? L"1" : (level >= 3 ? L"9" : L"6"));
}

// 生成 bsdtar 创建压缩包需要的格式/过滤器参数
// level：0 存储（不压缩） 1 快 2 标准 3 最大
static wstring FmtCreateArgs(int fmtIndex, int level, bool& storeHonoured)
{
    storeHonoured = true;
    switch (ClampFmt(fmtIndex))
    {
    case 0:   // ZIP
    case 12:  // JAR（内层就是 ZIP）
    case 13:  // CBZ（内层就是 ZIP）
    case 17:  // EXE 自解压：内层包固定用快档 ZIP
    {
        int lv = (fmtIndex == 17) ? 1 : level;
        if (lv <= 0)
            return L"--format zip --options zip:hdrcharset=UTF-8,compression=store";
        return L"--format zip --options zip:hdrcharset=UTF-8,compression-level=" +
               wstring(lv == 1 ? L"1" : (lv == 2 ? L"5" : L"9"));
    }
    case 1:   // 7Z
        if (level <= 0)
            return L"--format 7zip --options 7zip:compression=copy";
        if (level == 1)
            return L"--format 7zip --options 7zip:compression=deflate";
        return L"--format 7zip --options 7zip:compression=lzma2";
    case 2:
        return L"--format pax";
    case 3:   // TAR.GZ
        storeHonoured = (level != 0);
        return L"--format pax -z" + GzLevelArg(level);
    case 4:   // TAR.BZ2
        storeHonoured = (level != 0);
        return L"--format pax -j";
    case 5:   // TAR.XZ
        storeHonoured = (level != 0);
        return L"--format pax -J" +
               wstring(level <= 1 ? L" --options xz:compression-level=1"
                                  : (level >= 3 ? L" --options xz:compression-level=9" : L""));
    case 6:   // TAR.ZST
        storeHonoured = (level != 0);
        return L"--format pax --zstd" +
               wstring(level <= 1 ? L" --options zstd:compression-level=1"
                                  : (level >= 3 ? L" --options zstd:compression-level=19"
                                                : L" --options zstd:compression-level=3"));
    case 7:   // TAR.LZMA
        storeHonoured = (level != 0);
        return L"--format pax --lzma";
    case 8:   // TAR.Z
        storeHonoured = (level != 0);
        return L"--format pax -Z";
    case 9:   // CPIO
        storeHonoured = (level != 0);
        return L"--format cpio";
    case 10:  // 7Z 快（deflate）
        if (level <= 0)
            return L"--format 7zip --options 7zip:compression=copy";
        return L"--format 7zip --options 7zip:compression=deflate";
    case 11:  // CPIO.GZ
        storeHonoured = (level != 0);
        return L"--format cpio -z" + GzLevelArg(level);
    case 14:  // ISO 光盘镜像（不压缩）
        storeHonoured = false;
        return L"--format iso9660";
    case 15:  // XAR
        return L"--format xar";
    case 16:  // WARC
        storeHonoured = false;
        return L"--format warc";
    }
    return L"--format zip --options zip:hdrcharset=UTF-8";
}

// 按扩展名猜格式名，只用于日志/状态栏里显示
static wstring GuessFormatName(const fs::path& p);
static wstring SniffFormatName(const fs::path& p);   // 定义在按内容识别那一节

static wstring GuessFormatName(const fs::path& p)
{
    wstring name = p.filename().wstring();
    for (auto& ch : name) ch = towlower(ch);
    auto ends = [&](const wchar_t* s) {
        size_t n = wcslen(s);
        return name.size() >= n && name.compare(name.size() - n, n, s) == 0;
    };

    // 复合扩展名优先，不然 .tar.gz 会被 .gz 抢走
    if (ends(L".tar.gz") || ends(L".tgz"))     return L"TAR.GZ";
    if (ends(L".tar.bz2") || ends(L".tbz2") || ends(L".tbz")) return L"TAR.BZ2";
    if (ends(L".tar.xz") || ends(L".txz"))     return L"TAR.XZ";
    if (ends(L".tar.zst") || ends(L".tzst"))   return L"TAR.ZST";
    if (ends(L".tar.lzma") || ends(L".tlzma")) return L"TAR.LZMA";
    if (ends(L".tar.z") || ends(L".taz"))      return L"TAR.Z";
    if (ends(L".cpio.gz"))                     return L"CPIO.GZ";
    if (ends(L".cpio.bz2"))                    return L"CPIO.BZ2";

    if (ends(L".tar"))      return L"TAR";
    if (ends(L".cpio"))     return L"CPIO";
    if (ends(L".7z"))       return L"7Z";
    if (ends(L".zip"))      return L"ZIP";
    if (ends(L".rar"))      return L"RAR";
    if (ends(L".iso"))      return L"ISO";
    if (ends(L".cab"))      return L"CAB";
    if (ends(L".deb"))      return L"DEB";
    if (ends(L".rpm"))      return L"RPM";
    if (ends(L".apk") || ends(L".jar") || ends(L".docx") || ends(L".xlsx") ||
        ends(L".pptx") || ends(L".odt") || ends(L".ods") || ends(L".epub"))
        return L"ZIP";
    if (ends(L".ar") || ends(L".a") || ends(L".lib")) return L"AR";
    if (ends(L".xar"))      return L"XAR";
    if (ends(L".lzh") || ends(L".lha")) return L"LZH";
    if (ends(L".lz"))       return L"LZIP";
    if (ends(L".lz4"))      return L"LZ4";
    if (ends(L".lzma"))     return L"LZMA";
    if (ends(L".z"))        return L"Z";
    if (ends(L".zst"))      return L"ZST";
    if (ends(L".gz"))       return L"GZ";
    if (ends(L".bz2"))      return L"BZ2";
    if (ends(L".xz"))       return L"XZ";
    if (ends(L".exe"))      return Tr(L"自解压 EXE");

    // 扩展名不认识（比如有人把 .7z 改成 .1）：读文件头认一下真实格式再显示
    wstring sniffed = SniffFormatName(p);
    return sniffed.empty() ? Tr(L"未知") : sniffed;
}

// 去掉压缩包的扩展名，用来给解压目录 / 修复包起名
static wstring StripArchiveExt(const wstring& filename)
{
    wstring low = filename;
    for (auto& ch : low) ch = towlower(ch);
    const wchar_t* kExts[] = {
        L".tar.gz", L".tar.bz2", L".tar.xz", L".tar.zst", L".tar.lzma", L".tar.z",
        L".tgz", L".tbz2", L".tbz", L".txz", L".tzst", L".tlzma", L".taz",
        L".cpio.gz", L".cpio.bz2", L".cpio",
        L".tar", L".zip", L".7z", L".rar", L".exe", L".iso", L".cab", L".deb", L".rpm",
        L".ar", L".xar", L".lzh", L".lha", L".lz", L".lz4", L".lzma", L".z",
        L".gz", L".bz2", L".xz", L".zst"
    };
    for (auto e : kExts)
    {
        size_t n = wcslen(e);
        if (low.size() > n && low.compare(low.size() - n, n, e) == 0)
            return filename.substr(0, filename.size() - n);
    }
    return filename;
}

// ---------------------------------------------------------------- 带密码压缩（ZIP + AES-256）
//
// 系统的 bsdtar 只会读加密包、不会写，所以带密码压缩由本程序自己写 ZIP：
// WinZip AES（AE-2）格式，AES-256-CBC 加密正文，PBKDF2-HMAC-SHA1 每个文件派生一把钥匙，
// 加密交给 Windows 自带的 CNG（bcrypt），不引第三方库。
// 条目用「仅存储」方式写，兼容 7-Zip、WinRAR、Bandizip 和我们自己。

struct AesZipEnt
{
    std::string name;
    u64 size = 0;
    u64 csize = 0;
    u64 offset = 0;
    bool dir = false;
};

static std::string Utf8Of(const wstring& s)
{
    if (s.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string r((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), r.data(), n, nullptr, nullptr);
    return r;
}

static void Put16(std::ofstream& f, unsigned short v) { f.write((const char*)&v, 2); }
static void Put32(std::ofstream& f, unsigned long v) { f.write((const char*)&v, 4); }

static bool AesDeriveKey(const wstring& pass, const unsigned char* salt, unsigned char* out66)
{
    std::string pw = Utf8Of(pass);
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0)
        return false;
    NTSTATUS st = BCryptDeriveKeyPBKDF2(alg, (PUCHAR)pw.data(), (ULONG)pw.size(),
                                        (PUCHAR)salt, 16, 1000, out66, 66, 0);
    BCryptCloseAlgorithmProvider(alg, 0);
    return st == 0;
}

// 按 WinZip AES 的规矩加密一个文件：AES-256-CTR 生成密文，再算 10 字节校验码(HMAC-SHA1)
static bool AesCtrFile(std::ofstream& f, const fs::path& file, u64 size,
                       const unsigned char* key32, const unsigned char* auth32,
                       unsigned char* authOut10)
{
    BCRYPT_ALG_HANDLE aesAlg = nullptr;
    BCRYPT_KEY_HANDLE aesKey = nullptr;
    BCRYPT_ALG_HANDLE hmacAlg = nullptr;
    BCRYPT_HASH_HANDLE hmac = nullptr;

    bool ok = true;
    if (BCryptOpenAlgorithmProvider(&aesAlg, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0) ok = false;
    if (ok)
    {
        BCryptSetProperty(aesAlg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_ECB,
                          sizeof(BCRYPT_CHAIN_MODE_ECB), 0);
        ok = BCryptGenerateSymmetricKey(aesAlg, &aesKey, nullptr, 0, (PUCHAR)key32, 32, 0) == 0;
    }
    if (ok)
    {
        ok = BCryptOpenAlgorithmProvider(&hmacAlg, BCRYPT_SHA1_ALGORITHM, nullptr,
                                         BCRYPT_ALG_HANDLE_HMAC_FLAG) == 0;
        if (ok)
            ok = BCryptCreateHash(hmacAlg, &hmac, nullptr, 0, (PUCHAR)auth32, 32, 0) == 0;
    }

    std::ifstream in(file, std::ios::binary);
    if (!in) ok = false;

    // WinZip 的计数器：16 字节，低 32 位从 1 开始按小端递增
    unsigned char ctr[16] = {};
    ctr[0] = 1;

    vector<unsigned char> plain;
    vector<unsigned char> ctrs;
    vector<unsigned char> ks;
    vector<unsigned char> ciph;
    u64 left = size;

    while (ok && left > 0)
    {
        size_t want = (size_t)std::min<u64>(left, 1 << 20);
        plain.resize(want);
        in.read((char*)plain.data(), (std::streamsize)want);
        if ((size_t)in.gcount() != want) { ok = false; break; }
        left -= want;

        size_t blocks = (want + 15) / 16;
        ctrs.resize(blocks * 16);
        for (size_t i = 0; i < blocks; ++i)
        {
            memcpy(&ctrs[i * 16], ctr, 16);
            // 计数器 +1（128 位小端）
            for (int b = 0; b < 16; ++b)
            {
                if (++ctr[b] != 0) break;
            }
        }
        ks.resize(blocks * 16);
        ULONG done = 0;
        if (BCryptEncrypt(aesKey, ctrs.data(), (ULONG)ctrs.size(), nullptr, nullptr, 0,
                          ks.data(), (ULONG)ks.size(), &done, 0) != 0)
        { ok = false; break; }

        ciph.resize(want);
        for (size_t i = 0; i < want; ++i)
            ciph[i] = (unsigned char)(plain[i] ^ ks[i]);

        if (BCryptHashData(hmac, ciph.data(), (ULONG)ciph.size(), 0) != 0) { ok = false; break; }
        f.write((const char*)ciph.data(), (std::streamsize)ciph.size());
        if (!f.good()) { ok = false; break; }
        PrAdvance(want);
    }

    if (ok)
    {
        unsigned char full[20] = {};
        ok = BCryptFinishHash(hmac, full, 20, 0) == 0;
        if (ok) memcpy(authOut10, full, 10);
    }

    if (hmac) BCryptDestroyHash(hmac);
    if (hmacAlg) BCryptCloseAlgorithmProvider(hmacAlg, 0);
    if (aesKey) BCryptDestroyKey(aesKey);
    if (aesAlg) BCryptCloseAlgorithmProvider(aesAlg, 0);
    return ok;
}

static int WriteAesZip(const vector<fs::path>& items, const fs::path& out, const wstring& pass)
{
    std::error_code ec;

    struct Ent { fs::path path; std::string name; bool dir; };
    vector<Ent> ents;
    vector<wstring> used;      // 顶层名字，重名的加 _2、_3，免得在包里互相盖掉

    auto claim = [&](const wstring& want) -> wstring
    {
        wstring name = want;
        int k = 1;
        while (true)
        {
            bool dup = false;
            for (const auto& u : used)
                if (_wcsicmp(u.c_str(), name.c_str()) == 0) { dup = true; break; }
            if (!dup) break;
            ++k;
            name = want + L"_" + std::to_wstring(k);
        }
        used.push_back(name);
        return name;
    };

    for (const auto& src : items)
    {
        if (!fs::exists(src, ec))
            continue;

        if (fs::is_directory(src, ec))
        {
            wstring root = src.filename().wstring();
            if (root.empty()) root = L"archive";
            root = claim(root);
            ents.push_back({ src, Utf8Of(root) + "/", true });
            for (fs::recursive_directory_iterator it(src, ec), end; it != end; it.increment(ec))
            {
                if (ec) break;
                std::error_code de;
                wstring rel = fs::relative(it->path(), src, de).generic_wstring();
                if (rel.empty()) continue;
                wstring full = root + L"/" + rel;
                bool isDirEntry = it->is_directory(de);
                if (isDirEntry) full += L"/";
                ents.push_back({ it->path(), Utf8Of(full), isDirEntry });
            }
        }
        else
        {
            wstring base = src.filename().wstring();
            if (base.empty()) base = L"file";
            base = claim(base);
            ents.push_back({ src, Utf8Of(base), false });
        }
    }

    if (ents.empty())
    {
        Line(Tr(L"没有可压缩的内容。"));
        return 1;
    }

    std::sort(ents.begin(), ents.end(), [](const Ent& a, const Ent& b) { return a.name < b.name; });

    // 4GB 以内，不做 ZIP64
    u64 estimate = 0;
    u64 plainTotal = 0;
    for (auto& e : ents)
    {
        if (e.dir) continue;
        u64 s = (u64)fs::file_size(e.path, ec);
        plainTotal += s;
        estimate += s + 28 + 46 + e.name.size() * 2 + 40;
    }
    if (estimate > 0xFFFFFFF0ull || ents.size() > 60000)
    {
        Line(Tr(L"这个内容太大，带密码压缩只能做到 4GB 以内、6 万个文件以内。"));
        return 5;
    }

    Line(FmtS(Tr(L"带密码压缩：用 ZIP（AES-256）封装 %s 个文件"), { std::to_wstring(ents.size()) }));

    // 这条路是在本进程里一段一段加密写出去的，字节数是准的（存着写，压缩比就是 1）
    PrBegin(true, out.wstring(), wstring(), 1.0);
    PrTotal(plainTotal);

    std::ofstream f(out, std::ios::binary | std::ios::trunc);
    if (!f)
    {
        Line(FmtS(Tr(L"写不进这个文件：%s"), { out.wstring() }));
        return 5;
    }

    SYSTEMTIME st;
    GetLocalTime(&st);
    unsigned short dosDate = (unsigned short)(((st.wYear - 1980) << 9) | (st.wMonth << 5) | st.wDay);
    unsigned short dosTime = (unsigned short)((st.wHour << 11) | (st.wMinute << 5) | (st.wSecond / 2));

    vector<AesZipEnt> recs;
    recs.reserve(ents.size());
    bool ok = true;
    std::error_code sizeEc;

    for (auto& e : ents)
    {
        AesZipEnt rec;
        rec.name = e.name;
        rec.dir = e.dir;
        rec.offset = (u64)f.tellp();

        if (e.dir)
        {
            Put32(f, 0x04034b50);
            Put16(f, 20);
            Put16(f, 0x0800);
            Put16(f, 0);            // 存储
            Put16(f, dosTime);
            Put16(f, dosDate);
            Put32(f, 0);
            Put32(f, 0);
            Put32(f, 0);
            Put16(f, (unsigned short)rec.name.size());
            Put16(f, 0);
            f.write(rec.name.data(), (std::streamsize)rec.name.size());
            recs.push_back(rec);
            continue;
        }

        u64 size = (u64)fs::file_size(e.path, sizeEc);
        rec.size = size;
        rec.csize = 18 + size + 10;

        unsigned char salt[16] = {};
        if (BCryptGenRandom(nullptr, salt, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        {
            ok = false;
            break;
        }
        unsigned char dk[66] = {};
        if (!AesDeriveKey(pass, salt, dk)) { ok = false; break; }

        // 本地文件头
        Put32(f, 0x04034b50);
        Put16(f, 51);                       // 需要 5.1（AES 加密）
        Put16(f, 0x0001 | 0x0800);          // 加密 + UTF-8 名字
        Put16(f, 99);                       // 99 = AES
        Put16(f, dosTime);
        Put16(f, dosDate);
        Put32(f, 0);                        // AE-2 的 CRC 固定写 0
        Put32(f, (unsigned long)rec.csize);
        Put32(f, (unsigned long)size);
        Put16(f, (unsigned short)rec.name.size());
        Put16(f, 11);                       // 0x9901 扩展
        f.write(rec.name.data(), (std::streamsize)rec.name.size());
        Put16(f, 0x9901);
        Put16(f, 7);
        Put16(f, 2);                        // AE-2
        f.write("AE", 2);
        f.write("\x03", 1);                 // AES-256
        Put16(f, 0);                        // 实际压缩方法：存储

        // 盐 + 校验值 + 密文
        f.write((const char*)salt, 16);
        f.write((const char*)(dk + 64), 2);
        unsigned char auth[10] = {};
        PrSetName(e.path.filename().wstring());
        if (!AesCtrFile(f, e.path, size, dk, dk + 32, auth)) { ok = false; break; }
        f.write((const char*)auth, 10);
        if (!f.good()) { ok = false; break; }

        recs.push_back(rec);
    }

    if (!ok)
    {
        f.close();
        std::error_code delEc;
        fs::remove(out, delEc);
        Line(Tr(L"加密写入失败，可能是文件被占用或磁盘写满了。"));
        return 5;
    }

    // 中央目录
    u64 cdStart = (u64)f.tellp();
    for (auto& r : recs)
    {
        Put32(f, 0x02014b50);
        Put16(f, 51);
        Put16(f, r.dir ? 20 : 51);
        Put16(f, r.dir ? 0x0800 : (0x0001 | 0x0800));
        Put16(f, r.dir ? 0 : 99);
        Put16(f, dosTime);
        Put16(f, dosDate);
        Put32(f, 0);
        Put32(f, (unsigned long)r.csize);
        Put32(f, (unsigned long)r.size);
        Put16(f, (unsigned short)r.name.size());
        Put16(f, r.dir ? 0 : 11);
        Put16(f, 0);
        Put16(f, 0);
        Put16(f, 0);
        Put32(f, r.dir ? ((unsigned long)0x10 << 16) : 0);
        Put32(f, (unsigned long)r.offset);
        f.write(r.name.data(), (std::streamsize)r.name.size());
        if (!r.dir)
        {
            Put16(f, 0x9901);
            Put16(f, 7);
            Put16(f, 2);
            f.write("AE", 2);
            f.write("\x03", 1);
            Put16(f, 0);
        }
    }
    u64 cdSize = (u64)f.tellp() - cdStart;

    Put32(f, 0x06054b50);
    Put16(f, 0);
    Put16(f, 0);
    Put16(f, (unsigned short)recs.size());
    Put16(f, (unsigned short)recs.size());
    Put32(f, (unsigned long)cdSize);
    Put32(f, (unsigned long)cdStart);
    Put16(f, 0);
    f.flush();
    bool good = f.good();
    f.close();

    if (!good)
    {
        std::error_code delEc;
        fs::remove(out, delEc);
        Line(Tr(L"加密包写完了但收尾失败，已删除半成品。"));
        return 5;
    }
    return 0;
}

// ---------------------------------------------------------------- 自解压 exe（SFX）
//
// 做法：把本程序自己的 exe 复制一份，后面追加内层 zip，再写 32 字节尾标记。
// 生成的 exe 双击运行时，先读自身末尾，发现是自解压包就自动解压到它所在目录。
// 代价：追加数据后原来的数字签名失效（这是所有自解压工具的通病）。

static wstring ExePath();   // 定义在后面，这里先声明（自解压要用自己的路径）

static const char kSfxMagic[8] = { 'X', 'C', 'Z', 'S', 'F', 'X', '1', '0' };
static const size_t kSfxFooter = 32;   // 8 魔数 + 8 偏移 + 8 长度 + 8 保留

static bool AppendFileBytes(const fs::path& dst, const fs::path& src, u64& dstSize)
{
    std::ifstream in(src.wstring(), std::ios::binary);
    if (!in) return false;
    std::ofstream out(dst.wstring(), std::ios::binary | std::ios::app);
    if (!out) return false;

    std::vector<char> buf(1 << 20);
    while (in)
    {
        in.read(buf.data(), (std::streamsize)buf.size());
        std::streamsize n = in.gcount();
        if (n > 0)
        {
            out.write(buf.data(), n);
            dstSize += (u64)n;
        }
    }
    out.flush();
    return out.good();
}

static bool MakeSfxFrom(const fs::path& innerZip, const fs::path& outExe, wstring& err)
{
    wstring self = ExePath();
    if (!CopyFileW(self.c_str(), outExe.wstring().c_str(), TRUE))
    {
        err = Tr(L"无法复制本程序自身，可能目标文件正被占用。");
        return false;
    }

    u64 selfSize = 0;
    {
        std::error_code ec;
        selfSize = (u64)fs::file_size(outExe, ec);
        if (ec || selfSize == 0)
        {
            err = Tr(L"读取复制出来的程序失败。");
            return false;
        }
    }

    u64 innerSize = 0;
    {
        std::error_code ec;
        innerSize = (u64)fs::file_size(innerZip, ec);
        if (ec || innerSize == 0)
        {
            err = Tr(L"内层压缩包是空的。");
            return false;
        }
    }

    u64 written = 0;
    if (!AppendFileBytes(outExe, innerZip, written) || written != innerSize)
    {
        err = Tr(L"把压缩数据追加到程序末尾时失败。");
        return false;
    }

    std::ofstream out(outExe.wstring(), std::ios::binary | std::ios::app);
    if (!out)
    {
        err = Tr(L"写自解压标记失败。");
        return false;
    }
    u64 zOff = selfSize, zLen = innerSize, reserved = 0;
    out.write(kSfxMagic, 8);
    out.write(reinterpret_cast<const char*>(&zOff), 8);
    out.write(reinterpret_cast<const char*>(&zLen), 8);
    out.write(reinterpret_cast<const char*>(&reserved), 8);
    out.flush();
    if (!out.good())
    {
        err = Tr(L"写自解压标记失败。");
        return false;
    }
    return true;
}

// 启动时检查自己是不是自解压包；是的话把内层 zip 落到临时目录
static bool g_sfxRun = false;
static wstring g_sfxInnerZip;
static wstring g_sfxDest;      // 自解压时固定解到 exe 同名的文件夹

static bool DetectSfx()
{
    wstring self = ExePath();
    std::ifstream f(self, std::ios::binary);
    if (!f) return false;

    f.seekg(0, std::ios::end);
    std::streamoff endPos = f.tellg();
    if (endPos < (std::streamoff)(kSfxFooter + 1024)) return false;
    u64 total = (u64)endPos;

    f.seekg((std::streamoff)(total - kSfxFooter));
    unsigned char tail[kSfxFooter] = {};
    f.read(reinterpret_cast<char*>(tail), (std::streamsize)kSfxFooter);
    if (f.gcount() != (std::streamsize)kSfxFooter) return false;
    if (memcmp(tail, kSfxMagic, 8) != 0) return false;

    u64 off = 0, len = 0;
    memcpy(&off, tail + 8, 8);
    memcpy(&len, tail + 16, 8);
    if (off < 1024 || len == 0 || off + len > total - kSfxFooter) return false;

    std::error_code ec;
    fs::path tmpDir = fs::temp_directory_path(ec);
    if (ec) tmpDir = L".";
    wstring name = L"xcz_sfx_" + std::to_wstring(GetTickCount64()) + L".zip";
    fs::path inner = tmpDir / name;

    std::ifstream src(self, std::ios::binary);
    std::ofstream dst(inner.wstring(), std::ios::binary);
    if (!src || !dst) return false;
    src.seekg((std::streamoff)off);
    std::vector<char> buf(1 << 20);
    u64 left = len;
    while (left > 0)
    {
        std::streamsize want = (std::streamsize)(left < buf.size() ? left : buf.size());
        src.read(buf.data(), want);
        std::streamsize got = src.gcount();
        if (got <= 0) break;
        dst.write(buf.data(), got);
        left -= (u64)got;
    }
    dst.flush();
    if (left != 0)
    {
        std::error_code delEc;
        fs::remove(inner, delEc);
        return false;
    }

    g_sfxRun = true;
    g_sfxInnerZip = inner.wstring();
    return true;
}

static int CompressAsSfx(const vector<fs::path>& items, fs::path out, u64 original, u64 files,
                         std::chrono::steady_clock::time_point begin)
{
    wstring tar = FindTar();
    if (tar.empty())
    {
        Line(Tr(L"系统里找不到 tar.exe（Windows 10 1803 及以上才有），无法压缩。"));
        return 2;
    }

    Line(FmtS(Tr(L"正在生成自解压程序：%s"), { out.filename().wstring() }));
    Line(FmtS(Tr(L"格式：%s    共 %s 个文件，%s"),
              { wstring(CurFmt().label), std::to_wstring(files), SizeText(original) }));

    std::error_code ec;
    fs::path tmpZip = fs::temp_directory_path(ec) /
                      (L"xcz_sfx_base_" + std::to_wstring(GetTickCount64()) + L".zip");

    bool dummy = true;
    wstring fmtArgs = FmtCreateArgs(0, 1, dummy);   // 内层用快档 ZIP，生成过程更快
    wstring srcArgs;
    for (const auto& it : items)
    {
        fs::path par = it.parent_path();
        if (par.empty()) par = fs::current_path();
        srcArgs += L" -C " + Quote(par.wstring()) + L" " + Quote(it.filename().wstring());
    }
    wstring cmd = Quote(tar) + L" " + fmtArgs + L" -c -f " + Quote(tmpZip.wstring()) + srcArgs;

    int code = -1;
    wstring output;
    if (!RunHidden(cmd, code, output) || code != 0)
    {
        std::error_code delEc;
        fs::remove(tmpZip, delEc);
        Line(FmtS(Tr(L"压缩失败，引擎返回码：%s"), { std::to_wstring(code) }));
        if (!output.empty())
        {
            wstring tailMsg = output;
            if (tailMsg.size() > 600) tailMsg = tailMsg.substr(tailMsg.size() - 600);
            Line(tailMsg);
        }
        return 4;
    }

    wstring err;
    if (!MakeSfxFrom(tmpZip, out, err))
    {
        std::error_code delEc;
        fs::remove(tmpZip, delEc);
        std::error_code rmEc;
        fs::remove(out, rmEc);
        Line(err);
        return 5;
    }
    std::error_code delEc;
    fs::remove(tmpZip, delEc);

    std::error_code sizeEc;
    u64 packed = (u64)fs::file_size(out, sizeEc);
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    wchar_t timeBuf[64];
    swprintf_s(timeBuf, 64, Tr(L"%.2f 秒"), secs);
    wchar_t speedBuf[80];
    SpeedText(speedBuf, 80, original, secs);

    Line(Tr(L"自解压程序已生成"));
    Line(FmtS(Tr(L"输出：%s"), { out.wstring() }));
    Line(FmtS(Tr(L"原始 %s  →  程序 %s    耗时 %s（%s）"),
              { SizeText(original), SizeText(packed), wstring(timeBuf), wstring(speedBuf) }));
    Line(Tr(L"双击这个 exe 就会解到它旁边的同名文件夹，解完自动打开"));
    Line(Tr(L"提醒：追加数据后这个 exe 没有数字签名，Windows 可能提示「未知发布者」"));

    g_lastOutput = out.wstring();
    if (g_guiMode && g_cfg.openAfter)
        OpenResult(out.wstring());
    return 0;
}

// 把某个项目「不复制内容」地挂到临时目录里：文件用硬链接，文件夹用目录联接
static bool MakeStageEntry(const fs::path& src, const fs::path& dst)
{
    std::error_code ec;
    if (fs::is_directory(src, ec))
    {
        wstring cmd = L"cmd.exe /c mklink /J " + Quote(dst.wstring()) + L" " + Quote(src.wstring());
        int code = -1;
        wstring out;
        if (RunHidden(cmd, code, out) && code == 0)
            return true;
        ec.clear();
        fs::copy(src, dst, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
        return !ec;
    }
    fs::create_hard_link(src, dst, ec);
    if (!ec) return true;
    ec.clear();
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    return !ec;
}

struct TempDirGuard
{
    fs::path p;
    ~TempDirGuard()
    {
        if (!p.empty())
        {
            std::error_code e;
            fs::remove_all(p, e);
        }
    }
};

// 单个项目也走这里；多个项目会一起打进同一个包
static int CompressMany(const vector<fs::path>& srcItems, fs::path out, bool autoUnique)
{
    std::error_code ec;
    if (srcItems.empty())
    {
        Line(Tr(L"没有要压缩的项目。"));
        return 1;
    }

    vector<fs::path> items;
    for (const auto& s : srcItems)
    {
        if (!fs::exists(s, ec))
        {
            Line(FmtS(Tr(L"找不到这个路径：%s"), { s.wstring() }));
            return 1;
        }
        items.push_back(s);
    }

    const FmtDef& fmt = CurFmt();
    bool encrypting = !g_password.empty();
    wstring ext = encrypting ? wstring(L"zip") : wstring(fmt.ext);
    bool many = items.size() > 1;
    const fs::path& src = items.front();

    if (out.empty())
    {
        fs::path parent = src.parent_path();
        if (parent.empty()) parent = fs::current_path();
        wstring base;
        if (!many)
        {
            base = fs::is_directory(src, ec) ? src.filename().wstring() : src.stem().wstring();
        }
        else
        {
            // 多个项目：同一个文件夹里选的，就按文件夹名命名；否则给一个通用名
            bool sameParent = true;
            for (const auto& it : items)
            {
                fs::path p = it.parent_path();
                if (p.empty()) p = fs::current_path();
                if (_wcsicmp(p.wstring().c_str(), parent.wstring().c_str()) != 0)
                {
                    sameParent = false;
                    break;
                }
            }
            base = sameParent ? parent.filename().wstring() : wstring(L"XiaoChen压缩包");
            if (base.empty()) base = L"XiaoChen压缩包";
        }

        if (g_cfg.outMode == 1 && !g_cfg.outDir.empty() && !FmtFixedOutDir(g_cfg.format))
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
    double rNum = 0.0, rDen = 0.0;      // 按扩展名估的整体压缩比，给进度条用
    for (const auto& it : items)
    {
        if (IsFolder(it))
            original += FolderStatsX(it, files, rNum, rDen);
        else
        {
            ++files;
            u64 sz = (u64)fs::file_size(it, ec);
            original += sz;
            rNum += (double)sz * RatioForExt(it.extension().wstring());
            rDen += (double)sz;
        }
    }
    double ratioGuess = (rDen > 0.0) ? (rNum / rDen) : 0.55;
    if (ratioGuess < 0.15) ratioGuess = 0.15;
    if (ratioGuess > 1.0)  ratioGuess = 1.0;

    // 同名项目在包里会互相盖掉：把重名的挪到临时目录里加序号（硬链接／目录联接，不复制内容）
    TempDirGuard stageGuard;
    vector<fs::path> work = items;
    if (many)
    {
        bool dup = false;
        for (size_t i = 0; i < items.size() && !dup; ++i)
            for (size_t j = 0; j < i; ++j)
                if (_wcsicmp(items[i].filename().wstring().c_str(),
                             items[j].filename().wstring().c_str()) == 0)
                {
                    dup = true;
                    break;
                }

        if (dup)
        {
            fs::path stage = fs::temp_directory_path(ec) / (L"xcz_many_" + std::to_wstring(GetTickCount64()));
            fs::create_directories(stage, ec);
            if (!ec)
            {
                vector<wstring> taken;
                work.clear();
                for (const auto& it : items)
                {
                    wstring n = it.filename().wstring();
                    wstring cand = n;
                    int k = 1;
                    while (true)
                    {
                        bool clash = false;
                        for (const auto& t : taken)
                            if (_wcsicmp(t.c_str(), cand.c_str()) == 0) { clash = true; break; }
                        if (!clash) break;
                        ++k;
                        fs::path pp(n);
                        cand = pp.stem().wstring() + L"_" + std::to_wstring(k) + pp.extension().wstring();
                    }
                    taken.push_back(cand);
                    fs::path dst = stage / cand;
                    work.push_back(MakeStageEntry(it, dst) ? dst : it);
                }
                stageGuard.p = stage;
                Line(Tr(L"有同名项目，包内已自动加序号区分（原文件不动）"));
            }
        }
    }

    // 每个项目都用「-C 上级目录 名字」加进去，多个项目就是多个 -C（bsdtar 支持这样连续指定）
    wstring srcArgs;
    for (const auto& it : work)
    {
        fs::path par = it.parent_path();
        if (par.empty()) par = fs::current_path();
        srcArgs += L" -C " + Quote(par.wstring()) + L" " + Quote(it.filename().wstring());
    }

    if (many)
    {
        Line(FmtS(Tr(L"正在压缩 %s 个项目到一个包"), { std::to_wstring(items.size()) }));
        for (size_t i = 0; i < items.size() && i < 12; ++i)
            Line(L"  · " + items[i].filename().wstring());
        if (items.size() > 12)
            Line(L"  · ... " + std::to_wstring(items.size() - 12) + Tr(L" 个没展开列"));
    }
    else
    {
        Line(FmtS(Tr(L"正在压缩：%s"), { items.front().filename().wstring() }));
    }
    Line(FmtS(Tr(L"格式：%s    共 %s 个文件，%s"),
              { wstring(fmt.label), std::to_wstring(files), SizeText(original) }));
    if (g_cfg.level == 0 && FmtSelfCompressed(g_cfg.format))
        Line(Tr(L"提示：这个格式自带压缩，不支持「存储」档，已按标准强度压缩"));

    auto begin = std::chrono::steady_clock::now();

    if (encrypting)
    {
        if (ClampFmt(g_cfg.format) != 0)
            Line(Tr(L"那些格式本身没有加密能力，带密码时统一用 ZIP（AES-256）封装。"));

        int rc = WriteAesZip(items, out, g_password);
        if (rc != 0)
            return rc;

        std::error_code sizeEc;
        u64 packed = (u64)fs::file_size(out, sizeEc);
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        wchar_t timeBuf[64];
        swprintf_s(timeBuf, 64, Tr(L"%.2f 秒"), secs);

        Line(Tr(L"压缩完成"));
        Line(FmtS(Tr(L"输出：%s"), { out.wstring() }));
        Line(FmtS(Tr(L"原始 %s  →  压缩后 %s    耗时 %s"),
                  { SizeText(original), SizeText(packed), wstring(timeBuf) }));
        Line(Tr(L"包里每个文件都用 AES-256 加密，解压时要输密码"));

        g_lastOutput = out.wstring();
        if (g_guiMode && g_cfg.openAfter)
            OpenResult(out.wstring());
        return 0;
    }

    if (ClampFmt(g_cfg.format) == kFmtSfx)
        return CompressAsSfx(work, out, original, files, begin);

    bool storeHonoured = true;
    wstring fmtArgs = FmtCreateArgs(g_cfg.format, g_cfg.level, storeHonoured);

    // 压缩进度：包是随读随写的，看它涨到哪儿就知道读到哪儿了
    PrBegin(true, out.wstring(), wstring(), ratioGuess);
    PrTotal(original);
    vector<wstring> roots;
    for (const auto& it : work)
    {
        fs::path par = it.parent_path();
        if (par.empty()) par = fs::current_path();
        roots.push_back(par.wstring());
    }
    auto onPackLine = [](const wstring& ln, void* u)
    {
        vector<wstring>* rs = reinterpret_cast<vector<wstring>*>(u);
        wstring name = StripTarVerb(ln);
        if (name.empty()) return;
        if (name.size() > 4 && name.compare(0, 4, L"tar:") == 0) return;   // 引擎自己的抱怨，不是文件
        if (name.back() == L'/' || name.back() == L'\\')
        {
            PrNextEntry(name, wstring(), 0);          // 目录：只更新正在处理的名字
            return;
        }
        wstring abs;
        for (const auto& r : *rs)
        {
            fs::path c = fs::path(r) / fs::path(name);
            if (Exists(c)) { abs = c.wstring(); break; }
        }
        if (abs.empty())
            PrNextEntry(name, wstring(), 0);
        else
            PrNextEntry(fs::path(abs).filename().wstring(), abs, PathSize(abs));
    };

    wstring cmd = Quote(tar) + L" " + fmtArgs + L" -c -v -f " + Quote(out.wstring()) + srcArgs;

    int code = -1;
    wstring output;
    if (!RunHiddenEx(cmd, code, output, onPackLine, &roots))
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
    wchar_t speedBuf[80];
    SpeedText(speedBuf, 80, original, seconds);
    Line(FmtS(Tr(L"原始 %s  →  压缩后 %s    耗时 %s（%s）"),
              { SizeText(original), SizeText(packed), wstring(timeBuf), wstring(speedBuf) }));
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

static int Compress(const fs::path& src, fs::path out, bool autoUnique)
{
    return CompressMany(vector<fs::path>{ src }, out, autoUnique);
}

// ---------------------------------------------------------------- 按内容识别真实格式
// 现实里常有：把 .7z 改成 .zip、把 .iso 改名成 .rar，光看扩展名就被骗了。
// 这里读文件头认一下它到底是什么，解压失败时按真实格式再试一次。

enum ZipKind { ZK_UNKNOWN, ZK_ZIP, ZK_7Z, ZK_RAR, ZK_GZ, ZK_BZ2, ZK_XZ, ZK_ZST,
               ZK_TAR, ZK_ISO, ZK_CAB, ZK_LZMA, ZK_PE, ZK_AR };

static ZipKind SniffKind(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) return ZK_UNKNOWN;
    unsigned char b[512] = {};
    f.read((char*)b, sizeof(b));
    size_t n = (size_t)f.gcount();
    if (n < 4) return ZK_UNKNOWN;

    auto at = [&](size_t off, const char* sig, size_t len) {
        return n >= off + len && memcmp(b + off, sig, len) == 0;
    };

    if (at(0, "PK\x03\x04", 4) || at(0, "PK\x05\x06", 4) || at(0, "PK\x07\x08", 4)) return ZK_ZIP;
    if (at(0, "7z\xBC\xAF\x27\x1C", 6)) return ZK_7Z;
    if (at(0, "Rar!\x1A\x07", 6)) return ZK_RAR;
    if (at(0, "\x1F\x8B", 2)) return ZK_GZ;
    if (at(0, "BZh", 3)) return ZK_BZ2;
    if (at(0, "\xFD" "7zXZ\x00", 6)) return ZK_XZ;
    if (at(0, "\x28\xB5\x2F\xFD", 4)) return ZK_ZST;
    if (at(0, "MSCF", 4)) return ZK_CAB;
    if (at(0, "!<arch>", 7)) return ZK_AR;
    if (at(0, "\x5D\x00\x00", 3)) return ZK_LZMA;
    if (at(257, "ustar", 5)) return ZK_TAR;
    if (at(0, "MZ", 2)) return ZK_PE;       // 多半是自解压 exe
    return ZK_UNKNOWN;
}

static bool LooksIso(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    f.seekg(0x8001);
    char sig[5] = {};
    f.read(sig, 5);
    return f.gcount() == 5 && memcmp(sig, "CD001", 5) == 0;
}

static const wchar_t* KindName(ZipKind k)
{
    switch (k)
    {
    case ZK_ZIP:  return L"ZIP";
    case ZK_7Z:   return L"7Z";
    case ZK_RAR:  return L"RAR";
    case ZK_GZ:   return L"GZ";
    case ZK_BZ2:  return L"BZ2";
    case ZK_XZ:   return L"XZ";
    case ZK_ZST:  return L"ZST";
    case ZK_TAR:  return L"TAR";
    case ZK_ISO:  return L"ISO";
    case ZK_CAB:  return L"CAB";
    case ZK_LZMA: return L"LZMA";
    case ZK_PE:   return L"EXE";
    case ZK_AR:   return L"DEB";
    default:      return L"";
    }
}

// libarchive 自己认得大多数格式，只有这几种「改过名」的时候需要明确告诉它
// 注意：tar.exe 在 -x 解压模式下不接受 --format，给 ISO 传它是直接报错，
// 所以 ISO 这里必须留空（ISO 已经改走挂载复制，不再过 tar）
static const wchar_t* KindFormatArg(ZipKind k)
{
    switch (k)
    {
    case ZK_ZIP: return L"--format zip";
    case ZK_7Z:  return L"--format 7zip";
    case ZK_RAR: return L"--format rar";
    case ZK_TAR: return L"--format pax";
    case ZK_CAB: return L"--format cab";
    default:     return nullptr;
    }
}

// 给界面用：认出真实格式就回它的名字，认不出回空串
static wstring SniffFormatName(const fs::path& p)
{
    ZipKind k = SniffKind(p);
    if (k == ZK_UNKNOWN && LooksIso(p)) k = ZK_ISO;
    if (k == ZK_UNKNOWN) return wstring();
    return wstring(KindName(k));
}

// ------------------------------------------------ 光盘镜像（ISO / UDF）挂载后整盘复制
// 以前 ISO 也交给 tar.exe 解，可 UDF 格式（大多数 2GB 以上的镜像、系统镜像都是）
// libarchive 读不全，典型现象就是转半天没动静、最后只掉出一个 txt。
// 改成用 Windows 自带虚拟光驱挂载再整盘复制：ISO9660 / Joliet / UDF 都能读全，也快。

static void PostStatus(const wstring& s)
{
    if (!g_guiMode || !g_hwnd) return;
    wstring* p = new wstring(s);
    if (!PostMessageW(g_hwnd, WM_APP_STATUS, 0, reinterpret_cast<LPARAM>(p)))
        delete p;
}

// 看卷描述符：CD001 = ISO9660/Joliet，BEA01/NSR02/NSR03 = UDF
static bool IsIsoImage(const fs::path& p)
{
    std::error_code ec;
    uintmax_t sz = fs::file_size(p, ec);
    if (ec || sz < 0x10000) return false;

    std::ifstream f(p, std::ios::binary);
    if (!f) return false;

    char blk[2048];
    for (int i = 0; i < 32; ++i)
    {
        f.seekg((std::streamoff)0x8000 + (std::streamoff)i * 2048);
        f.read(blk, 2048);
        if (f.gcount() != 2048) break;
        unsigned char type = (unsigned char)blk[0];
        if (memcmp(blk + 1, "CD001", 5) == 0 && (type == 0 || type == 1 || type == 2 || type == 255))
            return true;
        if (memcmp(blk + 1, "BEA01", 5) == 0 || memcmp(blk + 1, "NSR02", 5) == 0 ||
            memcmp(blk + 1, "NSR03", 5) == 0)
            return true;
    }
    return false;
}

// PowerShell 参数走 -EncodedCommand，免去一堆引号转义
static wstring Base64OfUtf16(const wstring& s)
{
    static const wchar_t* T = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<unsigned char> b;
    b.reserve(s.size() * 2);
    for (wchar_t ch : s)
    {
        b.push_back((unsigned char)(ch & 0xFF));
        b.push_back((unsigned char)((ch >> 8) & 0xFF));
    }
    wstring out;
    for (size_t i = 0; i < b.size(); i += 3)
    {
        unsigned v = (unsigned)b[i] << 16;
        if (i + 1 < b.size()) v |= (unsigned)b[i + 1] << 8;
        if (i + 2 < b.size()) v |= (unsigned)b[i + 2];
        out += T[(v >> 18) & 63];
        out += T[(v >> 12) & 63];
        out += (i + 1 < b.size()) ? T[(v >> 6) & 63] : L'=';
        out += (i + 2 < b.size()) ? T[v & 63] : L'=';
    }
    return out;
}

static wstring FindPowerShell()
{
    const wchar_t* cands[] = {
        L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe",
        L"C:\\Windows\\Sysnative\\WindowsPowerShell\\v1.0\\powershell.exe"
    };
    for (auto c : cands)
        if (GetFileAttributesW(c) != INVALID_FILE_ATTRIBUTES)
            return wstring(c);

    wchar_t found[MAX_PATH] = {};
    if (SearchPathW(nullptr, L"powershell.exe", nullptr, MAX_PATH, found, nullptr) > 0)
        return wstring(found);
    return wstring();
}

static wstring RunPowerShell(const wstring& script, wstring& outText)
{
    outText.clear();
    wstring ps = FindPowerShell();
    if (ps.empty()) return wstring(L"找不到 PowerShell");
    wstring cmd = Quote(ps) + L" -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand " +
                  Base64OfUtf16(script);
    int code = 0;
    if (!RunHidden(cmd, code, outText)) return wstring(L"启动 PowerShell 失败");
    return wstring();
}

// 挂上镜像，拿到盘符；mine=true 表示是这次挂上去的（收尾要卸掉）
static bool MountIsoImage(const fs::path& iso, wchar_t& letter, bool& mine, wstring& err)
{
    letter = 0;
    mine = false;
    err.clear();

    wstring q;
    for (wchar_t ch : iso.wstring())
    {
        if (ch == L'\'') q += L"''";
        else q += ch;
    }

    wstring script =
        L"$ErrorActionPreference='Stop'\n"
        L"$p='" + q + L"'\n"
        L"$mine=0\n"
        L"try{\n"
        L" $d=Get-DiskImage -ImagePath $p -ErrorAction SilentlyContinue\n"
        L" if(-not $d -or -not $d.Attached){ Mount-DiskImage -ImagePath $p -ErrorAction Stop | Out-Null; $mine=1 }\n"
        L" $letter=''\n"
        L" for($i=0;$i -lt 120;$i++){\n"
        L"  $v=Get-DiskImage -ImagePath $p -ErrorAction SilentlyContinue | Get-Volume -ErrorAction SilentlyContinue\n"
        L"  if($v -and $v.DriveLetter){ $letter=$v.DriveLetter; break }\n"
        L"  Start-Sleep -Milliseconds 150\n"
        L" }\n"
        L" if($letter){ Write-Output ('XZDRIVE=' + $letter); Write-Output ('XZMINE=' + $mine) }\n"
        L" else { Write-Output 'XZERR=镜像挂上了但没出现盘符'; if($mine -eq 1){ Dismount-DiskImage -ImagePath $p -ErrorAction SilentlyContinue | Out-Null } }\n"
        L"}catch{ Write-Output ('XZERR=' + $_.Exception.Message); if($mine -eq 1){ try{ Dismount-DiskImage -ImagePath $p -ErrorAction SilentlyContinue | Out-Null }catch{} } }\n";

    wstring outText;
    wstring bad = RunPowerShell(script, outText);
    if (!bad.empty())
    {
        err = bad;
        return false;
    }

    size_t pos = 0;
    while (pos < outText.size())
    {
        size_t nl = outText.find(L'\n', pos);
        wstring ln = outText.substr(pos, nl == wstring::npos ? wstring::npos : nl - pos);
        pos = (nl == wstring::npos) ? outText.size() : nl + 1;
        while (!ln.empty() && (ln.back() == L'\r' || ln.back() == L' ')) ln.pop_back();
        if (ln.rfind(L"XZDRIVE=", 0) == 0 && ln.size() > 8)
            letter = ln[8];
        else if (ln.rfind(L"XZMINE=", 0) == 0)
            mine = (ln.size() > 7 && ln[7] == L'1');
        else if (ln.rfind(L"XZERR=", 0) == 0)
            err = ln.substr(6);
    }
    return letter != 0;
}

static void DismountIsoImage(const fs::path& iso)
{
    wstring q;
    for (wchar_t ch : iso.wstring())
    {
        if (ch == L'\'') q += L"''";
        else q += ch;
    }
    wstring script =
        L"$ErrorActionPreference='SilentlyContinue'\n"
        L"$p='" + q + L"'\n"
        L"$d=Get-DiskImage -ImagePath $p -ErrorAction SilentlyContinue\n"
        L"if($d -and $d.Attached){ Dismount-DiskImage -ImagePath $p | Out-Null }\n";
    wstring outText;
    RunPowerShell(script, outText);
}

struct IsoCopyCtx
{
    uint64_t bytesTotal = 0;
    uint64_t bytesDone = 0;
    size_t   filesTotal = 0;
    size_t   filesDone = 0;
    size_t   failed = 0;
    std::chrono::steady_clock::time_point lastPost;
};

static DWORD CALLBACK IsoCopyProgress(LARGE_INTEGER, LARGE_INTEGER transferred,
                                      LARGE_INTEGER, LARGE_INTEGER, DWORD, DWORD,
                                      HANDLE, HANDLE, LPVOID data)
{
    IsoCopyCtx* c = reinterpret_cast<IsoCopyCtx*>(data);
    auto now = std::chrono::steady_clock::now();
    if (now - c->lastPost >= std::chrono::milliseconds(400))
    {
        c->lastPost = now;
        uint64_t cur = c->bytesDone + (uint64_t)transferred.QuadPart;
        PrSetDone(cur);
        int pct = c->bytesTotal ? (int)(cur * 100 / c->bytesTotal) : 0;
        if (pct > 99) pct = 99;
        PostStatus(FmtS(Tr(L"正在从光盘镜像复制：%s%%（%s / %s，第 %s 个文件）"),
                        { std::to_wstring(pct),
                          SizeText(cur),
                          SizeText(c->bytesTotal),
                          std::to_wstring(c->filesDone + 1) }));
    }
    return PROGRESS_CONTINUE;
}

// 把挂载出来的整盘复制到 dest，返回复制成功的文件数
// 目录只遍历一遍（光驱上的每次元数据查询都慢），顺便拿到文件总数和总大小
static size_t CopyIsoTree(const fs::path& srcRoot, const fs::path& destRoot, size_t& failed)
{
    struct Item
    {
        fs::path src;
        fs::path rel;
        uint64_t size = 0;
    };

    std::vector<Item> files;
    std::vector<fs::path> dirs;
    uint64_t bytesTotal = 0;

    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(srcRoot, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec))
    {
        if (ec) { ec.clear(); continue; }
        std::error_code e2;
        fs::path rel = it->path().lexically_relative(srcRoot);
        if (rel.empty()) continue;

        if (it->is_directory(e2))
        {
            dirs.push_back(rel);
            continue;
        }
        if (!it->is_regular_file(e2)) continue;

        Item item;
        item.src = it->path();
        item.rel = rel;
        std::error_code e3;
        uintmax_t sz = it->file_size(e3);
        if (!e3) item.size = (uint64_t)sz;
        bytesTotal += item.size;
        files.push_back(std::move(item));
    }

    for (const auto& d : dirs)
    {
        std::error_code e;
        fs::create_directories(destRoot / d, e);
    }

    IsoCopyCtx ctx;
    ctx.bytesTotal = bytesTotal;
    ctx.filesTotal = files.size();
    ctx.lastPost = std::chrono::steady_clock::now();
    PrBegin(false, wstring(), destRoot.wstring());
    PrTotal(bytesTotal);
    if (!files.empty())
        PostStatus(FmtS(Tr(L"光盘镜像里共 %s 个文件（%s），开始复制..."),
                        { std::to_wstring(files.size()), SizeText(bytesTotal) }));

    for (const auto& f : files)
    {
        fs::path to = destRoot / f.rel;
        std::error_code e;
        fs::create_directories(to.parent_path(), e);
        SetFileAttributesW(to.c_str(), FILE_ATTRIBUTE_NORMAL);
        PrSetName(f.rel.filename().wstring());
        if (!CopyFileExW(f.src.c_str(), to.c_str(), IsoCopyProgress, &ctx, nullptr, 0))
        {
            ++ctx.failed;
            ++ctx.filesDone;              // 算进进度，免得百分比卡住不动
            ctx.bytesDone += f.size;
            continue;
        }
        ++ctx.filesDone;
        ctx.bytesDone += f.size;
    }

    failed = ctx.failed;
    return ctx.filesDone - ctx.failed;
}

// 返回 0 成功，-1 表示挂载或复制没成（交给后面的普通引擎再试）
static int ExtractIsoImage(const fs::path& iso, const fs::path& dest, size_t& outFiles)
{
    outFiles = 0;
    wchar_t letter = 0;
    bool mine = false;
    wstring err;

    PostStatus(Tr(L"正在挂载光盘镜像..."));
    if (!MountIsoImage(iso, letter, mine, err))
    {
        Line(FmtS(Tr(L"挂载光盘镜像没成功：%s"), { err.empty() ? wstring(L"未知原因") : err }));
        return -1;
    }

    fs::path srcRoot = fs::path(wstring(1, letter) + L":\\");
    Line(FmtS(Tr(L"已挂载到 %s 盘，开始整盘复制..."), { wstring(1, letter) }));

    size_t failed = 0;
    outFiles = CopyIsoTree(srcRoot, dest, failed);

    if (mine)
        DismountIsoImage(iso);   // 是我们挂的，复制完就卸掉，别在系统里留个光驱

    if (failed)
        Line(FmtS(Tr(L"有 %s 个文件没能复制出来（可能是镜像里的坏块）"), { std::to_wstring(failed) }));

    if (outFiles == 0)
    {
        Line(Tr(L"镜像挂上了，但一个文件都没复制出来"));
        return -1;
    }
    return 0;
}

// ---------------------------------------------------------------- 加密包先验（v3.1）
// 别的软件加密的包，解压引擎有时会「装作成功」：悄悄跳过加密项，或者只吐出一堆 0 字节
// 的空壳文件。用户看到的就是「别的软件要密码，这里不输密码也能解」。所以不再等引擎报错，
// 自己先看一遍文件头：只要目录里有加密标记，就必须先拿到密码，解完再逐个核对大小。

// ZIP 看中央目录的加密位；7z 看文件头的方法链里有没有 AES 编码器（06 F1 07 01）
static bool DetectEncryptedArchive(const fs::path& ark, size_t& encEntries, u64& encBytes)
{
    encEntries = 0;
    encBytes = 0;

    ZipInfo info;
    wstring err;
    if (ReadZipInfo(ark, info, err))
    {
        for (const auto& e : info.entries)
        {
            if (e.flags & 1)
            {
                ++encEntries;
                encBytes += e.original;
            }
        }
        return encEntries > 0;
    }

    std::ifstream f(ark.wstring(), std::ios::binary);
    if (!f) return false;
    unsigned char sig[6] = {};
    f.read(reinterpret_cast<char*>(sig), 6);
    if (!(sig[0] == 0x37 && sig[1] == 0x7A && sig[2] == 0xBC &&
          sig[3] == 0xAF && sig[4] == 0x27 && sig[5] == 0x1C))
        return false;                                   // 不是 7z

    f.seekg(12);
    unsigned char sh[16] = {};
    f.read(reinterpret_cast<char*>(sh), 16);            // 起始头里的「下一个头偏移 / 长度」
    u64 off = 0, size = 0;
    for (int i = 7; i >= 0; --i) off  = (off  << 8) | sh[i];
    for (int i = 7; i >= 0; --i) size = (size << 8) | sh[8 + i];
    if (size == 0 || size > (8u << 20)) return false;

    f.seekg((std::streamoff)(32 + off));
    std::vector<unsigned char> hdr((size_t)size);
    f.read(reinterpret_cast<char*>(hdr.data()), (std::streamsize)size);
    static const unsigned char kAes[4] = { 0x06, 0xF1, 0x07, 0x01 };
    for (size_t i = 0; i + 4 <= hdr.size(); ++i)
    {
        if (memcmp(hdr.data() + i, kAes, 4) == 0)
        {
            encEntries = 1;
            return true;
        }
    }
    return false;
}

// 数一下加密项里有多少「解出来是空壳」（文件不存在，或大小跟目录里记的不一致）
static size_t CountBadEncryptedOutputs(const fs::path& dest, const ZipInfo& info)
{
    size_t bad = 0;
    for (const auto& e : info.entries)
    {
        if (!(e.flags & 1) || e.original == 0) continue;   // 没加密，或者本来就是空文件
        if (e.name.empty() || e.name.back() == L'/' || e.name.back() == L'\\') continue;
        wstring rel = e.name;
        for (auto& ch : rel) if (ch == L'/') ch = L'\\';
        fs::path f = dest / fs::path(rel);
        std::error_code ec;
        if (!fs::exists(f, ec))
        {
            ++bad;
            continue;
        }
        u64 sz = (u64)fs::file_size(f, ec);
        if (ec || sz != e.original) ++bad;
    }
    return bad;
}

// 密码没对时留下的空壳文件，别留在目录里让人误会
static void RemoveEmptyEncryptedOutputs(const fs::path& dest, const ZipInfo& info)
{
    for (const auto& e : info.entries)
    {
        if (!(e.flags & 1) || e.original == 0) continue;
        if (e.name.empty() || e.name.back() == L'/' || e.name.back() == L'\\') continue;
        wstring rel = e.name;
        for (auto& ch : rel) if (ch == L'/') ch = L'\\';
        fs::path f = dest / fs::path(rel);
        std::error_code ec;
        if (!fs::exists(f, ec)) continue;
        if (fs::file_size(f, ec) == 0 && !ec)
            fs::remove(f, ec);
    }
}

// 系统的 tar 引擎解不了 7z 的 AES（会直接说「内容已加密，暂不支持」）。
// 机器上装了 7-Zip 就借它来解一下，没有就老实告诉用户。
static wstring FindSevenZip()
{
    const wchar_t* cands[] = {
        L"C:\\Program Files\\7-Zip\\7z.exe",
        L"C:\\Program Files (x86)\\7-Zip\\7z.exe"
    };
    for (const wchar_t* c : cands)
        if (Exists(fs::path(c))) return wstring(c);

    wchar_t buf[MAX_PATH] = {};
    DWORD n = sizeof(buf);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\7-Zip", L"Path",
                     RRF_RT_REG_SZ, nullptr, buf, &n) == ERROR_SUCCESS)
    {
        wstring p = wstring(buf) + L"7z.exe";
        if (Exists(fs::path(p))) return p;
    }
    return wstring();
}

static int ExtractWithSevenZip(const fs::path& zip, const fs::path& dest,
                               const wstring& pass, size_t& outFiles)
{
    outFiles = 0;
    wstring z = FindSevenZip();
    if (z.empty()) return -1;

    Line(Tr(L"这个加密包自带引擎解不开，改用系统里的 7-Zip 再试一次..."));
    wstring cmd = Quote(z) + L" x -y -bd -o" + Quote(dest.wstring()) + L" " + Quote(zip.wstring());
    if (!pass.empty()) cmd += L" -p" + Quote(pass);

    int code = -1;
    wstring out;
    if (!RunHidden(cmd, code, out)) return -1000;

    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(dest, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec))
    {
        if (ec) break;
        if (it->is_regular_file(ec)) ++outFiles;
    }
    return (code == 0 && outFiles > 0) ? 0 : 1;
}

static int Extract(const fs::path& zip, fs::path dest, bool uniqueDest = true)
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

    // v3.1：带密码的包，解压前先把密码要到手（没密码就不跑引擎，免得它「装作成功」）
    if (!PreparePasswordForArchive(zip))
        return 5;

    size_t encEntries = 0;
    u64 encBytes = 0;
    bool encrypted = DetectEncryptedArchive(zip, encEntries, encBytes);
    bool is7z = (SniffKind(zip) == ZK_7Z);

    if (dest.empty())
    {
        fs::path parent = zip.parent_path();
        if (parent.empty()) parent = fs::current_path();
        dest = parent / StripArchiveExt(zip.filename().wstring());
    }
    dest = uniqueDest ? UniquePath(dest) : dest;
    fs::create_directories(dest, ec);

    auto begin = std::chrono::steady_clock::now();

    // 成功时的统一收尾（realFiles 有值就报实际解出的文件数）
    auto finishOk = [&](size_t realFiles) -> int
    {
        double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        Line(Tr(L"解压完成"));
        Line(FmtS(Tr(L"输出目录：%s"), { dest.wstring() }));
        if (realFiles)
            Line(FmtS(Tr(L"已展开 %s 个文件"), { std::to_wstring(realFiles) }));
        else if (indexed)
            Line(FmtS(Tr(L"已展开 %s 个文件"), { std::to_wstring(CountFiles(info)) }));
        wchar_t buf[80];
        swprintf_s(buf, 80, Tr(L"耗时 %.2f 秒"), seconds);
        Line(wstring(buf));

        g_lastOutput = dest.wstring();
        if (g_quiet)
            ShellExecuteW(nullptr, L"open", dest.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (g_guiMode && g_cfg.openAfter)
            OpenResult(dest.wstring());
        return 0;
    };

    Line(FmtS(Tr(L"正在解压：%s（%s）"), { zip.filename().wstring(), GuessFormatName(zip) }));

    // 光盘镜像：tar 读不全 UDF（表现就是半天没反应、最后只出一个 txt），
    // 改走 Windows 自带虚拟光驱，挂载后整盘复制，内容一个不少
    if (IsIsoImage(zip))
    {
        Line(Tr(L"这是光盘镜像，先用 Windows 虚拟光驱挂载，再整盘复制..."));
        size_t realFiles = 0;
        if (ExtractIsoImage(zip, dest, realFiles) == 0)
            return finishOk(realFiles);
        Line(Tr(L"挂载复制没成，改用解压引擎再试一次..."));
    }

    wstring tar = FindTar();
    if (tar.empty())
    {
        Line(Tr(L"系统里找不到 tar.exe（Windows 10 1803 及以上才有），无法解压。"));
        return 2;
    }

    wstring destStr = dest.wstring();
    u64 prTotal = indexed ? info.totalOriginal : 0;
    auto onXLine = [](const wstring& ln, void* u)
    {
        const wstring* root = reinterpret_cast<const wstring*>(u);
        wstring name = StripTarVerb(ln);
        if (name.empty()) return;
        if (name.size() > 4 && name.compare(0, 4, L"tar:") == 0) return;   // 引擎的报错，不是文件
        if (name.back() == L'/' || name.back() == L'\\')
        {
            PrNextEntry(name, wstring(), 0);
            return;
        }
        wstring rel = name;
        for (auto& ch : rel) if (ch == L'/') ch = L'\\';
        fs::path abs = fs::path(*root) / fs::path(rel);
        PrNextEntry(fs::path(rel).filename().wstring(), abs.wstring(), 0);
    };

    auto runExtract = [&](wstring& outText, const wstring& extraArgs) -> int
    {
        PrBegin(false, wstring(), destStr);
        PrTotal(prTotal);
        wstring cmd = Quote(tar) + L" -x -v -f " + Quote(zip.wstring()) + L" -C " + Quote(dest.wstring());
        if (!extraArgs.empty())
            cmd += L" " + extraArgs;
        if (!g_password.empty())
            cmd += L" --passphrase " + Quote(g_password);
        int c = -999;
        outText.clear();
        if (!RunHiddenEx(cmd, c, outText, onXLine, &destStr))
            return -1000;
        return c;
    };

    int code = -1;
    wstring output;
    size_t okFiles = 0;          // 借 7-Zip 解开时，它数出来的文件数
    bool viaSevenZip = false;

    // 引擎说成功也不算数：加密项按目录里的原始大小逐个核对，出现空壳就当作密码不对
    auto verifyCipher = [&]()
    {
        if (code != 0 || !indexed) return;
        size_t bad = CountBadEncryptedOutputs(dest, info);
        if (!bad) return;
        Line(FmtS(Tr(L"有 %s 个加密文件只解出空壳，密码应该不对"), { std::to_wstring(bad) }));
        output = L"passphrase";
        code = 1;
    };

    code = runExtract(output, L"");
    if (code == -1000)
    {
        Line(Tr(L"启动解压引擎失败。"));
        return 3;
    }
    verifyCipher();

    // 加密压缩包：让用户输密码再重试（ZIP 的 AES / 传统加密、7Z 加密都走这条）
    // 密码输错还能再输，最多三次；解压失败时也不把旧密码留着祸害下一个包
    int tries = 0;
    while (code != 0 && g_guiMode && tries < 3)
    {
        bool hint = MentionsPassphrase(output) || !g_passwordArchive.empty();
        if (!hint && g_password.empty()) break;   // 报错跟密码无关，别瞎问
        if (!hint && tries > 0) break;            // 密码已经试过，是别的原因失败
        ++tries;
        g_password.clear();
        if (SendMessageW(g_hwnd, WM_APP_ASKPASS, 0, 0) != 1)
        {
            Line(Tr(L"没有输入密码，这次解压先停下"));
            break;
        }
        g_passwordArchive = zip.wstring();
        Line(tries == 1 ? Tr(L"用输入的密码重试解压...") : Tr(L"密码可能不对，再试一次..."));
        // 7z 的 AES 自带引擎压根解不了，别让人反复输密码：有 7-Zip 就先用它
        if (is7z && g_password.size())
        {
            size_t got = 0;
            if (ExtractWithSevenZip(zip, dest, g_password, got) == 0)
            {
                okFiles = got;
                viaSevenZip = true;
                code = 0;
                break;
            }
        }
        code = runExtract(output, L"");
        verifyCipher();
    }

    if (viaSevenZip)
        return finishOk(okFiles);

    if (code != 0)
    {
        // 7z 把文件名头压起来了，光看文件头认不出加密，就以引擎的话为准
        if (!encrypted && MentionsPassphrase(output)) encrypted = true;

        if (encrypted && indexed && uniqueDest)
            RemoveEmptyEncryptedOutputs(dest, info);   // 密码没对留下的空壳别留着

        // 自带引擎确实解不动这个加密包（7z 的 AES 引擎本身不支持）：机器上有 7-Zip 就借它一次
        if (encrypted && !g_password.empty())
        {
            size_t got = 0;
            int rc7 = ExtractWithSevenZip(zip, dest, g_password, got);
            if (rc7 == 0)
                return finishOk(got);
            if (rc7 == -1)
                Line(Tr(L"这颗包是 AES 加密的 7z，本程序自带引擎解不了，机器上又没装 7-Zip"));
        }

        g_password.clear();     // 别让错密码留到下一个包
        g_passwordArchive.clear();
        if (encrypted)
            Line(Tr(L"这个压缩包有密码，密码不对就解不开，再试一次吧"));
        Line(FmtS(Tr(L"解压失败，引擎返回码：%s"), { std::to_wstring(code) }));
        if (!output.empty())
        {
            wstring tailMsg = output;
            if (tailMsg.size() > 600) tailMsg = tailMsg.substr(tailMsg.size() - 600);
            Line(tailMsg);
        }
        return 4;
    }

    return finishOk(0);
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

// ================================================================ 高级工具箱（v2.5）
//
// 这里是一整套自研的进阶能力：分卷、保险库、增量备份、对比、校验、画像、搜索、体检。
// 关于「能不能接 ChatGPT」：压缩、校验、体检这类活不需要大模型，接外部 API 反而要联网、
// 要 API Key、要按次付费，还会把用户文件内容传到别人的服务器上。所以这里的「智能」
// 用本地规则引擎实现（按内容构成打分推荐格式与强度），完全离线、零费用、文件不出本机。
// 下面所有功能都只依赖 Windows 自带组件（bcrypt 做哈希、CryptProtectData 做加密、
// bsdtar 做打包），不引入任何第三方库。

#pragma comment(lib, "crypt32.lib")

static wstring WideOfUtf8(const std::string& s)
{
    if (s.empty()) return wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (len <= 0) return wstring();
    wstring w((size_t)len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), len);
    return w;
}

// ---- SHA-256（BCrypt，系统自带实现）
static std::string Sha256Bytes(const void* data, size_t size, bool& ok)
{
    ok = false;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    DWORD objLen = 0, hashLen = 0, cb = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        return std::string();

    bool good = BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &cb, 0) >= 0
             && BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashLen, sizeof(hashLen), &cb, 0) >= 0;
    std::vector<unsigned char> obj, hash;
    if (good)
    {
        obj.resize(objLen);
        hash.resize(hashLen);
        good = BCryptCreateHash(alg, &h, obj.data(), objLen, nullptr, 0, 0) >= 0;
    }
    if (good && size)
        good = BCryptHashData(h, (PUCHAR)data, (ULONG)size, 0) >= 0;
    if (good)
        good = BCryptFinishHash(h, hash.data(), hashLen, 0) >= 0;

    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (!good) return std::string();

    static const char* hx = "0123456789abcdef";
    std::string out;
    out.reserve(hashLen * 2);
    for (unsigned char c : hash)
    {
        out.push_back(hx[c >> 4]);
        out.push_back(hx[c & 0x0F]);
    }
    ok = true;
    return out;
}

static std::string Sha256File(const fs::path& p, bool& ok, u64* bytesOut = nullptr)
{
    ok = false;
    std::ifstream f(p, std::ios::binary);
    if (!f) return std::string();

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    DWORD objLen = 0, hashLen = 0, cb = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        return std::string();

    bool good = BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &cb, 0) >= 0
             && BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashLen, sizeof(hashLen), &cb, 0) >= 0;
    std::vector<unsigned char> obj, hash;
    if (good)
    {
        obj.resize(objLen);
        hash.resize(hashLen);
        good = BCryptCreateHash(alg, &h, obj.data(), objLen, nullptr, 0, 0) >= 0;
    }

    std::vector<char> buf(1 << 20);
    u64 total = 0;
    while (good && f)
    {
        f.read(buf.data(), (std::streamsize)buf.size());
        std::streamsize n = f.gcount();
        if (n <= 0) break;
        total += (u64)n;
        good = BCryptHashData(h, (PUCHAR)buf.data(), (ULONG)n, 0) >= 0;
    }
    if (good)
        good = BCryptFinishHash(h, hash.data(), hashLen, 0) >= 0;

    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (bytesOut) *bytesOut = total;
    if (!good) return std::string();

    static const char* hx = "0123456789abcdef";
    std::string out;
    out.reserve(hashLen * 2);
    for (unsigned char c : hash)
    {
        out.push_back(hx[c >> 4]);
        out.push_back(hx[c & 0x0F]);
    }
    ok = true;
    return out;
}

// ---- Base64 / DPAPI：保险库里存的是「只有当前 Windows 账户能解开」的密文
static std::string B64Enc(const std::string& in)
{
    if (in.empty()) return std::string();
    DWORD n = 0;
    if (!CryptBinaryToStringA((const BYTE*)in.data(), (DWORD)in.size(),
                              CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &n))
        return std::string();
    std::string out((size_t)n, '\0');
    if (!CryptBinaryToStringA((const BYTE*)in.data(), (DWORD)in.size(),
                              CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, out.data(), &n))
        return std::string();
    while (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}

static std::string B64Dec(const std::string& in)
{
    if (in.empty()) return std::string();
    DWORD n = 0;
    if (!CryptStringToBinaryA(in.c_str(), (DWORD)in.size(), CRYPT_STRING_BASE64, nullptr, &n, nullptr, nullptr))
        return std::string();
    std::string out((size_t)n, '\0');
    if (!CryptStringToBinaryA(in.c_str(), (DWORD)in.size(), CRYPT_STRING_BASE64,
                              (BYTE*)out.data(), &n, nullptr, nullptr))
        return std::string();
    out.resize(n);
    return out;
}

static bool ProtectBlob(const std::string& plain, std::string& out)
{
    DATA_BLOB in{};
    in.pbData = (BYTE*)plain.data();
    in.cbData = (DWORD)plain.size();
    DATA_BLOB enc{};
    if (!CryptProtectData(&in, L"XiaoChen Zip 密码保险库", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &enc))
        return false;
    out.assign((const char*)enc.pbData, (size_t)enc.cbData);
    LocalFree(enc.pbData);
    return true;
}

static bool UnprotectBlob(const std::string& blob, std::string& out)
{
    if (blob.empty()) return false;
    DATA_BLOB in{};
    in.pbData = (BYTE*)blob.data();
    in.cbData = (DWORD)blob.size();
    DATA_BLOB dec{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &dec))
        return false;
    out.assign((const char*)dec.pbData, (size_t)dec.cbData);
    LocalFree(dec.pbData);
    return true;
}

// ---- 工具箱自己的配置（与 settings.ini 放同一目录，互不干扰）
struct ProCfg
{
    int     volMB = 100;        // 分卷大小
    wstring bakSrc, bakDst;     // 备份源 / 目标
    int     bakDays = 1;        // 每几天跑一次
    int     bakKeep = 5;        // 保留几份
    bool    bakOn = false;      // 计划备份开没开
    wstring bakLast;            // 上次执行的日期（yyyy-mm-dd）
    bool    vaultAuto = true;   // 打开加密包时先用保险库里的密码试一次
};

static ProCfg g_pro;

static wstring ProIniFile()
{
    wstring s = SettingsFile();
    size_t cut = s.find_last_of(L'\\');
    if (cut == wstring::npos) return s + L".pro.ini";
    return s.substr(0, cut) + L"\\pro.ini";
}

static void LoadProCfg()
{
    wstring f = ProIniFile();
    StripIniBom(f);
    g_pro.volMB = (int)GetPrivateProfileIntW(L"pro", L"volMB", 100, f.c_str());
    if (g_pro.volMB < 1) g_pro.volMB = 1;
    if (g_pro.volMB > 4096) g_pro.volMB = 4096;

    g_pro.bakDays = (int)GetPrivateProfileIntW(L"pro", L"bakDays", 1, f.c_str());
    if (g_pro.bakDays < 1) g_pro.bakDays = 1;
    g_pro.bakKeep = (int)GetPrivateProfileIntW(L"pro", L"bakKeep", 5, f.c_str());
    if (g_pro.bakKeep < 1) g_pro.bakKeep = 1;
    g_pro.bakOn = GetPrivateProfileIntW(L"pro", L"bakOn", 0, f.c_str()) != 0;
    g_pro.vaultAuto = GetPrivateProfileIntW(L"pro", L"vaultAuto", 1, f.c_str()) != 0;

    wchar_t buf[MAX_PATH * 2] = {};
    GetPrivateProfileStringW(L"pro", L"bakSrc", L"", buf, MAX_PATH * 2, f.c_str());
    g_pro.bakSrc = buf;
    GetPrivateProfileStringW(L"pro", L"bakDst", L"", buf, MAX_PATH * 2, f.c_str());
    g_pro.bakDst = buf;
    wchar_t buf2[64] = {};
    GetPrivateProfileStringW(L"pro", L"bakLast", L"", buf2, 64, f.c_str());
    g_pro.bakLast = buf2;
}

static void SaveProCfg()
{
    wstring f = ProIniFile();
    WritePrivateProfileStringW(L"pro", L"volMB", std::to_wstring(g_pro.volMB).c_str(), f.c_str());
    WritePrivateProfileStringW(L"pro", L"bakSrc", g_pro.bakSrc.c_str(), f.c_str());
    WritePrivateProfileStringW(L"pro", L"bakDst", g_pro.bakDst.c_str(), f.c_str());
    WritePrivateProfileStringW(L"pro", L"bakDays", std::to_wstring(g_pro.bakDays).c_str(), f.c_str());
    WritePrivateProfileStringW(L"pro", L"bakKeep", std::to_wstring(g_pro.bakKeep).c_str(), f.c_str());
    WritePrivateProfileStringW(L"pro", L"bakOn", g_pro.bakOn ? L"1" : L"0", f.c_str());
    WritePrivateProfileStringW(L"pro", L"bakLast", g_pro.bakLast.c_str(), f.c_str());
    WritePrivateProfileStringW(L"pro", L"vaultAuto", g_pro.vaultAuto ? L"1" : L"0", f.c_str());
}

// ---- 密码保险库
struct VaultEntry
{
    wstring key;    // 压缩包名（可以写 *.zip 这样的后缀通配，也可以写 * 当通用密码）
    wstring pass;
};

static vector<VaultEntry> g_vault;
static bool g_vaultLoaded = false;

static wstring VaultFile()
{
    wstring s = SettingsFile();
    size_t cut = s.find_last_of(L'\\');
    if (cut == wstring::npos) return s + L".vault.dat";
    return s.substr(0, cut) + L"\\vault.dat";
}

static void VaultLoad()
{
    if (g_vaultLoaded) return;
    g_vaultLoaded = true;
    g_vault.clear();

    std::ifstream f(fs::path(VaultFile()), std::ios::binary);
    if (!f) return;
    std::string blob((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();

    std::string plain;
    if (!UnprotectBlob(blob, plain)) return;

    size_t pos = 0;
    while (pos < plain.size())
    {
        size_t nl = plain.find('\n', pos);
        if (nl == std::string::npos) nl = plain.size();
        std::string line = plain.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        VaultEntry e;
        e.key = WideOfUtf8(line.substr(0, tab));
        e.pass = WideOfUtf8(line.substr(tab + 1));
        if (!e.key.empty() && !e.pass.empty())
            g_vault.push_back(e);
    }
}

static void VaultSave()
{
    g_vaultLoaded = true;
    std::string plain;
    for (const auto& e : g_vault)
    {
        plain += Utf8Of(e.key);
        plain += '\t';
        plain += Utf8Of(e.pass);
        plain += '\n';
    }

    std::error_code ec;
    fs::path file(VaultFile());
    if (!file.parent_path().empty())
        fs::create_directories(file.parent_path(), ec);

    std::string blob;
    if (!plain.empty() && !ProtectBlob(plain, blob))
        return;

    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out.write(blob.data(), (std::streamsize)blob.size());
}

static void VaultSet(const wstring& key, const wstring& pass)
{
    VaultLoad();
    for (auto& e : g_vault)
    {
        if (_wcsicmp(e.key.c_str(), key.c_str()) == 0)
        {
            e.pass = pass;
            VaultSave();
            return;
        }
    }
    g_vault.push_back(VaultEntry{ key, pass });
    VaultSave();
}

static void VaultRemove(const wstring& key)
{
    VaultLoad();
    for (size_t i = 0; i < g_vault.size(); ++i)
    {
        if (_wcsicmp(g_vault[i].key.c_str(), key.c_str()) == 0)
        {
            g_vault.erase(g_vault.begin() + (long long)i);
            VaultSave();
            return;
        }
    }
}

// 按压缩包名去保险库里找密码：先精确名，再不带扩展名的名字，最后通配后缀，最后通用项
static bool VaultLookup(const wstring& archivePath, wstring& pass)
{
    if (archivePath.empty()) return false;
    VaultLoad();
    if (g_vault.empty()) return false;

    wstring name = fs::path(archivePath).filename().wstring();
    wstring stem = fs::path(archivePath).stem().wstring();
    wstring lower = name;
    for (auto& ch : lower) ch = towlower(ch);

    wstring generic;
    for (const auto& e : g_vault)
    {
        if (e.key == L"*") { generic = e.pass; continue; }
        if (_wcsicmp(e.key.c_str(), name.c_str()) == 0 || _wcsicmp(e.key.c_str(), stem.c_str()) == 0)
        {
            pass = e.pass;
            return true;
        }
        if (!e.key.empty() && e.key[0] == L'*')
        {
            wstring tail = e.key.substr(1);
            for (auto& ch : tail) ch = towlower(ch);
            if (lower.size() >= tail.size() &&
                lower.compare(lower.size() - tail.size(), tail.size(), tail) == 0)
            {
                pass = e.pass;
                return true;
            }
        }
    }
    if (!generic.empty())
    {
        pass = generic;
        return true;
    }
    return false;
}

// v3.1：解压前确认密码。带密码的包没有密码就压根不跑引擎，
// 免得引擎跳过加密项、或者只留下 0 字节空壳，看上去像「不用密码也能解」。
static bool PreparePasswordForArchive(const fs::path& ark)
{
    size_t encCount = 0;
    u64 encBytes = 0;
    if (!DetectEncryptedArchive(ark, encCount, encBytes))
        return true;                       // 没密码，照常解

    wstring path = ark.wstring();

    // 上一个包用过的密码不能拿来顶这个包（压缩时输入的密码也一样，见 StartWork）
    if (!g_password.empty() && !g_passwordArchive.empty() &&
        _wcsicmp(g_passwordArchive.c_str(), path.c_str()) != 0)
    {
        g_password.clear();
    }

    if (g_password.empty() && g_pro.vaultAuto)
    {
        wstring vp;
        if (VaultLookup(path, vp) && !vp.empty())
        {
            g_password = vp;
            g_passwordArchive = path;
        }
    }
    if (!g_password.empty())
        return true;

    if (!g_guiMode)
    {
        Line(FmtS(Tr(L"这个压缩包有密码（%s 个加密文件），请加 -p <密码> 再解压"),
                  { std::to_wstring(encCount) }));
        return false;
    }

    if (SendMessageW(g_hwnd, WM_APP_ASKPASS, 0, 0) != 1)
    {
        Line(Tr(L"这个压缩包有密码，没有密码解不开"));
        return false;
    }
    g_passwordArchive = path;
    Line(FmtS(Tr(L"这个包有 %s 个加密文件，用输入的密码解开"), { std::to_wstring(encCount) }));
    return true;
}

// ---- 分卷压缩 / 合并
// 切出来的文件叫 xxx.zip.001 / .002 ……，旁边附一份 xxx.zip.xzvol.txt 说明。
// 这样别的电脑上即使没装本程序，也能把 .001 起头的几个文件按顺序拼回去。
static int SplitPackage(const fs::path& pkg, int mbPerPart)
{
    std::error_code ec;
    if (!fs::exists(pkg, ec))
    {
        Line(FmtS(Tr(L"找不到要分卷的文件：%s"), { pkg.wstring() }));
        return 1;
    }

    u64 total = (u64)fs::file_size(pkg, ec);
    u64 partSize = (u64)mbPerPart * 1024ull * 1024ull;
    if (partSize == 0) partSize = 100ull * 1024ull * 1024ull;
    if (total <= partSize)
    {
        Line(FmtS(Tr(L"整个包只有 %s，没超过一卷的大小，不用分卷。"), { SizeText(total) }));
        return 0;
    }

    std::ifstream in(pkg, std::ios::binary);
    if (!in)
    {
        Line(Tr(L"打不开这个文件。"));
        return 1;
    }

    u64 done = 0;
    int index = 0;
    vector<fs::path> parts;
    std::vector<char> buf((size_t)std::min<u64>(partSize, 8ull * 1024ull * 1024ull));

    while (done < total)
    {
        wchar_t num[16];
        swprintf_s(num, 16, L".%03d", ++index);
        fs::path part = fs::path(pkg.wstring() + num);
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out)
        {
            Line(FmtS(Tr(L"写不了分卷：%s"), { part.wstring() }));
            return 1;
        }

        u64 left = std::min<u64>(partSize, total - done);
        while (left > 0)
        {
            size_t want = (size_t)std::min<u64>(left, (u64)buf.size());
            in.read(buf.data(), (std::streamsize)want);
            std::streamsize got = in.gcount();
            if (got <= 0) break;
            out.write(buf.data(), got);
            left -= (u64)got;
            done += (u64)got;
        }
        out.close();
        parts.push_back(part);

        PostStatus(FmtS(Tr(L"正在分卷 %s / %s"),
                        { SizeText(done), SizeText(total) }));
    }
    in.close();

    bool ok = false;
    std::string sha = Sha256File(pkg, ok);

    fs::path note(pkg.wstring() + L".xzvol.txt");
    {
        std::ofstream nf(note, std::ios::binary | std::ios::trunc);
        if (nf)
        {
            std::string text;
            text += "XiaoChen Zip 分卷包说明\r\n";
            text += "原始文件: " + Utf8Of(pkg.filename().wstring()) + "\r\n";
            text += "分卷数: " + std::to_string(parts.size()) + "\r\n";
            text += "每卷大小: " + std::to_string(mbPerPart) + " MB\r\n";
            text += "总字节: " + std::to_string(total) + "\r\n";
            text += "SHA256: " + (ok ? sha : std::string("(未计算)")) + "\r\n";
            text += "合并方法: 把 .001 .002 ... 按顺序拼回一个文件即可（本程序「分卷合并」可一键完成）。\r\n";
            nf.write(text.data(), (std::streamsize)text.size());
        }
    }

    Line(Tr(L"分卷完成"));
    Line(FmtS(Tr(L"切成 %s 卷，每卷 %s"), { std::to_wstring(parts.size()), SizeText(partSize) }));
    Line(FmtS(Tr(L"第一卷：%s"), { parts.front().wstring() }));
    Line(FmtS(Tr(L"说明文件：%s"), { note.wstring() }));
    if (ok)
        Line(L"SHA256: " + wstring(sha.begin(), sha.end()));

    g_lastOutput = parts.front().wstring();
    return 0;
}

// 从任意一个分卷（.001 / .002 …）反推卷列表；返回是否找到
static bool CollectVolumes(const fs::path& any, fs::path& base, vector<fs::path>& parts)
{
    parts.clear();
    wstring p = any.wstring();

    // 去掉末尾的 .NNN
    size_t dot = p.find_last_of(L'.');
    if (dot == wstring::npos) return false;
    wstring tail = p.substr(dot + 1);
    if (tail.size() != 3) return false;
    for (wchar_t ch : tail)
        if (!iswdigit(ch)) return false;
    base = fs::path(p.substr(0, dot));

    std::error_code ec;
    for (int i = 1; i <= 9999; ++i)
    {
        wchar_t num[16];
        swprintf_s(num, 16, L".%03d", i);
        fs::path cand(base.wstring() + num);
        if (!fs::exists(cand, ec)) break;
        parts.push_back(cand);
    }
    return !parts.empty();
}

static bool LooksLikeVolume(const fs::path& p)
{
    fs::path base;
    vector<fs::path> parts;
    return CollectVolumes(p, base, parts);
}

static int MergeVolumes(const fs::path& firstPart, fs::path outOverride = fs::path())
{
    fs::path base;
    vector<fs::path> parts;
    if (!CollectVolumes(firstPart, base, parts))
    {
        Line(Tr(L"这不是分卷文件：文件名需要以 .001 这样的三位数字结尾。"));
        return 1;
    }

    std::error_code ec;
    fs::path out = outOverride.empty() ? UniquePath(base) : outOverride;
    std::ofstream dst(out, std::ios::binary | std::ios::trunc);
    if (!dst)
    {
        Line(FmtS(Tr(L"写不了输出文件：%s"), { out.wstring() }));
        return 1;
    }

    u64 total = 0;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        std::ifstream in(parts[i], std::ios::binary);
        if (!in)
        {
            Line(FmtS(Tr(L"读不了这个分卷：%s"), { parts[i].wstring() }));
            return 1;
        }
        std::vector<char> buf(1 << 20);
        while (in)
        {
            in.read(buf.data(), (std::streamsize)buf.size());
            std::streamsize n = in.gcount();
            if (n <= 0) break;
            dst.write(buf.data(), n);
            total += (u64)n;
        }
        PostStatus(FmtS(Tr(L"正在合并第 %s / %s 卷"),
                        { std::to_wstring(i + 1), std::to_wstring(parts.size()) }));
    }
    dst.close();

    Line(Tr(L"分卷合并完成"));
    Line(FmtS(Tr(L"合入 %s 卷，还原出 %s"), { std::to_wstring(parts.size()), SizeText(total) }));
    Line(FmtS(Tr(L"输出：%s"), { out.wstring() }));

    // 说明文件里记了原始 SHA256，顺手核对一遍
    fs::path note(base.wstring() + L".xzvol.txt");
    if (fs::exists(note, ec))
    {
        std::ifstream nf(note, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(nf)), std::istreambuf_iterator<char>());
        std::string want;
        size_t pos = text.find("SHA256:");
        if (pos != std::string::npos)
        {
            pos += 7;
            while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t')) ++pos;
            while (pos < text.size() && isxdigit((unsigned char)text[pos]))
                want.push_back(text[pos++]);
        }
        bool ok = false;
        std::string got = Sha256File(out, ok);
        if (ok && want.size() == 64)
        {
            if (_stricmp(got.c_str(), want.c_str()) == 0)
                Line(Tr(L"校验通过：内容和分卷前的原始包完全一致"));
            else
            {
                Line(Tr(L"警告：校验和不一致，某个分卷可能缺了或损坏了"));
                Line(L"  期望 " + wstring(want.begin(), want.end()));
                Line(L"  实际 " + wstring(got.begin(), got.end()));
            }
        }
    }

    g_lastOutput = out.wstring();
    return 0;
}

// ---- 通用条目列表：zip 用本程序的解析器（拿得到大小、CRC、加密标志），
//      其他格式借 bsdtar 列目录（只有名字，没有每项大小）
static bool ListArchiveEntries(const fs::path& arc, vector<ZipEntry>& entries, wstring& err)
{
    entries.clear();

    ZipInfo info;
    wstring zipErr;
    if (ReadZipInfo(arc, info, zipErr))
    {
        entries = info.entries;
        return true;
    }

    wstring tar = FindTar();
    if (tar.empty())
    {
        err = Tr(L"系统里找不到 tar.exe，读不了这个格式的目录。");
        return false;
    }

    int code = -1;
    wstring text;
    if (!RunHidden(Quote(tar) + L" -t -f " + Quote(arc.wstring()), code, text) || code != 0)
    {
        err = Tr(L"读不出这个压缩包的目录，可能已损坏或需要密码。");
        return false;
    }

    size_t pos = 0;
    while (pos < text.size())
    {
        size_t nl = text.find(L'\n', pos);
        if (nl == wstring::npos) nl = text.size();
        wstring line = text.substr(pos, nl - pos);
        pos = nl + 1;
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ' || line.back() == L'\t'))
            line.pop_back();
        if (line.empty()) continue;
        ZipEntry e;
        e.name = line;
        entries.push_back(e);
    }
    return !entries.empty();
}

static wstring LowerOf(wstring s)
{
    for (auto& ch : s) ch = towlower(ch);
    return s;
}

// ---- 压缩包对比：谁多了、谁少了、谁变大了
static int ArchiveDiff(const fs::path& a, const fs::path& b)
{
    vector<ZipEntry> ea, eb;
    wstring err;

    Line(FmtS(Tr(L"对比：%s  ←→  %s"), { a.filename().wstring(), b.filename().wstring() }));
    if (!ListArchiveEntries(a, ea, err))
    {
        Line(FmtS(Tr(L"读不了第一个包：%s"), { a.wstring() }));
        Line(err);
        return 1;
    }
    if (!ListArchiveEntries(b, eb, err))
    {
        Line(FmtS(Tr(L"读不了第二个包：%s"), { b.wstring() }));
        Line(err);
        return 1;
    }

    std::map<wstring, u64> ma, mb;
    for (const auto& e : ea)
        if (!e.name.empty() && e.name.back() != L'/') ma[LowerOf(e.name)] = e.original;
    for (const auto& e : eb)
        if (!e.name.empty() && e.name.back() != L'/') mb[LowerOf(e.name)] = e.original;

    vector<wstring> onlyA, onlyB, changed;
    u64 sameCount = 0;
    for (const auto& kv : ma)
    {
        auto it = mb.find(kv.first);
        if (it == mb.end())
            onlyA.push_back(kv.first);
        else if (kv.second != it->second)
            changed.push_back(kv.first);
        else
            ++sameCount;
    }
    for (const auto& kv : mb)
        if (ma.find(kv.first) == ma.end())
            onlyB.push_back(kv.first);

    Line(FmtS(Tr(L"两个包各 %s / %s 个文件"), { std::to_wstring(ma.size()), std::to_wstring(mb.size()) }));
    Line(FmtS(Tr(L"内容完全相同：%s 个"), { std::to_wstring(sameCount) }));

    auto dump = [](const wchar_t* title, const vector<wstring>& list)
    {
        if (list.empty()) return;
        Line(FmtS(title, { std::to_wstring(list.size()) }));
        for (size_t i = 0; i < list.size() && i < 25; ++i)
            Line(L"  · " + list[i]);
        if (list.size() > 25)
            Line(L"  · ... " + std::to_wstring(list.size() - 25) + Tr(L" 个没展开列"));
    };

    dump(Tr(L"只在第一个包里（%s 个）："), onlyA);
    dump(Tr(L"只在第二个包里（%s 个）："), onlyB);
    dump(Tr(L"同名但大小不同（%s 个）："), changed);

    if (onlyA.empty() && onlyB.empty() && changed.empty())
        Line(Tr(L"结论：两个包的文件清单和每个文件的大小完全一致。"));

    return 0;
}

// ---- SHA-256 清单：生成一份可当证据的校验文件
static void CollectFilesForManifest(const fs::path& target, const fs::path& root,
                                    vector<fs::path>& files, u64& totalBytes)
{
    std::error_code ec;
    files.clear();
    totalBytes = 0;
    if (fs::is_directory(target, ec))
    {
        for (const auto& e : fs::recursive_directory_iterator(target, fs::directory_options::skip_permission_denied, ec))
        {
            std::error_code fe;
            if (!e.is_regular_file(fe)) continue;
            files.push_back(e.path());
            totalBytes += (u64)fs::file_size(e.path(), fe);
        }
    }
    else if (fs::is_regular_file(target, ec))
    {
        files.push_back(target);
        totalBytes += (u64)fs::file_size(target, ec);
    }
}

static int MakeShaManifest(const fs::path& target)
{
    std::error_code ec;
    if (!fs::exists(target, ec))
    {
        Line(FmtS(Tr(L"找不到：%s"), { target.wstring() }));
        return 1;
    }

    // 清单里的路径按「清单所在目录」为基准，这样把清单和素材一起搬走也能校验
    fs::path root = target.parent_path();
    if (root.empty()) root = fs::current_path();
    {
        std::error_code ab;
        root = fs::absolute(root, ab);
        if (ab) root = target.parent_path();
    }

    vector<fs::path> files;
    u64 total = 0;
    CollectFilesForManifest(target, root, files, total);
    if (files.empty())
    {
        Line(Tr(L"这里没有任何文件可以生成清单。"));
        return 1;
    }

    fs::path out = target;
    if (fs::is_directory(target, ec))
        out = fs::path(target.wstring() + L".sha256");
    else
    {
        wstring name = target.filename().wstring();
        out = target.parent_path() / (name + L".sha256");
    }
    out = UniquePath(out);

    std::ofstream f(out, std::ios::binary | std::ios::trunc);
    if (!f)
    {
        Line(FmtS(Tr(L"写不了清单文件：%s"), { out.wstring() }));
        return 1;
    }

    Line(FmtS(Tr(L"正在计算 %s 个文件的 SHA-256……"), { std::to_wstring(files.size()) }));

    size_t done = 0;
    u64 hashedBytes = 0;
    for (const auto& p : files)
    {
        bool ok = false;
        u64 sz = 0;
        std::string h = Sha256File(p, ok, &sz);
        if (!ok) continue;

        std::error_code rel;
        fs::path rp = fs::relative(p, root, rel);
        if (rel || rp.empty()) rp = p.filename();

        std::string line = h + "  " + Utf8Of(rp.generic_wstring()) + "\r\n";
        f.write(line.data(), (std::streamsize)line.size());

        hashedBytes += sz;
        if ((++done % 200) == 0)
            PostStatus(FmtS(Tr(L"已算 %s / %s 个文件"),
                            { std::to_wstring(done), std::to_wstring(files.size()) }));
    }
    f.close();

    Line(Tr(L"清单生成完成"));
    Line(FmtS(Tr(L"清单文件：%s"), { out.wstring() }));
    Line(FmtS(Tr(L"收录 %s 个文件，合计 %s"), { std::to_wstring(done), SizeText(hashedBytes) }));
    Line(Tr(L"以后用「校验清单」就能发现哪个文件被改过或损坏了"));

    g_lastOutput = out.wstring();
    return 0;
}

static int VerifyShaManifest(const fs::path& manifest)
{
    std::ifstream f(manifest, std::ios::binary);
    if (!f)
    {
        Line(FmtS(Tr(L"打不开清单：%s"), { manifest.wstring() }));
        return 1;
    }

    fs::path base = manifest.parent_path();
    Line(FmtS(Tr(L"按清单校验：%s"), { manifest.filename().wstring() }));

    size_t checked = 0, good = 0, bad = 0, missing = 0;
    std::string raw;
    while (std::getline(f, raw))
    {
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        if (raw.size() < 66) continue;

        std::string want = raw.substr(0, 64);
        size_t p = 64;
        while (p < raw.size() && (raw[p] == ' ' || raw[p] == '\t')) ++p;
        std::string rel = raw.substr(p);
        if (rel.empty() || want.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
            continue;

        fs::path file = base / fs::path(WideOfUtf8(rel));
        std::error_code ec;
        ++checked;

        if (!fs::exists(file, ec))
        {
            ++missing;
            Line(L"  [缺失] " + WideOfUtf8(rel));
            continue;
        }

        bool ok = false;
        std::string got = Sha256File(file, ok);
        if (!ok)
        {
            ++bad;
            Line(L"  [读不了] " + WideOfUtf8(rel));
        }
        else if (_stricmp(got.c_str(), want.c_str()) == 0)
            ++good;
        else
        {
            ++bad;
            Line(L"  [不一致] " + WideOfUtf8(rel));
        }
    }

    Line(FmtS(Tr(L"校验完成：共 %s 项，通过 %s，不一致 %s，缺失 %s"),
              { std::to_wstring(checked), std::to_wstring(good),
                std::to_wstring(bad), std::to_wstring(missing) }));
    if (checked == 0)
    {
        Line(Tr(L"这份清单里没有可识别的行。"));
        return 1;
    }
    if (bad == 0 && missing == 0)
        Line(Tr(L"全部通过：这些文件和做清单时一模一样"));
    else
        Line(Tr(L"有问题的文件已在上面逐条标出"));
    return (bad == 0 && missing == 0) ? 0 : 1;
}

// ---- 内容画像：先看清里面是什么，再决定怎么压
struct ExtStat
{
    wstring ext;
    u64 bytes = 0;
    size_t count = 0;
};

static bool ExtIsPacked(const wstring& ext)
{
    static const wchar_t* packed[] = {
        L"jpg", L"jpeg", L"png", L"gif", L"webp", L"heic", L"bmp", L"mp4", L"mkv", L"avi",
        L"mov", L"wmv", L"mp3", L"flac", L"aac", L"m4a", L"ogg", L"zip", L"7z", L"rar",
        L"gz", L"bz2", L"xz", L"zst", L"docx", L"xlsx", L"pptx", L"apk", L"jar", L"pdf"
    };
    for (auto p : packed)
        if (ext == p) return true;
    return false;
}

struct ProfileResult
{
    u64 totalBytes = 0;
    size_t fileCount = 0;
    u64 packedBytes = 0;
    vector<ExtStat> byExt;
    vector<std::pair<u64, wstring>> topFiles;
    bool hasSizes = true;   // 有些格式读不到每项大小
};

static ProfileResult ProfileTarget(const fs::path& target, wstring& err)
{
    ProfileResult r;
    std::map<wstring, ExtStat> agg;
    vector<std::pair<u64, wstring>> tops;

    std::error_code ec;
    if (fs::exists(target, ec) && fs::is_directory(target, ec))
    {
        for (const auto& e : fs::recursive_directory_iterator(target, fs::directory_options::skip_permission_denied, ec))
        {
            std::error_code fe;
            if (!e.is_regular_file(fe)) continue;

            u64 sz = (u64)fs::file_size(e.path(), fe);
            wstring ext = LowerOf(e.path().extension().wstring());
            if (!ext.empty() && ext[0] == L'.') ext = ext.substr(1);
            if (ext.empty()) ext = L"(无扩展名)";

            ExtStat& s = agg[ext];
            s.ext = ext;
            s.bytes += sz;
            ++s.count;

            r.totalBytes += sz;
            ++r.fileCount;
            if (ExtIsPacked(ext)) r.packedBytes += sz;
            tops.push_back({ sz, e.path().filename().wstring() });
        }
    }
    else if (fs::exists(target, ec))
    {
        vector<ZipEntry> entries;
        if (!ListArchiveEntries(target, entries, err))
            return r;

        for (const auto& e : entries)
        {
            if (!e.name.empty() && e.name.back() == L'/') continue;
            wstring ext = LowerOf(fs::path(e.name).extension().wstring());
            if (!ext.empty() && ext[0] == L'.') ext = ext.substr(1);
            if (ext.empty()) ext = L"(无扩展名)";

            ExtStat& s = agg[ext];
            s.ext = ext;
            s.bytes += e.original;
            ++s.count;

            r.totalBytes += e.original;
            ++r.fileCount;
            if (e.original == 0) r.hasSizes = false;
            if (ExtIsPacked(ext)) r.packedBytes += e.original;
            tops.push_back({ e.original, e.name });
        }
    }
    else
    {
        err = Tr(L"找不到这个路径。");
        return r;
    }

    for (auto& kv : agg)
        r.byExt.push_back(kv.second);
    std::sort(r.byExt.begin(), r.byExt.end(),
              [](const ExtStat& x, const ExtStat& y) { return x.bytes > y.bytes; });

    std::sort(tops.begin(), tops.end(),
              [](const auto& x, const auto& y) { return x.first > y.first; });
    for (size_t i = 0; i < tops.size() && i < 10; ++i)
        r.topFiles.push_back(tops[i]);

    return r;
}

static void PrintProfile(const ProfileResult& r, const wstring& title)
{
    Line(FmtS(Tr(L"内容画像：%s"), { title }));
    if (r.fileCount == 0)
    {
        Line(Tr(L"里面没有文件。"));
        return;
    }

    Line(FmtS(Tr(L"共 %s 个文件，原始体积 %s"),
              { std::to_wstring(r.fileCount), SizeText(r.totalBytes) }));

    double packedRatio = r.totalBytes > 0 ? (double)r.packedBytes / (double)r.totalBytes * 100.0 : 0.0;
    wchar_t ratio[80];
    swprintf_s(ratio, 80, Tr(L"已经是压缩格式的内容占 %.1f%%"), packedRatio);
    Line(wstring(ratio));

    Line(Tr(L"占用空间最多的类型："));
    for (size_t i = 0; i < r.byExt.size() && i < 8; ++i)
    {
        const auto& s = r.byExt[i];
        double pct = r.totalBytes > 0 ? (double)s.bytes / (double)r.totalBytes * 100.0 : 0.0;
        int bars = (int)(pct / 4.0);
        wstring bar;
        for (int k = 0; k < bars && k < 25; ++k) bar += L'#';
        wchar_t line[256];
        swprintf_s(line, 256, L"  %-10s %5.1f%%  %s  (%s 个)",
                   s.ext.c_str(), pct, bar.c_str(), std::to_wstring(s.count).c_str());
        Line(wstring(line));
    }

    if (!r.topFiles.empty())
    {
        Line(Tr(L"占地方最大的 10 个文件："));
        for (const auto& f : r.topFiles)
        {
            if (f.first == 0) continue;
            Line(L"  " + SizeText(f.first) + L"   " + f.second);
        }
    }

    if (!r.hasSizes)
        Line(Tr(L"提示：这个格式的目录里没有记录每个文件的大小，只能按文件名统计"));
}

// ---- 智能推荐：按内容构成给格式和强度打分（本地规则，不联网）
struct Advice
{
    int fmt = 0;
    int level = 2;
    wstring why;
};

static Advice MakeAdvice(const ProfileResult& r)
{
    Advice a;
    if (r.fileCount == 0)
    {
        a.why = Tr(L"里面没有东西，按默认的 ZIP 标准强度就行。");
        return a;
    }

    double packed = r.totalBytes > 0 ? (double)r.packedBytes / (double)r.totalBytes : 0.0;

    if (packed >= 0.72)
    {
        a.fmt = 0;      // ZIP
        a.level = 1;    // 快
        a.why = Tr(L"大部分内容本身已经是压缩格式（图片、视频、办公文档），再压几乎不会变小，"
                   L"所以按 ZIP + 快档处理：速度最快，兼容性最好。");
    }
    else if (r.totalBytes > 4ull * 1024 * 1024 * 1024)
    {
        a.fmt = 6;      // TAR.ZST
        a.level = 2;
        a.why = Tr(L"总体积超过 4 GB，用 TAR.ZST 这种又快又小的组合更划算，比 7Z 最大档省下大量等待时间。");
    }
    else if (r.fileCount > 2000 && r.totalBytes < 200ull * 1024 * 1024)
    {
        a.fmt = 1;      // 7Z
        a.level = 3;
        a.why = Tr(L"小文件很多、总量不大，7Z 最大档能把重复的目录结构和文本冗余压到底，体积最省。");
    }
    else if (packed < 0.25)
    {
        a.fmt = 1;      // 7Z
        a.level = 3;
        a.why = Tr(L"以文本、源码、日志、未压缩数据为主，7Z 最大档通常能再省一半以上空间。");
    }
    else
    {
        a.fmt = 1;      // 7Z
        a.level = 2;
        a.why = Tr(L"内容混杂，7Z 标准档在体积和速度之间最平衡。");
    }
    return a;
}

static int AdviseFor(const fs::path& target, bool apply)
{
    wstring err;
    ProfileResult r = ProfileTarget(target, err);
    if (r.fileCount == 0)
    {
        Line(err.empty() ? Tr(L"这里没有可分析的内容。") : err);
        return 1;
    }

    PrintProfile(r, target.filename().wstring());
    Advice a = MakeAdvice(r);

    Line(FmtS(Tr(L"建议：%s  ·  %s 档"), { wstring(kFmts[a.fmt].label),
              a.level == 0 ? wstring(L"存储") : a.level == 1 ? wstring(L"快")
              : a.level == 2 ? wstring(L"标准") : wstring(L"最大") }));
    Line(a.why);

    if (apply)
    {
        g_cfg.format = a.fmt;
        g_cfg.level = a.level;
        SaveSettings();
        Line(Tr(L"已把默认格式和强度改成上面这套，下次点「压缩」直接按它来"));
    }
    return 0;
}

// ---- 包内搜索：不解压，按文件名找；zip 还能顺带翻一下小文本的内容
static int SearchInArchive(const fs::path& arc, const wstring& keyword)
{
    if (keyword.empty())
    {
        Line(Tr(L"没有输入关键词。"));
        return 1;
    }

    vector<ZipEntry> entries;
    wstring err;
    if (!ListArchiveEntries(arc, entries, err))
    {
        Line(err);
        return 1;
    }

    wstring kw = LowerOf(keyword);
    size_t hits = 0;
    Line(FmtS(Tr(L"在 %s 里搜索「%s」"), { arc.filename().wstring(), keyword }));

    for (const auto& e : entries)
    {
        if (e.name.empty() || e.name.back() == L'/') continue;
        if (LowerOf(e.name).find(kw) == wstring::npos) continue;
        ++hits;
        if (hits <= 60)
            Line(L"  · " + e.name + (e.original ? L"   (" + SizeText(e.original) + L")" : L""));
    }
    if (hits > 60)
        Line(L"  · ... " + std::to_wstring(hits - 60) + Tr(L" 个没展开列"));

    Line(hits ? FmtS(Tr(L"按文件名找到 %s 个"), { std::to_wstring(hits) })
              : Tr(L"按文件名没找到匹配项"));

    // 内容搜索：只对 zip、只翻前 30 个不大的文本类条目
    ZipInfo zipInfo;
    wstring ze;
    if (ReadZipInfo(arc, zipInfo, ze))
    {
        wstring tar = FindTar();
        if (!tar.empty())
        {
            int scanned = 0;
            Line(Tr(L"顺手翻一下包内小文本的内容……"));
            for (const auto& e : zipInfo.entries)
            {
                if (scanned >= 30) break;
                if (e.name.empty() || e.name.back() == L'/') continue;
                if (e.original == 0 || e.original > 2ull * 1024 * 1024) continue;
                wstring ext = LowerOf(fs::path(e.name).extension().wstring());
                if (ext != L".txt" && ext != L".md" && ext != L".log" && ext != L".csv"
                    && ext != L".json" && ext != L".xml" && ext != L".ini" && ext != L".cpp"
                    && ext != L".h" && ext != L".py" && ext != L".html" && ext != L".js")
                    continue;

                ++scanned;
                int code = -1;
                wstring content;
                RunHidden(Quote(tar) + L" -x -f " + Quote(arc.wstring()) + L" -O " + Quote(e.name),
                          code, content);
                if (code != 0 || content.empty()) continue;
                if (LowerOf(content).find(kw) != wstring::npos)
                {
                    Line(Tr(L"  内容命中：") + e.name);
                    ++hits;
                }
            }
        }
    }

    Line(hits ? Tr(L"搜索结束，结果都在上面") : Tr(L"什么都没找到，换个短一点的关键词试试"));
    return hits ? 0 : 1;
}

// ---- 重复内容检测：同一份东西被存了好几遍，就是白占空间
static int DedupReport(const fs::path& target)
{
    std::error_code ec;
    std::vector<std::pair<u64, fs::path>> files;

    if (fs::is_directory(target, ec))
    {
        for (const auto& e : fs::recursive_directory_iterator(target, fs::directory_options::skip_permission_denied, ec))
        {
            std::error_code fe;
            if (!e.is_regular_file(fe)) continue;
            u64 sz = (u64)fs::file_size(e.path(), fe);
            if (sz == 0) continue;
            files.push_back({ sz, e.path() });
        }
    }
    else if (fs::is_regular_file(target, ec))
    {
        files.push_back({ (u64)fs::file_size(target, ec), target });
    }

    if (files.empty())
    {
        Line(Tr(L"这里没有文件可查。"));
        return 1;
    }

    std::sort(files.begin(), files.end(),
              [](const auto& x, const auto& y) { return x.first > y.first; });

    Line(FmtS(Tr(L"重复内容检测：%s"), { target.wstring() }));
    Line(FmtS(Tr(L"共 %s 个文件，%s"),
              { std::to_wstring(files.size()),
                SizeText(std::accumulate(files.begin(), files.end(), (u64)0,
                                         [](u64 acc, const auto& p) { return acc + p.first; })) }));

    size_t groups = 0;
    u64 wasted = 0;
    size_t i = 0;
    while (i < files.size() && groups < 40)
    {
        size_t j = i;
        while (j < files.size() && files[j].first == files[i].first) ++j;
        if (j - i >= 2 && files[i].first >= 1024)
        {
            // 同大小的组里，按内容哈希再确认一次
            std::map<std::string, vector<fs::path>> byHash;
            for (size_t k = i; k < j && k < i + 30; ++k)
            {
                bool ok = false;
                std::string h = Sha256File(files[k].second, ok);
                if (ok) byHash[h].push_back(files[k].second);
            }
            bool reported = false;
            for (const auto& kv : byHash)
            {
                if (kv.second.size() < 2) continue;
                if (!reported)
                {
                    Line(FmtS(Tr(L"下面这些文件内容完全相同（各 %s）："), { SizeText(files[i].first) }));
                    reported = true;
                    ++groups;
                }
                for (const auto& p : kv.second)
                    Line(L"  · " + p.wstring());
                wasted += files[i].first * (u64)(kv.second.size() - 1);
                Line(L"");
            }
        }
        i = j;
    }

    if (groups == 0)
        Line(Tr(L"没有发现重复内容，这个目录很干净"));
    else
        Line(FmtS(Tr(L"把重复的只留一份，大约能省 %s"), { SizeText(wasted) }));
    return 0;
}

// ---- 一键体检：加密、完整性、结构、体积一起看
static int HealthCheck(const fs::path& arc)
{
    std::error_code ec;
    if (!fs::exists(arc, ec))
    {
        Line(Tr(L"找不到这个压缩包。"));
        return 1;
    }

    Line(FmtS(Tr(L"体检报告：%s"), { arc.filename().wstring() }));
    Line(FmtS(Tr(L"体积：%s"), { SizeText((u64)fs::file_size(arc, ec)) }));

    vector<ZipEntry> entries;
    wstring err;
    if (!ListArchiveEntries(arc, entries, err))
    {
        Line(Tr(L"结论：目录结构都读不出来，这个包损坏得比较严重。"));
        Line(Tr(L"建议：用主界面的「修复压缩包」试着抢救一遍。"));
        return 1;
    }

    size_t files = 0;
    u64 original = 0, packed = 0;
    bool encrypted = false;
    for (const auto& e : entries)
    {
        if (!e.name.empty() && e.name.back() == L'/') continue;
        ++files;
        original += e.original;
        packed += e.compressed;
        if (e.flags & 1) encrypted = true;
    }

    Line(FmtS(Tr(L"结构：%s 个文件，目录表完整"), { std::to_wstring(files) }));
    if (original > 0)
    {
        double ratio = (1.0 - (double)packed / (double)original) * 100.0;
        wchar_t buf[80];
        swprintf_s(buf, 80, Tr(L"压缩率：原始 %s → 包内 %s（省 %.1f%%）"),
                   SizeText(original).c_str(), SizeText(packed).c_str(), ratio);
        Line(wstring(buf));
    }
    Line(encrypted ? Tr(L"加密：有密码保护（别人拿到也打不开）") : Tr(L"加密：没有密码"));

    // 深度校验：真把内容全解一遍，只有这样才能验 CRC
    wstring tar = FindTar();
    if (!tar.empty() && !encrypted)
    {
        u64 sz = (u64)fs::file_size(arc, ec);
        if (sz > 8ull * 1024 * 1024 * 1024)
            Line(Tr(L"体积超过 8 GB，跳过逐字节校验（太久了）"));
        else
        {
            PostStatus(Tr(L"正在逐字节校验包内内容……"));
            wstring cmd = Quote(L"C:\\Windows\\System32\\cmd.exe") + L" /c \"" + Quote(tar)
                        + L" -x -f " + Quote(arc.wstring()) + L" -O 1>NUL 2>NUL\"";
            int code = -1;
            wstring dump;
            RunHidden(cmd, code, dump);
            Line(code == 0 ? Tr(L"数据校验：通过，每个字节都能正确解出来")
                           : Tr(L"数据校验：有问题，有损坏的片段（可以试「修复压缩包」）"));
        }
    }
    else if (encrypted)
        Line(Tr(L"数据校验：有密码的包跳过（需要先输密码）"));

    if (files > 0 && original > 0)
    {
        u64 avg = original / (u64)files;
        Line(FmtS(Tr(L"平均文件大小：%s"), { SizeText(avg) }));
        if (avg < 32 * 1024 && files > 3000)
            Line(Tr(L"结构提示：小文件很多，用 7Z 归档通常比 ZIP 更省空间"));
    }

    Line(Tr(L"体检结束，上面每一条都可以直接拿来判断这个包能不能放心用"));
    return 0;
}

// ---- 定时增量备份：隔几天把指定文件夹里变化过的内容打成一个包
static long long DateToDay(int y, int m, int d)
{
    // 简化儒略日，够用来算天数差
    int a = (14 - m) / 12;
    int yy = y + 4800 - a;
    int mm = m + 12 * a - 3;
    return d + (153 * mm + 2) / 5 + 365 * yy + yy / 4 - yy / 100 + yy / 400 - 32045;
}

static wstring TodayStamp()
{
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[32];
    swprintf_s(buf, 32, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    return buf;
}

static wstring NowStamp()
{
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[32];
    swprintf_s(buf, 32, L"%04d%02d%02d_%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    return buf;
}

static bool BackupDue()
{
    if (!g_pro.bakOn) return false;
    if (g_pro.bakSrc.empty() || g_pro.bakDst.empty()) return false;
    if (g_pro.bakLast.empty()) return true;

    int y = 0, m = 0, d = 0;
    if (swscanf_s(g_pro.bakLast.c_str(), L"%d-%d-%d", &y, &m, &d) != 3) return true;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    long long last = DateToDay(y, m, d);
    long long today = DateToDay(st.wYear, st.wMonth, st.wDay);
    return (today - last) >= g_pro.bakDays;
}

static int BackupRun(bool manual)
{
    std::error_code ec;
    if (g_pro.bakSrc.empty() || g_pro.bakDst.empty())
    {
        Line(Tr(L"备份还没设置：先选好要备份的文件夹，再选备份放在哪儿。"));
        return 1;
    }
    if (!fs::is_directory(fs::path(g_pro.bakSrc), ec))
    {
        Line(FmtS(Tr(L"要备份的文件夹不存在：%s"), { g_pro.bakSrc }));
        return 1;
    }

    fs::create_directories(fs::path(g_pro.bakDst), ec);
    if (!fs::is_directory(fs::path(g_pro.bakDst), ec))
    {
        Line(FmtS(Tr(L"备份位置建不出来：%s"), { g_pro.bakDst }));
        return 1;
    }

    // 上一次的清单：相对路径 → 大小 + 修改时间
    fs::path state = fs::path(g_pro.bakDst) / L".xcbackup.state";
    std::map<wstring, std::pair<u64, u64>> last;
    {
        std::ifstream sf(state, std::ios::binary);
        std::string line;
        while (sf && std::getline(sf, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t t1 = line.find('\t');
            if (t1 == std::string::npos) continue;
            size_t t2 = line.find('\t', t1 + 1);
            if (t2 == std::string::npos) continue;
            u64 size = (u64)_strtoui64(line.substr(0, t1).c_str(), nullptr, 10);
            u64 time = (u64)_strtoui64(line.substr(t1 + 1, t2 - t1 - 1).c_str(), nullptr, 10);
            wstring rel = WideOfUtf8(line.substr(t2 + 1));
            last[rel] = { size, time };
        }
    }

    fs::path srcRoot(g_pro.bakSrc);
    vector<std::pair<wstring, std::pair<u64, u64>>> changed;
    u64 scanBytes = 0;

    for (const auto& e : fs::recursive_directory_iterator(srcRoot, fs::directory_options::skip_permission_denied, ec))
    {
        std::error_code fe;
        if (!e.is_regular_file(fe)) continue;

        u64 sz = (u64)fs::file_size(e.path(), fe);
        u64 tm = 0;
        {
            std::error_code te;
            auto ft = fs::last_write_time(e.path(), te);
            if (!te)
                tm = (u64)std::chrono::duration_cast<std::chrono::seconds>(ft.time_since_epoch()).count();
        }

        std::error_code relEc;
        fs::path rel = fs::relative(e.path(), srcRoot, relEc);
        if (relEc || rel.empty()) continue;

        wstring relKey = rel.generic_wstring();
        auto it = last.find(relKey);
        if (it == last.end() || it->second.first != sz || it->second.second != tm)
            changed.push_back({ relKey, { sz, tm } });
        scanBytes += sz;
    }

    Line(FmtS(Tr(L"备份扫描：源共 %s，其中 %s 个文件有变化"),
              { SizeText(scanBytes), std::to_wstring(changed.size()) }));

    if (changed.empty())
    {
        Line(Tr(L"没有任何变化，这次不用生成新备份。"));
        g_pro.bakLast = TodayStamp();
        SaveProCfg();
        return 0;
    }

    wstring tar = FindTar();
    if (tar.empty())
    {
        Line(Tr(L"系统里找不到 tar.exe，没法打包。"));
        return 1;
    }

    // 增量：只把变化过的文件打进去，包内保留「源文件夹名/相对路径」，还原时一眼看得出从哪来
    fs::path out = fs::path(g_pro.bakDst) / (wstring(L"备份_") + NowStamp() + L".zip");
    out = UniquePath(out);

    fs::path srcParent = srcRoot.parent_path();
    if (srcParent.empty()) srcParent = fs::current_path();
    wstring srcName = srcRoot.filename().wstring();
    if (srcName.empty()) srcName = L"backup";

    wstring args;
    for (const auto& c : changed)
        args += L" -C " + Quote(srcParent.wstring()) + L" " + Quote(srcName + L"/" + c.first);

    wstring cmd = Quote(tar) + L" -a -c -f " + Quote(out.wstring()) + args;
    int code = -1;
    wstring dump;
    if (!RunHidden(cmd, code, dump) || code != 0)
    {
        Line(FmtS(Tr(L"备份打包失败（返回码 %s）"), { std::to_wstring(code) }));
        if (!dump.empty())
        {
            wstring tail = dump.size() > 500 ? dump.substr(dump.size() - 500) : dump;
            Line(tail);
        }
        return 1;
    }

    // 成功后刷新清单
    {
        std::ofstream sf(state, std::ios::binary | std::ios::trunc);
        for (const auto& kv : last)
        {
            // 保留没变的旧记录
            if (std::find_if(changed.begin(), changed.end(),
                             [&](const auto& c) { return c.first == kv.first; }) != changed.end())
                continue;
            std::string line = std::to_string(kv.second.first) + "\t"
                             + std::to_string(kv.second.second) + "\t"
                             + Utf8Of(kv.first) + "\r\n";
            sf.write(line.data(), (std::streamsize)line.size());
        }
        for (const auto& c : changed)
        {
            std::string line = std::to_string(c.second.first) + "\t"
                             + std::to_string(c.second.second) + "\t"
                             + Utf8Of(c.first) + "\r\n";
            sf.write(line.data(), (std::streamsize)line.size());
        }
    }

    Line(Tr(L"备份完成"));
    Line(FmtS(Tr(L"新增备份：%s"), { out.wstring() }));
    Line(FmtS(Tr(L"本次包含 %s 个变化文件"), { std::to_wstring(changed.size()) }));

    // 滚动保留：只留最近 N 份
    vector<fs::path> olds;
    for (const auto& e : fs::directory_iterator(fs::path(g_pro.bakDst), ec))
    {
        std::error_code fe;
        if (!e.is_regular_file(fe)) continue;
        wstring name = e.path().filename().wstring();
        if (name.rfind(L"备份_", 0) == 0 && LowerOf(e.path().extension().wstring()) == L".zip")
            olds.push_back(e.path());
    }
    std::sort(olds.begin(), olds.end());
    while ((int)olds.size() > g_pro.bakKeep)
    {
        std::error_code de;
        fs::remove(olds.front(), de);
        Line(FmtS(Tr(L"按保留份数删掉旧备份：%s"), { olds.front().filename().wstring() }));
        olds.erase(olds.begin());
    }

    g_pro.bakLast = TodayStamp();
    SaveProCfg();
    g_lastOutput = out.wstring();
    if (manual && g_guiMode && g_cfg.openAfter)
        OpenResult(out.wstring());
    return 0;
}

// ---- 解压统一入口：拖进来的是分卷就先拼回去，再按普通包解
static int ExtractAny(const fs::path& p, fs::path dest = fs::path(), bool uniqueDest = true)
{
    if (LooksLikeVolume(p))
    {
        fs::path base;
        vector<fs::path> parts;
        if (CollectVolumes(p, base, parts))
        {
            std::error_code ec;
            fs::path merged = fs::temp_directory_path(ec)
                            / (L"xzvol_" + std::to_wstring(GetTickCount64()) + L"_" + base.filename().wstring());
            Line(FmtS(Tr(L"这是分卷包，先把 %s 卷合并起来……"), { std::to_wstring(parts.size()) }));
            int rc = MergeVolumes(p, merged);
            if (rc != 0) return rc;

            int xr = Extract(merged, dest, uniqueDest);
            std::error_code de;
            fs::remove(merged, de);
            return xr;
        }
    }
    return Extract(p, dest, uniqueDest);
}

// ---------------------------------------------------------------- 文件关联（打开方式）

static const wchar_t* kProgId = L"XiaoChenZip.Archive";

// 注册给「打开方式」的扩展名（不求成为默认，只在右键菜单和打开方式列表里出现）
static const wchar_t* kAssocExts[] =
{
    L".zip", L".7z", L".rar", L".tar", L".gz", L".bz2", L".xz", L".zst", L".lzma",
    L".lz", L".lz4", L".z", L".cab", L".iso", L".cpio", L".deb", L".rpm", L".ar",
    L".xar", L".lzh", L".lha", L".tgz", L".tbz2", L".txz", L".tzst", L".tlzma", L".taz",
    L".cpio.gz", L".cpio.bz2", L".apk", L".jar", L".epub"
};
static const int kAssocExtCount = (int)(sizeof(kAssocExts) / sizeof(kAssocExts[0]));

static wstring ExePath()
{
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return wstring(buf);
}

static wstring ExeName()
{
    fs::path p(ExePath());
    return p.filename().wstring();
}

static bool RegSet(HKEY root, const wstring& sub, const wchar_t* name, const wstring& val)
{
    HKEY k = nullptr;
    if (RegCreateKeyExW(root, sub.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS)
        return false;
    LONG r = RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(),
                            (DWORD)((val.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

static bool RegDelValue(HKEY root, const wstring& sub, const wchar_t* name)
{
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS)
        return false;
    LONG r = RegDeleteValueW(k, name);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

// 当前有没有把本程序注册成压缩包的打开方式
static bool AssocRegistered()
{
    HKEY k = nullptr;
    wstring sub = wstring(L"Software\\Classes\\") + kProgId;
    bool ok = RegOpenKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, KEY_READ, &k) == ERROR_SUCCESS;
    if (ok) RegCloseKey(k);
    return ok;
}

// 只写 HKCU，不需要管理员权限；不抢默认关联，只往「打开方式」里加一项
// exeIn 为空时用自己；安装流程要传「装到目录里的那个程序」，不能传安装包自己
static bool ApplyAssoc(bool on, const wstring& exeIn = wstring())
{
    wstring base = L"Software\\Classes\\";
    wstring exe = exeIn.empty() ? ExePath() : exeIn;
    wstring appKey = base + L"Applications\\" + fs::path(exe).filename().wstring();

    if (on)
    {
        RegSet(HKEY_CURRENT_USER, base + kProgId, nullptr, L"XiaoChen Zip 压缩包");
        RegSet(HKEY_CURRENT_USER, base + kProgId + L"\\DefaultIcon", nullptr, L"\"" + exe + L"\",0");
        RegSet(HKEY_CURRENT_USER, base + kProgId + L"\\shell\\open", nullptr, Tr(L"用 XiaoChen Zip 打开"));
        RegSet(HKEY_CURRENT_USER, base + kProgId + L"\\shell\\open\\command", nullptr,
               L"\"" + exe + L"\" \"%1\"");
        RegSet(HKEY_CURRENT_USER, base + kProgId + L"\\shell\\extract", nullptr, Tr(L"解压到当前文件夹"));
        RegSet(HKEY_CURRENT_USER, base + kProgId + L"\\shell\\extract\\command", nullptr,
               L"\"" + exe + L"\" -x \"%1\" -q");
        RegSet(HKEY_CURRENT_USER, appKey, L"FriendlyAppName", L"XiaoChen Zip");
        RegSet(HKEY_CURRENT_USER, appKey + L"\\shell\\open\\command", nullptr,
               L"\"" + exe + L"\" \"%1\"");
        for (int i = 0; i < kAssocExtCount; ++i)
        {
            wstring ext = kAssocExts[i];
            RegSet(HKEY_CURRENT_USER, appKey + L"\\SupportedTypes", ext.c_str(), L"");
            RegSet(HKEY_CURRENT_USER, base + ext + L"\\OpenWithProgids", kProgId, L"");
        }
    }
    else
    {
        RegDeleteTreeW(HKEY_CURRENT_USER, (base + kProgId).c_str());
        RegDeleteTreeW(HKEY_CURRENT_USER, appKey.c_str());
        for (int i = 0; i < kAssocExtCount; ++i)
        {
            wstring ext = kAssocExts[i];
            RegDelValue(HKEY_CURRENT_USER, base + ext + L"\\OpenWithProgids", kProgId);
        }
    }

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return true;
}

// 读一个字符串注册表值，读不到返回 false
static bool RegReadStr(HKEY root, const wchar_t* sub, const wchar_t* name, wstring& out)
{
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_READ, &k) != ERROR_SUCCESS)
        return false;
    wchar_t buf[2048] = {};
    DWORD sz = sizeof(buf) - sizeof(wchar_t), type = 0;
    LONG rc = RegQueryValueExW(k, name, nullptr, &type, (LPBYTE)buf, &sz);
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS)
        return false;
    out = buf;
    return true;
}

// 自己是不是躺在安装目录里（只有装好的那份才去管关联，绿色版从 U 盘跑不动它）
static bool LooksInstalled()
{
    const wchar_t* sub =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{DC745778-082C-4E80-9E52-91E668519490}_is1";
    wstring selfDir = fs::path(ExePath()).parent_path().wstring();
    while (!selfDir.empty() && (selfDir.back() == L'\\' || selfDir.back() == L'/')) selfDir.pop_back();

    const HKEY roots[2] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    for (HKEY r : roots)
    {
        wstring loc;
        if (!RegReadStr(r, sub, L"InstallLocation", loc)) continue;
        while (!loc.empty() && (loc.back() == L'\\' || loc.back() == L'/')) loc.pop_back();
        if (_wcsicmp(loc.c_str(), selfDir.c_str()) == 0) return true;
    }
    return false;
}

// 关联自愈：以前安装时把「安装包自己」写进了打开方式，
// 结果双击压缩包会弹出安装向导。每次启动顺手核对，指错了就改回自己。
static void FixAssocIfWrong()
{
    wstring cmd;
    if (!RegReadStr(HKEY_CURRENT_USER, L"Software\\Classes\\XiaoChenZip.Archive\\shell\\open\\command",
                    nullptr, cmd))
        return;                           // 本来就没注册，不用管
    if (!LooksInstalled())
        return;                           // 不是装好的那份，别乱改

    wstring want = L"\"" + ExePath() + L"\" \"%1\"";
    if (_wcsicmp(cmd.c_str(), want.c_str()) == 0)
        return;
    ApplyAssoc(true);
}

// ---------------------------------------------------------------- 病毒扫描（Windows Defender）

static wstring FindDefender()
{
    const wchar_t* cands[] = {
        L"C:\\Program Files\\Windows Defender\\MpCmdRun.exe",
        L"C:\\Program Files (x86)\\Windows Defender\\MpCmdRun.exe"
    };
    for (auto c : cands)
        if (GetFileAttributesW(c) != INVALID_FILE_ATTRIBUTES)
            return wstring(c);
    return wstring();
}

static int ScanWithDefender(const fs::path& target, bool verbose = true)
{
    std::error_code ec;
    if (!fs::exists(target, ec))
    {
        if (verbose) Line(FmtS(Tr(L"找不到这个路径：%s"), { target.wstring() }));
        return 1;
    }

    wstring mp = FindDefender();
    if (mp.empty())
    {
        if (verbose) Line(Tr(L"本机找不到 Windows Defender 的扫描程序（MpCmdRun.exe），没法扫描。"));
        return 2;
    }

    // 扫描引擎是系统自带的 Defender 服务，服务没起来就调不动
    bool serviceRunning = false;
    {
        SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (scm)
        {
            SC_HANDLE svc = OpenServiceW(scm, L"WinDefend", SERVICE_QUERY_STATUS);
            if (svc)
            {
                SERVICE_STATUS st{};
                if (QueryServiceStatus(svc, &st))
                    serviceRunning = (st.dwCurrentState == SERVICE_RUNNING);
                CloseServiceHandle(svc);
            }
            CloseServiceHandle(scm);
        }
    }
    if (!serviceRunning)
    {
        if (verbose)
        {
            Line(Tr(L"本机的 Windows Defender 没在运行（多半装了别的杀毒软件），微软引擎调不动。"));
            Line(Tr(L"想用微软引擎，去「Windows 安全中心」把防病毒打开，或者先卸掉第三方杀软再试。"));
        }
        return 3;
    }

    if (verbose)
    {
        Line(FmtS(Tr(L"正在用 Windows Defender 扫描：%s"), { target.wstring() }));
        Line(Tr(L"第一次扫描可能要十几秒，请稍等"));
    }

    auto begin = std::chrono::steady_clock::now();
    wstring cmd = Quote(mp) + L" -Scan -ScanType 3 -File " + Quote(target.wstring());
    int code = -1;
    wstring output;
    if (!RunHidden(cmd, code, output))
    {
        if (verbose) Line(Tr(L"启动扫描程序失败。"));
        return 3;
    }

    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    if (verbose)
    {
        wchar_t buf[80];
        swprintf_s(buf, 80, Tr(L"耗时 %.2f 秒"), seconds);
        Line(wstring(buf));
    }

    wstring low = output;
    for (auto& c : low) c = towlower(c);
    auto has = [&](const wchar_t* s) { return low.find(s) != wstring::npos; };

    if (code == 0 || has(L"no threat") || has(L"no virus") || has(L"clean"))
    {
        if (verbose) Line(Tr(L"扫描完成：没有发现威胁"));
        return 0;
    }
    if (has(L"threat") || has(L"virus") || has(L"malware"))
    {
        if (verbose) Line(Tr(L"扫描完成：发现威胁，Windows 安全中心会按它的策略处理"));
        return 5;
    }

    if (verbose)
    {
        Line(FmtS(Tr(L"扫描没能完成，返回码：%s"), { std::to_wstring(code) }));
        if (!output.empty())
        {
            wstring tail = output;
            if (tail.size() > 400) tail = tail.substr(tail.size() - 400);
            Line(tail);
        }
    }
    return 4;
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
    Line(Tr(L"    XiaoChen Zip.exe -s <文件或文件夹>            用 Windows Defender 扫描"));
    Line(Tr(L"    XiaoChen Zip.exe -p <密码> -x <压缩包>         带密码解压"));
    Line(Tr(L"    XiaoChen Zip.exe -assoc | -unassoc            注册 / 取消「打开方式」"));
    Line(L"");
    Line(Tr(L"  格式：zip 7z tar tgz(tar.gz) tbz2(tar.bz2) txz(tar.xz) tzst(tar.zst) tlzma(tar.lzma) taz(tar.Z) cpio"));
    Line(L"");
}

// ---------------------------------------------------------------- 图形界面

// ---- 配色：深色 / 浅色两套，跟着主题走（0=跟随系统 1=深色 2=浅色）
static COLORREF C_BG, C_PANEL, C_PANEL2, C_BORDER, C_ACCENT, C_ACCENT_HI;
static COLORREF C_TEXT, C_SUB, C_OK, C_HOVER, C_TRACK, C_SCROLLTH, C_DISABLED, C_PROGBG;
static int  g_themeMode = 0;        // 设置里的选择
static bool g_darkUi    = true;     // 当前实际生效的明暗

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
    HID_SETTINGS,
    HID_PREVIEW,
    HID_SCAN,
    HID_FILEMANY,
    HID_CLEAR,
    HID_PRO
};

struct Hotzone
{
    RECT r;
    int id;
};

static HWND   g_edit = nullptr;
static HFONT  g_fTitle = nullptr, g_fSub = nullptr, g_fCard = nullptr;
static HFONT  g_fCardSub = nullptr, g_fBtn = nullptr, g_fStatus = nullptr, g_fLog = nullptr;
static HFONT  g_fSetTitle = nullptr, g_fLabel = nullptr;
static HBRUSH g_brBg = nullptr, g_brPanel = nullptr, g_brPanel2 = nullptr;
static vector<Hotzone> g_hot;

// 高级工具箱窗口的共享状态（窗口实现在后面，主窗口的定时自检要提前用到）
static HWND    g_proWnd = nullptr;
static int     g_proSel = 0;
static int     g_proHover = -1;
static vector<Hotzone> g_proHot;
static wstring g_proStatus;
static wstring g_shotPath;
static bool    ShotWindow(HWND h, const wstring& file);

// ---- 权限（v3.0）：解压到需要管理员的位置时，用管理员身份重新打开并接着干
static wstring g_elevZip;                 // 命令行 -xto 带进来的包
static wstring g_elevDest;                // 以及这次要解到哪儿
static bool    g_destFixed = false;       // 目标目录是定死的，不要再生成「xxx(2)」
static wstring g_lastZip, g_lastDest;     // 上一次解压是谁、解到哪儿（失败时用来提权重来）
static bool    g_lastWasExtract = false;

// ---- 托盘与后台运行（v2.6）：关窗口不退出，任务在后台接着跑；失败提示等系统空闲再弹
static const UINT WM_TRAYMSG = WM_APP + 30;

// ---- 单实例（v2.8）：再点一次程序，不再起第二个后台进程，而是把已经跑着的那个叫出来
static const UINT  WM_SHOWME      = WM_APP + 33;
static const DWORD kCopyDataMagic = 0x58435A31;   // 'XCZ1'：带过来的待打开文件
static HANDLE      g_singleMutex  = nullptr;      // 留着不放，进程退出时系统自动释放
static HWND        FindRunningInstance();
static bool        HandOffToRunning(const wstring& fileArg);
static void        ForceForeground(HWND h);
static NOTIFYICONDATAW g_nid{};
static bool    g_trayAdded = false;
static HWND    g_trayOwner = nullptr;
static bool    g_quitting = false;
static wstring g_noticeTitle, g_noticeBody;
static bool    g_noticePending = false;

static void TrayAdd(HWND owner, const wchar_t* tip);
static void TrayRemove();
static void TrayBalloon(const wchar_t* title, const wchar_t* body, DWORD flags);
static void TrayTip(const wstring& tip);
static void HideToBackground(HWND wnd, bool busy);
static void RestoreFromTray();
static bool SystemIdleEnough();
static void QueueNotice(const wstring& title, const wstring& body);
static void PumpNotice();
static void QuitApp(HWND wnd);
static vector<wstring> g_items;   // 待处理的项目（多选：可以同时放文件和文件夹）
static bool    g_busy = false;
static int     g_hover = HID_NONE;
// 进度显示（v2.9）：真字节数算出来的，不是原地打转的假动画
static int     g_showPct = -1;    // 显示到的百分比，-1 = 总量还不清楚
static int     g_marquee = 0;     // 总量不清楚时那根来回走的条
static PrSnap  g_prView;          // 定时器取的一帧快照，画的时候直接读
static wstring g_prText;          // "42%  1.2 GB / 3.0 GB  18 MB/s" 这一行
static bool    g_trayTipDone = false;   // 每次打开只提示一次
static wstring g_status;   // 文案在 RunGui 里按当前语言填入
static bool    g_hasResult = false;
static int     g_dpi = 96;
static const int CLIENT_W = 960;
static const int CLIENT_H = 645;

static int S(int v) { return MulDiv(v, g_dpi, 96); }

// 系统是深色还是浅色（Windows 10/11 的「应用模式」）
static bool SystemPrefersDark()
{
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &k) == ERROR_SUCCESS)
    {
        DWORD light = 1, sz = sizeof(light), type = 0;
        if (RegQueryValueExW(k, L"AppsUseLightTheme", nullptr, &type, (LPBYTE)&light, &sz) != ERROR_SUCCESS)
            light = 1;
        RegCloseKey(k);
        return light == 0;
    }
    return true;
}

static void ApplyThemePalette(bool dark)
{
    g_darkUi = dark;
    if (dark)
    {
        C_BG       = RGB(20, 22, 26);
        C_PANEL    = RGB(30, 34, 41);
        C_PANEL2   = RGB(22, 25, 31);
        C_BORDER   = RGB(50, 56, 67);
        C_ACCENT   = RGB(59, 130, 246);
        C_ACCENT_HI= RGB(96, 165, 250);
        C_TEXT     = RGB(232, 235, 241);
        C_SUB      = RGB(140, 148, 163);
        C_OK       = RGB(52, 211, 153);
        C_HOVER    = RGB(45, 51, 60);
        C_TRACK    = RGB(58, 64, 74);
        C_SCROLLTH = RGB(70, 76, 86);
        C_DISABLED = RGB(37, 45, 56);
        C_PROGBG   = RGB(127, 29, 29);
    }
    else
    {
        C_BG       = RGB(246, 247, 250);
        C_PANEL    = RGB(255, 255, 255);
        C_PANEL2   = RGB(240, 242, 246);
        C_BORDER   = RGB(213, 219, 227);
        C_ACCENT   = RGB(37, 99, 235);
        C_ACCENT_HI= RGB(59, 130, 246);
        C_TEXT     = RGB(23, 26, 33);
        C_SUB      = RGB(96, 105, 120);
        C_OK       = RGB(5, 150, 105);
        C_HOVER    = RGB(234, 238, 244);
        C_TRACK    = RGB(216, 221, 229);
        C_SCROLLTH = RGB(190, 197, 208);
        C_DISABLED = RGB(226, 230, 236);
        C_PROGBG   = RGB(254, 226, 226);
    }
}

// 按设置值（0 跟随系统）算出此刻该用哪套，并套上
static void ResolveThemeFromSetting()
{
    bool dark = (g_themeMode == 1) || (g_themeMode == 0 && SystemPrefersDark());
    ApplyThemePalette(dark);
}

// 换主题后：重建画刷、改窗口类背景、把所有本进程窗口重画一遍
static BOOL CALLBACK ThemeRepaintProc(HWND h, LPARAM)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId())
        return TRUE;
    SetClassLongPtrW(h, GCLP_HBRBACKGROUND, (LONG_PTR)g_brBg);
    InvalidateRect(h, nullptr, TRUE);
    UpdateWindow(h);
    return TRUE;
}

static void RepaintAllForTheme()
{
    // 旧刷子不删：窗口类里可能还挂着，留着比删了安全（一共就三个小对象）
    g_brBg     = CreateSolidBrush(C_BG);
    g_brPanel  = CreateSolidBrush(C_PANEL);
    g_brPanel2 = CreateSolidBrush(C_PANEL2);
    EnumWindows(ThemeRepaintProc, 0);
}


static void PvInvalidateBody();
static void ShowSettings();
static void OpenPreview();
static void ShowPro();
static void ShowDownloader();
static void ShowAccount();
static HWND g_dlWnd;   // 下载器窗口（自检截图要用，先声明）
static HWND g_accWnd;  // 账号窗口（同上）
static bool AskPasswordDialog();
static bool ShowAddDialog();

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

    Hotzone a{ { S(239), S(248), S(389), S(288) }, HID_FILE };
    Hotzone b{ { S(405), S(248), S(555), S(288) }, HID_FOLDER };
    Hotzone b2{ { S(571), S(248), S(721), S(288) }, HID_FILEMANY };
    Hotzone c{ { S(m), y1, S(m + 168), y2 }, HID_COMPRESS };
    Hotzone c2{ { S(m + 172), y1, S(m + 206), y2 }, HID_FORMAT };
    Hotzone d{ { S(258), y1, S(378), y2 }, HID_EXTRACT };
    Hotzone e{ { S(386), y1, S(486), y2 }, HID_LIST };
    Hotzone p{ { S(494), y1, S(594), y2 }, HID_PREVIEW };
    Hotzone s{ { S(602), y1, S(702), y2 }, HID_SCAN };
    Hotzone r{ { S(710), y1, S(810), y2 }, HID_REPAIR };
    Hotzone f{ { S(CLIENT_W - 140), y1, S(CLIENT_W - 44), y2 }, HID_OPEN };
    Hotzone g{ { S(CLIENT_W - 144), S(24), S(CLIENT_W - 44), S(62) }, HID_SETTINGS };
    Hotzone pro{ { S(CLIENT_W - 268), S(24), S(CLIENT_W - 152), S(62) }, HID_PRO };
    Hotzone cl{ { S(CLIENT_W - 44 - 92), S(122), S(CLIENT_W - 44 - 16), S(150) }, HID_CLEAR };

    g_hot.push_back(a);
    g_hot.push_back(b);
    g_hot.push_back(b2);
    g_hot.push_back(c);
    g_hot.push_back(c2);
    g_hot.push_back(d);
    g_hot.push_back(e);
    g_hot.push_back(p);
    g_hot.push_back(s);
    g_hot.push_back(r);
    g_hot.push_back(f);
    g_hot.push_back(g);
    g_hot.push_back(pro);
    g_hot.push_back(cl);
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

    RECT rPro{ S(CLIENT_W - 268), S(24), S(CLIENT_W - 152), S(62) };
    DrawTextIn(dc, Tr(L"高级工具"), rPro, g_fBtn, g_hover == HID_PRO ? C_ACCENT : C_SUB,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    RECT card{ S(44), S(116), rc.right - S(44), S(296) };
    FillRound(dc, card, S(16), C_PANEL);
    StrokeRound(dc, card, S(16), C_BORDER, 1);

    if (g_items.empty())
    {
        RECT r1{ card.left, S(162), card.right, S(192) };
        DrawTextIn(dc, Tr(L"把文件或文件夹拖到这里"), r1, g_fCard, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        RECT r2{ card.left + S(20), S(200), card.right - S(20), S(224) };
        DrawTextIn(dc, Tr(L"zip / 7z / rar / tar / gz / xz / exe 自解压包都能拖进来"), r2, g_fCardSub, C_SUB,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }
    else if (g_items.size() == 1)
    {
        fs::path p(g_items[0]);
        std::error_code ec;
        bool folder = fs::is_directory(p, ec);
        RECT r1{ card.left + S(20), S(156), card.right - S(20), S(188) };
        DrawTextIn(dc, (folder ? Tr(L"已选择文件夹：") : Tr(L"已选择文件：")) + p.filename().wstring(),
                   r1, g_fCard, C_ACCENT_HI, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        RECT r2{ card.left + S(20), S(194), card.right - S(20), S(218) };
        DrawTextIn(dc, ShortName(g_items[0], 74), r2, g_fCardSub, C_SUB, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT rc1{ card.right - S(92), S(124), card.right - S(16), S(150) };
        DrawTextIn(dc, Tr(L"清空"), rc1, g_fCardSub, g_hover == HID_CLEAR ? C_ACCENT_HI : C_SUB,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }
    else
    {
        RECT r1{ card.left + S(20), S(150), card.right - S(20), S(182) };
        DrawTextIn(dc, FmtS(Tr(L"已选择 %s 个项目"), { std::to_wstring(g_items.size()) }),
                   r1, g_fCard, C_ACCENT_HI, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        wstring names;
        for (size_t i = 0; i < g_items.size() && i < 6; ++i)
        {
            if (i) names += L"、";
            names += fs::path(g_items[i]).filename().wstring();
        }
        if (g_items.size() > 6) names += L" …";
        RECT r2{ card.left + S(20), S(188), card.right - S(20), S(214) };
        DrawTextIn(dc, ShortName(names, 62), r2, g_fCardSub, C_SUB, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT r3{ card.left + S(20), S(216), card.right - S(20), S(240) };
        DrawTextIn(dc, Tr(L"会一起打进同一个压缩包，格式和密码在点「压缩」后选"),
                   r3, g_fCardSub, C_SUB, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT rc1{ card.right - S(92), S(122), card.right - S(16), S(148) };
        DrawTextIn(dc, Tr(L"清空"), rc1, g_fCardSub, g_hover == HID_CLEAR ? C_ACCENT_HI : C_SUB,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }

    RECT rf{ S(239), S(248), S(389), S(288) };
    DrawTextIn(dc, Tr(L"＋ 添加文件"), rf, g_fCardSub, g_hover == HID_FILE ? C_ACCENT_HI : C_ACCENT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    RECT rd{ S(405), S(248), S(555), S(288) };
    DrawTextIn(dc, Tr(L"＋ 添加文件夹"), rd, g_fCardSub, g_hover == HID_FOLDER ? C_ACCENT_HI : C_ACCENT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    RECT rm{ S(571), S(248), S(721), S(288) };
    DrawTextIn(dc, Tr(L"＋ 多选文件"), rm, g_fCardSub, g_hover == HID_FILEMANY ? C_ACCENT_HI : C_ACCENT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    // 压缩按钮：左边是动作，右边那一段是格式下拉
    RECT rComp{ S(44), S(318), S(250), S(364) };
    RECT rArrow{ S(216), S(318), S(250), S(364) };
    bool hotMain = (g_hover == HID_COMPRESS) && !g_busy;
    bool hotArrow = (g_hover == HID_FORMAT) && !g_busy;
    FillRound(dc, rComp, S(10), hotMain && !hotArrow ? C_ACCENT_HI : C_ACCENT);
    if (hotArrow)
    {
        FillRound(dc, rArrow, S(10), C_ACCENT);
        HBRUSH br = CreateSolidBrush(C_ACCENT);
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
        { { S(258), S(318), S(378), S(364) }, HID_EXTRACT },
        { { S(386), S(318), S(486), S(364) }, HID_LIST },
        { { S(494), S(318), S(594), S(364) }, HID_PREVIEW },
        { { S(602), S(318), S(702), S(364) }, HID_SCAN },
        { { S(710), S(318), S(810), S(364) }, HID_REPAIR },
    };

    for (const auto& btn : btns)
    {
        bool hot = (g_hover == btn.id) && !g_busy;
        COLORREF fill = hot ? C_HOVER : C_PANEL;
        FillRound(dc, btn.r, S(10), fill);
        StrokeRound(dc, btn.r, S(10), C_BORDER, 1);
    }
    DrawTextIn(dc, Tr(L"解压到文件夹"), RECT{ S(258), S(318), S(378), S(364) }, g_fBtn, C_TEXT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"查看内容"), RECT{ S(386), S(318), S(486), S(364) }, g_fBtn, C_TEXT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"文件预览"), RECT{ S(494), S(318), S(594), S(364) }, g_fBtn, C_TEXT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"病毒扫描"), RECT{ S(602), S(318), S(702), S(364) }, g_fBtn,
               C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"修复压缩包"), RECT{ S(710), S(318), S(810), S(364) }, g_fBtn, C_TEXT,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    RECT ropen{ S(CLIENT_W - 140), S(318), S(CLIENT_W - 44), S(364) };
    DrawTextIn(dc, Tr(L"打开位置"), ropen, g_fBtn,
               g_hasResult ? C_ACCENT : RGB(80, 86, 96), DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    RECT rStatus{ S(44), S(378), rc.right - S(44), S(404) };
    RECT rPct{ rStatus.left, rStatus.top, rStatus.right, rStatus.bottom };
    if (g_busy && !g_prText.empty())
        rStatus.right = rPct.left + (rPct.right - rPct.left) * 3 / 5;   // 左边留给状态文字
    DrawTextIn(dc, g_status, rStatus, g_fStatus, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    if (g_busy && !g_prText.empty())
        DrawTextIn(dc, g_prText, rPct, g_fStatus, C_ACCENT, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);

    RECT track{ S(44), S(412), rc.right - S(44), S(422) };
    FillRound(dc, track, S(5), C_TRACK);
    if (g_busy)
    {
        int totalW = track.right - track.left;
        if (g_showPct >= 0)
        {
            int w = totalW * g_showPct / 100;
            if (w < S(2)) w = S(2);
            RECT fillBar{ track.left, track.top, track.left + w, track.bottom };
            FillRound(dc, fillBar, S(5), C_ACCENT);
        }
        else
        {
            int w = totalW / 4;
            int x = track.left + (totalW - w) * g_marquee / 100;
            RECT fillBar{ x, track.top, x + w, track.bottom };
            FillRound(dc, fillBar, S(5), C_ACCENT);
        }
    }
    else if (g_hasResult)
    {
        FillRound(dc, track, S(5), C_OK);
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

// 把日志框里的字读出来（查「拒绝访问」这类关键句用）
static wstring EditContent(HWND edit)
{
    if (!edit) return wstring();
    int len = GetWindowTextLengthW(edit);
    if (len <= 0) return wstring();
    vector<wchar_t> buf((size_t)len + 2, 0);
    GetWindowTextW(edit, buf.data(), len + 1);
    return wstring(buf.data());
}

// 文件对话框的类型下拉，按当前语言拼（带嵌入的 \0，只能手工拼）
static wstring BuildFilter()
{
    wstring f;
    f += Tr(L"压缩包");
    f += L" (*.zip;*.7z;*.rar;*.tar;*.gz;*.bz2;*.xz;*.zst;*.lzma;*.lz;*.lz4;*.cab;*.iso;*.cpio;*.deb;*.rpm;*.ar;*.xar;*.lzh;*.exe)";
    f.push_back(L'\0');
    f += L"*.zip;*.7z;*.rar;*.tar;*.gz;*.bz2;*.xz;*.zst;*.lzma;*.lz;*.lz4;*.cab;*.iso;*.cpio;*.deb;*.rpm;*.ar;*.xar;*.lzh;*.exe";
    f += L";*.tgz;*.tbz2;*.tbz;*.txz;*.tzst;*.tlzma;*.taz;*.tar.gz;*.tar.bz2;*.tar.xz;*.tar.zst;*.tar.lzma;*.tar.Z";
    f += L";*.apk;*.jar;*.docx;*.xlsx;*.pptx;*.odt;*.ods;*.epub;*.a;*.lib";
    f.push_back(L'\0');
    f += Tr(L"所有文件");
    f.push_back(L'\0');
    f += L"*.*";
    f.push_back(L'\0');
    f.push_back(L'\0');
    return f;
}

// ---------------------------------------------------------------- 选择列表（多选）

static bool ItemExists(const wstring& p)
{
    for (const auto& s : g_items)
        if (_wcsicmp(s.c_str(), p.c_str()) == 0)
            return true;
    return false;
}

static void AddItemPath(const wstring& p)
{
    if (p.empty() || g_items.size() >= 300 || ItemExists(p))
        return;
    g_items.push_back(p);
}

static void SyncItemsStatus()
{
    if (g_items.empty())
    {
        SetStatus(Tr(L"把文件或文件夹拖到窗口里，或点下面的按钮开始"));
        return;
    }
    if (g_items.size() == 1)
    {
        std::error_code ec;
        bool folder = fs::is_directory(fs::path(g_items[0]), ec);
        SetStatus((folder ? Tr(L"已选择文件夹：") : Tr(L"已选择文件：")) +
                  fs::path(g_items[0]).filename().wstring());
        return;
    }
    SetStatus(FmtS(Tr(L"已选择 %s 个项目，点「压缩」一起打包"), { std::to_wstring(g_items.size()) }));
}

static void PickFile()
{
    // 多选：返回的字符串是「目录 \0 文件1 \0 文件2 \0 \0」，只选一个时就是完整路径
    const DWORD kCap = 64 * 1024;
    static vector<wchar_t> buf(kCap, 0);
    static wstring filter = BuildFilter();
    ZeroMemory(buf.data(), kCap * sizeof(wchar_t));

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = kCap;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    ofn.lpstrTitle = Tr(L"选择要处理的文件（按住 Ctrl 或 Shift 可以多选）");
    if (!GetOpenFileNameW(&ofn))
        return;

    const wchar_t* p = buf.data();
    wstring dir = p;
    p += dir.size() + 1;
    if (*p == 0)
    {
        AddItemPath(dir);          // 单个文件
    }
    else
    {
        while (*p)
        {
            wstring name = p;
            p += name.size() + 1;
            wstring full = dir;
            if (!full.empty() && full.back() != L'\\' && full.back() != L'/')
                full += L'\\';
            full += name;
            AddItemPath(full);
        }
    }
    SyncItemsStatus();
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void PickFolder()
{
    BROWSEINFOW bi{};
    bi.hwndOwner = g_hwnd;
    bi.lpszTitle = Tr(L"选择要压缩的文件夹（可以再点一次继续添加）");
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (idl)
    {
        wchar_t buf[MAX_PATH] = {};
        if (SHGetPathFromIDListW(idl, buf))
        {
            AddItemPath(buf);
            SyncItemsStatus();
            InvalidateRect(g_hwnd, nullptr, FALSE);
        }
        CoTaskMemFree(idl);
    }
}

// ---------------------------------------------------------------- 权限与提权（v3.0）
// 解压目标要是在 Program Files、C:\Windows 这种地方，普通权限建不出文件。
// 先探一下能不能写；写不了就问一句，然后用管理员身份把自己重新拉起来接着干。

static bool DirWritable(const fs::path& dir)
{
    std::error_code ec;
    fs::path p = dir;
    int guard = 0;
    while (!p.empty() && !fs::exists(p, ec) && guard++ < 64)
        p = p.parent_path();
    if (p.empty()) return false;
    wstring probe = (p / (L".xzprobe_" + std::to_wstring(GetTickCount64()))).wstring();
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

static bool RelaunchElevatedExtract(const wstring& zip, const fs::path& dest)
{
    wstring exe = ExePath();
    wstring params = L"-xto \"" + zip + L"\" \"" + dest.wstring() + L"\"";
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = exe.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei))
        return false;                 // 用户点了「否」，或者 UAC 被拒
    if (sei.hProcess) CloseHandle(sei.hProcess);
    return true;
}

static void StartWork(int mode);

// ---------------------------------------------------------------- 发布者证书（v3.0）
// 自签证书不被系统信任时，哪怕用管理员运行，UAC 也只会显示「未知发布者」。
// 把内嵌的证书装进本机的「受信任根证书」和「受信任发布者」，属性页和 UAC 才会认 xiaochenky.com。
static bool InstallTrustCert()
{
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(100), RT_RCDATA);
    if (!res) return false;
    DWORD size = SizeofResource(nullptr, res);
    HGLOBAL gl = LoadResource(nullptr, res);
    if (!gl || !size) return false;
    const void* data = LockResource(gl);
    if (!data) return false;

    wchar_t tmp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tmp);
    wstring cer = wstring(tmp) + L"xiaochenky_xz.cer";
    HANDLE f = CreateFileW(cer.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    WriteFile(f, data, size, &wrote, nullptr);
    CloseHandle(f);

    wstring cmd = L"/c certutil -addstore -f Root \"" + cer + L"\" && certutil -addstore -f TrustedPublisher \"" + cer + L"\"";
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"cmd.exe";
    sei.lpParameters = cmd.c_str();
    sei.nShow = SW_HIDE;
    bool ok = ShellExecuteExW(&sei) != FALSE;
    if (ok && sei.hProcess)
    {
        WaitForSingleObject(sei.hProcess, 20000);
        DWORD code = 1;
        GetExitCodeProcess(sei.hProcess, &code);
        CloseHandle(sei.hProcess);
        ok = (code == 0);
    }
    DeleteFileW(cer.c_str());
    return ok;
}

// 解压前先看目标能不能写，能写就照旧，不能写就问要不要提权
static bool ExtractNeedsAdmin(const wstring& zip, const fs::path& dest, bool ask)
{
    if (DirWritable(dest)) return false;
    if (!ask) return true;
    wstring msg = FmtS(Tr(L"这个位置需要管理员权限才能写入：\n%s\n\n用管理员身份重新打开本程序，"
                          L"并把「%s」解到这里吗？"),
                       { dest.wstring(), fs::path(zip).filename().wstring() });
    if (MessageBoxW(g_hwnd, msg.c_str(), Tr(L"需要管理员权限"),
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON1) != IDYES)
        return false;
    if (RelaunchElevatedExtract(zip, dest))
    {
        AppendLog(Tr(L"已用管理员身份重新打开，接着解压……"));
        PostQuitMessage(0);           // 老进程让位，别两个都在
    }
    return true;
}

static void StartWork(int mode)
{
    if (g_busy) return;
    g_fmtOpen = false;
    g_fmtChip = -1;
    if (g_items.empty())
    {
        SetStatus(Tr(L"请先选择或拖入一个文件／文件夹"));
        return;
    }

    // 解压前先探一下目标目录能不能写；写不了就问要不要用管理员身份重来（v3.0）
    if (mode == 1)
    {
        wstring zipPath = g_items.front();
        fs::path destGuess = g_sfxDest.empty() ? fs::path() : fs::path(g_sfxDest);
        if (destGuess.empty())
        {
            std::error_code ec0;
            fs::path parent = fs::path(zipPath).parent_path();
            if (parent.empty()) parent = fs::current_path();
            destGuess = parent / StripArchiveExt(fs::path(zipPath).filename().wstring());
        }
        g_lastZip = zipPath;
        g_lastDest = destGuess.wstring();
        g_lastWasExtract = true;
        if (ExtractNeedsAdmin(zipPath, destGuess, true))
            return;          // 已经提权重开（或用户放弃），这一轮不在这儿跑了
    }
    else
    {
        g_lastWasExtract = false;
    }

    g_busy = true;
    g_hasResult = false;
    g_showPct = -1;
    g_marquee = 0;
    g_prText.clear();
    PrBegin(mode == 0, wstring());
    SetTimer(g_hwnd, 1, 30, nullptr);

    vector<wstring> items = g_items;
    wstring first = items.front();
    wstring sfxDest = g_sfxDest;
    gLog = [](const wstring& s) { LogToUi(s); };

    if (mode == 0)
    {
        if (items.size() > 1)
            SetStatus(FmtS(Tr(L"正在压缩 %s 个项目（%s）..."),
                           { std::to_wstring(items.size()), wstring(CurFmt().label) }));
        else
            SetStatus(FmtS(Tr(L"正在压缩（%s）..."), { wstring(CurFmt().label) }));
    }
    else
    {
        if (items.size() > 1)
            SetStatus(Tr(L"这个操作只处理第一个项目"));
        if (mode == 1) SetStatus(Tr(L"正在解压..."));
        else if (mode == 3) SetStatus(Tr(L"正在修复..."));
        else if (mode == 4) SetStatus(Tr(L"正在用 Windows Defender 扫描..."));
        else SetStatus(Tr(L"正在读取压缩包..."));
    }

    std::thread([mode, items, first, sfxDest]()
    {
        vector<fs::path> paths;
        for (const auto& s : items) paths.push_back(fs::path(s));

        int rc = 1;
        if (mode == 0)
        {
            rc = CompressMany(paths, fs::path(), true);
            // 压缩时填的密码只给这次压缩用，压完就清掉，别顺手套到下一个要解的包上
            g_password.clear();
            g_passwordArchive.clear();
        }
        else if (mode == 1) rc = ExtractAny(fs::path(first),
                                           sfxDest.empty() ? fs::path() : fs::path(sfxDest),
                                           !g_destFixed);
        else if (mode == 3) rc = Repair(fs::path(first));
        else if (mode == 4) rc = ScanWithDefender(fs::path(first));
        else rc = ListContent(fs::path(first));
        PostMessageW(g_hwnd, WM_APP_DONE, rc == 0 ? 1 : 0, 0);
    }).detach();
}

// ---------------------------------------------------------------- 格式选择浮层

static RECT FmtPanelRect()
{
    // 向上展开：按钮行上方，避免被下面的日志编辑框挡住
    int rows = (kFmtCount + 3) / 4;
    int h = 20 + rows * 36 + (rows - 1) * 5;
    int bottom = 308;
    return RECT{ S(208), S(bottom - h), S(208) + S(376), S(bottom) };
}

static RECT FmtChipRect(int i)
{
    int col = i % 4, row = i / 4;
    int cw = S(82), ch = S(36), gap = S(5);
    RECT panel = FmtPanelRect();
    int x = panel.left + S(10) + col * (cw + gap);
    int y = panel.top + S(10) + row * (ch + gap);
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
        FillRound(dc, r, S(8), sel ? C_ACCENT : (hot ? C_HOVER : C_PANEL2));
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

    // 系统主题（深/浅）变了：跟随系统的话立刻换过来
    case WM_SETTINGCHANGE:
        if (g_themeMode == 0 && lp && wcscmp(reinterpret_cast<const wchar_t*>(lp), L"ImmersiveColorSet") == 0)
        {
            ResolveThemeFromSetting();
            RepaintAllForTheme();
        }
        return 0;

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
        else if (hit == HID_FILEMANY) PickFile();
        else if (hit == HID_FOLDER) PickFolder();
        else if (hit == HID_CLEAR)
        {
            g_items.clear();
            SyncItemsStatus();
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        else if (hit == HID_COMPRESS)
        {
            // 点「压缩」先弹「添加到压缩包」：格式、强度、位置、密码都在那里定
            if (ShowAddDialog())
                StartWork(0);
        }
        else if (hit == HID_FORMAT)
        {
            g_fmtOpen = true;
            g_fmtChip = g_cfg.format;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        else if (hit == HID_EXTRACT) StartWork(1);
        else if (hit == HID_LIST) StartWork(2);
        else if (hit == HID_REPAIR) StartWork(3);
        else if (hit == HID_SCAN) StartWork(4);
        else if (hit == HID_PREVIEW) OpenPreview();
        else if (hit == HID_SETTINGS) ShowSettings();
        else if (hit == HID_PRO) ShowPro();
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
        UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < n; ++i)
        {
            wchar_t buf[1024] = {};
            if (DragQueryFileW(drop, i, buf, 1024) > 0)
                AddItemPath(buf);
        }
        DragFinish(drop);
        SyncItemsStatus();
        InvalidateRect(hwnd, nullptr, FALSE);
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

    case WM_APP_ASKPASS:
        return AskPasswordDialog() ? 1 : 0;

    case WM_APP_STATUS:
    {
        wstring* s = reinterpret_cast<wstring*>(lp);
        if (s)
        {
            SetStatus(*s);
            delete s;
        }
        return 0;
    }

    case WM_APP_DONE:
        g_busy = false;
        KillTimer(hwnd, 1);
        g_hasResult = (wp == 1);
        g_showPct = 100;
        g_prText.clear();
        SetStatus(g_hasResult ? Tr(L"完成，点「打开位置」就能找到结果") : Tr(L"出错了，详情见下方日志"));
        SetWindowTextW(hwnd, L"XiaoChen Zip");
        TrayTip(g_hasResult ? wstring(L"XiaoChen Zip · 已完成")
                            : wstring(L"XiaoChen Zip · 出错了，回来看看日志"));
        // 缩在托盘里就安安静静跑完：不弹气泡、不弹框，结果在状态栏和托盘提示里
        InvalidateRect(hwnd, nullptr, FALSE);

        // 解压失败、日志里又带着「拒绝访问」→ 多半是目标目录要管理员权限，问一句提权重来
        if (wp != 1 && g_lastWasExtract && !g_lastZip.empty())
        {
            g_lastWasExtract = false;               // 同一个任务只问一次
            wstring txt = EditContent(g_edit);
            bool denied = txt.find(L"拒绝访问") != wstring::npos ||
                          txt.find(L"Access is denied") != wstring::npos ||
                          txt.find(L"权限不足") != wstring::npos;
            fs::path dest(g_lastDest);
            if (denied && !dest.empty() && !DirWritable(dest))
            {
                wstring msg = FmtS(Tr(L"解压没成功：这个位置需要管理员权限才能写入：\n%s\n\n"
                                      L"用管理员身份重新打开本程序，并把「%s」解到这里吗？"),
                                   { dest.wstring(), fs::path(g_lastZip).filename().wstring() });
                if (MessageBoxW(hwnd, msg.c_str(), Tr(L"需要管理员权限"),
                                MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON1) == IDYES)
                {
                    if (RelaunchElevatedExtract(g_lastZip, dest))
                    {
                        AppendLog(Tr(L"已用管理员身份重新打开，接着解压……"));
                        PostQuitMessage(0);
                    }
                }
            }
        }
        return 0;

    case WM_TIMER:
        if (wp == 1 && g_busy)
        {
            PrSnap s = PrGet();
            g_prView = s;
            if (s.pct >= 0)
            {
                if (s.pct > g_showPct) g_showPct = s.pct;   // 只往前走，别来回跳
            }
            g_marquee = (g_marquee + 5) % 100;
            g_prText = PrReadout(s);
            // 标题和托盘提示上也带着百分比，缩到托盘也不用打开窗口看
            static DWORD lastTip = 0;
            DWORD now = GetTickCount();
            if (now - lastTip > 400)
            {
                lastTip = now;
                wstring phase = s.pack ? Tr(L"压缩中") : Tr(L"解压中");
                wstring tip = L"XiaoChen Zip · " + phase;
                if (s.pct >= 0) tip += L" " + std::to_wstring(s.pct) + L"%";
                SetWindowTextW(hwnd, tip.c_str());
                TrayTip(tip);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (wp == 3) PumpNotice();
        // 开发自检：打开工具箱 → 拍主窗 → 换一项再拍工具箱 → 退出
        if (wp == 9 && !g_shotPath.empty())
        {
            KillTimer(hwnd, 9);
            g_proSel = 0;
            ShowPro();
            UpdateWindow(hwnd);
            ShotWindow(hwnd, g_shotPath + L"_main.png");
            if (g_proWnd)
            {
                UpdateWindow(g_proWnd);
                ShotWindow(g_proWnd, g_shotPath + L"_pro0.png");
                g_proSel = 11;
                InvalidateRect(g_proWnd, nullptr, FALSE);
                UpdateWindow(g_proWnd);
                ShotWindow(g_proWnd, g_shotPath + L"_pro11.png");
                g_proSel = 10;
                InvalidateRect(g_proWnd, nullptr, FALSE);
                UpdateWindow(g_proWnd);
                ShotWindow(g_proWnd, g_shotPath + L"_pro10.png");
                g_proSel = 13;
                InvalidateRect(g_proWnd, nullptr, FALSE);
                UpdateWindow(g_proWnd);
                ShotWindow(g_proWnd, g_shotPath + L"_pro13.png");

                ShowDownloader();
                if (g_dlWnd)
                {
                    UpdateWindow(g_dlWnd);
                    Sleep(60);
                    ShotWindow(g_dlWnd, g_shotPath + L"_dl.png");
                    DestroyWindow(g_dlWnd);
                }
                ShowAccount();
                if (g_accWnd)
                {
                    UpdateWindow(g_accWnd);
                    Sleep(60);
                    ShotWindow(g_accWnd, g_shotPath + L"_acc.png");
                    DestroyWindow(g_accWnd);
                }
                DestroyWindow(g_proWnd);
            }
            PostQuitMessage(0);
        }
        return 0;

    case WM_SHOWME:
        // 又点了一次程序：把已经在跑的这个叫到前面来
        RestoreFromTray();
        ForceForeground(hwnd);
        return 0;

    case WM_COPYDATA:
    {
        PCOPYDATASTRUCT cd = (PCOPYDATASTRUCT)lp;
        if (cd && cd->dwData == kCopyDataMagic && cd->lpData && cd->cbData > 0)
        {
            std::string u8((const char*)cd->lpData, cd->cbData);
            while (!u8.empty() && u8.back() == '\0') u8.pop_back();
            wstring p = WideOfUtf8(u8);
            if (!p.empty())
            {
                // v3.0：又双击了另一个压缩包 —— 没在干活的时候，直接把列表换成新打开的这个，
                // 别让窗口里还挂着上一次那份；正忙着压缩/解压时才往后追加，免得把在跑的任务弄乱。
                bool replaced = false;
                if (!g_busy && !g_items.empty())
                {
                    g_items.clear();
                    g_hasResult = false;
                    replaced = true;
                }
                AddItemPath(p);
                SyncItemsStatus();
                InvalidateRect(hwnd, nullptr, FALSE);
                if (replaced)
                    AppendLog(FmtS(Tr(L"已切换到这次打开的「%s」（上一次选的内容已清掉）"),
                                  { ShortName(p, 56) }));
                else
                    AppendLog(FmtS(Tr(L"又点了一次程序，把「%s」接到了已经开着的这个窗口里"),
                                  { ShortName(p, 56) }));
            }
            RestoreFromTray();
            ForceForeground(hwnd);
            return TRUE;
        }
        break;
    }

    case WM_TRAYMSG:
        if (lp == WM_LBUTTONDBLCLK || lp == WM_LBUTTONUP || lp == WM_LBUTTONDOWN)
        {
            RestoreFromTray();
            return 0;
        }
        if (lp == WM_RBUTTONUP)
        {
            POINT pt;
            GetCursorPos(&pt);
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, 1, Tr(L"打开主界面"));
            AppendMenuW(m, MF_STRING, 3, Tr(L"让 Windows 认识本程序（装证书）"));
            AppendMenuW(m, MF_STRING, 2, Tr(L"退出程序"));
            SetForegroundWindow(hwnd);
            int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                          pt.x, pt.y, 0, hwnd, nullptr);
            DestroyMenu(m);
            if (cmd == 1) RestoreFromTray();
            else if (cmd == 2) QuitApp(hwnd);
            else if (cmd == 3)
            {
                bool ok = InstallTrustCert();
                MessageBoxW(hwnd,
                            ok ? Tr(L"证书已经装好了。\n\n以后 Windows 的 UAC 提示、文件属性里的「数字签名」"
                                     L"会显示发布者 xiaochenky.com，不再是「未知发布者」。\n"
                                     L"（已经开着的程序还是旧提示，重新打开一次就生效。）")
                               : Tr(L"没有装成。\n\n多半是 UAC 那一步点了「否」，或者系统拒绝了写入。\n"
                                     L"可以右键本程序选「以管理员身份运行」，再从托盘菜单点一次。"),
                            Tr(L"发布者证书"), MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
            }
            return 0;
        }
        return 0;

    case WM_CLOSE:
        // 关窗口不退出：缩到托盘，任务接着跑（要退出走托盘右键）
        if (!g_quitting)
        {
            HideToBackground(hwnd, g_busy);
            return 0;
        }
        break;

    case WM_DESTROY:
        DragAcceptFiles(hwnd, FALSE);
        TrayRemove();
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
    SID_LEVEL0 = 201, SID_LEVEL1, SID_LEVEL2, SID_LEVEL3,
    SID_OUT0, SID_OUT1, SID_CHANGE,
    SID_AUTOOPEN, SID_SAVE, SID_CANCEL, SID_RESET,
    SID_LANG0, SID_LANG1, SID_LANG2, SID_LANG3,
    SID_LANG4, SID_LANG5, SID_LANG6, SID_LANG7,
    SID_LANG8, SID_LANG9, SID_LANG10, SID_LANG11,
    SID_LANG12, SID_LANG13, SID_LANG14, SID_LANG15,
    SID_ASSOC,
    SID_UPD0, SID_UPD1, SID_CHECKUPD, SID_HOME,
    SID_TH0, SID_TH1, SID_TH2,
    SID_PWEDIT = 260
};

// 语言选择条上显示的名字（各用自己语言写，不翻译）
static const wchar_t* kLangLabel[LANG_COUNT] =
{
    L"简体中文", L"繁體中文", L"English", L"日本語",
    L"한국어", L"Français", L"Deutsch", L"Español",
    L"Português", L"Русский", L"Italiano", L"العربية",
    L"Tiếng Việt", L"Indonesia", L"Türkçe"
};

static const int SET_W = 620;
static const int SET_H = 1006;

// ---------------------------------------------------------------- 检查更新
static const wchar_t* kAppVer    = L"3.1";
static const wchar_t* kReleaseUrl = L"https://github.com/XiaoChen126126/XiaoChen-Zip/releases";

// "v1.9.2" / "1.9" → 数字串，方便逐段比大小
static void VerParts(const wstring& s, int out[4])
{
    out[0] = out[1] = out[2] = out[3] = 0;
    int idx = 0, cur = 0;
    bool has = false;
    for (wchar_t ch : s)
    {
        if (ch >= L'0' && ch <= L'9')
        {
            cur = cur * 10 + (ch - L'0');
            has = true;
            if (cur > 9999) cur = 9999;
        }
        else if (has)
        {
            if (idx < 4) out[idx] = cur;
            ++idx;
            cur = 0;
            has = false;
            if (idx >= 4) break;
        }
    }
    if (has && idx < 4) out[idx] = cur;
}

static bool VerGreater(const wstring& a, const wstring& b)
{
    int pa[4], pb[4];
    VerParts(a, pa);
    VerParts(b, pb);
    for (int i = 0; i < 4; ++i)
        if (pa[i] != pb[i])
            return pa[i] > pb[i];
    return false;
}

// 走 WinHTTP 取 https://api.github.com 的 JSON（只有这一处联网）
static bool HttpGetApi(const wstring& path, std::string& out, wstring& err)
{
    out.clear();
    wstring ua = FmtS(L"XiaoChen-Zip/%s", { wstring(kAppVer) });
    HINTERNET ses = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { err = L"初始化网络失败"; return false; }
    WinHttpSetTimeouts(ses, 6000, 6000, 9000, 9000);

    HINTERNET con = WinHttpConnect(ses, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!con) { WinHttpCloseHandle(ses); err = L"连不上 api.github.com"; return false; }

    HINTERNET req = WinHttpOpenRequest(con, L"GET", path.c_str(), nullptr,
                                       WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                       WINHTTP_FLAG_SECURE);
    if (!req)
    {
        WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
        err = L"建不起请求";
        return false;
    }
    WinHttpAddRequestHeaders(req, L"User-Agent: XiaoChen-Zip\r\nAccept: application/vnd.github+json\r\n",
                             (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);

    bool ok = false;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
        && WinHttpReceiveResponse(req, nullptr))
    {
        DWORD code = 0, n = sizeof(code);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &n, WINHTTP_NO_HEADER_INDEX);
        if (code == 200)
        {
            ok = true;
            for (;;)
            {
                DWORD got = 0;
                if (!WinHttpQueryDataAvailable(req, &got) || got == 0) break;
                std::string buf(got, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(req, &buf[0], got, &read) || read == 0) break;
                buf.resize(read);
                out += buf;
                if (out.size() > (1u << 20)) break;   // 1 MB 足够
            }
        }
        else
        {
            err = FmtS(L"服务器回了 HTTP %s", { std::to_wstring(code) });
        }
    }
    else
    {
        err = L"请求没发出去，可能是网络或代理的问题";
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

struct RelItem
{
    wstring tag;
    bool    pre = false;
    bool    draft = false;
};

// 极简扫描：GitHub releases 的每个对象里取 tag_name，以及附近的 draft / prerelease
static void ParseReleases(const std::string& js, vector<RelItem>& out)
{
    size_t p = 0;
    while ((p = js.find("\"tag_name\"", p)) != std::string::npos)
    {
        size_t q = js.find('"', p + 10);
        if (q == std::string::npos) break;
        size_t e = js.find('"', q + 1);
        if (e == std::string::npos) break;
        std::string tag = js.substr(q + 1, e - q - 1);

        size_t windowEnd = (std::min)(js.size(), e + 1500);
        std::string tail = js.substr(e, windowEnd - e);

        RelItem it;
        it.tag = wstring(tag.begin(), tag.end());
        it.pre = tail.find("\"prerelease\":true") != std::string::npos;
        it.draft = tail.find("\"draft\":true") != std::string::npos;
        out.push_back(it);
        p = e;
    }
}

// 按通道挑出「够得着的最新版」；找不到返回空串
static wstring PickLatestRelease(const vector<RelItem>& list, int channel, bool& pickedIsPre)
{
    wstring best;
    pickedIsPre = false;
    for (const auto& r : list)
    {
        if (r.draft) continue;
        if (channel == 1 && r.pre) continue;   // 只检查正式版
        if (best.empty() || VerGreater(r.tag, best))
        {
            best = r.tag;
            pickedIsPre = r.pre;
        }
    }
    return best;
}

// ---------------------------------------------------------------- 静默更新
// 真实情况是：所有版本都挂在 latest-all 这一个 release 下面，tag 永远叫
// latest-all，里面没有版本号。以前拿 tag 去比大小，永远比出「已是最新」，
// 所以点了检查更新也总说没有新版 —— 这就是「更新不了」的原因。
// 现在改成从资产文件名（XiaoChen-Zip-v2.1-Portable-signed.exe）里读版本号。

static bool IsElevatedNow();               // 定义在文件末尾
static bool DirWritableNow(const fs::path& dir);

struct AssetPick { int maj = -1, min = -1; std::string url; };

static void VerFromAssetName(const std::string& name, int& maj, int& min)
{
    maj = min = -1;
    size_t v = name.find("-v");
    if (v == std::string::npos) return;
    size_t p = v + 2;
    int a = 0, b = 0;
    bool has = false;
    while (p < name.size() && name[p] >= '0' && name[p] <= '9')
    {
        a = a * 10 + (name[p++] - '0');
        has = true;
    }
    if (!has) return;
    if (p < name.size() && name[p] == '.')
    {
        ++p;
        while (p < name.size() && name[p] >= '0' && name[p] <= '9')
            b = b * 10 + (name[p++] - '0');
    }
    maj = a;
    min = b;
}

static AssetPick PickBestAsset(const std::string& js)
{
    AssetPick best;
    size_t p = 0;
    while ((p = js.find("\"browser_download_url\"", p)) != std::string::npos)
    {
        size_t q = js.find('"', p + 23);
        if (q == std::string::npos) break;
        size_t e = js.find('"', q + 1);
        if (e == std::string::npos) break;
        std::string url = js.substr(q + 1, e - q - 1);
        p = e;

        size_t slash = url.find_last_of('/');
        std::string fname = (slash == std::string::npos) ? url : url.substr(slash + 1);
        if (fname.find("XiaoChen-Zip-v") != 0) continue;    // 只认自己发的包

        int maj = -1, min = -1;
        VerFromAssetName(fname, maj, min);
        if (maj < 0) continue;

        bool portable = fname.find("Portable") != std::string::npos;
        bool betterVer = (maj > best.maj) || (maj == best.maj && min > best.min);
        bool sameVer = (maj == best.maj && min == best.min);
        bool betterKind = sameVer && portable && best.url.find("Portable") == std::string::npos;
        if (betterVer || betterKind)
        {
            best.maj = maj;
            best.min = min;
            best.url = url;
        }
    }
    return best;
}

// GitHub 的下载会 302 跳到 objects.githubusercontent.com，所以必须允许重定向
static bool HttpDownloadToFile(const wstring& url, const fs::path& out, wstring& err)
{
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || !host[0])
    {
        err = L"更新地址解析不了";
        return false;
    }

    HINTERNET ses = WinHttpOpen(L"XiaoChen-Zip", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { err = L"初始化网络失败"; return false; }
    WinHttpSetTimeouts(ses, 8000, 8000, 20000, 60000);

    bool ok = false;
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort ? uc.nPort : INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!con) { WinHttpCloseHandle(ses); err = L"连不上下载服务器"; return false; }

    HINTERNET req = WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req)
    {
        WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
        err = L"建不起下载请求";
        return false;
    }

    DWORD pol = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &pol, sizeof(pol));
    WinHttpAddRequestHeaders(req, L"User-Agent: XiaoChen-Zip\r\n", (DWORD)-1,
                             WINHTTP_ADDREQ_FLAG_ADD);

    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
        && WinHttpReceiveResponse(req, nullptr))
    {
        DWORD code = 0, n = sizeof(code);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &n, WINHTTP_NO_HEADER_INDEX);
        if (code == 200)
        {
            std::ofstream f(out, std::ios::binary | std::ios::trunc);
            if (!f)
            {
                err = L"写不了临时文件";
            }
            else
            {
                unsigned long long total = 0;
                ok = true;
                for (;;)
                {
                    DWORD got = 0;
                    if (!WinHttpQueryDataAvailable(req, &got) || got == 0) break;
                    std::string buf(got, '\0');
                    DWORD read = 0;
                    if (!WinHttpReadData(req, &buf[0], got, &read) || read == 0) break;
                    f.write(buf.data(), read);
                    total += read;
                    if (total > 200ull * 1024 * 1024) break;
                }
                f.close();
                if (total < 100000)
                {
                    ok = false;
                    err = L"下载到的文件不完整";
                }
            }
        }
        else
        {
            err = FmtS(L"服务器回了 HTTP %s", { std::to_wstring(code) });
        }
    }
    else
    {
        err = L"下载请求没发出去（网络或代理问题）";
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

// 写一个等自己退出后再替换的小脚本：等进程没了 → 覆盖 exe → 起新版 → 自删
static bool SpawnSelfReplace(const fs::path& newExe, wstring& err)
{
    fs::path old = fs::path(ExePath());
    wchar_t tbuf[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, tbuf)) { err = L"找不到临时目录"; return false; }
    fs::path bat = fs::path(tbuf) / L"xz_silent_update.bat";

    wstring qOld = L"\"" + old.wstring() + L"\"";
    wstring qNew = L"\"" + newExe.wstring() + L"\"";
    wstring script;
    script += L"@echo off\r\n";
    script += L"setlocal\r\n";
    script += L":wait\r\n";
    script += L"tasklist /fi \"imagename eq XiaoChen Zip.exe\" 2>nul | find /i \"XiaoChen Zip.exe\" >nul\r\n";
    script += L"if not errorlevel 1 (\r\n";
    script += L"  ping -n 2 127.0.0.1 >nul\r\n";
    script += L"  goto wait\r\n";
    script += L")\r\n";
    script += L"copy /y " + qNew + L" " + qOld + L" >nul\r\n";
    script += L"if errorlevel 1 goto fail\r\n";
    script += L"start \"\" " + qOld + L"\r\n";
    script += L"del " + qNew + L" >nul 2>nul\r\n";
    script += L"del \"%~f0\" >nul 2>nul\r\n";
    script += L"exit /b\r\n";
    script += L":fail\r\n";
    script += L"start \"\" " + qOld + L"\r\n";
    script += L"del \"%~f0\" >nul 2>nul\r\n";

    // cmd 默认按系统代码页读批处理，中文路径得用 ANSI 写进去
    int need = WideCharToMultiByte(CP_ACP, 0, script.c_str(), (int)script.size(),
                                   nullptr, 0, nullptr, nullptr);
    std::string ansi(need > 0 ? need : 0, '\0');
    if (need > 0)
        WideCharToMultiByte(CP_ACP, 0, script.c_str(), (int)script.size(),
                            &ansi[0], need, nullptr, nullptr);
    {
        std::ofstream bf(bat, std::ios::binary | std::ios::trunc);
        if (!bf) { err = L"写不了更新脚本"; return false; }
        bf.write(ansi.data(), (std::streamsize)ansi.size());
    }

    bool needAdmin = !IsElevatedNow() && !DirWritableNow(old.parent_path());
    wstring cmdline = L"/c \"" + bat.wstring() + L"\"";

    if (needAdmin)
    {
        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.lpVerb = L"runas";
        sei.lpFile = L"cmd.exe";
        sei.lpParameters = cmdline.c_str();
        sei.nShow = SW_HIDE;
        if (!ShellExecuteExW(&sei))
        {
            err = L"替换程序需要管理员权限，刚才取消了";
            return false;
        }
        return true;
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    wstring full = L"cmd.exe " + cmdline;
    std::vector<wchar_t> mutableCmd(full.begin(), full.end());
    mutableCmd.push_back(0);
    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
    {
        err = L"起不了更新脚本";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

static void CheckUpdate(HWND owner, int channel)
{
    (void)channel;      // 所有版本都在同一个发布页，通道只影响提示措辞

    wstring path = L"/repos/XiaoChen126126/XiaoChen-Zip/releases?per_page=30";
    std::string js;
    wstring err;
    if (!HttpGetApi(path, js, err))
    {
        MessageBoxW(owner, FmtS(Tr(L"检查更新失败：%s"), { err }).c_str(),
                    L"XiaoChen Zip", MB_ICONWARNING | MB_OK);
        return;
    }

    AssetPick best = PickBestAsset(js);
    if (best.maj < 0)
    {
        MessageBoxW(owner, Tr(L"这个版本没有可下载的安装包。"),
                    L"XiaoChen Zip", MB_ICONINFORMATION | MB_OK);
        return;
    }

    wstring latest = FmtS(L"%s.%s", { std::to_wstring(best.maj), std::to_wstring(best.min) });
    if (!VerGreater(latest, kAppVer))
    {
        MessageBoxW(owner,
                    FmtS(Tr(L"已经是最新版本 (v%s)。"), { wstring(kAppVer) }).c_str(),
                    L"XiaoChen Zip", MB_ICONINFORMATION | MB_OK);
        return;
    }

    wstring msg = FmtS(Tr(L"发现新版本 v%s（当前 v%s）。\n\n现在自动更新吗？程序会自己关一下，下好替换掉、再自动打开，不用你下一步下一步地点。"),
                       { latest, wstring(kAppVer) });
    if (MessageBoxW(owner, msg.c_str(), L"XiaoChen Zip",
                    MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON1) != IDYES)
        return;

    wchar_t tbuf[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tbuf);
    fs::path tmp = fs::path(tbuf) / L"XiaoChenZip_update.exe";
    std::error_code ec;
    fs::remove(tmp, ec);

    wstring url(best.url.begin(), best.url.end());
    if (!HttpDownloadToFile(url, tmp, err))
    {
        MessageBoxW(owner, FmtS(Tr(L"更新包下载失败：%s"), { err }).c_str(),
                    L"XiaoChen Zip", MB_ICONWARNING | MB_OK);
        return;
    }

    if (SniffKind(tmp) != ZK_PE)
    {
        fs::remove(tmp, ec);
        MessageBoxW(owner, Tr(L"更新包下载失败：下载到的不是有效的程序文件"),
                    L"XiaoChen Zip", MB_ICONWARNING | MB_OK);
        return;
    }

    if (!SpawnSelfReplace(tmp, err))
    {
        MessageBoxW(owner, FmtS(Tr(L"更新已经就绪，但替换程序失败：%s"), { err }).c_str(),
                    L"XiaoChen Zip", MB_ICONWARNING | MB_OK);
        return;
    }

    MessageBoxW(owner, Tr(L"下载好了，程序马上重启完成更新。"),
                L"XiaoChen Zip", MB_ICONINFORMATION | MB_OK);
    ExitProcess(0);     // 让更新脚本接手：等进程退出后覆盖 exe 再启动
}

static HWND g_setWnd = nullptr;
static HWND g_setPwEdit = nullptr;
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
    FillRound(dc, r, radius, on ? C_ACCENT : C_TRACK);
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

    add(300, 126, 361, 158, SID_LEVEL0);
    add(364, 126, 425, 158, SID_LEVEL1);
    add(428, 126, 489, 158, SID_LEVEL2);
    add(492, 126, 558, 158, SID_LEVEL3);

    add(300, 212, 426, 244, SID_OUT0);
    add(430, 212, 558, 244, SID_OUT1);

    add(512, 252, 558, 280, SID_CHANGE);
    add(508, 296, 568, 322, SID_AUTOOPEN);

    // 语言：4 列 × 4 行
    for (int i = 0; i < LANG_COUNT; ++i)
    {
        int col = i % 4, row = i / 4;
        int x = 36 + col * 132;
        int y = 454 + row * 40;
        add(x, y, x + 126, y + 34, SID_LANG0 + i);
    }

    add(508, 630, 568, 656, SID_ASSOC);

    // ---- 检查更新
    add(300, 730, 452, 766, SID_UPD0);       // 内测版 + 正式版
    add(460, 730, 584, 766, SID_UPD1);       // 只检测正式版
    add(36, 800, 208, 836, SID_CHECKUPD);    // 立即检查更新
    add(352, 800, 452, 836, SID_HOME);       // 项目主页（点开浏览器）

    add(36, 878, 176, 914, SID_TH0);      // 跟随系统
    add(184, 878, 324, 914, SID_TH1);     // 深色
    add(332, 878, 472, 914, SID_TH2);     // 浅色

    add(36, 954, 130, 990, SID_RESET);
    add(356, 954, 448, 990, SID_CANCEL);
    add(456, 954, 564, 990, SID_SAVE);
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
    HDC pdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);

    // 画到内存位图，最后一次性贴到窗口：打开、滚动、鼠标滑过都不再闪
    int bw = rc.right > 0 ? rc.right : 1;
    int bh = rc.bottom > 0 ? rc.bottom : 1;
    HDC dc = CreateCompatibleDC(pdc);
    HBITMAP bmp = CreateCompatibleBitmap(pdc, bw, bh);
    HBITMAP obmp = (HBITMAP)SelectObject(dc, bmp);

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
    DrawSeg(dc, RECT{ S(300), S(126), S(361), S(158) }, Tr(L"存储"), g_cfgEdit.level == 0);
    DrawSeg(dc, RECT{ S(364), S(126), S(425), S(158) }, Tr(L"快"), g_cfgEdit.level == 1);
    DrawSeg(dc, RECT{ S(428), S(126), S(489), S(158) }, Tr(L"标准"), g_cfgEdit.level == 2);
    DrawSeg(dc, RECT{ S(492), S(126), S(558), S(158) }, Tr(L"最大"), g_cfgEdit.level == 3);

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

    // ---- 压缩密码
    FillRound(dc, RECT{ S(36), S(340), rc.right - S(36), S(342) }, 1, C_BORDER);
    DrawTextIn(dc, Tr(L"压缩密码"), RECT{ S(36), S(348), S(292), S(380) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    {
        RECT box{ S(300), S(348), S(558), S(380) };
        FillRound(dc, box, S(6), C_PANEL2);
        StrokeRound(dc, box, S(6), C_BORDER, 1);
    }
    DrawTextIn(dc, Tr(L"留空＝不加密；填了就用 ZIP（AES-256）加密"), RECT{ S(36), S(386), rc.right - S(36), S(404) },
               g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"密码只在本次使用，不会写进设置"), RECT{ S(36), S(406), rc.right - S(36), S(424) },
               g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    // ---- 语言
    FillRound(dc, RECT{ S(36), S(430), rc.right - S(36), S(432) }, 1, C_BORDER);
    DrawTextIn(dc, Tr(L"语言"), RECT{ S(36), S(436), S(300), S(452) }, g_fLabel, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    for (int i = 0; i < LANG_COUNT; ++i)
    {
        int col = i % 4, row = i / 4;
        int x = 36 + col * 132;
        int y = 454 + row * 40;
        DrawSeg(dc, RECT{ S(x), S(y), S(x + 126), S(y + 34) }, kLangLabel[i], g_cfgEdit.lang == i);
    }

    // ---- 文件关联（打开方式）
    FillRound(dc, RECT{ S(36), S(620), rc.right - S(36), S(622) }, 1, C_BORDER);
    DrawTextIn(dc, Tr(L"文件关联"), RECT{ S(36), S(628), S(300), S(660) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawSwitch(dc, RECT{ S(508), S(632), S(568), S(658) }, AssocRegistered());
    {
        wstring hint = AssocRegistered()
            ? FmtS(Tr(L"已注册 %s 种格式：右键压缩包能选「用 XiaoChen Zip 打开」，也能「解压到当前文件夹」"),
                   { std::to_wstring(kAssocExtCount) })
            : Tr(L"还没注册。打开后，右键压缩包会多出本程序的选项（不抢系统默认）");
        DrawTextIn(dc, hint, RECT{ S(36), S(662), rc.right - S(36), S(684) }, g_fCardSub, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    }

    // ---- 检查更新
    FillRound(dc, RECT{ S(36), S(700), rc.right - S(36), S(702) }, 1, C_BORDER);
    DrawTextIn(dc, Tr(L"检查更新"), RECT{ S(36), S(704), S(300), S(722) }, g_fLabel, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"更新通道"), RECT{ S(36), S(730), S(292), S(766) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawSeg(dc, RECT{ S(300), S(730), S(452), S(766) }, Tr(L"内测版 + 正式版"), g_cfgEdit.updateChannel == 0);
    DrawSeg(dc, RECT{ S(460), S(730), S(584), S(766) }, Tr(L"只检测正式版"), g_cfgEdit.updateChannel == 1);

    DrawTextIn(dc,
               g_cfgEdit.updateChannel == 0
                   ? Tr(L"内测版和正式版都检查，能最早拿到新功能（可能不太稳）")
                   : Tr(L"只检查正式版，稳定优先"),
               RECT{ S(36), S(772), rc.right - S(36), S(792) }, g_fCardSub, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);

    {
        RECT rCheck{ S(36), S(800), S(208), S(836) };
        FillRound(dc, rCheck, S(8), g_setHover == SID_CHECKUPD ? C_HOVER : C_PANEL);
        StrokeRound(dc, rCheck, S(8), C_BORDER, 1);
        DrawTextIn(dc, Tr(L"立即检查更新"), rCheck, g_fCardSub, C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        DrawTextIn(dc, FmtS(Tr(L"当前版本 v%s"), { wstring(kAppVer) }),
                   RECT{ S(220), S(800), S(344), S(836) }, g_fCardSub, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        // 项目主页：字下面画条线，看着像能点的
        RECT rHome{ S(352), S(800), S(452), S(836) };
        DrawTextIn(dc, Tr(L"项目主页"), rHome, g_fCardSub,
                   g_setHover == SID_HOME ? C_ACCENT_HI : C_ACCENT,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        {
            int y = rHome.top + S(26);
            HPEN pen = CreatePen(PS_SOLID, 1, g_setHover == SID_HOME ? C_ACCENT_HI : C_ACCENT);
            HGDIOBJ oldPen = SelectObject(dc, pen);
            MoveToEx(dc, S(352), y, nullptr);
            LineTo(dc, S(404), y);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }
    }

    // ---- 外观（深色 / 浅色 / 跟随系统）
    FillRound(dc, RECT{ S(36), S(848), rc.right - S(36), S(850) }, 1, C_BORDER);
    DrawTextIn(dc, Tr(L"外观"), RECT{ S(36), S(852), S(300), S(872) }, g_fLabel, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawSeg(dc, RECT{ S(36), S(878), S(176), S(914) }, Tr(L"跟随系统"), g_cfgEdit.theme == 0);
    DrawSeg(dc, RECT{ S(184), S(878), S(324), S(914) }, Tr(L"深色"), g_cfgEdit.theme == 1);
    DrawSeg(dc, RECT{ S(332), S(878), S(472), S(914) }, Tr(L"浅色"), g_cfgEdit.theme == 2);
    DrawTextIn(dc,
               g_cfgEdit.theme == 0
                   ? Tr(L"跟着 Windows 的「应用模式」走，系统换深色它也换")
                   : (g_cfgEdit.theme == 1 ? Tr(L"一直用深色，白天晚上都一样")
                                           : Tr(L"一直用浅色，白天看着更清楚")),
               RECT{ S(36), S(920), rc.right - S(36), S(940) }, g_fCardSub, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);

    DrawTextIn(dc, Tr(L"恢复默认"), RECT{ S(36), S(954), S(150), S(990) }, g_fCardSub,
               g_setHover == SID_RESET ? C_ACCENT : C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT rCancel{ S(356), S(954), S(448), S(990) };
    FillRound(dc, rCancel, S(8), g_setHover == SID_CANCEL ? C_HOVER : C_PANEL);
    StrokeRound(dc, rCancel, S(8), C_BORDER, 1);
    DrawTextIn(dc, Tr(L"取消"), rCancel, g_fBtn, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    RECT rSave{ S(456), S(954), S(564), S(990) };
    FillRound(dc, rSave, S(8), g_setHover == SID_SAVE ? C_ACCENT_HI : C_ACCENT);
    DrawTextIn(dc, Tr(L"保存"), rSave, g_fBtn, RGB(255, 255, 255), DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    // 整块贴回窗口，再收掉临时位图
    BitBlt(pdc, 0, 0, bw, bh, dc, 0, 0, SRCCOPY);
    SelectObject(dc, obmp);
    DeleteObject(bmp);
    DeleteDC(dc);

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

    case WM_SETTINGCHANGE:
        if (g_themeMode == 0 && lp && wcscmp(reinterpret_cast<const wchar_t*>(lp), L"ImmersiveColorSet") == 0)
        {
            ResolveThemeFromSetting();
            RepaintAllForTheme();
        }
        return 0;

    case WM_COMMAND:
        return 0;

    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL2);
        return (LRESULT)g_brPanel2;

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

        if (hit >= SID_LANG0 && hit < SID_LANG0 + LANG_COUNT)
        {
            g_cfgEdit.lang = hit - SID_LANG0;
            g_lang = (Lang)g_cfgEdit.lang;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        switch (hit)
        {
        case SID_LEVEL0: g_cfgEdit.level = 0; break;
        case SID_LEVEL1: g_cfgEdit.level = 1; break;
        case SID_LEVEL2: g_cfgEdit.level = 2; break;
        case SID_LEVEL3: g_cfgEdit.level = 3; break;
        case SID_OUT0: g_cfgEdit.outMode = 0; break;
        case SID_OUT1:
            g_cfgEdit.outMode = 1;
            if (g_cfgEdit.outDir.empty())
                ChooseOutDir(hwnd);
            break;
        case SID_CHANGE: ChooseOutDir(hwnd); break;
        case SID_AUTOOPEN: g_cfgEdit.openAfter = !g_cfgEdit.openAfter; break;
        case SID_ASSOC: ApplyAssoc(!AssocRegistered()); break;
        case SID_UPD0: g_cfgEdit.updateChannel = 0; break;
        case SID_UPD1: g_cfgEdit.updateChannel = 1; break;
        case SID_CHECKUPD:
            CheckUpdate(hwnd, g_cfgEdit.updateChannel);
            break;
        case SID_HOME:
            ShellExecuteW(nullptr, L"open", kReleaseUrl, nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case SID_TH0:
        case SID_TH1:
        case SID_TH2:
            g_cfgEdit.theme = (hit == SID_TH0) ? 0 : (hit == SID_TH1 ? 1 : 2);
            g_themeMode = g_cfgEdit.theme;
            ResolveThemeFromSetting();
            RepaintAllForTheme();
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        case SID_RESET:
        {
            int keepLang = g_cfg.lang;      // 恢复默认不把语言重置掉
            g_cfgEdit = AppSettings{};
            g_cfgEdit.lang = keepLang;
            g_lang = (Lang)keepLang;
            if (g_setPwEdit) SetWindowTextW(g_setPwEdit, L"");
            g_themeMode = g_cfgEdit.theme;
            ResolveThemeFromSetting();
            RepaintAllForTheme();
            break;
        }
        case SID_CANCEL:
            g_lang = (Lang)g_cfg.lang;
            g_themeMode = g_cfg.theme;
            ResolveThemeFromSetting();
            RepaintAllForTheme();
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
            {
                wchar_t pwb[256] = {};
                if (g_setPwEdit) GetWindowTextW(g_setPwEdit, pwb, 256);
                g_password = pwb;
            }
            SaveSettings();
            g_themeMode = g_cfg.theme;
            ResolveThemeFromSetting();
            RepaintAllForTheme();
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
        g_setPwEdit = nullptr;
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

    g_setPwEdit = CreateWindowExW(0, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | ES_PASSWORD | ES_AUTOHSCROLL,
                                  S(308), S(352), S(244), S(26),
                                  g_setWnd, (HMENU)SID_PWEDIT, hinst, nullptr);
    if (g_setPwEdit)
    {
        SendMessageW(g_setPwEdit, WM_SETFONT, (WPARAM)g_fLabel, TRUE);
        SendMessageW(g_setPwEdit, EM_SETPASSWORDCHAR, (WPARAM)L'●', 0);
        if (!g_password.empty())
            SetWindowTextW(g_setPwEdit, g_password.c_str());
    }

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

// ---------------------------------------------------------------- 自解压包的自解压过程
// 双击自解压 exe 只开一个小窗：想放哪儿自己选，留空就解到 exe 旁边的同名文件夹

static HWND    g_sfxWnd = nullptr;
static HWND    g_sfxEdit = nullptr;
static WNDPROC g_sfxEditOld = nullptr;
static bool    g_sfxClassReady = false;
static int     g_sfxState = 0;      // 0 准备 / 1 解压中 / 2 完成 / 3 失败
static int     g_sfxPhase = 0;
static int     g_sfxHover = 0;      // 1 浏览 / 2 开始 / 3 取消
static wstring g_sfxMsg;            // 窗里显示的 exe 文件名
static wstring g_sfxLog;            // 引擎最后说的一句话，出错时显示
static wstring g_sfxTarget;         // 这次解到哪儿
static const int SFX_W = 460;
static const int SFX_H = 214;

static RECT SfxEditRect()   { return RECT{ S(96), S(86), S(348), S(114) }; }
static RECT SfxBrowseRect() { return RECT{ S(354), S(86), S(432), S(114) }; }
static RECT SfxBarRect()    { return RECT{ S(28), S(146), S(432), S(166) }; }
static RECT SfxCancelRect() { return RECT{ S(232), S(176), S(322), S(208) }; }
static RECT SfxGoRect()     { return RECT{ S(332), S(176), S(432), S(208) }; }

static void PaintSfx(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);

    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    DrawTextIn(dc, Tr(L"XiaoChen Zip 自解压"), RECT{ S(28), S(14), S(432), S(44) },
               g_fCard, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, ShortName(g_sfxMsg, 46), RECT{ S(28), S(46), S(432), S(70) },
               g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    DrawTextIn(dc, Tr(L"解压到："), RECT{ S(28), S(86), S(92), S(114) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    {
        RECT box = SfxEditRect();
        InflateRect(&box, S(2), S(2));
        FillRound(dc, box, S(6), C_PANEL2);
        StrokeRound(dc, box, S(6), C_BORDER, 1);
    }

    {
        RECT b = SfxBrowseRect();
        bool hot = (g_sfxHover == 1 && g_sfxState == 0);
        FillRound(dc, b, S(8), hot ? C_HOVER : C_PANEL);
        StrokeRound(dc, b, S(8), hot ? C_ACCENT : C_BORDER, 1);
        DrawTextIn(dc, Tr(L"浏览…"), b, g_fBtn, g_sfxState == 0 ? C_TEXT : C_SUB,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }

    {
        RECT hintRect{ S(96), S(118), S(432), S(138) };
        wstring hint;
        int color = C_SUB;
        if (g_sfxState == 0) hint = Tr(L"留空就解到它旁边的同名文件夹");
        else if (g_sfxState == 1) hint = Tr(L"正在解压，请稍等...");
        else if (g_sfxState == 2) { hint = Tr(L"解压完成，正在打开文件夹"); color = C_OK; }
        else hint = Tr(L"解压失败");
        DrawTextIn(dc, ShortName(hint, 40), hintRect, g_fCardSub,
                   g_sfxState == 3 ? RGB(248, 113, 113) : color,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }

    RECT bar = SfxBarRect();
    FillRound(dc, bar, S(5), C_PANEL2);
    if (g_sfxState == 2)
    {
        FillRound(dc, bar, S(5), C_OK);
    }
    else if (g_sfxState == 1)
    {
        // 不确定进度：一小段来回跑，让人看得出程序在干活
        int full = bar.right - bar.left;
        int seg = full / 4;
        int travel = full - seg;
        int p = g_sfxPhase % (travel * 2);
        if (p > travel) p = travel * 2 - p;
        RECT b{ bar.left + p, bar.top, bar.left + p + seg, bar.bottom };
        FillRound(dc, b, S(5), C_ACCENT);
    }
    else if (g_sfxState == 3)
    {
        FillRound(dc, bar, S(5), C_PROGBG);
    }

    {
        RECT rCancel = SfxCancelRect();
        FillRound(dc, rCancel, S(8), g_sfxHover == 3 ? C_HOVER : C_PANEL);
        StrokeRound(dc, rCancel, S(8), C_BORDER, 1);
        DrawTextIn(dc, (g_sfxState == 2 || g_sfxState == 3) ? Tr(L"关闭") : Tr(L"取消"),
                   rCancel, g_fBtn, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT rGo = SfxGoRect();
        bool canGo = (g_sfxState == 0);
        FillRound(dc, rGo, S(8), canGo ? (g_sfxHover == 2 ? C_ACCENT_HI : C_ACCENT) : C_DISABLED);
        DrawTextIn(dc, g_sfxState == 1 ? Tr(L"解压中...") : Tr(L"开始解压"), rGo, g_fBtn,
                   canGo ? RGB(255, 255, 255) : C_SUB, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }

    EndPaint(hwnd, &ps);
}

static int SfxHitTest(POINT pt)
{
    RECT b = SfxBrowseRect(), g = SfxGoRect(), c = SfxCancelRect();
    if (PtInRect(&b, pt)) return 1;
    if (PtInRect(&g, pt)) return 2;
    if (PtInRect(&c, pt)) return 3;
    return 0;
}

static void SfxBrowse(HWND owner)
{
    BROWSEINFOW bi{};
    bi.hwndOwner = owner;
    bi.lpszTitle = Tr(L"解压到哪个文件夹");
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (idl)
    {
        wchar_t buf[MAX_PATH * 2] = {};
        if (SHGetPathFromIDListW(idl, buf) && g_sfxEdit)
            SetWindowTextW(g_sfxEdit, buf);
        CoTaskMemFree(idl);
    }
}

static void SfxBegin()
{
    if (g_sfxState != 0) return;

    wchar_t buf[MAX_PATH * 2] = {};
    if (g_sfxEdit) GetWindowTextW(g_sfxEdit, buf, MAX_PATH * 2);
    wstring user = buf;
    {
        // 临时调试
        wchar_t dbg[MAX_PATH * 2] = {};
        wcscpy_s(dbg, L"edit=");
        wcscat_s(dbg, buf);
        wcscat_s(dbg, L"\r\n");
        FILE* fp = nullptr;
        if (_wfopen_s(&fp, L"C:\\Users\\xiaoc\\AppData\\Local\\Temp\\sfxdbg.txt", L"a, ccs=UTF-8") == 0 && fp)
        {
            fwprintf(fp, L"%s", dbg);
            fclose(fp);
        }
    }

    fs::path self(ExePath());
    bool isDefault = true;

    if (!user.empty())
    {
        std::error_code ec;
        fs::create_directories(fs::path(user), ec);
        if (ec)
        {
            MessageBoxW(g_sfxWnd, Tr(L"这个文件夹建不出来，换一个吧。"), L"XiaoChen Zip",
                        MB_ICONWARNING | MB_OK);
            return;
        }
        g_sfxTarget = user;
        isDefault = false;
    }
    if (isDefault)
        g_sfxTarget = (self.parent_path() / self.stem()).wstring();

    if (g_sfxEdit) EnableWindow(g_sfxEdit, FALSE);
    g_sfxState = 1;
    InvalidateRect(g_sfxWnd, nullptr, FALSE);

    wstring inner = g_sfxInnerZip;
    wstring dest = g_sfxTarget;
    bool unique = isDefault;      // 自己选的文件夹就照实解，不要再加 (1)

    std::thread([inner, dest, unique]()
    {
        int rc = Extract(fs::path(inner), fs::path(dest), unique);
        PostMessageW(g_sfxWnd, WM_APP_DONE, (WPARAM)(rc == 0 ? 1 : 0), 0);
    }).detach();
}

static LRESULT CALLBACK SfxEditProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_KEYDOWN && w == VK_RETURN)
    {
        SfxBegin();
        return 0;
    }
    return CallWindowProcW(g_sfxEditOld, h, m, w, l);
}

static LRESULT CALLBACK SfxProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
        SetTimer(hwnd, 1, 30, nullptr);
        return 0;

    case WM_PAINT:
        PaintSfx(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL2);
        return (LRESULT)g_brPanel2;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = SfxHitTest(pt);
        if (hit != g_sfxHover)
        {
            g_sfxHover = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, hit ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_MOUSELEAVE:
        g_sfxHover = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = SfxHitTest(pt);
        if (hit == 1) { if (g_sfxState == 0) SfxBrowse(hwnd); }
        else if (hit == 2) SfxBegin();
        else if (hit == 3) DestroyWindow(hwnd);
        return 0;
    }

    case WM_TIMER:
        if (wp == 1)
        {
            if (g_sfxState == 1)
            {
                ++g_sfxPhase;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        else if (wp == 2)
        {
            KillTimer(hwnd, 2);
            DestroyWindow(hwnd);
        }
        else if (wp == 3) PumpNotice();
        return 0;

    case WM_APP_DONE:
    {
        g_sfxState = (wp == 1) ? 2 : 3;
        InvalidateRect(hwnd, nullptr, FALSE);
        UpdateWindow(hwnd);

        if (g_sfxState == 2)
            SetTimer(hwnd, 2, 1200, nullptr);   // 让「解压完成」露一下脸再关
        else if (IsWindowVisible(hwnd) && !g_sfxLog.empty())
            MessageBoxW(hwnd, g_sfxLog.c_str(), L"XiaoChen Zip", MB_ICONWARNING | MB_OK);
        else
        {
            // 已经缩到后台：成功轻轻提示，失败等他闲下来再弹
            if (g_sfxState == 2)
                TrayBalloon(L"XiaoChen Zip", Tr(L"后台解压完成，双击托盘图标回来看看。"), NIIF_INFO);
            else
                QueueNotice(L"XiaoChen Zip",
                            g_sfxLog.empty() ? Tr(L"这个自解压包没能解开。") : g_sfxLog);
        }
        return 0;
    }

    case WM_TRAYMSG:
        if (lp == WM_LBUTTONDBLCLK || lp == WM_LBUTTONUP || lp == WM_LBUTTONDOWN)
        {
            RestoreFromTray();
            return 0;
        }
        if (lp == WM_RBUTTONUP)
        {
            POINT pt;
            GetCursorPos(&pt);
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, 1, Tr(L"打开主界面"));
            AppendMenuW(m, MF_STRING, 2, Tr(L"退出程序"));
            SetForegroundWindow(hwnd);
            int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                          pt.x, pt.y, 0, hwnd, nullptr);
            DestroyMenu(m);
            if (cmd == 1) RestoreFromTray();
            else if (cmd == 2) QuitApp(hwnd);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        // 解压进行中关窗口：转后台接着解，别白费
        if (!g_quitting && g_sfxState == 1)
        {
            HideToBackground(hwnd, true);
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        KillTimer(hwnd, 2);
        KillTimer(hwnd, 3);
        TrayRemove();
        g_sfxWnd = nullptr;
        g_sfxEdit = nullptr;
        if (!g_sfxInnerZip.empty())
        {
            std::error_code ec;
            fs::remove(fs::path(g_sfxInnerZip), ec);   // 临时解出来的内层包用完就删
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


static int RunSfxExtract()
{
    g_guiMode = true;
    g_quiet = true;             // 解完自动打开目录，别的窗就不弹了
    g_sfxState = 0;
    g_sfxPhase = 0;
    g_sfxHover = 0;

    HINSTANCE hinst = GetModuleHandleW(nullptr);

    g_themeMode = g_cfg.theme;
    ResolveThemeFromSetting();

    g_brBg = CreateSolidBrush(C_BG);
    g_brPanel = CreateSolidBrush(C_PANEL);
    g_brPanel2 = CreateSolidBrush(C_PANEL2);

    fs::path self(ExePath());
    g_sfxMsg = self.filename().wstring();
    g_sfxDest = (self.parent_path() / self.stem()).wstring();

    if (!g_sfxClassReady)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = SfxProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipSfx";
        HICON appIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIcon = appIcon ? appIcon : LoadIconW(nullptr, IDI_APPLICATION);
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        g_sfxClassReady = true;
    }

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT wr{ 0, 0, S(SFX_W), S(SFX_H) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    g_sfxWnd = CreateWindowExW(0, L"XiaoChenZipSfx", Tr(L"XiaoChen Zip 自解压"), style,
                               x, y, w, h, nullptr, nullptr, hinst, nullptr);
    if (!g_sfxWnd)
        return 1;

    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(g_sfxWnd, 20, &darkTitle, sizeof(darkTitle));

    CreateFonts();
    g_hwnd = g_sfxWnd;          // 日志/密码框都挂这个小窗上
    gLog = [](const wstring& s) { g_sfxLog = s; };

    // 解压目标：默认空着，用户想改就填或者点「浏览」
    RECT er = SfxEditRect();
    g_sfxEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                er.left + S(8), er.top + S(3), (er.right - er.left) - S(16), S(24),
                                g_sfxWnd, (HMENU)71, hinst, nullptr);
    if (g_sfxEdit)
    {
        SendMessageW(g_sfxEdit, WM_SETFONT, (WPARAM)g_fLabel, TRUE);
        SendMessageW(g_sfxEdit, EM_SETCUEBANNER, TRUE,
                     (LPARAM)Tr(L"留空＝解到旁边的同名文件夹"));
        g_sfxEditOld = (WNDPROC)SetWindowLongPtrW(g_sfxEdit, GWLP_WNDPROC, (LONG_PTR)SfxEditProc);
    }

    ShowWindow(g_sfxWnd, SW_SHOW);
    UpdateWindow(g_sfxWnd);
    if (g_sfxEdit) SetFocus(g_sfxEdit);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

// ---------------------------------------------------------------- 界面自检截图（开发用）
// -shot <路径前缀>：启动后自动打开高级工具箱，把主窗口和工具箱各存一张 PNG 再退出
static int PngEncoderClsid(CLSID& clsid)
{
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return -1;
    vector<BYTE> buf(size);
    Gdiplus::ImageCodecInfo* pInfo = (Gdiplus::ImageCodecInfo*)buf.data();
    if (!pInfo) return -1;
    Gdiplus::GetImageEncoders(num, size, pInfo);
    for (UINT i = 0; i < num; ++i)
        if (wcscmp(pInfo[i].MimeType, L"image/png") == 0)
        {
            clsid = pInfo[i].Clsid;
            return (int)i;
        }
    return -1;
}

static bool ShotWindow(HWND h, const wstring& file)
{
    if (!h) return false;
    RECT rc;
    GetClientRect(h, &rc);
    int w = rc.right - rc.left, ht = rc.bottom - rc.top;
    if (w <= 0 || ht <= 0) return false;

    // 自绘窗口用 PrintWindow 常抓到大半张空白（WM_PAINT 走的是 BeginPaint 的 DC），
    // 所以这里先强制重画一遍，再从窗口自身 DC 拷像素。
    RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    Sleep(120);
    UpdateWindow(h);

    HDC hdcSrc = GetDC(h);
    HDC hdcMem = CreateCompatibleDC(hdcSrc);
    HBITMAP hbm = CreateCompatibleBitmap(hdcSrc, w, ht);
    HGDIOBJ old = SelectObject(hdcMem, hbm);
    if (hdcMem && hbm)
        BitBlt(hdcMem, 0, 0, w, ht, hdcSrc, 0, 0, SRCCOPY);
    SelectObject(hdcMem, old);
    DeleteDC(hdcMem);
    ReleaseDC(h, hdcSrc);

    CLSID png{};
    bool ok = false;
    if (PngEncoderClsid(png) >= 0)
    {
        Gdiplus::Bitmap bmp(hbm, nullptr);
        ok = bmp.Save(file.c_str(), &png, nullptr) == Gdiplus::Ok;
    }
    DeleteObject(hbm);
    return ok;
}

// ---------------------------------------------------------------- 托盘与后台运行
// 关窗口 = 缩到托盘，任务不断；提示等用户不忙了再弹

static void TrayAdd(HWND owner, const wchar_t* tip)
{
    if (!owner) return;
    TrayRemove();
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = owner;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYMSG;
    g_nid.hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
                                    IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                    GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(g_nid.szTip, tip ? tip : L"XiaoChen Zip", _TRUNCATE);
    g_trayAdded = Shell_NotifyIconW(NIM_ADD, &g_nid) != FALSE;
}

static void TrayRemove()
{
    if (g_trayAdded)
    {
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        g_trayAdded = false;
    }
}

static void TrayBalloon(const wchar_t* title, const wchar_t* body, DWORD flags)
{
    if (!g_trayAdded || !title || !body) return;
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = flags;
    wcsncpy_s(n.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(n.szInfo, body, _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

// 只改托盘图标下面那行提示文字，不弹任何东西（进度就靠它报）
static void TrayTip(const wstring& tip)
{
    if (!g_trayAdded || tip.empty()) return;
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_TIP;
    wcsncpy_s(n.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

static void HideToBackground(HWND wnd, bool busy)
{
    if (!wnd) return;
    g_trayOwner = wnd;
    TrayAdd(wnd, L"XiaoChen Zip");
    ShowWindow(wnd, SW_HIDE);
    // 每次打开节目只提示这一下，后面就一直安安静静在托盘里干活
    if (!g_trayTipDone)
    {
        g_trayTipDone = true;
        TrayBalloon(L"XiaoChen Zip",
                    busy ? Tr(L"已经缩到托盘，任务在后台接着跑。双击图标叫回窗口，右键退出。")
                         : Tr(L"已经缩到托盘。双击图标叫回窗口，右键退出。"),
                    NIIF_INFO);
    }
}

static void RestoreFromTray()
{
    HWND w = g_trayOwner;
    if (!w) w = g_hwnd;
    if (!w) return;
    TrayRemove();
    ShowWindow(w, SW_SHOW);
    ShowWindow(w, SW_RESTORE);
    SetForegroundWindow(w);
    InvalidateRect(w, nullptr, FALSE);
}

// 多久没动鼠标键盘
static DWORD IdleMilliseconds()
{
    LASTINPUTINFO li{};
    li.cbSize = sizeof(li);
    if (!GetLastInputInfo(&li)) return 0;
    DWORD now = GetTickCount();
    return (now >= li.dwTime) ? (now - li.dwTime) : 0;
}

// 前台是不是别人的全屏程序（看视频、打游戏时别打扰）
static bool ForegroundIsFullscreenOther()
{
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) return false;
    RECT wr{};
    if (!GetWindowRect(fg, &wr)) return false;
    HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return false;
    int w = wr.right - wr.left, h = wr.bottom - wr.top;
    int mw = mi.rcMonitor.right - mi.rcMonitor.left;
    int mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
    return w >= mw - 4 && h >= mh - 4;
}

// 连续 20 秒没人碰电脑、前台也不是全屏 → 认为他现在没在干别的
static bool SystemIdleEnough()
{
    return IdleMilliseconds() >= 20000 && !ForegroundIsFullscreenOther();
}

static void QueueNotice(const wstring& title, const wstring& body)
{
    g_noticeTitle = title;
    g_noticeBody = body;
    g_noticePending = true;

    // 先用托盘气泡轻提示一下，不抢焦点
    if (g_trayAdded)
        TrayBalloon(title.c_str(), body.c_str(), NIIF_WARNING);

    HWND host = g_trayOwner ? g_trayOwner : g_hwnd;
    if (host) SetTimer(host, 3, 1000, nullptr);
    PumpNotice();
}

static void PumpNotice()
{
    if (!g_noticePending) return;
    if (!SystemIdleEnough()) return;   // 他还在忙，1 秒后再看

    g_noticePending = false;
    HWND host = g_trayOwner ? g_trayOwner : g_hwnd;
    if (host) KillTimer(host, 3);

    RestoreFromTray();
    MessageBoxW(host, g_noticeBody.c_str(), g_noticeTitle.c_str(),
                MB_ICONWARNING | MB_OK | MB_TOPMOST);
}

static void QuitApp(HWND wnd)
{
    if (g_busy)
    {
        HWND owner = g_trayOwner ? g_trayOwner : wnd;
        if (MessageBoxW(owner, Tr(L"还有任务在跑，现在退出会把它们中断。确定要退出吗？"),
                        L"XiaoChen Zip", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return;
    }
    g_quitting = true;
    TrayRemove();
    HWND target = g_trayOwner ? g_trayOwner : wnd;
    if (target) DestroyWindow(target);
    else if (g_hwnd) DestroyWindow(g_hwnd);
}

static int RunGui(const wchar_t* initialPath)
{
    g_guiMode = true;    HINSTANCE hinst = GetModuleHandleW(nullptr);

    Gdiplus::GdiplusStartupInput gdipIn;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipIn, nullptr);

    g_themeMode = g_cfg.theme;
    ResolveThemeFromSetting();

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
        AddItemPath(initialPath);
        SyncItemsStatus();
    }

    // 提权后的第二程：把这个包接着解到刚才那个（需要管理员权限的）目录
    if (!g_elevZip.empty())
    {
        AddItemPath(g_elevZip);
        SyncItemsStatus();
        g_sfxDest = g_elevDest;
        g_destFixed = true;
        AppendLog(FmtS(Tr(L"已用管理员身份重新打开，接着把「%s」解到 %s"),
                       { fs::path(g_elevZip).filename().wstring(), g_elevDest }));
        StartWork(1);
    }

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    // 计划备份：到日子了就在后台跑一次，日志直接写进主界面
    if (BackupDue())
    {
        gLog = [](const wstring& s) { LogToUi(s); };
        AppendLog(Tr(L"计划备份到点了，正在后台执行（不影响界面操作）……"));
        std::thread([]() { BackupRun(false); }).detach();
    }

    // 自己是自解压包：自动解到 exe 所在的同名文件夹，用户双击就能拿到文件
    if (g_sfxRun)
    {
        fs::path selfPath(ExePath());
        g_sfxDest = (selfPath.parent_path() / selfPath.stem()).wstring();
        SetWindowTextW(g_hwnd, L"XiaoChen Zip · 自解压");
        SetStatus(Tr(L"这是自解压程序，正在解压到它的文件夹..."));
        AppendLog(Tr(L"检测到自解压数据，目标目录：") + g_sfxDest);
        StartWork(1);
    }

    // 开发自检：-shot <前缀> 时先让窗口显示完，再走 WM_TIMER 9 的自动截图
    if (!g_shotPath.empty())
        SetTimer(g_hwnd, 9, 900, nullptr);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (gdipToken) Gdiplus::GdiplusShutdown(gdipToken);
    return 0;
}

// ---------------------------------------------------------------- 添加到压缩包
// 点「压缩」先开这个窗：格式、强度、保存位置、密码都在这儿定，再开始压

static HWND    g_addWnd = nullptr;
static HWND    g_addPwEdit = nullptr;
static WNDPROC g_addEditOld = nullptr;
static bool    g_addOk = false;
static bool    g_addClassReady = false;
static int     g_addHover = HID_NONE;
static int     g_addFmt = 0;
static int     g_addLevel = 2;
static int     g_addOut = 0;
static wstring g_addOutDir;
static vector<Hotzone> g_addHot;

static const int ADD_W = 760;
static const int ADD_H = 504;

static RECT AddChipRect(int i)
{
    int col = i % 6, row = i / 6;
    int cw = 110, ch = 34, gap = 8;
    int x = 32 + col * (cw + gap);
    int y = 114 + row * (ch + gap);
    return RECT{ S(x), S(y), S(x + cw), S(y + ch) };
}

static void BuildAddZones()
{
    g_addHot.clear();
    for (int i = 0; i < kFmtCount; ++i)
    {
        Hotzone h;
        h.r = AddChipRect(i);
        h.id = 100 + i;
        g_addHot.push_back(h);
    }
    auto add = [](int l, int t, int r, int b, int id)
    {
        Hotzone h;
        h.r = RECT{ S(l), S(t), S(r), S(b) };
        h.id = id;
        g_addHot.push_back(h);
    };
    add(140, 246, 240, 278, 30);          // 存储
    add(248, 246, 348, 278, 31);          // 快
    add(356, 246, 456, 278, 32);          // 标准
    add(464, 246, 564, 278, 33);          // 最大
    if (!FmtFixedOutDir(g_addFmt))
    {
        add(140, 292, 300, 326, 40);          // 与源文件同目录
        add(308, 292, 428, 326, 41);          // 指定文件夹
        add(596, 320, 704, 348, 42);          // 更改
    }
    add(ADD_W - 272, 440, ADD_W - 160, 478, 50);   // 取消
    add(ADD_W - 148, 440, ADD_W - 30, 478, 51);    // 开始压缩
}

static int AddHitTest(POINT pt)
{
    for (const auto& h : g_addHot)
        if (pt.x >= h.r.left && pt.x < h.r.right && pt.y >= h.r.top && pt.y < h.r.bottom)
            return h.id;
    return HID_NONE;
}

static void PickOutDirForAdd(HWND owner)
{
    BROWSEINFOW bi{};
    bi.hwndOwner = owner;
    bi.lpszTitle = Tr(L"压缩包放到哪个文件夹");
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (idl)
    {
        wchar_t buf[MAX_PATH] = {};
        if (SHGetPathFromIDListW(idl, buf))
        {
            g_addOutDir = buf;
            g_addOut = 1;
        }
        CoTaskMemFree(idl);
    }
}

static void PaintAdd(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);

    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    DrawTextIn(dc, Tr(L"添加到压缩包"), RECT{ S(32), S(14), rc.right - S(32), S(50) },
               g_fSetTitle, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    {
        wstring sub = g_items.size() > 1
            ? FmtS(Tr(L"把选中的 %s 个项目打进一个包"), { std::to_wstring(g_items.size()) })
            : Tr(L"设置好了就点「开始压缩」");
        DrawTextIn(dc, sub, RECT{ S(32), S(50), rc.right - S(32), S(74) },
                   g_fSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }

    // ---- 格式
    DrawTextIn(dc, Tr(L"压缩格式"), RECT{ S(32), S(82), S(300), S(108) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, FmtS(Tr(L"共 %s 种"), { std::to_wstring(kFmtCount) }),
               RECT{ S(ADD_W - 240), S(82), S(ADD_W - 32), S(108) }, g_fCardSub, C_SUB,
               DT_RIGHT | DT_SINGLELINE | DT_VCENTER);

    for (int i = 0; i < kFmtCount; ++i)
    {
        RECT r = AddChipRect(i);
        bool sel = (i == g_addFmt);
        bool hot = (g_addHover == 100 + i);
        FillRound(dc, r, S(8), sel ? C_ACCENT : (hot ? C_HOVER : C_PANEL2));
        if (!sel)
            StrokeRound(dc, r, S(8), hot ? C_ACCENT : C_BORDER, 1);
        DrawTextIn(dc, kFmts[i].label, r, g_fCardSub, sel ? RGB(255, 255, 255) : C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }

    // ---- 强度
    DrawTextIn(dc, Tr(L"压缩强度"), RECT{ S(32), S(246), S(132), S(278) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawSeg(dc, RECT{ S(140), S(246), S(240), S(278) }, Tr(L"存储"), g_addLevel == 0);
    DrawSeg(dc, RECT{ S(248), S(246), S(348), S(278) }, Tr(L"快"), g_addLevel == 1);
    DrawSeg(dc, RECT{ S(356), S(246), S(456), S(278) }, Tr(L"标准"), g_addLevel == 2);
    DrawSeg(dc, RECT{ S(464), S(246), S(564), S(278) }, Tr(L"最大"), g_addLevel == 3);

    // ---- 保存位置（EXE 自解压 / ISO 固定放源文件旁边，不给选）
    DrawTextIn(dc, Tr(L"保存位置"), RECT{ S(32), S(292), S(132), S(326) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    if (FmtFixedOutDir(g_addFmt))
    {
        DrawTextIn(dc, Tr(L"这个格式固定生成在源文件旁边，不用选位置"),
                   RECT{ S(140), S(292), S(ADD_W - 32), S(326) }, g_fCardSub, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }
    else
    {
        DrawSeg(dc, RECT{ S(140), S(292), S(300), S(326) }, Tr(L"与源文件同目录"), g_addOut == 0);
        DrawSeg(dc, RECT{ S(308), S(292), S(428), S(326) }, Tr(L"指定文件夹"), g_addOut == 1);

        if (g_addOut == 1)
        {
            wstring hint = g_addOutDir.empty() ? Tr(L"还没选文件夹，点右边「更改」") : g_addOutDir;
            DrawTextIn(dc, ShortName(hint, 56), RECT{ S(140), S(326), S(580), S(348) }, g_fCardSub, C_SUB,
                       DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
            DrawTextIn(dc, Tr(L"更改"), RECT{ S(596), S(320), S(704), S(348) }, g_fCardSub,
                       g_addHover == 42 ? C_ACCENT_HI : C_ACCENT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        }
    }

    // ---- 密码
    DrawTextIn(dc, Tr(L"压缩密码"), RECT{ S(32), S(354), S(132), S(382) }, g_fLabel, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    {
        RECT box{ S(138), S(352), S(446), S(386) };
        FillRound(dc, box, S(6), C_PANEL2);
        StrokeRound(dc, box, S(6), C_BORDER, 1);
    }
    DrawTextIn(dc, Tr(L"留空＝不加密；填了统一用 ZIP（AES-256）封装，解压时要输这个密码"),
               RECT{ S(32), S(390), rc.right - S(32), S(410) }, g_fCardSub, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    // ---- 按钮
    {
        RECT rCancel{ S(ADD_W - 272), S(440), S(ADD_W - 160), S(478) };
        FillRound(dc, rCancel, S(8), g_addHover == 50 ? C_HOVER : C_PANEL);
        StrokeRound(dc, rCancel, S(8), C_BORDER, 1);
        DrawTextIn(dc, Tr(L"取消"), rCancel, g_fBtn, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT rGo{ S(ADD_W - 148), S(440), S(ADD_W - 30), S(478) };
        FillRound(dc, rGo, S(8), g_addHover == 51 ? C_ACCENT_HI : C_ACCENT);
        DrawTextIn(dc, Tr(L"开始压缩"), rGo, g_fBtn, RGB(255, 255, 255),
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }

    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK AddEditProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_KEYDOWN)
    {
        if (w == VK_RETURN) { PostMessageW(g_addWnd, WM_COMMAND, 51, 0); return 0; }
        if (w == VK_ESCAPE) { PostMessageW(g_addWnd, WM_COMMAND, 50, 0); return 0; }
    }
    return CallWindowProcW(g_addEditOld, h, m, w, l);
}

static LRESULT CALLBACK AddProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
        PaintAdd(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL2);
        return (LRESULT)g_brPanel2;

    case WM_COMMAND:
        if (LOWORD(wp) == 51)
        {
            wchar_t pwb[256] = {};
            if (g_addPwEdit) GetWindowTextW(g_addPwEdit, pwb, 256);
            g_password = pwb;
            g_cfg.format = g_addFmt;
            g_cfg.level = g_addLevel;
            g_cfg.outMode = FmtFixedOutDir(g_addFmt) ? 0 : g_addOut;
            g_cfg.outDir = g_addOutDir;
            if (g_cfg.outMode == 1 && g_cfg.outDir.empty())
                g_cfg.outMode = 0;
            SaveSettings();
            g_addOk = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wp) == 50)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = AddHitTest(pt);
        if (hit != g_addHover)
        {
            g_addHover = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, hit != HID_NONE ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_MOUSELEAVE:
        g_addHover = HID_NONE;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = AddHitTest(pt);

        if (hit >= 100 && hit < 100 + kFmtCount)
        {
            g_addFmt = hit - 100;
            if (FmtFixedOutDir(g_addFmt))
                g_addOut = 0;          // EXE / ISO 不用选位置
            BuildAddZones();           // 保存位置那几块要不要画，跟着格式变
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        switch (hit)
        {
        case 30: g_addLevel = 0; break;
        case 31: g_addLevel = 1; break;
        case 32: g_addLevel = 2; break;
        case 33: g_addLevel = 3; break;
        case 40: g_addOut = 0; break;
        case 41:
            g_addOut = 1;
            if (g_addOutDir.empty())
                PickOutDirForAdd(hwnd);
            break;
        case 42: PickOutDirForAdd(hwnd); break;
        case 50: DestroyWindow(hwnd); return 0;
        case 51: SendMessageW(hwnd, WM_COMMAND, 51, 0); return 0;
        }

        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        g_addWnd = nullptr;
        g_addPwEdit = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool ShowAddDialog()
{
    if (g_addWnd)
    {
        SetForegroundWindow(g_addWnd);
        return false;
    }
    if (g_items.empty())
    {
        SetStatus(Tr(L"先选好要压缩的文件或文件夹"));
        return false;
    }

    g_addFmt = ClampFmt(g_cfg.format);
    g_addLevel = g_cfg.level;
    g_addOutDir = g_cfg.outDir;
    g_addOut = (g_cfg.outMode == 1 && !g_addOutDir.empty()) ? 1 : 0;
    g_addOk = false;
    g_addHover = HID_NONE;
    BuildAddZones();

    HINSTANCE hinst = GetModuleHandleW(nullptr);
    if (!g_addClassReady)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = AddProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipAddTo";
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        g_addClassReady = true;
    }

    DWORD style = WS_POPUP | WS_CAPTION;
    RECT wr{ 0, 0, S(ADD_W), S(ADD_H) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;

    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    g_addWnd = CreateWindowExW(0, L"XiaoChenZipAddTo", Tr(L"添加到压缩包"), style, x, y, w, h,
                               g_hwnd, nullptr, hinst, nullptr);
    if (!g_addWnd)
        return false;

    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(g_addWnd, 20, &darkTitle, sizeof(darkTitle));

    g_addPwEdit = CreateWindowExW(0, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | ES_PASSWORD | ES_AUTOHSCROLL,
                                  S(148), S(358), S(288), S(26),
                                  g_addWnd, (HMENU)61, hinst, nullptr);
    if (g_addPwEdit)
    {
        SendMessageW(g_addPwEdit, WM_SETFONT, (WPARAM)g_fLabel, TRUE);
        SendMessageW(g_addPwEdit, EM_SETPASSWORDCHAR, (WPARAM)L'●', 0);
        if (!g_password.empty())
            SetWindowTextW(g_addPwEdit, g_password.c_str());
        g_addEditOld = (WNDPROC)SetWindowLongPtrW(g_addPwEdit, GWLP_WNDPROC, (LONG_PTR)AddEditProc);
    }

    ShowWindow(g_addWnd, SW_SHOW);
    UpdateWindow(g_addWnd);
    if (g_addPwEdit) SetFocus(g_addPwEdit);

    EnableWindow(g_hwnd, FALSE);

    MSG msg;
    while (g_addWnd && GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    InvalidateRect(g_hwnd, nullptr, FALSE);
    return g_addOk;
}

// ---------------------------------------------------------------- 密码输入框

static HWND g_pwWnd = nullptr;
static HWND g_pwEdit = nullptr;
static bool g_pwOk = false;
static bool g_pwClassReady = false;
static WNDPROC g_pwEditOld = nullptr;
static wstring g_pwText;   // 点「确定」的瞬间就把输入框里的内容抄出来：
                           // 窗口一销毁，编辑框句柄就失效了，事后再 GetWindowTextW 只会拿到空串

static void PwAccept()
{
    wchar_t buf[512] = {};
    if (g_pwEdit) GetWindowTextW(g_pwEdit, buf, 512);
    g_pwText = buf;
    g_pwOk = true;
    if (g_pwWnd) DestroyWindow(g_pwWnd);
}

static LRESULT CALLBACK PwEditProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_KEYDOWN)
    {
        if (w == VK_RETURN) { PwAccept(); return 0; }
        if (w == VK_ESCAPE) { if (g_pwWnd) DestroyWindow(g_pwWnd); return 0; }
    }
    return CallWindowProcW(g_pwEditOld, h, m, w, l);
}

static RECT PwOkRect(HWND hwnd)
{
    RECT rc; GetClientRect(hwnd, &rc);
    return RECT{ rc.right - S(192), S(112), rc.right - S(102), S(148) };
}

static RECT PwCancelRect(HWND hwnd)
{
    RECT rc; GetClientRect(hwnd, &rc);
    return RECT{ rc.right - S(96), S(112), rc.right - S(24), S(148) };
}

static LRESULT CALLBACK PwProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(C_BG);
        FillRect(dc, &rc, bg);
        DeleteObject(bg);

        DrawTextIn(dc, Tr(L"这个压缩包有密码"), RECT{ S(24), S(14), rc.right - S(24), S(46) },
                   g_fSetTitle, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        DrawTextIn(dc, Tr(L"输入密码，回车或点「确定」"), RECT{ S(24), S(48), rc.right - S(24), S(66) },
                   g_fSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        RECT okr = PwOkRect(hwnd);
        FillRound(dc, okr, S(8), C_ACCENT);
        DrawTextIn(dc, Tr(L"确定"), okr, g_fBtn, RGB(255, 255, 255),
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT car = PwCancelRect(hwnd);
        FillRound(dc, car, S(8), C_PANEL);
        StrokeRound(dc, car, S(8), C_BORDER, 1);
        DrawTextIn(dc, Tr(L"取消"), car, g_fBtn, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL2);
        return (LRESULT)g_brPanel2;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        RECT okr = PwOkRect(hwnd), car = PwCancelRect(hwnd);
        if (PtInRect(&okr, pt)) { PwAccept(); }
        else if (PtInRect(&car, pt)) { DestroyWindow(hwnd); }
        return 0;
    }

    case WM_DESTROY:
        g_pwWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool AskPasswordDialog()
{
    if (g_pwWnd)
    {
        SetForegroundWindow(g_pwWnd);
        return false;
    }

    HINSTANCE hinst = GetModuleHandleW(nullptr);
    if (!g_pwClassReady)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = PwProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipPassword";
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        g_pwClassReady = true;
    }

    g_pwOk = false;
    g_pwText.clear();

    DWORD style = WS_POPUP | WS_CAPTION;
    RECT wr{ 0, 0, S(460), S(190) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;

    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    HWND wnd = CreateWindowExW(0, L"XiaoChenZipPassword", Tr(L"输入密码"), style, x, y, w, h,
                               g_hwnd, nullptr, hinst, nullptr);
    if (!wnd) return false;

    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(wnd, 20, &darkTitle, sizeof(darkTitle));
    g_pwWnd = wnd;

    RECT rc;
    GetClientRect(wnd, &rc);

    // 保险库里有这个包的密码就先填上，用户直接按回车就行
    wstring preset;
    if (g_pro.vaultAuto && !g_items.empty())
    {
        wstring p;
        if (VaultLookup(g_items.front(), p))
            preset = p;
    }

    g_pwEdit = CreateWindowExW(0, L"EDIT", preset.c_str(), WS_CHILD | WS_VISIBLE | ES_PASSWORD | ES_AUTOHSCROLL,
                               S(24), S(74), rc.right - S(48), S(30), wnd, (HMENU)1, hinst, nullptr);
    SendMessageW(g_pwEdit, WM_SETFONT, (WPARAM)g_fBtn, TRUE);
    g_pwEditOld = (WNDPROC)SetWindowLongPtrW(g_pwEdit, GWLP_WNDPROC, (LONG_PTR)PwEditProc);

    ShowWindow(wnd, SW_SHOW);
    UpdateWindow(wnd);
    SetFocus(g_pwEdit);

    EnableWindow(g_hwnd, FALSE);

    MSG msg;
    while (g_pwWnd && GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    bool ok = g_pwOk && !g_pwText.empty();
    if (ok) g_password = g_pwText;
    g_pwText.clear();
    g_pwEdit = nullptr;
    g_pwEditOld = nullptr;

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    return ok;
}

// ================================================================ 高级工具箱窗口
//
// 主界面右下角的「高级工具」按钮打开这里：左边一列能力，右边说明 + 参数 + 执行。

struct ProToolDef
{
    const wchar_t* name;
    const wchar_t* desc;
};

static const ProToolDef kProTools[] =
{
    { L"分卷压缩",   L"把一个包按指定大小切成 .001 / .002 …… 分开发送或分次上传网盘时用。带一份说明文件，记着原始 SHA-256。" },
    { L"分卷合并",   L"把 .001 起头的分卷按顺序拼回完整包，并用说明文件里的 SHA-256 核对是否严丝合缝。" },
    { L"SHA-256 清单", L"给文件或整个文件夹生成 .sha256 清单，作为「原件没被动过」的凭证，可以随文件一起发出去。" },
    { L"校验清单",   L"按 .sha256 清单逐项复核，哪个文件被改过、哪个缺了，一条条列清楚。" },
    { L"压缩包对比", L"两个包的目录逐项比对：谁多了、谁少了、哪个文件大小变了，一眼看清。" },
    { L"内容画像",   L"看清包里或文件夹里都是什么：类型占比、最占地方的十个文件、已压缩内容占多少。" },
    { L"智能推荐",   L"按内容构成算出最合适的格式与强度，一键写进默认设置，下次压缩直接按它来。" },
    { L"包内搜索",   L"不解压，按文件名找；zip 还会顺手翻一下包内小文本里的内容。" },
    { L"重复检测",   L"同一份东西存了好几遍？按内容哈希找出来，并算清白占了多少空间。" },
    { L"一键体检",   L"加密状态、目录完整性、逐字节校验、体积结构，一份报告全看完。" },
    { L"增量备份",   L"只压上次之后变化过的文件，按份数滚动清理旧备份，也能按天自动跑。" },
    { L"密码保险库", L"常用解压密码用当前 Windows 账户的密钥加密保存，打开加密包时自动填入。" },
    { L"链接下载",   L"粘一个 http / https 链接就能下：自动跟跳转、断点续传、实时速度和剩余时间。给的是一条网页时，会自己在页面里找真正的文件直链。需要登录的网盘分享页不代登录，也不绕会员。" },
    { L"账号与云同步", L"用 GitHub 账号登录，读出你的头像和资料，令牌只在本机加密保存。账号里能存东西：把设置和密码保险库备份成你账号下的私有 Gist，换一台电脑登录同一账号就能取回来。" },
};

static const int kProToolCount = (int)(sizeof(kProTools) / sizeof(kProTools[0]));

static const int PRO_W = 940;
static const int PRO_H = 700;

// 左边列表每一行的位置
static RECT ProRowRect(int i)
{
    int top = 106 + i * 38;
    return RECT{ S(44), S(top), S(296), S(top + 34) };
}

static RECT ProExecRect()   { return RECT{ S(PRO_W - 262), S(PRO_H - 92), S(PRO_W - 66), S(PRO_H - 52) }; }
static RECT ProCloseRect()  { return RECT{ S(PRO_W - 116), S(22), S(PRO_W - 40), S(50) }; }

// ---- 几个通用选择框（工具箱里用，不动主界面的选择状态）
static bool ProPickFile(const wchar_t* filter, const wchar_t* title, wstring& out)
{
    static vector<wchar_t> buf(64 * 1024, 0);
    ZeroMemory(buf.data(), buf.size() * sizeof(wchar_t));

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_proWnd ? g_proWnd : g_hwnd;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    ofn.lpstrTitle = title;
    if (!GetOpenFileNameW(&ofn))
        return false;

    out = buf.data();
    return !out.empty();
}

static bool ProPickFolder(const wchar_t* title, wstring& out)
{
    BROWSEINFOW bi{};
    bi.hwndOwner = g_proWnd ? g_proWnd : g_hwnd;
    bi.lpszTitle = title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (!idl) return false;

    wchar_t buf[MAX_PATH] = {};
    bool ok = SHGetPathFromIDListW(idl, buf) && buf[0] != 0;
    CoTaskMemFree(idl);
    if (ok) out = buf;
    return ok;
}

// ---- 通用单行文本输入框（模态，和密码框同一套做法）
static HWND    g_txWnd = nullptr;
static HWND    g_txEdit = nullptr;
static WNDPROC g_txEditOld = nullptr;
static bool    g_txOk = false;
static bool    g_txClassReady = false;
static wstring g_txHint;
static wstring g_txText;

static void TxAccept()
{
    if (!g_txEdit) return;
    wchar_t buf[1024] = {};
    GetWindowTextW(g_txEdit, buf, 1024);
    g_txText = buf;
    g_txOk = true;
    DestroyWindow(g_txWnd);
}

static RECT TxEditRect(HWND h)
{
    RECT rc;
    GetClientRect(h, &rc);
    return RECT{ S(24), S(76), rc.right - S(24), S(108) };
}

static RECT TxOkRect(HWND h)
{
    RECT rc;
    GetClientRect(h, &rc);
    return RECT{ rc.right - S(232), rc.bottom - S(52), rc.right - S(132), rc.bottom - S(20) };
}

static RECT TxCancelRect(HWND h)
{
    RECT rc;
    GetClientRect(h, &rc);
    return RECT{ rc.right - S(120), rc.bottom - S(52), rc.right - S(24), rc.bottom - S(20) };
}

static LRESULT CALLBACK TxEditProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_KEYDOWN && w == VK_RETURN)
    {
        TxAccept();
        return 0;
    }
    if (m == WM_KEYDOWN && w == VK_ESCAPE)
    {
        DestroyWindow(g_txWnd);
        return 0;
    }
    if (m == WM_CHAR && w == 1)   // Ctrl+A 全选
    {
        SendMessageW(h, EM_SETSEL, 0, -1);
        return 0;
    }
    return CallWindowProcW(g_txEditOld, h, m, w, l);
}

static LRESULT CALLBACK TxProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);

        HBRUSH bg = CreateSolidBrush(C_BG);
        FillRect(dc, &rc, bg);
        DeleteObject(bg);

        RECT rh{ S(24), S(24), rc.right - S(24), S(70) };
        DrawTextIn(dc, g_txHint, rh, g_fCardSub, C_TEXT,
                   DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);

        RECT eb = TxEditRect(hwnd);
        FillRound(dc, eb, S(6), C_PANEL2);
        StrokeRound(dc, eb, S(6), C_BORDER, 1);

        RECT okr = TxOkRect(hwnd);
        FillRound(dc, okr, S(8), C_ACCENT);
        DrawTextIn(dc, Tr(L"确定"), okr, g_fBtn, RGB(255, 255, 255),
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT car = TxCancelRect(hwnd);
        FillRound(dc, car, S(8), C_PANEL);
        StrokeRound(dc, car, S(8), C_BORDER, 1);
        DrawTextIn(dc, Tr(L"取消"), car, g_fBtn, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL2);
        return (LRESULT)g_brPanel2;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        RECT okr = TxOkRect(hwnd), car = TxCancelRect(hwnd);
        if (PtInRect(&okr, pt)) TxAccept();
        else if (PtInRect(&car, pt)) DestroyWindow(hwnd);
        return 0;
    }

    case WM_DESTROY:
        g_txWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool AskTextDialog(const wstring& title, const wstring& hint,
                          const wstring& initial, wstring& out)
{
    if (g_txWnd)
    {
        SetForegroundWindow(g_txWnd);
        return false;
    }

    HINSTANCE hinst = GetModuleHandleW(nullptr);
    if (!g_txClassReady)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = TxProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipText";
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        g_txClassReady = true;
    }

    g_txOk = false;
    g_txText.clear();
    g_txHint = hint;

    DWORD style = WS_POPUP | WS_CAPTION;
    RECT wr{ 0, 0, S(560), S(230) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;

    RECT pr{};
    if (g_proWnd) GetWindowRect(g_proWnd, &pr);
    else GetWindowRect(g_hwnd, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    HWND wnd = CreateWindowExW(0, L"XiaoChenZipText", title.c_str(), style, x, y, w, h,
                               g_proWnd ? g_proWnd : g_hwnd, nullptr, hinst, nullptr);
    if (!wnd) return false;

    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(wnd, 20, &darkTitle, sizeof(darkTitle));
    g_txWnd = wnd;

    RECT rc;
    GetClientRect(wnd, &rc);

    g_txEdit = CreateWindowExW(0, L"EDIT", initial.c_str(),
                               WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                               S(26), S(78), rc.right - S(52), S(28),
                               wnd, (HMENU)1, hinst, nullptr);
    SendMessageW(g_txEdit, WM_SETFONT, (WPARAM)g_fBtn, TRUE);
    g_txEditOld = (WNDPROC)SetWindowLongPtrW(g_txEdit, GWLP_WNDPROC, (LONG_PTR)TxEditProc);

    ShowWindow(wnd, SW_SHOW);
    UpdateWindow(wnd);
    SetFocus(g_txEdit);
    SendMessageW(g_txEdit, EM_SETSEL, 0, -1);

    HWND owner = g_proWnd ? g_proWnd : g_hwnd;
    EnableWindow(owner, FALSE);

    MSG msg;
    while (g_txWnd && GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    bool ok = g_txOk;
    out = g_txText;
    g_txText.clear();
    g_txEdit = nullptr;
    g_txEditOld = nullptr;

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return ok;
}

// ================================================================ 链接下载器
//
// 工具箱第 13 项。粘一个 http / https 链接就能下：自动跟跳转、断点续传、
// 进度与速度。给的是一条网页时，会去页面里找真正的文件直链。
// 只做公开可下载的东西：需要登录的网盘分享页不代登录，也不绕会员限制。

static const int DL_W = 960;
static const int DL_H = 560;

// g_dlWnd 已在前置声明处定义
static HWND g_dlUrlEdit = nullptr, g_dlDirEdit = nullptr, g_dlNameEdit = nullptr;
static std::thread g_dlThread;
static std::atomic<int>  g_dlPhase{ 0 };          // 0 空闲 1 下载中 2 完成 3 失败 4 已取消
static std::atomic<unsigned long long> g_dlDone{ 0 };
static std::atomic<unsigned long long> g_dlTotal{ 0 };
static std::atomic<bool> g_dlCancel{ false };
static std::mutex     g_dlMtx;
static std::wstring   g_dlMsg;
static std::wstring   g_dlOutPath;
static DWORD          g_dlLastTick = 0;
static unsigned long long g_dlLastBytes = 0;
static double         g_dlSpeed = 0;
static int            g_dlHover = -1;

#define DL_DONE_MSG (WM_APP + 41)
#define DL_TICK_ID  21

static void DlSetMsg(const std::wstring& m)
{
    std::lock_guard<std::mutex> lk(g_dlMtx);
    g_dlMsg = m;
}

static std::wstring DlGetMsg()
{
    std::lock_guard<std::mutex> lk(g_dlMtx);
    return g_dlMsg;
}

static std::string U8OfWide(const std::wstring& s)
{
    if (s.empty()) return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return std::string();
    std::string r((size_t)len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), r.data(), len, nullptr, nullptr);
    return r;
}

struct UrlBits
{
    bool tls = true;
    std::wstring host;
    std::wstring path;
    INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
};

static bool SplitUrl(const std::wstring& url, UrlBits& out)
{
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t scheme[32] = {}, host[512] = {}, path[4096] = {};
    uc.lpszScheme = scheme;     uc.dwSchemeLength = 31;
    uc.lpszHostName = host;     uc.dwHostNameLength = 511;
    uc.lpszUrlPath = path;      uc.dwUrlPathLength = 4095;

    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) return false;
    if (uc.nScheme != INTERNET_SCHEME_HTTPS && uc.nScheme != INTERNET_SCHEME_HTTP) return false;
    if (!host[0]) return false;

    out.tls = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    out.host = host;
    out.path = path[0] ? path : L"/";
    out.port = uc.nPort ? uc.nPort : (out.tls ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT);
    return true;
}

static std::wstring UrlRoot(const UrlBits& b)
{
    std::wstring r = b.tls ? L"https://" : L"http://";
    r += b.host;
    INTERNET_PORT def = b.tls ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
    if (b.port != def) r += L":" + std::to_wstring(b.port);
    return r;
}

// 相对链接 → 绝对链接
static std::wstring UrlAbs(const std::wstring& base, const std::wstring& rel)
{
    if (rel.empty()) return std::wstring();
    if (rel.compare(0, 7, L"http://") == 0 || rel.compare(0, 8, L"https://") == 0) return rel;
    if (rel.compare(0, 2, L"//") == 0)
    {
        UrlBits b;
        if (!SplitUrl(base, b)) return std::wstring();
        return (b.tls ? L"https:" : L"http:") + rel;
    }

    UrlBits b;
    if (!SplitUrl(base, b)) return std::wstring();
    if (rel[0] == L'/') return UrlRoot(b) + rel;

    std::wstring dir = b.path;
    size_t s = dir.find_last_of(L'/');
    dir = (s == std::wstring::npos) ? L"/" : dir.substr(0, s + 1);
    return UrlRoot(b) + dir + rel;
}

// 读一页文本（上限 4MB），用来嗅探直链
static bool HttpGetText(const std::wstring& url, std::string& body, std::wstring& err)
{
    UrlBits b;
    if (!SplitUrl(url, b)) { err = Tr(L"链接格式不对，要 http 或 https 开头"); return false; }

    HINTERNET ses = WinHttpOpen(L"XiaoChen-Zip", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { err = Tr(L"初始化网络失败"); return false; }
    WinHttpSetTimeouts(ses, 8000, 8000, 15000, 20000);

    HINTERNET con = WinHttpConnect(ses, b.host.c_str(), b.port, 0);
    if (!con) { WinHttpCloseHandle(ses); err = Tr(L"连不上这个网站"); return false; }

    HINTERNET req = WinHttpOpenRequest(con, L"GET", b.path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, b.tls ? WINHTTP_FLAG_SECURE : 0);
    if (!req)
    {
        WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
        err = Tr(L"建不起请求");
        return false;
    }
    DWORD pol = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &pol, sizeof(pol));
    WinHttpAddRequestHeaders(req, L"User-Agent: XiaoChen-Zip\r\nAccept: */*\r\n", (DWORD)-1,
                             WINHTTP_ADDREQ_FLAG_ADD);

    bool ok = false;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
        && WinHttpReceiveResponse(req, nullptr))
    {
        DWORD code = 0, n = sizeof(code);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &n, WINHTTP_NO_HEADER_INDEX);
        if (code == 200)
        {
            ok = true;
            for (;;)
            {
                DWORD got = 0;
                if (!WinHttpQueryDataAvailable(req, &got) || got == 0) break;
                std::string buf(got, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(req, &buf[0], got, &read) || read == 0) break;
                body.append(buf.data(), read);
                if (body.size() > 4u * 1024 * 1024) break;
            }
        }
        else
        {
            err = FmtS(Tr(L"网站返回 %s"), { std::to_wstring(code) });
        }
    }
    else
    {
        err = Tr(L"网络没通，或者这个地址打不开");
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

// 从网页里挑一个像文件的链接
static std::wstring SniffLink(const std::string& html, const std::wstring& pageUrl)
{
    static const char* kExts[] = {
        ".zip", ".rar", ".7z", ".exe", ".msi", ".iso", ".apk",
        ".mp4", ".mkv", ".avi", ".mov", ".flv", ".mp3", ".flac", ".wav",
        ".pdf", ".doc", ".docx", ".xls", ".xlsx", ".ppt", ".pptx",
        ".tar", ".gz", ".bz2", ".xz", ".txt"
    };

    std::wstring best;
    size_t pos = 0;
    for (;;)
    {
        size_t href = html.find("href=", pos);
        size_t src = html.find("src=", pos);
        size_t at;
        if (href == std::string::npos) at = src;
        else if (src == std::string::npos) at = href;
        else at = (href < src) ? href : src;
        if (at == std::string::npos) break;

        size_t p = at + 5;
        while (p < html.size() && (html[p] == ' ' || html[p] == '"' || html[p] == '\'')) ++p;
        size_t q = p;
        while (q < html.size() && html[q] != '"' && html[q] != '\'' && html[q] != '>'
               && !isspace((unsigned char)html[q])) ++q;
        pos = (q > at + 5) ? q : at + 5;
        if (q <= p) continue;

        std::string raw = html.substr(p, q - p);
        std::string lower = raw;
        for (auto& c : lower) c = (char)tolower((unsigned char)c);

        bool hit = false;
        for (const char* e : kExts)
        {
            size_t L = strlen(e);
            if (lower.size() > L && lower.compare(lower.size() - L, L, e) == 0) { hit = true; break; }
        }
        if (!hit) continue;

        std::wstring w = WideOfUtf8(raw);
        w = UrlAbs(pageUrl, w);
        if (w.empty()) continue;
        if (best.empty()) best = w;
    }
    return best;
}

// 带进度的下载（断点续传：先写 .part，好了再改名）
static bool HttpFetchFile(const std::wstring& url, const fs::path& out, std::wstring& ctype,
                          std::wstring& err)
{
    UrlBits b;
    if (!SplitUrl(url, b)) { err = Tr(L"链接格式不对"); return false; }

    HINTERNET ses = WinHttpOpen(L"XiaoChen-Zip", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { err = Tr(L"初始化网络失败"); return false; }
    WinHttpSetTimeouts(ses, 10000, 10000, 30000, 60000);

    HINTERNET con = WinHttpConnect(ses, b.host.c_str(), b.port, 0);
    if (!con) { WinHttpCloseHandle(ses); err = Tr(L"连不上下载服务器"); return false; }

    HINTERNET req = WinHttpOpenRequest(con, L"GET", b.path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, b.tls ? WINHTTP_FLAG_SECURE : 0);
    if (!req)
    {
        WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
        err = Tr(L"建不起下载请求");
        return false;
    }
    DWORD pol = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &pol, sizeof(pol));
    WinHttpAddRequestHeaders(req, L"User-Agent: XiaoChen-Zip\r\nAccept: */*\r\n", (DWORD)-1,
                             WINHTTP_ADDREQ_FLAG_ADD);

    fs::path part = out;
    part += L".part";

    std::error_code ec;
    unsigned long long have = 0;
    if (fs::exists(part, ec)) have = (unsigned long long)fs::file_size(part, ec);

    if (have > 0)
    {
        std::wstring range = L"Range: bytes=" + std::to_wstring(have) + L"-\r\n";
        WinHttpAddRequestHeaders(req, range.c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
    }

    bool ok = false;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
        && WinHttpReceiveResponse(req, nullptr))
    {
        DWORD code = 0, n = sizeof(code);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &n, WINHTTP_NO_HEADER_INDEX);

        wchar_t ct[256] = {};
        DWORD ctLen = sizeof(ct);
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_TYPE, WINHTTP_HEADER_NAME_BY_INDEX,
                                ct, &ctLen, WINHTTP_NO_HEADER_INDEX))
            ctype = ct;

        if (code == 200 || code == 206)
        {
            unsigned long long resume = (code == 206) ? have : 0;

            wchar_t lenBuf[64] = {};
            DWORD lenSize = sizeof(lenBuf);
            unsigned long long bodyLen = 0;
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                                    lenBuf, &lenSize, WINHTTP_NO_HEADER_INDEX))
                bodyLen = _wcstoui64(lenBuf, nullptr, 10);
            g_dlTotal = resume ? resume + bodyLen : bodyLen;

            std::ofstream f(part, std::ios::binary | (resume ? std::ios::app : std::ios::trunc));
            if (!f)
            {
                err = Tr(L"写不了这个位置，换个保存目录试试");
            }
            else
            {
                g_dlDone = resume;
                ok = true;
                for (;;)
                {
                    if (g_dlCancel) { ok = false; err = Tr(L"已取消"); break; }
                    DWORD got = 0;
                    if (!WinHttpQueryDataAvailable(req, &got) || got == 0) break;
                    std::string buf(got, '\0');
                    DWORD read = 0;
                    if (!WinHttpReadData(req, &buf[0], got, &read) || read == 0) break;
                    f.write(buf.data(), read);
                    g_dlDone += read;
                }
                f.close();

                if (ok)
                {
                    unsigned long long total = g_dlTotal;
                    if (total && g_dlDone < total)
                    {
                        ok = false;
                        err = FmtS(Tr(L"只下到 %s / %s，连接断了。再点一次「开始下载」会接着下"),
                                   { SizeText(g_dlDone.load()), SizeText(total) });
                    }
                }
            }
        }
        else if (code == 416)
        {
            err = Tr(L"这个文件已经下完了");
        }
        else
        {
            err = FmtS(Tr(L"服务器返回 %s，不给下"), { std::to_wstring(code) });
        }
    }
    else
    {
        err = Tr(L"网络断开了");
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);

    if (ok)
    {
        fs::remove(out, ec);
        fs::rename(part, out, ec);
        if (ec)
        {
            ok = false;
            err = Tr(L"下好了但改名失败，去看看那个 .part 文件");
        }
    }
    return ok;
}

static std::wstring DlNameFromUrl(const std::wstring& url)
{
    UrlBits b;
    if (!SplitUrl(url, b)) return L"download.bin";
    std::wstring p = b.path;
    size_t s = p.find_last_of(L'/');
    std::wstring name = (s == std::wstring::npos) ? p : p.substr(s + 1);
    if (name.empty()) return L"download.bin";
    if (name.find(L'?') != std::wstring::npos) name = name.substr(0, name.find(L'?'));
    for (auto& c : name)
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' || c == L'"'
            || c == L'<' || c == L'>' || c == L'|')
            c = L'_';
    return name.empty() ? L"download.bin" : name;
}

static std::wstring DlDefaultDir()
{
    PWSTR p = nullptr;
    std::wstring d;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &p)) && p) d = p;
    if (p) CoTaskMemFree(p);
    if (d.empty()) d = L".";
    return d;
}

static void DlWorker(std::wstring url, std::wstring dir, std::wstring name)
{
    g_dlPhase = 1;
    g_dlDone = 0;
    g_dlTotal = 0;
    DlSetMsg(Tr(L"正在连着服务器……"));

    std::error_code ec;
    fs::create_directories(fs::path(dir), ec);

    if (name.empty()) name = DlNameFromUrl(url);
    fs::path out = fs::path(dir) / name;

    std::wstring err, ctype;
    bool ok = HttpFetchFile(url, out, ctype, err);

    // 拿到的是一张网页 → 去页面里找真正的文件
    if (ok && (ctype.find(L"html") != std::wstring::npos))
    {
        fs::remove(out, ec);
        DlSetMsg(Tr(L"这个链接是一张网页，正在里面找文件地址……"));

        std::string body;
        std::wstring herr;
        if (HttpGetText(url, body, herr))
        {
            std::wstring direct = SniffLink(body, url);
            if (!direct.empty())
            {
                std::wstring n2 = DlNameFromUrl(direct);
                if (!n2.empty() && n2 != L"download.bin") name = n2;
                out = fs::path(dir) / name;
                DlSetMsg(Tr(L"找到文件地址，开始下：") + name);
                ok = HttpFetchFile(direct, out, ctype, err);
            }
            else
            {
                ok = false;
                err = Tr(L"页面里没找到能直接下的文件。要登录才能下的网盘分享页，本工具不代登录，也不绕会员。");
            }
        }
        else
        {
            ok = false;
            err = herr;
        }
    }

    if (g_dlCancel)
    {
        g_dlPhase = 4;
        DlSetMsg(Tr(L"已取消。已经下到的部分留在 .part 里，下次接着来。"));
    }
    else if (ok)
    {
        g_dlPhase = 2;
        std::lock_guard<std::mutex> lk(g_dlMtx);
        g_dlOutPath = out.wstring();
        g_dlMsg = FmtS(Tr(L"下完了：%s（%s）"), { name, SizeText(g_dlDone.load()) });
    }
    else
    {
        g_dlPhase = 3;
        DlSetMsg(err);
    }

    if (g_dlWnd) PostMessageW(g_dlWnd, DL_DONE_MSG, 0, 0);
}

// ---- 下载器窗口
static const int DL_HOT_PASTE = 1, DL_HOT_BROWSE = 2, DL_HOT_START = 3;
static const int DL_HOT_STOP = 4, DL_HOT_OPEN = 5, DL_HOT_CLOSE = 6;

// 命中判定：形参按值传，才能取到地址做 PtInRect
static bool HitRect(RECT r, POINT p) { return PtInRect(&r, p) != 0; }

static RECT DlRectPaste()  { return RECT{ S(724), S(124), S(840), S(156) }; }
static RECT DlRectBrowse() { return RECT{ S(724), S(192), S(840), S(224) }; }
static RECT DlRectStart()  { return RECT{ S(44), S(462), S(180), S(504) }; }
static RECT DlRectStop()   { return RECT{ S(190), S(462), S(320), S(504) }; }
static RECT DlRectOpen()   { return RECT{ S(330), S(462), S(470), S(504) }; }
static RECT DlRectClose()  { return RECT{ S(DL_W - 104), S(22), S(DL_W - 44), S(52) }; }

static void DlLayoutEdits(HWND hwnd)
{
    if (g_dlUrlEdit)  MoveWindow(g_dlUrlEdit,  S(44), S(124), S(DL_W - 44 - 220), S(32), TRUE);
    if (g_dlDirEdit)  MoveWindow(g_dlDirEdit,  S(44), S(192), S(DL_W - 44 - 220), S(32), TRUE);
    if (g_dlNameEdit) MoveWindow(g_dlNameEdit, S(44), S(260), S(DL_W - 44 - 220), S(32), TRUE);
}

static void PaintDl(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);

    RECT rc;
    GetClientRect(hwnd, &rc);
    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    DrawTextIn(dc, Tr(L"链接下载"), RECT{ S(44), S(22), S(DL_W - 160), S(56) },
               g_fTitle, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"粘链接就下 · 支持断点续传 · 网页里会自动找直链"),
               RECT{ S(44), S(58), S(DL_W - 160), S(82) },
               g_fSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT rclose = DlRectClose();
    DrawTextIn(dc, Tr(L"关闭"), rclose, g_fBtn,
               g_dlHover == DL_HOT_CLOSE ? C_ACCENT : C_SUB, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    DrawTextIn(dc, Tr(L"链接"), RECT{ S(44), S(98), S(200), S(120) }, g_fSub, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"保存到"), RECT{ S(44), S(166), S(200), S(188) }, g_fSub, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"文件名"), RECT{ S(44), S(234), S(200), S(256) }, g_fSub, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"留空就按链接自己取"), RECT{ S(724), S(262), S(920), S(290) },
               g_fStatus, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    struct SmallBtn { RECT r; int id; const wchar_t* t; };
    SmallBtn sbs[] = {
        { DlRectPaste(),  DL_HOT_PASTE,  L"从剪贴板" },
        { DlRectBrowse(), DL_HOT_BROWSE, L"选目录" },
    };
    for (auto& h : sbs)
    {
        FillRound(dc, h.r, S(8), g_dlHover == h.id ? C_HOVER : C_PANEL2);
        StrokeRound(dc, h.r, S(8), C_BORDER, 1);
        DrawTextIn(dc, Tr(h.t), h.r, g_fBtn, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }

    // 进度
    RECT bar{ S(44), S(310), S(DL_W - 44), S(340) };
    FillRound(dc, bar, S(10), C_PROGBG);
    unsigned long long done = g_dlDone, total = g_dlTotal;
    if (total > 0)
    {
        double frac = (double)done / (double)total;
        if (frac > 1.0) frac = 1.0;
        int w = (int)((bar.right - bar.left) * frac);
        if (w > S(6))
        {
            RECT fill{ bar.left, bar.top, bar.left + w, bar.bottom };
            FillRound(dc, fill, S(10), C_ACCENT);
        }
    }

    std::wstring st;
    int phase = g_dlPhase;
    if (phase == 1)
    {
        std::wstring totalTxt = total ? SizeText(total) : wstring(Tr(L"未知"));
        std::wstring line = FmtS(Tr(L"已下 %s / %s"), { SizeText(done), totalTxt });
        if (g_dlSpeed > 0)
            line += FmtS(Tr(L"   %s/s"), { SizeText((unsigned long long)g_dlSpeed) });
        if (total > done && g_dlSpeed > 0)
        {
            double left = (double)(total - done) / g_dlSpeed;
            if (left < 3600)
                line += FmtS(Tr(L"   还剩 %s 秒"), { std::to_wstring((int)left) });
        }
        st = line;
    }

    RECT rstate{ S(44), S(352), S(DL_W - 44), S(444) };
    DrawTextIn(dc, DlGetMsg(), rstate, g_fStatus, C_SUB, DT_LEFT | DT_WORDBREAK | DT_TOP);
    if (!st.empty())
        DrawTextIn(dc, st, RECT{ S(44), S(430), S(DL_W - 44), S(454) }, g_fStatus, C_TEXT,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    // 按钮
    RECT start = DlRectStart(), stop = DlRectStop(), open = DlRectOpen();
    bool busy = (phase == 1);
    FillRound(dc, start, S(9), busy ? C_DISABLED : (g_dlHover == DL_HOT_START ? C_ACCENT_HI : C_ACCENT));
    DrawTextIn(dc, busy ? Tr(L"下载中") : Tr(L"开始下载"), start, g_fBtn, RGB(255, 255, 255),
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    FillRound(dc, stop, S(9), g_dlHover == DL_HOT_STOP ? C_HOVER : C_PANEL2);
    StrokeRound(dc, stop, S(9), C_BORDER, 1);
    DrawTextIn(dc, Tr(L"取消"), stop, g_fBtn, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    FillRound(dc, open, S(9), g_dlHover == DL_HOT_OPEN ? C_HOVER : C_PANEL2);
    StrokeRound(dc, open, S(9), C_BORDER, 1);
    DrawTextIn(dc, Tr(L"打开所在文件夹"), open, g_fBtn, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    DrawTextIn(dc, Tr(L"只下公开可访问的东西。要登录才能看的网盘分享页，请先在浏览器里登录、拿到直链再粘进来。"),
               RECT{ S(44), S(514), S(DL_W - 44), S(544) }, g_fStatus, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    EndPaint(hwnd, &ps);
}

static void DlReadEdits(std::wstring& url, std::wstring& dir, std::wstring& name)
{
    wchar_t buf[4096];
    if (g_dlUrlEdit)  { GetWindowTextW(g_dlUrlEdit, buf, 4096); url = buf; }
    if (g_dlDirEdit)  { GetWindowTextW(g_dlDirEdit, buf, 4096); dir = buf; }
    if (g_dlNameEdit) { GetWindowTextW(g_dlNameEdit, buf, 4096); name = buf; }
}

static void DlStart(HWND hwnd)
{
    if (g_dlPhase == 1) return;

    std::wstring url, dir, name;
    DlReadEdits(url, dir, name);
    while (!url.empty() && (url.front() == L' ' || url.front() == L'\r' || url.front() == L'\n'))
        url.erase(url.begin());
    if (url.empty())
    {
        DlSetMsg(Tr(L"先粘一条链接进来。"));
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (dir.empty())
    {
        dir = DlDefaultDir();
        SetWindowTextW(g_dlDirEdit, dir.c_str());
    }

    if (g_dlThread.joinable()) g_dlThread.join();
    g_dlCancel = false;
    g_dlPhase = 1;
    g_dlSpeed = 0;
    g_dlLastTick = GetTickCount();
    g_dlLastBytes = 0;
    SetTimer(hwnd, DL_TICK_ID, 300, nullptr);
    DlSetMsg(Tr(L"准备开始……"));

    g_dlThread = std::thread(DlWorker, url, dir, name);
    InvalidateRect(hwnd, nullptr, FALSE);
}

static LRESULT CALLBACK DlProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        HINSTANCE hinst = GetModuleHandleW(nullptr);
        g_dlUrlEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                      S(44), S(124), S(DL_W - 264), S(32), hwnd, (HMENU)101, hinst, nullptr);
        g_dlDirEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                      S(44), S(192), S(DL_W - 264), S(32), hwnd, (HMENU)102, hinst, nullptr);
        g_dlNameEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                       S(44), S(260), S(DL_W - 264), S(32), hwnd, (HMENU)103, hinst, nullptr);
        for (HWND e : { g_dlUrlEdit, g_dlDirEdit, g_dlNameEdit })
            SendMessageW(e, WM_SETFONT, (WPARAM)g_fBtn, TRUE);
        SetWindowTextW(g_dlDirEdit, DlDefaultDir().c_str());

        DlSetMsg(Tr(L"粘一条链接，选个目录，点「开始下载」。中途关窗口也没事，会接着下。"));
        return 0;
    }

    case WM_PAINT:
        PaintDl(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL2);
        return (LRESULT)g_brPanel2;

    case WM_SETFOCUS:
        if (g_dlUrlEdit) SetFocus(g_dlUrlEdit);
        return 0;

    case WM_TIMER:
        if (wp == DL_TICK_ID)
        {
            unsigned long long d = g_dlDone;
            DWORD now = GetTickCount();
            DWORD dt = now - g_dlLastTick;
            if (dt >= 400)
            {
                double sp = (double)(d - g_dlLastBytes) * 1000.0 / (double)dt;
                g_dlSpeed = (sp > 0) ? sp : 0;
                g_dlLastTick = now;
                g_dlLastBytes = d;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case DL_DONE_MSG:
        KillTimer(hwnd, DL_TICK_ID);
        g_dlSpeed = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = -1;
        RECT rs[6] = { DlRectPaste(), DlRectBrowse(), DlRectStart(), DlRectStop(), DlRectOpen(), DlRectClose() };
        for (int i = 0; i < 6; ++i)
            if (PtInRect(&rs[i], pt)) { hit = i + 1; break; }
        if (hit != g_dlHover)
        {
            g_dlHover = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, hit != -1 ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_MOUSELEAVE:
        g_dlHover = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (HitRect(DlRectClose(), pt)) { DestroyWindow(hwnd); return 0; }

        if (HitRect(DlRectPaste(), pt))
        {
            if (OpenClipboard(hwnd))
            {
                HANDLE h = GetClipboardData(CF_UNICODETEXT);
                if (h)
                {
                    const wchar_t* p = (const wchar_t*)GlobalLock(h);
                    if (p) { SetWindowTextW(g_dlUrlEdit, p); GlobalUnlock(h); }
                }
                CloseClipboard();
            }
            return 0;
        }

        if (HitRect(DlRectBrowse(), pt))
        {
            std::wstring dir;
            if (ProPickFolder(Tr(L"下载的文件放到哪个文件夹"), dir))
                SetWindowTextW(g_dlDirEdit, dir.c_str());
            return 0;
        }

        if (HitRect(DlRectStart(), pt)) { DlStart(hwnd); return 0; }

        if (HitRect(DlRectStop(), pt))
        {
            if (g_dlPhase == 1)
            {
                g_dlCancel = true;
                DlSetMsg(Tr(L"正在停……"));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        if (HitRect(DlRectOpen(), pt))
        {
            std::wstring url, saveDir, name;
            DlReadEdits(url, saveDir, name);
            std::wstring target = g_dlOutPath.empty() ? saveDir : g_dlOutPath;
            if (target.empty()) return 0;
            std::wstring arg = L"/select,\"" + target + L"\"";
            ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
            return 0;
        }
        return 0;
    }

    case WM_DESTROY:
        g_dlCancel = true;
        KillTimer(hwnd, DL_TICK_ID);
        if (g_dlThread.joinable()) g_dlThread.detach();
        g_dlWnd = nullptr;
        g_dlUrlEdit = g_dlDirEdit = g_dlNameEdit = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ShowDownloader()
{
    if (g_dlWnd)
    {
        SetForegroundWindow(g_dlWnd);
        return;
    }

    HINSTANCE hinst = GetModuleHandleW(nullptr);
    static bool ready = false;
    if (!ready)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DlProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipDownloader";
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        ready = true;
    }

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT wr{ 0, 0, S(DL_W), S(DL_H) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left, h = wr.bottom - wr.top;

    RECT pr{};
    if (g_proWnd) GetWindowRect(g_proWnd, &pr);
    else GetWindowRect(g_hwnd, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    HWND wnd = CreateWindowExW(0, L"XiaoChenZipDownloader", Tr(L"链接下载"), style,
                               x, y, w, h, g_proWnd ? g_proWnd : g_hwnd, nullptr, hinst, nullptr);
    if (!wnd) return;

    BOOL dark = TRUE;
    DwmSetWindowAttribute(wnd, 20, &dark, sizeof(dark));
    g_dlWnd = wnd;
    ShowWindow(wnd, SW_SHOW);
    UpdateWindow(wnd);
}

// ================================================================ 账号与云同步
//
// 工具箱第 14 项。用 GitHub 账号登录（个人访问令牌，只在本机用 DPAPI 加密保存），
// 读出头像和资料；「存东西」落在你账号下的私有 Gist 里：设置 + 保险库，换机器能取回。

static const int ACC_W = 960;
static const int ACC_H = 560;

// g_accWnd 已在前置声明处定义
static HWND g_accTokenEdit = nullptr;
static bool g_accLogged = false;
static bool g_accBusy = false;
static std::atomic<bool> g_accCancel{ false };
static std::thread g_accThread;
static std::mutex g_accMtx;
static std::wstring g_accStatus;
static std::wstring g_accLogin, g_accName, g_accBio, g_accGistId;
static long long g_accRepos = 0, g_accFans = 0;
static std::wstring g_accAvatarPath;
static bool g_accAvatarOk = false;
static int  g_accHover = -1;

#define ACC_DONE_MSG (WM_APP + 42)

static void AccSetStatus(const std::wstring& s)
{
    std::lock_guard<std::mutex> lk(g_accMtx);
    g_accStatus = s;
    if (g_accWnd) InvalidateRect(g_accWnd, nullptr, FALSE);
}

static std::wstring AccGetStatus()
{
    std::lock_guard<std::mutex> lk(g_accMtx);
    return g_accStatus;
}

static std::wstring AccDir()
{
    std::wstring f = SettingsFile();
    size_t s = f.find_last_of(L'\\');
    return (s == std::wstring::npos) ? L"." : f.substr(0, s);
}

static std::wstring AccFileTxt() { return AccDir() + L"\\account.txt"; }
static std::wstring AccFileKey() { return AccDir() + L"\\account.key"; }

// ---- JSON 里抓字段（够用就行的轻量实现）
static std::wstring JsonStr(const std::string& j, const char* key)
{
    std::string pat = std::string("\"") + key + "\":";
    size_t p = j.find(pat);
    if (p == std::string::npos) return std::wstring();
    p += pat.size();
    while (p < j.size() && (j[p] == ' ' || j[p] == '\n' || j[p] == '\r' || j[p] == '\t')) ++p;
    if (p >= j.size()) return std::wstring();
    if (j[p] == 'n') return std::wstring();      // null
    if (j[p] != '"') return std::wstring();

    ++p;
    std::string s;
    while (p < j.size())
    {
        char c = j[p];
        if (c == '\\' && p + 1 < j.size())
        {
            char n = j[p + 1];
            if (n == 'n') s += '\n';
            else if (n == 't') s += '\t';
            else if (n == 'r') s += '\r';
            else if (n == 'u' && p + 5 < j.size())
            {
                unsigned v = 0;
                for (int k = 2; k <= 5; ++k)
                {
                    char h = j[p + k];
                    v <<= 4;
                    if (h >= '0' && h <= '9') v |= (h - '0');
                    else if (h >= 'a' && h <= 'f') v |= (h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') v |= (h - 'A' + 10);
                }
                wchar_t wc = (wchar_t)v;
                std::wstring tmp(1, wc);
                s += U8OfWide(tmp);
                p += 6;
                continue;
            }
            else s += n;
            p += 2;
            continue;
        }
        if (c == '"') break;
        s += c;
        ++p;
    }
    return WideOfUtf8(s);
}

static long long JsonNum(const std::string& j, const char* key)
{
    std::string pat = std::string("\"") + key + "\":";
    size_t p = j.find(pat);
    if (p == std::string::npos) return 0;
    p += pat.size();
    while (p < j.size() && (j[p] == ' ' || j[p] == '\n' || j[p] == '\r' || j[p] == '\t')) ++p;
    long long v = 0;
    bool neg = false;
    if (p < j.size() && j[p] == '-') { neg = true; ++p; }
    while (p < j.size() && j[p] >= '0' && j[p] <= '9')
    {
        v = v * 10 + (j[p] - '0');
        ++p;
    }
    return neg ? -v : v;
}

static std::string JsonEsc(const std::string& s)
{
    std::string o;
    for (char c : s)
    {
        switch (c)
        {
        case '"':  o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n";  break;
        case '\r': o += "\\r";  break;
        case '\t': o += "\\t";  break;
        default:
            if ((unsigned char)c < 0x20) o += ' ';
            else o += c;
        }
    }
    return o;
}

// ---- 调 api.github.com
static bool GhApi(const wchar_t* method, const std::wstring& path, const std::string& body,
                  const std::wstring& token, int& code, std::string& resp, std::wstring& err)
{
    code = 0;
    resp.clear();

    std::wstring ua = FmtS(L"XiaoChen-Zip/%s", { std::wstring(kAppVer) });
    HINTERNET ses = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { err = Tr(L"初始化网络失败"); return false; }
    WinHttpSetTimeouts(ses, 10000, 10000, 20000, 30000);

    HINTERNET con = WinHttpConnect(ses, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!con) { WinHttpCloseHandle(ses); err = Tr(L"连不上 GitHub（网络问题或代理）"); return false; }

    HINTERNET req = WinHttpOpenRequest(con, method, path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req)
    {
        WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
        err = Tr(L"建不起请求");
        return false;
    }

    std::wstring hdr = L"User-Agent: XiaoChen-Zip\r\nAccept: application/vnd.github+json\r\n";
    if (!token.empty()) hdr += L"Authorization: token " + token + L"\r\n";
    if (!body.empty()) hdr += L"Content-Type: application/json\r\n";
    WinHttpAddRequestHeaders(req, hdr.c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);

    bool ok = false;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(),
                           (DWORD)body.size(), (DWORD)body.size(), 0)
        && WinHttpReceiveResponse(req, nullptr))
    {
        DWORD n = sizeof(code);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &n, WINHTTP_NO_HEADER_INDEX);
        for (;;)
        {
            DWORD got = 0;
            if (!WinHttpQueryDataAvailable(req, &got) || got == 0) break;
            std::string buf(got, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(req, &buf[0], got, &read) || read == 0) break;
            resp.append(buf.data(), read);
            if (resp.size() > 8u * 1024 * 1024) break;
        }
        ok = true;
    }
    else
    {
        err = Tr(L"请求没发出去，检查网络");
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

// ---- 账号文件
static void AccSaveMeta()
{
    std::wstring t = L"login=" + g_accLogin + L"\nname=" + g_accName + L"\ngist=" + g_accGistId + L"\n";
    std::ofstream f(AccFileTxt(), std::ios::binary | std::ios::trunc);
    std::string u8 = U8OfWide(t);
    f.write(u8.data(), u8.size());
}

static void AccLoadMeta()
{
    std::ifstream f(AccFileTxt(), std::ios::binary);
    if (!f) return;
    std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto pick = [&](const char* k) -> std::wstring {
        std::string pat = std::string(k) + "=";
        size_t p = all.find(pat);
        if (p == std::string::npos) return std::wstring();
        p += pat.size();
        size_t e = all.find('\n', p);
        return WideOfUtf8(all.substr(p, (e == std::string::npos ? all.size() : e) - p));
    };
    g_accLogin = pick("login");
    g_accName = pick("name");
    g_accGistId = pick("gist");
    g_accLogged = !g_accLogin.empty();
}

static std::wstring AccLoadToken()
{
    std::ifstream f(AccFileKey(), std::ios::binary);
    if (!f) return std::wstring();
    std::string blob((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::string plain;
    if (!UnprotectBlob(blob, plain)) return std::wstring();
    return WideOfUtf8(plain);
}

static bool AccStoreToken(const std::wstring& token)
{
    std::string enc;
    if (!ProtectBlob(U8OfWide(token), enc)) return false;
    std::ofstream f(AccFileKey(), std::ios::binary | std::ios::trunc);
    f.write(enc.data(), enc.size());
    return true;
}

// ---- 登录 / 备份 / 恢复（都在后台线程）
static void AccDoLogin(std::wstring token)
{
    int code = 0;
    std::string resp;
    std::wstring err;

    if (token.empty())
    {
        AccSetStatus(Tr(L"先粘一个令牌。"));
        if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
        return;
    }

    AccSetStatus(Tr(L"正在核对令牌……"));
    if (!GhApi(L"GET", L"/user", "", token, code, resp, err))
    {
        AccSetStatus(err);
        if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
        return;
    }
    if (code != 200)
    {
        AccSetStatus(FmtS(Tr(L"令牌不对（GitHub 返回 %s）。请确认复制完整、没过期"),
                          { std::to_wstring(code) }));
        if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
        return;
    }

    std::wstring login = JsonStr(resp, "login");
    std::wstring name = JsonStr(resp, "name");
    std::wstring avatar = JsonStr(resp, "avatar_url");
    std::wstring bio = JsonStr(resp, "bio");
    long long repos = JsonNum(resp, "public_repos");
    long long fans = JsonNum(resp, "followers");

    AccSetStatus(Tr(L"资料拿到了，正在取头像……"));
    std::wstring avFile = AccDir() + L"\\avatar.png";
    std::wstring ctype, derr;
    bool avOk = false;
    if (!avatar.empty())
    {
        avOk = HttpFetchFile(avatar, fs::path(avFile), ctype, derr);
        if (avOk && !fs::exists(avFile))
            avOk = false;
    }

    g_accLogin = login;
    g_accName = name.empty() ? login : name;
    g_accBio = bio;
    g_accRepos = repos;
    g_accFans = fans;
    g_accAvatarPath = avFile;
    g_accAvatarOk = avOk;
    g_accLogged = !login.empty();

    AccStoreToken(token);
    AccSaveMeta();

    AccSetStatus(FmtS(Tr(L"登录成功：@%s。点「备份到云端」把设置和保险库存到你账号里"),
                      { g_accLogin }));
    if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
}

static bool ReadAllBytes(const std::wstring& file, std::string& out)
{
    std::ifstream f(file, std::ios::binary);
    if (!f) return false;
    out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return true;
}

static void AccDoBackup(std::wstring token)
{
    if (token.empty()) { AccSetStatus(Tr(L"先登录。")); if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0); return; }

    AccSetStatus(Tr(L"正在打包本机配置……"));
    std::string settings, pro, vault;
    ReadAllBytes(SettingsFile(), settings);
    ReadAllBytes(AccDir() + L"\\pro.ini", pro);
    ReadAllBytes(AccDir() + L"\\vault.dat", vault);

    std::string payload = "# XiaoChen Zip backup v1\n";
    payload += "settings=" + B64Enc(settings) + "\n";
    payload += "pro=" + B64Enc(pro) + "\n";
    payload += "vault=" + B64Enc(vault) + "\n";

    std::string body = "{\"description\":\"XiaoChen Zip backup\",\"public\":false,\"files\":{\"xiaochenzip-backup.txt\":{\"content\":\""
                     + JsonEsc(payload) + "\"}}}";

    int code = 0;
    std::string resp;
    std::wstring err;
    bool ok;
    if (g_accGistId.empty())
    {
        AccSetStatus(Tr(L"正在云端新建备份……"));
        ok = GhApi(L"POST", L"/gists", body, token, code, resp, err);
        if (ok && (code == 200 || code == 201))
        {
            std::wstring id = JsonStr(resp, "id");
            if (!id.empty()) { g_accGistId = id; AccSaveMeta(); }
        }
    }
    else
    {
        AccSetStatus(Tr(L"正在更新云端备份……"));
        ok = GhApi(L"PATCH", L"/gists/" + g_accGistId, body, token, code, resp, err);
    }

    if (!ok)
        AccSetStatus(err);
    else if (code == 200 || code == 201)
        AccSetStatus(FmtS(Tr(L"已存到你的私有 Gist（%s）。换电脑登录同一账号，点「从云端恢复」就能取回"),
                          { g_accGistId.empty() ? Tr(L"刚建好") : g_accGistId }));
    else if (code == 403 || code == 404)
        AccSetStatus(FmtS(Tr(L"这个令牌没有 gist 权限（GitHub 返回 %s）。重新生成时勾上 gist 再试"),
                          { std::to_wstring(code) }));
    else
        AccSetStatus(FmtS(Tr(L"备份失败，GitHub 返回 %s"), { std::to_wstring(code) }));

    if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
}

static void AccDoRestore(std::wstring token)
{
    if (token.empty() || g_accGistId.empty())
    {
        AccSetStatus(Tr(L"先登录；本机没记着云端备份的编号时，先「备份到云端」建一份。"));
        if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
        return;
    }

    AccSetStatus(Tr(L"正在从云端取备份……"));
    int code = 0;
    std::string resp;
    std::wstring err;
    if (!GhApi(L"GET", L"/gists/" + g_accGistId, "", token, code, resp, err))
    {
        AccSetStatus(err);
        if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
        return;
    }
    if (code != 200)
    {
        AccSetStatus(FmtS(Tr(L"取不回来，GitHub 返回 %s"), { std::to_wstring(code) }));
        if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
        return;
    }

    std::string content = U8OfWide(JsonStr(resp, "content"));
    if (content.empty())
    {
        AccSetStatus(Tr(L"云端那份里没有可恢复的内容。"));
        if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
        return;
    }

    auto pickLine = [&](const char* k) -> std::string {
        std::string pat = std::string(k) + "=";
        size_t p = content.find(pat);
        if (p == std::string::npos) return std::string();
        p += pat.size();
        size_t e = content.find('\n', p);
        return content.substr(p, (e == std::string::npos ? content.size() : e) - p);
    };

    std::string s1 = B64Dec(pickLine("settings"));
    std::string s2 = B64Dec(pickLine("pro"));
    std::string s3 = B64Dec(pickLine("vault"));

    int wrote = 0;
    auto wr = [&](const std::wstring& f, const std::string& d) {
        if (d.empty()) return;
        std::ofstream o(f, std::ios::binary | std::ios::trunc);
        o.write(d.data(), d.size());
        ++wrote;
    };
    wr(SettingsFile(), s1);
    wr(AccDir() + L"\\pro.ini", s2);
    wr(AccDir() + L"\\vault.dat", s3);

    AccSetStatus(FmtS(Tr(L"恢复完成，写回 %s 个文件。设置类的改动重新打开程序就生效"),
                      { std::to_wstring(wrote) }));
    if (g_accWnd) PostMessageW(g_accWnd, ACC_DONE_MSG, 0, 0);
}

// ---- 账号窗口
static RECT AccRectGen()    { return RECT{ S(44), S(128), S(248), S(166) }; }
static RECT AccRectLogin()  { return RECT{ S(44), S(240), S(212), S(282) }; }
static RECT AccRectBackup() { return RECT{ S(44), S(430), S(216), S(472) }; }
static RECT AccRectRestore(){ return RECT{ S(228), S(430), S(404), S(472) }; }
static RECT AccRectOut()    { return RECT{ S(416), S(430), S(544), S(472) }; }
static RECT AccRectClose()  { return RECT{ S(ACC_W - 104), S(22), S(ACC_W - 44), S(52) }; }
static RECT AccRectToken()  { return RECT{ S(44), S(186), S(ACC_W - 44), S(222) }; }

static void PaintAcc(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);

    RECT rc;
    GetClientRect(hwnd, &rc);
    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    DrawTextIn(dc, Tr(L"账号与云同步"), RECT{ S(44), S(22), S(ACC_W - 200), S(56) },
               g_fTitle, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, Tr(L"登录只为了读资料和存备份 · 令牌加密存在本机，不上传给第三方"),
               RECT{ S(44), S(58), S(ACC_W - 120), S(82) },
               g_fSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT rclose = AccRectClose();
    DrawTextIn(dc, Tr(L"关闭"), rclose, g_fBtn,
               g_accHover == 9 ? C_ACCENT : C_SUB, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    if (!g_accLogged)
    {
        DrawTextIn(dc, Tr(L"还没登录。点左边按钮去 GitHub 生成一个令牌（勾 gist），粘到下面这行，再点「登录」。"),
                   RECT{ S(44), S(96), S(ACC_W - 44), S(120) }, g_fStatus, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        RECT gen = AccRectGen(), login = AccRectLogin();
        FillRound(dc, gen, S(9), g_accHover == 1 ? C_HOVER : C_PANEL2);
        StrokeRound(dc, gen, S(9), C_BORDER, 1);
        DrawTextIn(dc, Tr(L"去 GitHub 生成令牌"), gen, g_fBtn, C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        FillRound(dc, login, S(9), g_accBusy ? C_DISABLED
                                             : (g_accHover == 2 ? C_ACCENT_HI : C_ACCENT));
        DrawTextIn(dc, g_accBusy ? Tr(L"登录中……") : Tr(L"登录"), login, g_fBtn, RGB(255, 255, 255),
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        DrawTextIn(dc, Tr(L"提示：令牌只需要 gist 一个权限，别的都别勾。它相当于一把钥匙，别发给别人。"),
                   RECT{ S(44), S(300), S(ACC_W - 44), S(360) }, g_fStatus, C_SUB,
                   DT_LEFT | DT_WORDBREAK | DT_TOP);
    }
    else
    {
        // 头像
        RECT av{ S(44), S(100), S(140), S(196) };
        bool drew = false;
        if (g_accAvatarOk && !g_accAvatarPath.empty())
        {
            Gdiplus::Bitmap bmp(g_accAvatarPath.c_str());
            if (bmp.GetLastStatus() == Gdiplus::Ok)
            {
                Gdiplus::Graphics g(dc);
                g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
                Gdiplus::GraphicsPath path;
                INT ax = (INT)av.left, ay = (INT)av.top;
                INT aw = (INT)(av.right - av.left), ah = (INT)(av.bottom - av.top);
                path.AddEllipse(ax, ay, aw, ah);
                g.SetClip(&path);
                g.DrawImage(&bmp, ax, ay, aw, ah);
                g.ResetClip();
                drew = true;
            }
        }
        if (!drew)
        {
            FillRound(dc, av, S(48), C_PANEL2);
            std::wstring ini = g_accName.empty() ? L"X" : g_accName.substr(0, 1);
            DrawTextIn(dc, ini, av, g_fTitle, C_SUB, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        }

        DrawTextIn(dc, g_accName, RECT{ S(156), S(100), S(ACC_W - 44), S(132) },
                   g_fCard, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        DrawTextIn(dc, L"@" + g_accLogin, RECT{ S(156), S(132), S(ACC_W - 44), S(156) },
                   g_fBtn, C_ACCENT_HI, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        std::wstring stat = FmtS(Tr(L"%s 个公开仓库 · %s 位关注者"),
                                 { std::to_wstring(g_accRepos), std::to_wstring(g_accFans) });
        DrawTextIn(dc, stat, RECT{ S(156), S(158), S(ACC_W - 44), S(182) },
                   g_fStatus, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        if (!g_accBio.empty())
            DrawTextIn(dc, g_accBio, RECT{ S(156), S(186), S(ACC_W - 44), S(230) },
                       g_fStatus, C_SUB, DT_LEFT | DT_WORDBREAK | DT_TOP);

        std::wstring cloud = g_accGistId.empty()
            ? Tr(L"云端还没有备份")
            : FmtS(Tr(L"云端备份编号：%s"), { g_accGistId });
        DrawTextIn(dc, cloud, RECT{ S(44), S(248), S(ACC_W - 44), S(300) },
                   g_fStatus, C_SUB, DT_LEFT | DT_WORDBREAK | DT_TOP);

        DrawTextIn(dc, Tr(L"备份的内容：设置、工具箱偏好、密码保险库。都是先加密再上传。"),
                   RECT{ S(44), S(392), S(ACC_W - 44), S(420) }, g_fStatus, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        struct { RECT r; int id; const wchar_t* t; bool primary; } btns[] = {
            { AccRectBackup(), 3, L"备份到云端", true },
            { AccRectRestore(), 4, L"从云端恢复", false },
            { AccRectOut(), 5, L"退出登录", false },
        };
        for (auto& b : btns)
        {
            bool hot = (g_accHover == b.id);
            if (b.primary)
                FillRound(dc, b.r, S(9), g_accBusy ? C_DISABLED : (hot ? C_ACCENT_HI : C_ACCENT));
            else
            {
                FillRound(dc, b.r, S(9), hot ? C_HOVER : C_PANEL2);
                StrokeRound(dc, b.r, S(9), C_BORDER, 1);
            }
            COLORREF tc = b.primary ? RGB(255, 255, 255) : C_TEXT;
            DrawTextIn(dc, Tr(b.t), b.r, g_fBtn, tc, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        }
    }

    DrawTextIn(dc, AccGetStatus(), RECT{ S(44), S(486), S(ACC_W - 44), S(544) },
               g_fStatus, C_SUB, DT_LEFT | DT_WORDBREAK | DT_TOP);

    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK AccProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        HINSTANCE hinst = GetModuleHandleW(nullptr);
        RECT tr = AccRectToken();
        g_accTokenEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_PASSWORD,
                                         tr.left, tr.top, tr.right - tr.left, tr.bottom - tr.top,
                                         hwnd, (HMENU)201, hinst, nullptr);
        SendMessageW(g_accTokenEdit, WM_SETFONT, (WPARAM)g_fBtn, TRUE);
        if (g_accLogged) ShowWindow(g_accTokenEdit, SW_HIDE);

        AccLoadMeta();
        if (g_accLogged)
        {
            g_accAvatarPath = AccDir() + L"\\avatar.png";
            g_accAvatarOk = fs::exists(g_accAvatarPath);
            AccSetStatus(FmtS(Tr(L"这台机器上已登录 @%s（令牌在本地加密保存，不用再输）"), { g_accLogin }));
        }
        else
        {
            AccSetStatus(Tr(L"默认仅你可见：备份是私有 Gist，别人拿不到。"));
        }
        return 0;
    }

    case WM_PAINT:
        PaintAcc(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL2);
        return (LRESULT)g_brPanel2;

    case ACC_DONE_MSG:
        g_accBusy = false;
        if (g_accTokenEdit) { SetWindowTextW(g_accTokenEdit, L""); }
        if (g_accLogged) ShowWindow(g_accTokenEdit, SW_HIDE);
        else ShowWindow(g_accTokenEdit, SW_SHOW);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = -1;
        if (HitRect(AccRectClose(), pt)) hit = 9;
        else if (!g_accLogged && HitRect(AccRectGen(), pt)) hit = 1;
        else if (!g_accLogged && HitRect(AccRectLogin(), pt)) hit = 2;
        else if (g_accLogged && HitRect(AccRectBackup(), pt)) hit = 3;
        else if (g_accLogged && HitRect(AccRectRestore(), pt)) hit = 4;
        else if (g_accLogged && HitRect(AccRectOut(), pt)) hit = 5;

        if (hit != g_accHover)
        {
            g_accHover = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, hit != -1 ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_MOUSELEAVE:
        g_accHover = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };

        if (HitRect(AccRectClose(), pt)) { DestroyWindow(hwnd); return 0; }

        if (!g_accLogged && HitRect(AccRectGen(), pt))
        {
            ShellExecuteW(nullptr, L"open",
                          L"https://github.com/settings/tokens/new?scopes=gist&description=XiaoChen%20Zip",
                          nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }

        if (!g_accLogged && HitRect(AccRectLogin(), pt))
        {
            wchar_t buf[1024] = {};
            GetWindowTextW(g_accTokenEdit, buf, 1024);
            std::wstring token = buf;
            while (!token.empty() && (token.back() == L' ' || token.back() == L'\r' || token.back() == L'\n'))
                token.pop_back();
            while (!token.empty() && (token.front() == L' ' || token.front() == L'\r'))
                token.erase(token.begin());
            if (token.empty()) { AccSetStatus(Tr(L"令牌是空的。")); return 0; }

            if (g_accBusy) return 0;
            g_accBusy = true;
            AccSetStatus(Tr(L"正在核对……"));
            if (g_accThread.joinable()) g_accThread.join();
            g_accThread = std::thread(AccDoLogin, token);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (g_accLogged && HitRect(AccRectBackup(), pt))
        {
            if (g_accBusy) return 0;
            std::wstring token = AccLoadToken();
            g_accBusy = true;
            AccSetStatus(Tr(L"准备上传……"));
            if (g_accThread.joinable()) g_accThread.join();
            g_accThread = std::thread(AccDoBackup, token);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (g_accLogged && HitRect(AccRectRestore(), pt))
        {
            if (g_accBusy) return 0;
            std::wstring token = AccLoadToken();
            g_accBusy = true;
            AccSetStatus(Tr(L"准备下载云端那份……"));
            if (g_accThread.joinable()) g_accThread.join();
            g_accThread = std::thread(AccDoRestore, token);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (g_accLogged && HitRect(AccRectOut(), pt))
        {
            fs::remove(fs::path(AccFileTxt()));
            fs::remove(fs::path(AccFileKey()));
            g_accLogged = false;
            g_accLogin.clear();
            g_accName.clear();
            g_accGistId.clear();
            g_accAvatarOk = false;
            SetWindowTextW(g_accTokenEdit, L"");
            ShowWindow(g_accTokenEdit, SW_SHOW);
            AccSetStatus(Tr(L"已退出登录，本机保存的令牌也删了。"));
            return 0;
        }
        return 0;
    }

    case WM_DESTROY:
        g_accWnd = nullptr;
        g_accTokenEdit = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ShowAccount()
{
    if (g_accWnd)
    {
        SetForegroundWindow(g_accWnd);
        return;
    }

    HINSTANCE hinst = GetModuleHandleW(nullptr);
    static bool ready = false;
    if (!ready)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = AccProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipAccount";
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        ready = true;
    }

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT wr{ 0, 0, S(ACC_W), S(ACC_H) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left, h = wr.bottom - wr.top;

    RECT pr{};
    if (g_proWnd) GetWindowRect(g_proWnd, &pr);
    else GetWindowRect(g_hwnd, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    HWND wnd = CreateWindowExW(0, L"XiaoChenZipAccount", Tr(L"账号与云同步"), style,
                               x, y, w, h, g_proWnd ? g_proWnd : g_hwnd, nullptr, hinst, nullptr);
    if (!wnd) return;

    BOOL dark = TRUE;
    DwmSetWindowAttribute(wnd, 20, &dark, sizeof(dark));
    g_accWnd = wnd;
    ShowWindow(wnd, SW_SHOW);
    UpdateWindow(wnd);
}

// ---- 工具箱窗口本体
static void ProBuildZones()
{
    g_proHot.clear();
    for (int i = 0; i < kProToolCount; ++i)
    {
        Hotzone h{ ProRowRect(i), 1000 + i };
        g_proHot.push_back(h);
    }
    g_proHot.push_back(Hotzone{ ProExecRect(), 2000 });
    g_proHot.push_back(Hotzone{ ProCloseRect(), 2001 });

    int sel = g_proSel;
    if (sel == 0)
    {
        g_proHot.push_back(Hotzone{ RECT{ S(446), S(300), S(566), S(334) }, 2100 });
    }
    else if (sel == 10)
    {
        g_proHot.push_back(Hotzone{ RECT{ S(344), S(332), S(566), S(366) }, 2100 });
        g_proHot.push_back(Hotzone{ RECT{ S(344), S(370), S(566), S(404) }, 2101 });
        g_proHot.push_back(Hotzone{ RECT{ S(344), S(408), S(566), S(442) }, 2102 });
    }
    else if (sel == 11)
    {
        g_proHot.push_back(Hotzone{ RECT{ S(344), S(300), S(480), S(334) }, 2100 });
        g_proHot.push_back(Hotzone{ RECT{ S(492), S(300), S(600), S(334) }, 2101 });
    }
}

static int ProHitTest(POINT pt)
{
    for (const auto& h : g_proHot)
        if (pt.x >= h.r.left && pt.x < h.r.right && pt.y >= h.r.top && pt.y < h.r.bottom)
            return h.id;
    return -1;
}

static wstring ProTargetName()
{
    if (g_items.empty()) return wstring();
    return g_items.front();
}

static void PaintPro(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);

    RECT rc;
    GetClientRect(hwnd, &rc);

    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    RECT rt{ S(44), S(24), S(PRO_W - 140), S(56) };
    DrawTextIn(dc, Tr(L"高级工具箱"), rt, g_fTitle, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT rs{ S(44), S(58), S(PRO_W - 140), S(82) };
    DrawTextIn(dc, Tr(L"14 项能力 · 前 12 项只在本机算，后 2 项要联网（下载 · 账号同步）"),
               rs, g_fSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT rclose = ProCloseRect();
    DrawTextIn(dc, Tr(L"关闭"), rclose, g_fBtn,
               g_proHover == 2001 ? C_ACCENT : C_SUB, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    // 左列
    RECT listPanel{ S(36), S(94), S(304), S(PRO_H - 22) };
    FillRound(dc, listPanel, S(12), C_PANEL);
    StrokeRound(dc, listPanel, S(12), C_BORDER, 1);

    for (int i = 0; i < kProToolCount; ++i)
    {
        RECT r = ProRowRect(i);
        bool sel = (i == g_proSel);
        bool hot = (g_proHover == 1000 + i);
        if (sel)
        {
            FillRound(dc, r, S(8), C_PANEL2);
            RECT bar{ r.left, r.top + S(6), r.left + S(4), r.bottom - S(6) };
            FillRound(dc, bar, S(2), C_ACCENT);
        }
        else if (hot)
        {
            FillRound(dc, r, S(8), C_HOVER);
        }
        RECT rr{ r.left + S(16), r.top, r.right - S(8), r.bottom };
        DrawTextIn(dc, Tr(kProTools[i].name), rr, g_fCardSub,
                   sel ? C_TEXT : (hot ? C_ACCENT_HI : C_SUB),
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }

    // 右面板
    RECT rightPanel{ S(316), S(94), S(PRO_W - 36), S(PRO_H - 22) };
    FillRound(dc, rightPanel, S(12), C_PANEL);
    StrokeRound(dc, rightPanel, S(12), C_BORDER, 1);

    const ProToolDef& tool = kProTools[g_proSel];
    RECT rname{ S(344), S(114), S(PRO_W - 60), S(152) };
    DrawTextIn(dc, Tr(tool.name), rname, g_fCard, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT rdesc{ S(344), S(158), S(PRO_W - 60), S(232) };
    DrawTextIn(dc, Tr(tool.desc), rdesc, g_fCardSub, C_SUB,
               DT_LEFT | DT_WORDBREAK | DT_TOP);

    // 当前处理对象
    wstring target = ProTargetName();
    RECT rlab{ S(344), S(240), S(PRO_W - 60), S(262) };
    DrawTextIn(dc, Tr(L"当前对象"), rlab, g_fLabel, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    RECT rval{ S(344), S(262), S(PRO_W - 60), S(290) };
    DrawTextIn(dc, target.empty() ? Tr(L"（还没选，回主界面拖一个文件或文件夹进来）")
                                  : ShortName(target, 62),
               rval, g_fCardSub, target.empty() ? C_SUB : C_ACCENT_HI,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    // 参数区（按工具不同）——统一放在「当前对象」下面，不跟上面的文字抢位置
    if (g_proSel == 0)
    {
        RECT t{ S(344), S(302), S(436), S(334) };
        DrawTextIn(dc, Tr(L"每卷大小"), t, g_fLabel, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        RECT chip{ S(446), S(300), S(566), S(334) };
        FillRound(dc, chip, S(8), g_proHover == 2100 ? C_ACCENT_HI : C_PANEL2);
        StrokeRound(dc, chip, S(8), C_BORDER, 1);
        DrawTextIn(dc, std::to_wstring(g_pro.volMB) + L" MB", chip, g_fCardSub, C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT hint{ S(578), S(300), S(PRO_W - 60), S(334) };
        DrawTextIn(dc, Tr(L"点一下切换 50 / 100 / 500 / 1024 MB"), hint, g_fCardSub, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }
    else if (g_proSel == 10)
    {
        RECT l1{ S(344), S(300), S(PRO_W - 60), S(327) };
        DrawTextIn(dc, Tr(L"备份设置"), l1, g_fLabel, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        RECT c1{ S(344), S(332), S(566), S(366) };
        FillRound(dc, c1, S(8), g_proHover == 2100 ? C_ACCENT_HI : C_PANEL2);
        StrokeRound(dc, c1, S(8), C_BORDER, 1);
        DrawTextIn(dc, Tr(L"把当前选择设为备份源"), c1, g_fCardSub, C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT c2{ S(344), S(370), S(566), S(404) };
        FillRound(dc, c2, S(8), g_proHover == 2101 ? C_ACCENT_HI : C_PANEL2);
        StrokeRound(dc, c2, S(8), C_BORDER, 1);
        DrawTextIn(dc, Tr(L"选择备份存放位置"), c2, g_fCardSub, C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT c3{ S(344), S(408), S(566), S(442) };
        FillRound(dc, c3, S(8), g_pro. bakOn ? C_ACCENT : C_PANEL2);
        StrokeRound(dc, c3, S(8), C_BORDER, 1);
        DrawTextIn(dc, g_pro.bakOn ? Tr(L"计划备份：已开启") : Tr(L"计划备份：已关闭"),
                   c3, g_fCardSub, g_pro.bakOn ? RGB(255, 255, 255) : C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT ri{ S(582), S(332), S(PRO_W - 60), S(356) };
        wstring info = Tr(L"源：") + (g_pro.bakSrc.empty() ? Tr(L"(未设置)") : ShortName(g_pro.bakSrc, 26));
        DrawTextIn(dc, info, ri, g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        RECT ri2{ S(582), S(358), S(PRO_W - 60), S(382) };
        wstring info2 = Tr(L"目标：") + (g_pro.bakDst.empty() ? Tr(L"(未设置)") : ShortName(g_pro.bakDst, 26));
        DrawTextIn(dc, info2, ri2, g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        wchar_t every[160];
        swprintf_s(every, 160, Tr(L"每 %d 天跑一次，保留最近 %d 份"),
                   g_pro.bakDays, g_pro.bakKeep);
        RECT ri3{ S(582), S(384), S(PRO_W - 60), S(408) };
        DrawTextIn(dc, every, ri3, g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }
    else if (g_proSel == 11)
    {
        RECT c1{ S(344), S(300), S(480), S(334) };
        FillRound(dc, c1, S(8), g_proHover == 2100 ? C_ACCENT_HI : C_PANEL2);
        StrokeRound(dc, c1, S(8), C_BORDER, 1);
        DrawTextIn(dc, Tr(L"添加 / 修改"), c1, g_fCardSub, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT c2{ S(492), S(300), S(600), S(334) };
        FillRound(dc, c2, S(8), g_proHover == 2101 ? C_ACCENT_HI : C_PANEL2);
        StrokeRound(dc, c2, S(8), C_BORDER, 1);
        DrawTextIn(dc, Tr(L"删除"), c2, g_fCardSub, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        VaultLoad();
        wstring lines;
        size_t show = g_vault.size() > 5 ? 5 : g_vault.size();
        for (size_t i = 0; i < show; ++i)
            lines += L"· " + g_vault[i].key + (i + 1 < show ? L"    " : L"");
        RECT i1{ S(344), S(348), S(PRO_W - 60), S(378) };
        DrawTextIn(dc, g_vault.empty() ? Tr(L"（保险库还是空的）") : lines,
                   i1, g_fCardSub, g_vault.empty() ? C_SUB : C_TEXT,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        RECT i2{ S(344), S(382), S(PRO_W - 60), S(410) };
        DrawTextIn(dc, Tr(L"密码用 Windows 当前账户加密保存，换账户或换电脑解不开。"),
                   i2, g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }

    // 执行按钮
    RECT exec = ProExecRect();
    bool execHot = (g_proHover == 2000);
    FillRound(dc, exec, S(9), execHot ? C_ACCENT_HI : C_ACCENT);
    wstring label = (g_proSel == 11) ? Tr(L"查看说明") : Tr(L"开始");
    if (g_proSel == 10) label = Tr(L"立即备份一次");
    if (g_proSel == 12) label = Tr(L"打开下载器");
    if (g_proSel == 13) label = Tr(L"打开账号");
    DrawTextIn(dc, label, exec, g_fBtn, RGB(255, 255, 255),
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    // 状态行
    RECT st{ S(344), S(PRO_H - 116), S(PRO_W - 286), S(PRO_H - 42) };
    DrawTextIn(dc, g_proStatus.empty() ? Tr(L"左边选一项，右下角点「开始」。结果会写在主界面的日志区里。")
                                       : g_proStatus,
               st, g_fStatus, C_SUB, DT_LEFT | DT_WORDBREAK);

    EndPaint(hwnd, &ps);
}

static void ProRunAsync(int idx);

static LRESULT CALLBACK ProProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
        ProBuildZones();
        return 0;

    case WM_PAINT:
        PaintPro(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = ProHitTest(pt);
        if (hit != g_proHover)
        {
            g_proHover = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, hit != -1 ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_MOUSELEAVE:
        g_proHover = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = ProHitTest(pt);

        if (hit >= 1000 && hit < 2000)
        {
            g_proSel = hit - 1000;
            g_proStatus.clear();
            ProBuildZones();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (hit == 2001)
        {
            DestroyWindow(hwnd);
            return 0;
        }

        if (hit == 2100 && g_proSel == 0)
        {
            if (g_pro.volMB == 50) g_pro.volMB = 100;
            else if (g_pro.volMB == 100) g_pro.volMB = 500;
            else if (g_pro.volMB == 500) g_pro.volMB = 1024;
            else g_pro.volMB = 50;
            SaveProCfg();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (g_proSel == 10)
        {
            if (hit == 2100)
            {
                wstring t = ProTargetName();
                std::error_code ec;
                if (t.empty() || !fs::is_directory(fs::path(t), ec))
                {
                    g_proStatus = Tr(L"先在主界面选一个文件夹，再点这里设为备份源。");
                }
                else
                {
                    g_pro.bakSrc = t;
                    SaveProCfg();
                    g_proStatus = Tr(L"备份源已设为当前文件夹。");
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (hit == 2101)
            {
                wstring dir;
                if (ProPickFolder(Tr(L"选择备份存放的文件夹"), dir))
                {
                    g_pro.bakDst = dir;
                    SaveProCfg();
                    g_proStatus = Tr(L"备份位置已设置。");
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (hit == 2102)
            {
                g_pro.bakOn = !g_pro.bakOn;
                SaveProCfg();
                g_proStatus = g_pro.bakOn
                            ? Tr(L"计划备份已开启：程序启动时会检查，到日子自动跑。")
                            : Tr(L"计划备份已关闭。");
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }

        if (g_proSel == 11)
        {
            if (hit == 2100)
            {
                wstring key, pass;
                if (AskTextDialog(Tr(L"添加密码"), Tr(L"这个密码对应哪个压缩包？写文件名即可，也可以写 *.zip 这样的后缀，写 * 表示通用密码。"), L"", key)
                    && !key.empty()
                    && AskTextDialog(Tr(L"添加密码"), Tr(L"输入密码本身。它会被当前 Windows 账户的密钥加密，换账户或换电脑都读不出来。"), L"", pass)
                    && !pass.empty())
                {
                    VaultSet(key, pass);
                    g_proStatus = Tr(L"已存入保险库。");
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (hit == 2101)
            {
                wstring key;
                if (AskTextDialog(Tr(L"删除密码"), Tr(L"输入要从保险库删掉的条目名称："), L"", key)
                    && !key.empty())
                {
                    VaultRemove(key);
                    g_proStatus = Tr(L"已删除（如果本来就没有这一条，等于什么都没变）。");
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }

        if (hit == 2000)
        {
            if (g_proSel == 12) { ShowDownloader(); return 0; }
            if (g_proSel == 13) { ShowAccount(); return 0; }
            if (g_proSel == 11)
            {
                g_proStatus = Tr(L"点「添加 / 修改」写入，点「删除」移除。条目按包文件名匹配，打开加密包时自动填入。");
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            ProRunAsync(g_proSel);
            return 0;
        }
        return 0;
    }

    case WM_DESTROY:
        g_proWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ShowPro()
{
    if (g_proWnd)
    {
        SetForegroundWindow(g_proWnd);
        return;
    }

    HINSTANCE hinst = GetModuleHandleW(nullptr);

    static bool classReady = false;
    if (!classReady)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ProProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipPro";
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        classReady = true;
    }

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT wr{ 0, 0, S(PRO_W), S(PRO_H) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;

    RECT pr{};
    GetWindowRect(g_hwnd, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;
    if (y < 40) y = 40;

    HWND wnd = CreateWindowExW(0, L"XiaoChenZipPro", Tr(L"高级工具箱"), style, x, y, w, h,
                               g_hwnd, nullptr, hinst, nullptr);
    if (!wnd) return;

    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(wnd, 20, &darkTitle, sizeof(darkTitle));

    g_proWnd = wnd;
    g_proStatus = Tr(L"左边选一项，右下角点「开始」。结果会写在主界面的日志区里。");
    ShowWindow(wnd, SW_SHOW);
    UpdateWindow(wnd);
}

// 工具执行：耗时操作放后台线程，日志照常回主界面
static void ProRunAsync(int idx)
{
    wstring target = ProTargetName();
    gLog = [](const wstring& s) { LogToUi(s); };

    auto need = [&](bool dirOk) -> bool
    {
        std::error_code ec;
        if (target.empty())
        {
            g_proStatus = Tr(L"先在主界面拖一个文件或文件夹进来。");
            return false;
        }
        if (!fs::exists(fs::path(target), ec))
        {
            g_proStatus = Tr(L"这个东西已经不在了，重新选一个。");
            return false;
        }
        if (!dirOk && fs::is_directory(fs::path(target), ec))
        {
            g_proStatus = Tr(L"这一项要选压缩包（不是文件夹）。");
            return false;
        }
        return true;
    };

    switch (idx)
    {
    case 0:   // 分卷压缩
    {
        if (!need(false)) { InvalidateRect(g_proWnd, nullptr, FALSE); return; }
        int mb = g_pro.volMB;
        g_proStatus = FmtS(Tr(L"正在分卷（每卷 %s MB）……"),
                           { std::to_wstring(mb) });
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([target, mb]() { SplitPackage(fs::path(target), mb); }).detach();
        return;
    }

    case 1:   // 分卷合并
    {
        wstring pick = target;
        if (pick.empty() || !LooksLikeVolume(fs::path(pick)))
        {
            if (!ProPickFile(L"分卷文件 (*.001)\0*.001\0所有文件 (*.*)\0*.*\0\0",
                             Tr(L"选择第一卷（.001）"), pick))
                return;
        }
        g_proStatus = Tr(L"正在合并分卷……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([pick]() { MergeVolumes(fs::path(pick)); }).detach();
        return;
    }

    case 2:   // 生成清单
    {
        if (!need(true)) { InvalidateRect(g_proWnd, nullptr, FALSE); return; }
        g_proStatus = Tr(L"正在计算 SHA-256……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([target]() { MakeShaManifest(fs::path(target)); }).detach();
        return;
    }

    case 3:   // 校验清单
    {
        wstring pick;
        std::error_code ec;
        if (!target.empty() && fs::exists(fs::path(target), ec) &&
            LowerOf(fs::path(target).extension().wstring()) == L".sha256")
            pick = target;
        else if (!ProPickFile(L"校验清单 (*.sha256)\0*.sha256\0所有文件 (*.*)\0*.*\0\0",
                              Tr(L"选择 .sha256 清单"), pick))
            return;

        g_proStatus = Tr(L"正在逐项校验……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([pick]() { VerifyShaManifest(fs::path(pick)); }).detach();
        return;
    }

    case 4:   // 对比
    {
        if (!need(false)) { InvalidateRect(g_proWnd, nullptr, FALSE); return; }
        wstring second;
        if (!ProPickFile(L"压缩包 (*.zip;*.7z;*.rar;*.tar;*.gz)\0*.zip;*.7z;*.rar;*.tar;*.gz;*.bz2;*.xz\0所有文件 (*.*)\0*.*\0\0",
                         Tr(L"选择要对比的第二个包"), second))
            return;
        g_proStatus = Tr(L"正在比对两个包……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([target, second]() { ArchiveDiff(fs::path(target), fs::path(second)); }).detach();
        return;
    }

    case 5:   // 画像
    {
        if (!need(true)) { InvalidateRect(g_proWnd, nullptr, FALSE); return; }
        g_proStatus = Tr(L"正在统计内容构成……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([target]() { AdviseFor(fs::path(target), false); }).detach();
        return;
    }

    case 6:   // 智能推荐（并应用）
    {
        if (!need(true)) { InvalidateRect(g_proWnd, nullptr, FALSE); return; }
        g_proStatus = Tr(L"正在按内容打分推荐……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([target]() { AdviseFor(fs::path(target), true); }).detach();
        return;
    }

    case 7:   // 包内搜索
    {
        if (!need(false)) { InvalidateRect(g_proWnd, nullptr, FALSE); return; }
        wstring kw;
        if (!AskTextDialog(Tr(L"包内搜索"), Tr(L"输入关键词（按文件名匹配，zip 还会翻一下包内小文本的内容）："), L"", kw)
            || kw.empty())
            return;
        g_proStatus = Tr(L"正在搜索……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([target, kw]() { SearchInArchive(fs::path(target), kw); }).detach();
        return;
    }

    case 8:   // 重复检测
    {
        if (!need(true)) { InvalidateRect(g_proWnd, nullptr, FALSE); return; }
        g_proStatus = Tr(L"正在按内容哈希找重复……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([target]() { DedupReport(fs::path(target)); }).detach();
        return;
    }

    case 9:   // 体检
    {
        if (!need(false)) { InvalidateRect(g_proWnd, nullptr, FALSE); return; }
        g_proStatus = Tr(L"正在体检……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([target]() { HealthCheck(fs::path(target)); }).detach();
        return;
    }

    case 10:  // 备份
    {
        if (g_pro.bakSrc.empty() || g_pro.bakDst.empty())
        {
            g_proStatus = Tr(L"先把备份源和存放位置设好：上面两个按钮。");
            InvalidateRect(g_proWnd, nullptr, FALSE);
            return;
        }
        g_proStatus = Tr(L"正在增量备份……");
        InvalidateRect(g_proWnd, nullptr, FALSE);
        std::thread([]() { BackupRun(true); }).detach();
        return;
    }
    }
}

// ---------------------------------------------------------------- 文件预览窗口

static HWND g_pvWnd = nullptr, g_pvList = nullptr, g_pvEdit = nullptr;
static vector<wstring> g_pvNames;
static wstring g_pvArchive;    // 不为空 = 预览压缩包里的某一项
static wstring g_pvFile;       // 普通文件
static wstring g_pvCurrent;    // 当前预览的文件（可能已解到临时目录）
static fs::path g_pvTmp;
static bool g_pvClassReady = false;
static Gdiplus::Image* g_pvImg = nullptr;
static bool g_pvShowImg = false;
static wstring g_pvInfo;
static int g_pvHover = 0;
static int g_pvScan = -1;          // -1 未扫 / 0 干净 / 5 有威胁 / 2,3 引擎不可用 / 1,4 未完成
static bool g_pvScanning = false;  // 正在扫（footer 显示「扫描中」）

// 列表和文本全部自己画，不用系统列表框／编辑框：那两种控件重画时必然先擦背景，就是「闪」
static wstring g_pvText;           // 右侧当前文本
static vector<wstring> g_pvLines;  // 按行切好，画的时候只画看得见的那几行
static int g_pvSel = -1;           // 选中项
static int g_pvListTop = 0;        // 列表第一行索引
static int g_pvTextTop = 0;        // 文本滚动像素
static int g_pvDrag = 0;           // 1 拖列表滚动条 2 拖文本滚动条
static int g_pvDragOff = 0;

static const int PV_W = 900;
static const int PV_H = 580;

static RECT PvListRect() { return RECT{ S(24), S(80), S(324), S(494) }; }
static RECT PvViewRect() { return RECT{ S(340), S(80), S(PV_W - 24), S(494) }; }
static RECT PvOpenRect() { return RECT{ S(PV_W - 220), S(506), S(PV_W - 110), S(542) }; }
static RECT PvCloseRect() { return RECT{ S(PV_W - 100), S(506), S(PV_W - 24), S(542) }; }

static wstring LowerExt(const fs::path& p)
{
    wstring e = p.extension().wstring();
    for (auto& c : e) c = towlower(c);
    return e;
}

static wstring DecodeBytes(const std::vector<unsigned char>& b, size_t& consumed)
{
    consumed = 0;
    if (b.empty()) return wstring();

    // UTF-16
    if (b.size() >= 2 && b[0] == 0xFF && b[1] == 0xFE)
    {
        size_t n = (b.size() - 2) / 2;
        std::vector<wchar_t> w(n);
        for (size_t i = 0; i < n; ++i) w[i] = (wchar_t)(b[2 + i * 2] | (b[2 + i * 2 + 1] << 8));
        consumed = b.size();
        return wstring(w.begin(), w.end());
    }
    if (b.size() >= 2 && b[0] == 0xFE && b[1] == 0xFF)
    {
        size_t n = (b.size() - 2) / 2;
        std::vector<wchar_t> w(n);
        for (size_t i = 0; i < n; ++i) w[i] = (wchar_t)((b[2 + i * 2] << 8) | b[2 + i * 2 + 1]);
        consumed = b.size();
        return wstring(w.begin(), w.end());
    }

    size_t off = 0;
    if (b.size() >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) off = 3;

    size_t len = b.size() - off;
    int wide = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char*)b.data() + off,
                                   (int)len, nullptr, 0);
    if (wide > 0)
    {
        wstring w((size_t)wide, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char*)b.data() + off, (int)len,
                            w.data(), wide);
        consumed = b.size();
        return w;
    }

    wide = MultiByteToWideChar(CP_ACP, 0, (const char*)b.data() + off, (int)len, nullptr, 0);
    if (wide > 0)
    {
        wstring w((size_t)wide, L'\0');
        MultiByteToWideChar(CP_ACP, 0, (const char*)b.data() + off, (int)len, w.data(), wide);
        consumed = b.size();
        return w;
    }
    return wstring();
}

static bool LooksBinary(const std::vector<unsigned char>& b)
{
    size_t probe = b.size() < 512 ? b.size() : 512;
    for (size_t i = 0; i < probe; ++i)
        if (b[i] == 0) return true;
    return false;
}

static wstring HexDump(const std::vector<unsigned char>& b, size_t maxBytes)
{
    size_t n = b.size() < maxBytes ? b.size() : maxBytes;
    wstring out;
    wchar_t line[160];
    for (size_t i = 0; i < n; i += 16)
    {
        wstring hex, txt;
        for (size_t j = 0; j < 16 && i + j < n; ++j)
        {
            swprintf_s(line, 160, L"%02X ", b[i + j]);
            hex += line;
            unsigned char c = b[i + j];
            txt += (c >= 32 && c < 127) ? (wchar_t)c : L'.';
        }
        swprintf_s(line, 160, L"%08llX  %-48s  %s\r\n", (unsigned long long)i, hex.c_str(), txt.c_str());
        out += line;
    }
    if (b.size() > maxBytes)
    {
        swprintf_s(line, 160, L"...\r\n");
        out += line;
    }
    return out;
}

static void PvSplitLines();

static void PvSetText(const wstring& text)
{
    g_pvText = text;
    PvSplitLines();
    g_pvTextTop = 0;
}

static RECT PvStatusRect() { return RECT{ S(340), S(498), S(PV_W - 240), S(524) }; }

static void PvInvalidateBody();

// ---- 自绘尺寸
static int PvRowH() { return S(24); }
static int PvLineH() { return S(18); }
static int PvBarW() { return S(8); }

static int PvListRows()
{
    RECT r = PvListRect();
    int inner = (r.bottom - r.top) - S(8);
    int n = inner / PvRowH();
    return n < 1 ? 1 : n;
}

static int PvListMaxTop()
{
    int m = (int)g_pvNames.size() - PvListRows();
    return m < 0 ? 0 : m;
}

static RECT PvListTrack()
{
    RECT r = PvListRect();
    return RECT{ r.right - S(12), r.top + S(6), r.right - S(4), r.bottom - S(6) };
}

static RECT PvTextInner()
{
    RECT v = PvViewRect();
    return RECT{ v.left + S(10), v.top + S(8), v.right - S(14), v.bottom - S(8) };
}

static RECT PvTextTrack()
{
    RECT v = PvViewRect();
    return RECT{ v.right - S(12), v.top + S(8), v.right - S(4), v.bottom - S(8) };
}

static int PvTextMaxTop()
{
    int viewH = PvTextInner().bottom - PvTextInner().top;
    int total = (int)g_pvLines.size() * PvLineH();
    return total > viewH ? total - viewH : 0;
}

// 通用滚动条滑块：total 总量、view 可见量、pos 当前位置
static RECT PvThumb(RECT track, int total, int view, int pos)
{
    int len = track.bottom - track.top;
    if (total <= view || total <= 0 || len <= 0)
        return RECT{ track.left, track.top, track.right, track.bottom };
    int h = len * view / total;
    if (h < S(28)) h = S(28);
    if (h > len) h = len;
    int maxPos = total - view;
    int span = len - h;
    int y = track.top + (maxPos > 0 ? (int)((double)span * pos / maxPos) : 0);
    return RECT{ track.left, y, track.right, y + h };
}

static void PvSplitLines()
{
    g_pvLines.clear();
    wstring cur;
    for (size_t i = 0; i < g_pvText.size(); ++i)
    {
        wchar_t ch = g_pvText[i];
        if (ch == L'\r') continue;
        if (ch == L'\n') { g_pvLines.push_back(cur); cur.clear(); }
        else cur += ch;
    }
    g_pvLines.push_back(cur);
}

// 点中一项就顺手扫一遍；结果是给「用系统程序打开」当门槛用的
static void PvScanCurrent()
{
    g_pvScan = -1;
    if (g_pvCurrent.empty()) return;

    g_pvScan = -2;   // -2 = 正在扫
    if (g_pvWnd)
    {
        RECT r = PvStatusRect();
        InvalidateRect(g_pvWnd, &r, FALSE);
        UpdateWindow(g_pvWnd);
    }

    g_pvScan = ScanWithDefender(fs::path(g_pvCurrent), false);

    if (g_pvWnd)
    {
        RECT r = PvStatusRect();
        InvalidateRect(g_pvWnd, &r, FALSE);
    }
}

static bool LoadPreviewEntry()
{
    if (g_pvImg) { delete g_pvImg; g_pvImg = nullptr; }
    g_pvShowImg = false;
    g_pvCurrent.clear();
    g_pvInfo.clear();
    g_pvScan = -1;

    if (g_pvSel < 0) return false;
    int sel = g_pvSel;
    if (sel < 0 || sel >= (int)g_pvNames.size())
    {
        PvSetText(L"");
        return false;
    }

    wstring name = g_pvNames[sel];
    bool isDir = !name.empty() && (name.back() == L'/' || name.back() == L'\\');

    fs::path file;
    if (!g_pvArchive.empty())
    {
        if (isDir)
        {
            g_pvInfo = Tr(L"这是一个目录，没有内容可预览");
            PvSetText(g_pvInfo);
            PvInvalidateBody();            return true;
        }

        file = g_pvTmp / fs::path(name);
        if (!Exists(file))
        {
            wstring tar = FindTar();
            if (tar.empty())
            {
                PvSetText(Tr(L"系统里找不到 tar.exe，没法预览压缩包内容。"));
                return false;
            }
            wstring cmd = Quote(tar) + L" -x -f " + Quote(g_pvArchive) +
                          L" -C " + Quote(g_pvTmp.wstring());
            if (!g_password.empty())
                cmd += L" --passphrase " + Quote(g_password);
            cmd += L" " + Quote(name);
            int code = -1;
            wstring out;
            RunHidden(cmd, code, out);
            if (!Exists(file))
            {
                wstring msg = Tr(L"这一项解不出来（可能加密或已损坏）。");
                if (!g_password.empty()) msg += Tr(L"（已用输入的密码试过）");
                PvSetText(msg);
                return false;
            }
        }
    }
    else
    {
        file = fs::path(g_pvFile);
    }

    g_pvCurrent = file.wstring();

    std::error_code ec;
    u64 size = (u64)fs::file_size(file, ec);
    if (ec)
    {
        PvSetText(Tr(L"读不了这个文件。"));
        return false;
    }

    // 图片：交给 GDI+ 解码，界面里按比例缩放画出来
    wstring ext = LowerExt(file);
    const wchar_t* kImgs[] = { L".png", L".jpg", L".jpeg", L".gif", L".bmp", L".ico", L".tif", L".tiff", L".webp" };
    bool isImg = false;
    for (auto e : kImgs)
        if (ext == e) { isImg = true; break; }

    if (isImg)
    {
        wstring imgPath = file.wstring();
        g_pvImg = new Gdiplus::Image(imgPath.c_str());
        if (g_pvImg && g_pvImg->GetLastStatus() == Gdiplus::Ok)
        {
            g_pvShowImg = true;
            wchar_t buf[80];
            swprintf_s(buf, 80, L"%u x %u  ·  %s", g_pvImg->GetWidth(), g_pvImg->GetHeight(),
                       SizeText(size).c_str());
            g_pvInfo = wstring(buf);
            PvInvalidateBody();
            PvScanCurrent();
            return true;
        }
        delete g_pvImg;
        g_pvImg = nullptr;
    }

    if (size > 24ull * 1024 * 1024 && !isImg)
    {
        g_pvInfo = FmtS(Tr(L"文件太大（%s），预览只做文字和图片，这么大的请解压后再看"), { SizeText(size) });
        PvSetText(g_pvInfo);
        PvInvalidateBody();
        PvScanCurrent();
        return true;
    }

    std::ifstream in(file, std::ios::binary);
    if (!in)
    {
        PvSetText(Tr(L"读不了这个文件。"));
        return false;
    }
    std::vector<unsigned char> bytes(size > 0 ? (size_t)size : 0);
    if (!bytes.empty())
        in.read((char*)bytes.data(), (std::streamsize)bytes.size());

    if (LooksBinary(bytes))
    {
        g_pvInfo = FmtS(Tr(L"二进制文件（%s），下面是开头 4 KB 的十六进制内容"), { SizeText(size) });
        wstring head = g_pvInfo + L"\r\n\r\n" + HexDump(bytes, 4096);
        PvSetText(head);
    }
    else
    {
        size_t consumed = 0;
        wstring text = DecodeBytes(bytes, consumed);
        g_pvInfo = FmtS(Tr(L"文本文件（%s）"), { SizeText(size) });
        PvSetText(g_pvInfo + L"\r\n\r\n" + text);
    }
    PvInvalidateBody();
    PvScanCurrent();
    return true;
}

static void LayoutPv(HWND)
{
    // 列表和文本都改成自绘了，没有子窗口要排
}

static void DrawPvList(HDC dc)
{
    RECT r = PvListRect();
    FillRound(dc, r, S(10), C_PANEL2);
    StrokeRound(dc, r, S(10), C_BORDER, 1);

    int rows = PvListRows();
    int maxTop = PvListMaxTop();
    if (g_pvListTop > maxTop) g_pvListTop = maxTop;
    if (g_pvListTop < 0) g_pvListTop = 0;

    int rowH = PvRowH();
    for (int i = 0; i < rows; ++i)
    {
        int idx = g_pvListTop + i;
        if (idx >= (int)g_pvNames.size()) break;
        RECT ir{ r.left + S(6), r.top + S(4) + i * rowH, r.right - S(14), r.top + S(4) + (i + 1) * rowH };
        bool sel = (idx == g_pvSel);
        if (sel) FillRound(dc, ir, S(6), C_ACCENT);
        wstring nm = g_pvNames[idx];
        DrawTextIn(dc, ShortName(nm, 44), RECT{ ir.left + S(8), ir.top, ir.right - S(4), ir.bottom },
                   g_fLog, sel ? RGB(255, 255, 255) : C_TEXT,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    }

    if ((int)g_pvNames.size() > rows)
    {
        RECT track = PvListTrack();
        FillRound(dc, track, S(3), C_TRACK);
        RECT th = PvThumb(track, (int)g_pvNames.size(), rows, g_pvListTop);
        FillRound(dc, th, S(3), g_pvDrag == 1 ? C_ACCENT_HI : C_SCROLLTH);
    }
}

static void DrawPvText(HDC dc)
{
    RECT v = PvViewRect();
    FillRound(dc, v, S(10), C_PANEL2);
    StrokeRound(dc, v, S(10), C_BORDER, 1);

    RECT in = PvTextInner();
    int lineH = PvLineH();
    int viewH = in.bottom - in.top;
    int maxTop = PvTextMaxTop();
    if (g_pvTextTop > maxTop) g_pvTextTop = maxTop;
    if (g_pvTextTop < 0) g_pvTextTop = 0;

    HRGN clip = CreateRectRgn(in.left, in.top, in.right, in.bottom);
    SelectClipRgn(dc, clip);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, C_TEXT);
    HFONT oldFont = (HFONT)SelectObject(dc, g_fLog);

    int first = g_pvTextTop / lineH;
    int count = viewH / lineH + 2;
    int offset = g_pvTextTop % lineH;
    for (int i = 0; i < count; ++i)
    {
        int li = first + i;
        if (li >= (int)g_pvLines.size()) break;
        int y = in.top - offset + i * lineH;
        RECT lr{ in.left, y, in.right, y + lineH };
        ExtTextOutW(dc, lr.left + S(2), lr.top + S(1), ETO_CLIPPED, &lr,
                    g_pvLines[li].c_str(), (UINT)g_pvLines[li].size(), nullptr);
    }

    SelectObject(dc, oldFont);
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);

    if (maxTop > 0)
    {
        RECT track = PvTextTrack();
        FillRound(dc, track, S(3), C_TRACK);
        RECT th = PvThumb(track, (int)g_pvLines.size() * lineH, viewH, g_pvTextTop);
        FillRound(dc, th, S(3), g_pvDrag == 2 ? C_ACCENT_HI : C_SCROLLTH);
    }
}

static void PaintPv(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC pdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);

    // 画到内存位图，最后一次性贴到窗口：打开、滚动、鼠标滑过都不再闪
    int bw = rc.right > 0 ? rc.right : 1;
    int bh = rc.bottom > 0 ? rc.bottom : 1;
    HDC dc = CreateCompatibleDC(pdc);
    HBITMAP bmp = CreateCompatibleBitmap(pdc, bw, bh);
    HBITMAP obmp = (HBITMAP)SelectObject(dc, bmp);

    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    wstring title = g_pvArchive.empty() ? fs::path(g_pvFile).filename().wstring()
                                        : fs::path(g_pvArchive).filename().wstring();
    DrawTextIn(dc, Tr(L"文件预览"), RECT{ S(24), S(14), S(200), S(48) }, g_fSetTitle, C_TEXT,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, ShortName(title, 70), RECT{ S(24), S(50), rc.right - S(24), S(72) }, g_fSub,
               C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    DrawPvList(dc);

    RECT vr = PvViewRect();
    if (g_pvShowImg && g_pvImg)
    {
        FillRound(dc, vr, S(10), C_PANEL2);
        StrokeRound(dc, vr, S(10), C_BORDER, 1);

        int aw = vr.right - vr.left - S(24);
        int ah = vr.bottom - vr.top - S(24);
        UINT iw = g_pvImg->GetWidth(), ih = g_pvImg->GetHeight();
        if (iw && ih)
        {
            double scale = (double)aw / iw;
            if ((double)ih * scale > ah) scale = (double)ah / ih;
            int dw = (int)(iw * scale), dh = (int)(ih * scale);
            if (dw < 1) dw = 1;
            if (dh < 1) dh = 1;
            int dx = vr.left + (vr.right - vr.left - dw) / 2;
            int dy = vr.top + (vr.bottom - vr.top - dh) / 2;

            Gdiplus::Graphics g(dc);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            g.DrawImage(g_pvImg, Gdiplus::Rect(dx, dy, dw, dh));
        }
    }
    else
    {
        DrawPvText(dc);
    }

    if (!g_pvInfo.empty())
        DrawTextIn(dc, ShortName(g_pvInfo, 76), RECT{ S(340), S(500), S(PV_W - 300), S(520) },
                   g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    // 扫描结果（微软引擎）：绿=干净，红=有威胁，灰=引擎不可用
    if (!g_pvCurrent.empty())
    {
        wstring note;
        COLORREF col = C_SUB;
        switch (g_pvScan)
        {
        case -2: note = Tr(L"正在扫描…"); break;
        case -1: note = Tr(L"尚未扫描"); break;
        case 0:  note = Tr(L"未发现威胁"); col = RGB(90, 200, 130); break;
        case 5:  note = Tr(L"发现威胁"); col = RGB(240, 96, 96); break;
        case 2:
        case 3:  note = Tr(L"微软引擎不可用"); break;
        default: note = Tr(L"扫描未完成"); break;
        }
        DrawTextIn(dc, note, PvStatusRect(), g_fCardSub, col,
                   DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    }

    RECT openr = PvOpenRect();
    FillRound(dc, openr, S(8), g_pvHover == 1 ? C_HOVER : C_PANEL);
    StrokeRound(dc, openr, S(8), C_BORDER, 1);
    DrawTextIn(dc, Tr(L"用系统程序打开"), openr, g_fCardSub, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    RECT closer = PvCloseRect();
    FillRound(dc, closer, S(8), g_pvHover == 2 ? C_ACCENT_HI : C_ACCENT);
    DrawTextIn(dc, Tr(L"关闭"), closer, g_fBtn, RGB(255, 255, 255), DT_CENTER | DT_SINGLELINE | DT_VCENTER);

    BitBlt(pdc, 0, 0, bw, bh, dc, 0, 0, SRCCOPY);
    SelectObject(dc, obmp);
    DeleteObject(bmp);
    DeleteDC(dc);

    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK PvProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
        PaintPv(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };

        if (g_pvDrag == 1)
        {
            RECT track = PvListTrack();
            RECT th = PvThumb(track, (int)g_pvNames.size(), PvListRows(), g_pvListTop);
            int span = (track.bottom - track.top) - (th.bottom - th.top);
            int maxTop = PvListMaxTop();
            if (span > 0 && maxTop > 0)
            {
                double t = (double)(pt.y - g_pvDragOff - track.top) / span;
                if (t < 0) t = 0;
                if (t > 1) t = 1;
                g_pvListTop = (int)(t * maxTop + 0.5);
                RECT lr = PvListRect();
                InvalidateRect(hwnd, &lr, FALSE);
            }
            return 0;
        }
        if (g_pvDrag == 2)
        {
            RECT track = PvTextTrack();
            int viewH = PvTextInner().bottom - PvTextInner().top;
            RECT th = PvThumb(track, (int)g_pvLines.size() * PvLineH(), viewH, g_pvTextTop);
            int span = (track.bottom - track.top) - (th.bottom - th.top);
            int maxTop = PvTextMaxTop();
            if (span > 0 && maxTop > 0)
            {
                double t = (double)(pt.y - g_pvDragOff - track.top) / span;
                if (t < 0) t = 0;
                if (t > 1) t = 1;
                g_pvTextTop = (int)(t * maxTop + 0.5);
                RECT v = PvViewRect();
                InvalidateRect(hwnd, &v, FALSE);
            }
            return 0;
        }

        int h = 0;
        RECT o = PvOpenRect(), c = PvCloseRect();
        if (PtInRect(&o, pt)) h = 1;
        else if (PtInRect(&c, pt)) h = 2;
        if (h != g_pvHover)
        {
            g_pvHover = h;
            InflateRect(&o, 1, 1);
            InflateRect(&c, 1, 1);
            InvalidateRect(hwnd, &o, FALSE);
            InvalidateRect(hwnd, &c, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_MOUSELEAVE:
        if (g_pvDrag == 0)
        {
            g_pvHover = 0;
            RECT o = PvOpenRect(), c = PvCloseRect();
            InflateRect(&o, 1, 1);
            InflateRect(&c, 1, 1);
            InvalidateRect(hwnd, &o, FALSE);
            InvalidateRect(hwnd, &c, FALSE);
        }
        return 0;

    case WM_LBUTTONUP:
        if (g_pvDrag)
        {
            g_pvDrag = 0;
            ReleaseCapture();
            RECT lr = PvListRect(), v = PvViewRect();
            InvalidateRect(hwnd, &lr, FALSE);
            InvalidateRect(hwnd, &v, FALSE);
        }
        return 0;

    case WM_MOUSEWHEEL:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };   // 屏幕坐标
        ScreenToClient(hwnd, &pt);
        int step = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -3 : 3;
        RECT lr = PvListRect(), vr = PvViewRect();
        if (PtInRect(&lr, pt) && (int)g_pvNames.size() > PvListRows())
        {
            g_pvListTop += step;
            InvalidateRect(hwnd, &lr, FALSE);
        }
        else if (PtInRect(&vr, pt) && !g_pvShowImg && PvTextMaxTop() > 0)
        {
            g_pvTextTop += step * PvLineH();
            InvalidateRect(hwnd, &vr, FALSE);
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (wp == VK_DOWN || wp == VK_UP)
        {
            if (!g_pvNames.empty())
            {
                int step = (wp == VK_DOWN) ? 1 : -1;
                int n = (int)g_pvNames.size();
                int s = g_pvSel < 0 ? 0 : g_pvSel;
                s += step;
                if (s < 0) s = 0;
                if (s >= n) s = n - 1;
                if (s != g_pvSel)
                {
                    g_pvSel = s;
                    if (g_pvSel < g_pvListTop) g_pvListTop = g_pvSel;
                    if (g_pvSel >= g_pvListTop + PvListRows()) g_pvListTop = g_pvSel - PvListRows() + 1;
                    RECT lr = PvListRect();
                    InvalidateRect(hwnd, &lr, FALSE);
                    LoadPreviewEntry();
                }
            }
            return 0;
        }
        if (wp == VK_PRIOR || wp == VK_NEXT)
        {
            RECT vr = PvViewRect();
            int page = (vr.bottom - vr.top) / PvLineH();
            g_pvTextTop += (wp == VK_NEXT ? page : -page) * PvLineH();
            InvalidateRect(hwnd, &vr, FALSE);
            return 0;
        }
        return 0;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        RECT o = PvOpenRect(), c = PvCloseRect(), lr = PvListRect(), vr = PvViewRect();

        if (PtInRect(&o, pt))
        {
            if (!g_pvCurrent.empty() && Exists(fs::path(g_pvCurrent)))
            {
                // 没有扫描结果就先扫一遍；扫出威胁要连问两次，第二次点「是」才放行
                if (g_pvScan != 0 && g_pvScan != 2 && g_pvScan != 3)
                    PvScanCurrent();

                if (g_pvScan == 5)
                {
                    if (MessageBoxW(hwnd, Tr(L"这个文件可能有害，仍要打开吗？"), Tr(L"病毒扫描"),
                                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
                        return 0;
                    if (MessageBoxW(hwnd, Tr(L"再确认一次：真的要用系统程序运行它吗？"), Tr(L"再次确认"),
                                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
                        return 0;
                }

                ShellExecuteW(nullptr, L"open", g_pvCurrent.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            return 0;
        }
        if (PtInRect(&c, pt))
        {
            DestroyWindow(hwnd);
            return 0;
        }

        if (PtInRect(&lr, pt))
        {
            int rows = PvListRows();
            int total = (int)g_pvNames.size();

            if (total > rows && pt.x >= lr.right - S(14))
            {
                RECT track = PvListTrack();
                RECT th = PvThumb(track, total, rows, g_pvListTop);
                if (PtInRect(&th, pt))
                {
                    g_pvDrag = 1;
                    g_pvDragOff = pt.y - th.top;
                    SetCapture(hwnd);
                }
                else
                {
                    g_pvListTop += (pt.y < th.top) ? -rows : rows;
                    InvalidateRect(hwnd, &lr, FALSE);
                }
                return 0;
            }

            int idx = g_pvListTop + (pt.y - (lr.top + S(4))) / PvRowH();
            if (idx >= 0 && idx < total && idx != g_pvSel)
            {
                g_pvSel = idx;
                InvalidateRect(hwnd, &lr, FALSE);
                LoadPreviewEntry();
                InvalidateRect(hwnd, &lr, FALSE);
            }
            return 0;
        }

        if (PtInRect(&vr, pt) && !g_pvShowImg && PvTextMaxTop() > 0 && pt.x >= vr.right - S(14))
        {
            RECT track = PvTextTrack();
            int viewH = PvTextInner().bottom - PvTextInner().top;
            RECT th = PvThumb(track, (int)g_pvLines.size() * PvLineH(), viewH, g_pvTextTop);
            if (PtInRect(&th, pt))
            {
                g_pvDrag = 2;
                g_pvDragOff = pt.y - th.top;
                SetCapture(hwnd);
            }
            else
            {
                g_pvTextTop += (pt.y < th.top) ? -viewH : viewH;
                InvalidateRect(hwnd, &vr, FALSE);
            }
        }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        if (g_pvImg) { delete g_pvImg; g_pvImg = nullptr; }
        g_pvShowImg = false;
        if (!g_pvTmp.empty())
        {
            std::error_code ec;
            fs::remove_all(g_pvTmp, ec);
            g_pvTmp.clear();
        }
        g_pvWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 列表和文本控件被系统重画时会先擦一遍背景，那一下就是「闪」。
// 接管它们的消息，自己只填一次底色，不让系统擦除。
static WNDPROC g_pvListOld = nullptr;
static WNDPROC g_pvEditOld = nullptr;

static LRESULT CALLBACK PvListWndProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND)
    {
        HDC dc = (HDC)w;
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(dc, &rc, g_brPanel2);
        return 1;
    }
    return CallWindowProcW(g_pvListOld, h, m, w, l);
}

static LRESULT CALLBACK PvEditWndProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND)
    {
        HDC dc = (HDC)w;
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(dc, &rc, g_brPanel2);
        return 1;
    }
    return CallWindowProcW(g_pvEditOld, h, m, w, l);
}

// 只把「内容区 + 扫描状态」刷一遍，不整窗重画
static void PvInvalidateBody()
{
    if (!g_pvWnd) return;
    RECT v = PvViewRect(), s = PvStatusRect();
    InflateRect(&v, 2, 2);
    InflateRect(&s, 2, 2);
    InvalidateRect(g_pvWnd, &v, FALSE);
    InvalidateRect(g_pvWnd, &s, FALSE);
}

static void OpenPreview()
{
    if (g_items.empty())
    {
        SetStatus(Tr(L"请先选择或拖入一个文件／文件夹"));
        return;
    }
    std::error_code ec;
    if (fs::is_directory(fs::path(g_items[0]), ec))
    {
        SetStatus(Tr(L"文件夹没法预览，选一个文件或压缩包吧"));
        return;
    }

    if (g_pvWnd)
    {
        SetForegroundWindow(g_pvWnd);
        return;
    }

    g_pvNames.clear();
    g_pvArchive.clear();
    g_pvFile.clear();
    g_pvCurrent.clear();
    g_pvInfo.clear();
    g_pvHover = 0;
    if (g_pvImg) { delete g_pvImg; g_pvImg = nullptr; }
    g_pvShowImg = false;

    wstring filePath = g_items[0];
    wstring tar = FindTar();

    // 先当压缩包试试，读不出来就当普通文件预览
    if (!tar.empty())
    {
        wstring cmd = Quote(tar) + L" -tf " + Quote(filePath);
        if (!g_password.empty())
            cmd += L" --passphrase " + Quote(g_password);
        int code = -1;
        wstring out;
        if (RunHidden(cmd, code, out) && code == 0 && !out.empty())
        {
            wstring cur;
            for (wchar_t ch : out)
            {
                if (ch == L'\n') { if (!cur.empty()) { g_pvNames.push_back(cur); cur.clear(); } }
                else if (ch != L'\r') cur += ch;
            }
            if (!cur.empty()) g_pvNames.push_back(cur);

            if (!g_pvNames.empty() && g_pvNames.size() <= 20000)
            {
                g_pvArchive = filePath;
                wchar_t tmp[MAX_PATH] = {};
                GetTempPathW(MAX_PATH, tmp);
                g_pvTmp = fs::path(tmp) / (L"XiaoChenZip-preview-" + std::to_wstring(GetTickCount64()));
                fs::create_directories(g_pvTmp, ec);
            }
        }
    }

    if (g_pvArchive.empty())
    {
        g_pvFile = filePath;
        g_pvNames.push_back(fs::path(filePath).filename().wstring());
    }

    HINSTANCE hinst = GetModuleHandleW(nullptr);
    if (!g_pvClassReady)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = PvProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipPreview";
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        g_pvClassReady = true;
    }

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT wr{ 0, 0, S(PV_W), S(PV_H) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;

    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    g_pvWnd = CreateWindowExW(0, L"XiaoChenZipPreview", Tr(L"文件预览"), style, x, y, w, h,
                              g_hwnd, nullptr, hinst, nullptr);
    if (!g_pvWnd)
    {
        if (!g_pvTmp.empty()) { fs::remove_all(g_pvTmp, ec); g_pvTmp.clear(); }
        return;
    }

    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(g_pvWnd, 20, &darkTitle, sizeof(darkTitle));

    g_pvList = nullptr;
    g_pvEdit = nullptr;
    g_pvText.clear();
    g_pvLines.clear();
    g_pvTextTop = 0;
    g_pvDrag = 0;

    g_pvListTop = 0;
    g_pvSel = g_pvNames.empty() ? -1 : 0;

    if (!g_pvNames.empty())
        LoadPreviewEntry();

    ShowWindow(g_pvWnd, SW_SHOW);
    UpdateWindow(g_pvWnd);
    SetFocus(g_pvWnd);

    EnableWindow(g_hwnd, FALSE);

    MSG msg;
    while (g_pvWnd && GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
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

// ---------------------------------------------------------------- 卸载
// 不用 Inno 自带的卸载引擎（那个 unins000.exe 有 4 MB 多），改成程序自己卸

static bool IsElevatedNow()
{
    BOOL adm = FALSE;
    PSID sid = nullptr;
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
                                 0, 0, 0, 0, 0, 0, &sid))
    {
        CheckTokenMembership(nullptr, sid, &adm);
        FreeSid(sid);
    }
    return adm != FALSE;
}

static bool DirWritableNow(const fs::path& dir)
{
    fs::path probe = dir / L"__xz_probe.tmp";
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(h);
    return true;
}

static int RunUninstall(bool quiet)
{
    wstring self = ExePath();
    fs::path selfPath(self);
    fs::path dir = selfPath.parent_path();

    // 装在 Program Files 下要提权才能删；装在用户目录就直接干
    if (!IsElevatedNow() && !DirWritableNow(dir))
    {
        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.lpVerb = L"runas";
        sei.lpFile = self.c_str();
        sei.lpParameters = quiet ? L"-uninstall -quiet" : L"-uninstall";
        sei.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&sei))
            return 0;      // 用户点了 UAC 的「否」
        return 0;
    }

    if (!quiet)
    {
        wstring msg = Tr(L"确定要卸载 XiaoChen Zip 吗？\n\n程序文件、开始菜单和桌面快捷方式、文件关联都会清掉，设置文件也一起删除。");
        if (MessageBoxW(nullptr, msg.c_str(), L"XiaoChen Zip",
                        MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return 0;
    }

    // 1) 快捷方式
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, buf)))
        DeleteFileW((fs::path(buf) / L"XiaoChen Zip.lnk").c_str());
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, buf)))
    {
        std::error_code ec;
        fs::remove_all(fs::path(buf) / L"XiaoChen Zip", ec);
    }

    // 2) 文件关联（右键「打开方式」/「解压到当前文件夹」）
    ApplyAssoc(false);

    // 3) 注册表：自己的键 + 控制面板的卸载项（HKLM / HKCU 都清，装哪都干净）
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\XiaoChen Zip");
    RegDeleteTreeW(HKEY_LOCAL_MACHINE,
                   L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{DC745778-082C-4E80-9E52-91E668519490}_is1");
    RegDeleteTreeW(HKEY_CURRENT_USER,
                   L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{DC745778-082C-4E80-9E52-91E668519490}_is1");

    // 3.5) 装过的发布者证书也撤掉（装的时候进了「受信任根」和「受信任发布者」，
    //      卸干净就别在系统里留一个没人用的信任项）。要写系统存储，所以走一次提权，
    //      用户点「否」或者本来就没装过，都直接跳过，不拦着卸载。
    {
        wstring ccmd = L"/c certutil -delstore -f Root xiaochenky.com >nul 2>nul & "
                       L"certutil -delstore -f TrustedPublisher xiaochenky.com >nul 2>nul";
        SHELLEXECUTEINFOW ci{};
        ci.cbSize = sizeof(ci);
        ci.fMask = SEE_MASK_NOCLOSEPROCESS;
        ci.lpVerb = L"runas";
        ci.lpFile = L"cmd.exe";
        ci.lpParameters = ccmd.c_str();
        ci.nShow = SW_HIDE;
        if (ShellExecuteExW(&ci) && ci.hProcess)
        {
            WaitForSingleObject(ci.hProcess, 15000);
            CloseHandle(ci.hProcess);
        }
    }

    // 4) 设置文件
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, buf)))
    {
        std::error_code ec;
        fs::remove_all(fs::path(buf) / L"XiaoChen Zip", ec);
    }

    // 5) 程序目录里除自己以外的所有东西
    std::error_code ec;
    for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); )
    {
        std::error_code ec2;
        if (_wcsicmp(it->path().c_str(), self.c_str()) != 0)
            fs::remove_all(it->path(), ec2);
        it.increment(ec2);
    }

    if (!quiet)
        MessageBoxW(nullptr, Tr(L"卸载完成。"), L"XiaoChen Zip", MB_ICONINFORMATION | MB_OK);

    // 6) 让 cmd 等一秒，把这支 exe 和空目录删掉。
    //    注意必须先 cd 到 Windows 目录：双击卸载时进程的工作目录就是安装目录，
    //    cmd 继承过去就把自己要删的目录占住了，rmdir 一定失败，留下一个空文件夹。
    //    删目录要重试几次：主程序刚退出时可能还被 Defender 扫描锁着，一次 rmdir 会漏。
    wchar_t winDir[MAX_PATH] = {};
    if (!GetWindowsDirectoryW(winDir, MAX_PATH)) wcscpy_s(winDir, L"C:\\Windows");
    wstring cmd = L"/c cd /d \"" + wstring(winDir) + L"\" & ping -n 3 127.0.0.1 >nul & del /f /q \"" +
                  self + L"\"";
    for (int i = 0; i < 5; ++i)
        cmd += L" & rmdir /s /q \"" + dir.wstring() + L"\" & ping -n 3 127.0.0.1 >nul";
    ShellExecuteW(nullptr, L"open", L"cmd.exe", cmd.c_str(), winDir, SW_HIDE);
    return 0;
}

// ---------------------------------------------------------------- 安装程序
// 不用 Inno Setup：安装包就是本程序自己（用 XZ_SETUP 宏编出来的那一份）。
// 双击进安装向导，装完把自身复制到目标目录，卸载仍然走 -uninstall。
// 这样安装包 ≈ 程序本体大小（不到 600 KB），不带任何第三方安装引擎。

#ifdef XZ_SETUP

static const wchar_t* kUninstSub =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{DC745778-082C-4E80-9E52-91E668519490}_is1";

static wstring RegStr(HKEY root, const wchar_t* sub, const wchar_t* name)
{
    HKEY k = nullptr;
    wstring out;
    if (RegOpenKeyExW(root, sub, 0, KEY_READ, &k) == ERROR_SUCCESS)
    {
        wchar_t buf[1024] = {};
        DWORD sz = sizeof(buf) - sizeof(wchar_t), type = 0;
        if (RegQueryValueExW(k, name, nullptr, &type, (LPBYTE)buf, &sz) == ERROR_SUCCESS)
            out = buf;
        RegCloseKey(k);
    }
    return out;
}

static wstring DefaultInstallDir()
{
    wchar_t buf[MAX_PATH] = {};
    if (SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILES, nullptr, 0, buf) == S_OK && buf[0])
        return (fs::path(buf) / L"XiaoChen Zip").wstring();
    return L"C:\\Program Files\\XiaoChen Zip";
}

static wstring NormDir(wstring s)
{
    for (auto& c : s) c = towlower(c);
    while (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    return s;
}

// 自己就躺在安装目录里 → 这是装好的程序，不是安装包
// 注意：HKLM 和 HKCU 都要看。机器上可能同时存在两份安装（一份在 Program Files，
// 一份在用户目录），只读 HKLM 会把装在用户目录的那份误判成「安装包」。
static bool InInstallDir()
{
    wstring self = NormDir(fs::path(ExePath()).parent_path().wstring());
    if (self == NormDir(DefaultInstallDir())) return true;

    const HKEY roots[2] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    for (HKEY r : roots)
    {
        wstring reg = RegStr(r, kUninstSub, L"InstallLocation");
        if (!reg.empty() && self == NormDir(reg)) return true;
    }
    return false;
}

static bool MakeShortcut(const wstring& lnk, const wstring& target, const wstring& args,
                         const wstring& desc, const wstring& workdir)
{
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IShellLinkW, (void**)&sl)))
        return false;
    sl->SetPath(target.c_str());
    sl->SetArguments(args.c_str());
    sl->SetDescription(desc.c_str());
    if (!workdir.empty()) sl->SetWorkingDirectory(workdir.c_str());
    sl->SetIconLocation(target.c_str(), 0);

    IPersistFile* pf = nullptr;
    bool ok = false;
    if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf)))
    {
        ok = SUCCEEDED(pf->Save(lnk.c_str(), TRUE));
        pf->Release();
    }
    sl->Release();
    return ok;
}

// 把编进资源里的「使用说明」写出来
static bool WriteReadme(const fs::path& dir)
{
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(2), RT_RCDATA);
    if (!r) return false;
    HGLOBAL g = LoadResource(nullptr, r);
    DWORD sz = SizeofResource(nullptr, r);
    const void* p = g ? LockResource(g) : nullptr;
    if (!p || !sz) return false;
    HANDLE h = CreateFileW((dir / L"使用说明.txt").c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    BOOL ok = WriteFile(h, p, sz, &wrote, nullptr);
    CloseHandle(h);
    return ok && wrote == sz;
}

// 把编进资源里的「程序本体」写到安装目录。
// 这份本体是独立编出来的绿色版（已签名、正常箱子图标），不是安装器自己，
// 所以装完之后双击它看到的是程序，而不是又一个安装包。
static bool WritePayload(const fs::path& dir)
{
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(4), RT_RCDATA);
    if (!r) return false;
    HGLOBAL g = LoadResource(nullptr, r);
    DWORD sz = SizeofResource(nullptr, r);
    const void* p = g ? LockResource(g) : nullptr;
    if (!p || sz < 1024) return false;      // 明显不对，别往盘上写半截文件

    fs::path out = dir / L"XiaoChen Zip.exe";
    HANDLE h = CreateFileW(out.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    BOOL ok = WriteFile(h, p, sz, &wrote, nullptr);
    CloseHandle(h);
    if (!(ok && wrote == sz))
    {
        DeleteFileW(out.c_str());
        return false;
    }
    return true;
}

// 把编进资源里的「卸载程序」写出来。
// 这个 uninst.exe 是单独的工程（..\Uninst）编出来的，只有一百来 KB，
// 干的事就是问一句「真要卸吗」，然后把清理交给主程序的 -uninstall。
static bool WriteUninst(const fs::path& dir)
{
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(3), RT_RCDATA);
    if (!r) return false;
    HGLOBAL g = LoadResource(nullptr, r);
    DWORD sz = SizeofResource(nullptr, r);
    const void* p = g ? LockResource(g) : nullptr;
    if (!p || !sz) return false;

    fs::path out = dir / L"uninst.exe";
    HANDLE h = CreateFileW(out.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    BOOL ok = WriteFile(h, p, sz, &wrote, nullptr);
    CloseHandle(h);
    if (!(ok && wrote == sz))
    {
        DeleteFileW(out.c_str());
        return false;
    }
    return true;
}

static bool RegSetStr(HKEY root, const wchar_t* sub, const wchar_t* name, const wstring& val)
{
    HKEY k = nullptr;
    if (RegCreateKeyExW(root, sub, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS)
        return false;
    LONG rc = RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(),
                             (DWORD)((val.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    return rc == ERROR_SUCCESS;
}

static bool RegSetDword(HKEY root, const wchar_t* sub, const wchar_t* name, DWORD val)
{
    HKEY k = nullptr;
    if (RegCreateKeyExW(root, sub, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS)
        return false;
    LONG rc = RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&val, sizeof(val));
    RegCloseKey(k);
    return rc == ERROR_SUCCESS;
}

// 真正干活的部分。返回空串＝成功，否则是给人看的原因
static wstring DoInstall(const wstring& dirIn)
{
    fs::path dir(dirIn);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec)
        return FmtS(Tr(L"建不出安装目录：%s"), { dir.wstring() });

    wstring self = ExePath();
    fs::path target = dir / L"XiaoChen Zip.exe";

    // 优先释放安装包里那份「干净的程序本体」（绿色版，已签名）：
    // 它的图标是正常的单箱子，装到目录里才像程序；
    // 而安装包自己（也就是现在这个进程）图标是「箱子里套箱子」，专门用来区分。
    // 老构建里没有这份资源时，退回到「复制自己」。
    bool placed = WritePayload(dir);
    if (!placed && _wcsicmp(self.c_str(), target.c_str()) != 0)
    {
        if (!CopyFileW(self.c_str(), target.c_str(), FALSE))
            return FmtS(Tr(L"复制程序失败（错误码 %s），换个文件夹试试"),
                        { std::to_wstring(GetLastError()) });
    }

    WriteReadme(dir);       // 说明写不出来不算致命
    bool hasUninst = WriteUninst(dir);   // 卸载程序尽量写，写不出来就把注册表指回主程序

    // 覆盖安装老版本（Inno 时代留下的）时，把那个 4 MB 多的卸载器顺手清掉
    const wchar_t* stale[] = { L"unins000.exe", L"unins000.dat", L"unins000.msg", L"unins001.exe" };
    for (auto n : stale)
        DeleteFileW((dir / n).c_str());

    wchar_t buf[MAX_PATH] = {};
    wstring exe = target.wstring();
    wstring wd = dir.wstring();
    wstring uninstExe = hasUninst ? (dir / L"uninst.exe").wstring() : exe;
    wstring uninstArgs = hasUninst ? wstring() : wstring(L" -uninstall");

    if (SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, buf) == S_OK)
        MakeShortcut((fs::path(buf) / L"XiaoChen Zip.lnk").wstring(), exe, L"", L"XiaoChen Zip", wd);

    if (SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, buf) == S_OK)
    {
        fs::path grp = fs::path(buf) / L"XiaoChen Zip";
        fs::create_directories(grp, ec);
        MakeShortcut((grp / L"XiaoChen Zip.lnk").wstring(), exe, L"", L"XiaoChen Zip", wd);
        MakeShortcut((grp / L"使用说明.lnk").wstring(), (dir / L"使用说明.txt").wstring(), L"",
                     L"使用说明", wd);
        MakeShortcut((grp / L"卸载 XiaoChen Zip.lnk").wstring(), uninstExe, uninstArgs,
                     L"卸载 XiaoChen Zip", wd);
    }

    // 关联要指向「装到目录里的程序」，不能指向安装包自己——
    // 以前这里用的是 ExePath()，装完双击压缩包会把安装包调起来弹安装向导。
    ApplyAssoc(true, target.wstring());

    HKEY root = IsElevatedNow() ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    RegSetStr(root, kUninstSub, L"DisplayName", L"XiaoChen Zip");
    RegSetStr(root, kUninstSub, L"DisplayVersion", kAppVer);
    RegSetStr(root, kUninstSub, L"Publisher", L"XiaoChen");
    RegSetStr(root, kUninstSub, L"DisplayIcon", exe);
    RegSetStr(root, kUninstSub, L"InstallLocation", wd);
    RegSetStr(root, kUninstSub, L"UninstallString", L"\"" + uninstExe + L"\"" + uninstArgs);
    RegSetStr(root, kUninstSub, L"QuietUninstallString",
              L"\"" + uninstExe + L"\"" + uninstArgs + L" -quiet");
    RegSetDword(root, kUninstSub, L"NoModify", 1);
    RegSetDword(root, kUninstSub, L"NoRepair", 1);
    RegSetDword(root, kUninstSub, L"EstimatedSize", 700);
    return wstring();
}

// ---- 安装向导界面

static HWND    g_insWnd = nullptr;
static HWND    g_insEdit = nullptr;
static WNDPROC g_insEditOld = nullptr;
static bool    g_insClassReady = false;
static int     g_insState = 0;      // 0 准备 / 1 安装中 / 2 完成 / 3 失败
static int     g_insPhase = 0;
static int     g_insHover = 0;      // 1 浏览 / 2 安装 / 3 取消
static wstring g_insErr;
static wstring g_insDir;            // 装完之后记着装到哪儿
static const int INS_W = 520;
static const int INS_H = 316;

static RECT InsEditRect()   { return RECT{ S(100), S(102), S(404), S(134) }; }
static RECT InsBrowseRect() { return RECT{ S(412), S(102), S(492), S(134) }; }
static RECT InsBarRect()    { return RECT{ S(28), S(190), S(492), S(198) }; }
static RECT InsCancelRect() { return RECT{ S(292), S(258), S(384), S(296) }; }
static RECT InsGoRect()     { return RECT{ S(396), S(258), S(492), S(296) }; }

static void PaintIns(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);

    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    DrawTextIn(dc, Tr(L"安装 XiaoChen Zip"), RECT{ S(28), S(16), S(492), S(54) },
               g_fSetTitle, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    DrawTextIn(dc, FmtS(Tr(L"版本 v%s · 轻量压缩工具，一会儿就好"), { wstring(kAppVer) }),
               RECT{ S(28), S(56), S(492), S(80) }, g_fSub, C_SUB,
               DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    bool done = (g_insState == 2);
    bool busy = (g_insState == 1);

    if (!done)
    {
        DrawTextIn(dc, Tr(L"安装到："), RECT{ S(28), S(102), S(96), S(134) }, g_fLabel, C_TEXT,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        RECT box = InsEditRect();
        InflateRect(&box, S(2), S(2));
        FillRound(dc, box, S(6), C_PANEL2);
        StrokeRound(dc, box, S(6), C_BORDER, 1);

        RECT b = InsBrowseRect();
        bool hot = (g_insHover == 1 && !busy);
        FillRound(dc, b, S(8), hot ? C_HOVER : C_PANEL);
        StrokeRound(dc, b, S(8), hot ? C_ACCENT : C_BORDER, 1);
        DrawTextIn(dc, Tr(L"浏览…"), b, g_fBtn, busy ? C_SUB : C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        DrawTextIn(dc, Tr(L"会创建桌面和开始菜单快捷方式，并注册压缩包的右键打开方式"),
                   RECT{ S(28), S(142), S(492), S(162) }, g_fCardSub, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }

    if (busy)
    {
        RECT bar = InsBarRect();
        FillRound(dc, bar, S(4), C_PANEL2);
        int full = bar.right - bar.left;
        int seg = full / 4;
        int travel = full - seg;
        int p = g_insPhase % (travel * 2);
        if (p > travel) p = travel * 2 - p;
        RECT run{ bar.left + p, bar.top, bar.left + p + seg, bar.bottom };
        FillRound(dc, run, S(4), C_ACCENT);

        DrawTextIn(dc, Tr(L"正在安装，请稍等..."), RECT{ S(28), S(206), S(492), S(228) },
                   g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }
    else if (g_insState == 2)
    {
        DrawTextIn(dc, Tr(L"安装完成"), RECT{ S(28), S(150), S(492), S(196) },
                   g_fCard, C_OK, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        DrawTextIn(dc, FmtS(Tr(L"已经装到 %s"), { ShortName(g_insDir, 56) }),
                   RECT{ S(28), S(200), S(492), S(224) }, g_fCardSub, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        DrawTextIn(dc, Tr(L"桌面和开始菜单里都有入口，控制面板里也能卸载"),
                   RECT{ S(28), S(226), S(492), S(248) }, g_fCardSub, C_SUB,
                   DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }
    else if (g_insState == 3)
    {
        DrawTextIn(dc, Tr(L"安装没成功"), RECT{ S(28), S(180), S(492), S(212) },
                   g_fCard, RGB(248, 113, 113), DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        DrawTextIn(dc, ShortName(g_insErr, 70), RECT{ S(28), S(214), S(492), S(238) },
                   g_fCardSub, C_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }

    {
        RECT rCancel = InsCancelRect();
        FillRound(dc, rCancel, S(8), g_insHover == 3 ? C_HOVER : C_PANEL);
        StrokeRound(dc, rCancel, S(8), C_BORDER, 1);
        DrawTextIn(dc, busy ? Tr(L"取消") : (done ? Tr(L"关闭") : Tr(L"取消")),
                   rCancel, g_fBtn, busy ? C_SUB : C_TEXT,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);

        RECT rGo = InsGoRect();
        bool canGo = !busy;
        COLORREF fill = canGo ? (g_insHover == 2 ? C_ACCENT_HI : C_ACCENT) : C_DISABLED;
        FillRound(dc, rGo, S(8), fill);
        DrawTextIn(dc, busy ? Tr(L"安装中...") : (done ? Tr(L"完成") : Tr(L"安装")),
                   rGo, g_fBtn, canGo ? RGB(255, 255, 255) : C_SUB,
                   DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }

    EndPaint(hwnd, &ps);
}

static int InsHitTest(POINT pt)
{
    RECT b = InsBrowseRect(), g = InsGoRect(), c = InsCancelRect();
    if (PtInRect(&b, pt)) return 1;
    if (PtInRect(&g, pt)) return 2;
    if (PtInRect(&c, pt)) return 3;
    return 0;
}

static void InsBrowse(HWND owner)
{
    BROWSEINFOW bi{};
    bi.hwndOwner = owner;
    bi.lpszTitle = Tr(L"装到哪个文件夹");
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (idl)
    {
        wchar_t buf[MAX_PATH * 2] = {};
        if (SHGetPathFromIDListW(idl, buf) && g_insEdit)
            SetWindowTextW(g_insEdit, buf);
        CoTaskMemFree(idl);
    }
}

static void InsBegin()
{
    if (g_insState == 1 || g_insState == 2) return;

    wchar_t buf[MAX_PATH * 2] = {};
    if (g_insEdit) GetWindowTextW(g_insEdit, buf, MAX_PATH * 2);
    wstring dir = buf;
    if (dir.empty()) dir = DefaultInstallDir();

    if (g_insEdit) EnableWindow(g_insEdit, FALSE);
    g_insState = 1;
    g_insErr.clear();
    InvalidateRect(g_insWnd, nullptr, FALSE);

    std::thread([dir]()
    {
        wstring err = DoInstall(dir);
        g_insErr = err;
        g_insDir = dir;
        PostMessageW(g_insWnd, WM_APP_DONE, (WPARAM)(err.empty() ? 1 : 0), 0);
    }).detach();
}

static LRESULT CALLBACK InsEditProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_KEYDOWN && w == VK_RETURN)
    {
        InsBegin();
        return 0;
    }
    return CallWindowProcW(g_insEditOld, h, m, w, l);
}

static LRESULT CALLBACK InsProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
        SetTimer(hwnd, 1, 30, nullptr);
        return 0;

    case WM_PAINT:
        PaintIns(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL2);
        return (LRESULT)g_brPanel2;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = InsHitTest(pt);
        if (hit != g_insHover)
        {
            g_insHover = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, hit ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_MOUSELEAVE:
        g_insHover = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = InsHitTest(pt);
        if (hit == 1) { if (g_insState == 0 || g_insState == 3) InsBrowse(hwnd); }
        else if (hit == 2)
        {
            if (g_insState == 2)
            {
                // 「完成」：先把装好的程序拉起来，再关窗
                wstring exe = (fs::path(g_insDir) / L"XiaoChen Zip.exe").wstring();
                if (fs::exists(fs::path(exe)))
                {
                    SHELLEXECUTEINFOW sei{};
                    sei.cbSize = sizeof(sei);
                    sei.lpFile = exe.c_str();
                    sei.nShow = SW_SHOWNORMAL;
                    ShellExecuteExW(&sei);
                }
                DestroyWindow(hwnd);
            }
            else InsBegin();
        }
        else if (hit == 3)
        {
            if (g_insState == 2) DestroyWindow(hwnd);
            else if (g_insState == 0 || g_insState == 3) DestroyWindow(hwnd);
            // 安装中不给关，避免半截文件
        }
        return 0;
    }

    case WM_TIMER:
        if (wp == 1 && g_insState == 1)
        {
            ++g_insPhase;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_APP_DONE:
    {
        g_insState = (wp == 1) ? 2 : 3;
        if (g_insEdit) EnableWindow(g_insEdit, g_insState == 3);
        InvalidateRect(hwnd, nullptr, FALSE);
        UpdateWindow(hwnd);
        return 0;
    }

    case WM_CLOSE:
        if (g_insState == 1) return 0;      // 装着呢，别让人中途关掉
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        g_insWnd = nullptr;
        g_insEdit = nullptr;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int RunSetup(const wstring& presetDir)
{
    g_guiMode = true;
    g_quiet = true;
    g_insState = 0;
    g_insPhase = 0;
    g_insHover = 0;
    g_insErr.clear();

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    HINSTANCE hinst = GetModuleHandleW(nullptr);

    g_themeMode = g_cfg.theme;
    ResolveThemeFromSetting();

    g_brBg = CreateSolidBrush(C_BG);
    g_brPanel = CreateSolidBrush(C_PANEL);
    g_brPanel2 = CreateSolidBrush(C_PANEL2);

    if (!g_insClassReady)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = InsProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g_brBg;
        wc.lpszClassName = L"XiaoChenZipSetup";
        HICON appIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        wc.hIcon = appIcon ? appIcon : LoadIconW(nullptr, IDI_APPLICATION);
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);
        g_insClassReady = true;
    }

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT wr{ 0, 0, S(INS_W), S(INS_H) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    g_insWnd = CreateWindowExW(0, L"XiaoChenZipSetup", Tr(L"安装 XiaoChen Zip"), style,
                               x, y, w, h, nullptr, nullptr, hinst, nullptr);
    if (!g_insWnd)
        return 1;

    BOOL darkTitle = TRUE;
    DwmSetWindowAttribute(g_insWnd, 20, &darkTitle, sizeof(darkTitle));

    CreateFonts();
    g_hwnd = g_insWnd;

    RECT er = InsEditRect();
    g_insEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                er.left + S(8), er.top + S(3), (er.right - er.left) - S(16), S(24),
                                g_insWnd, (HMENU)81, hinst, nullptr);
    if (g_insEdit)
    {
        SendMessageW(g_insEdit, WM_SETFONT, (WPARAM)g_fLabel, TRUE);
        SetWindowTextW(g_insEdit,
                       (presetDir.empty() ? DefaultInstallDir() : presetDir).c_str());
        g_insEditOld = (WNDPROC)SetWindowLongPtrW(g_insEdit, GWLP_WNDPROC, (LONG_PTR)InsEditProc);
    }

    ShowWindow(g_insWnd, SW_SHOW);
    UpdateWindow(g_insWnd);
    if (g_insEdit) SetFocus(g_insEdit);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return 0;
}

#endif // XZ_SETUP

// ---------------------------------------------------------------- 单实例
// 以前每点一次程序就多一个后台进程，托盘里越堆越多。现在先看有没有已经开着的：
// 有就把那个叫到前面来（顺便把要找开的包递过去），自己悄悄退出。

static bool IsOurMainWindow(HWND h)
{
    wchar_t cls[64] = {};
    if (!GetClassNameW(h, cls, 64)) return false;
    if (wcscmp(cls, L"XiaoChenZipWindow") != 0) return false;

    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid || pid == GetCurrentProcessId()) return false;

    // 类名已经够独特了，再核一下进程映像名，防止认错别人的窗口
    HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!ph) return true;
    wchar_t path[MAX_PATH] = {};
    DWORD n = MAX_PATH;
    bool same = false;
    if (QueryFullProcessImageNameW(ph, 0, path, &n))
    {
        wstring p = path;
        for (auto& c : p) c = towlower(c);
        const wstring tail = L"xiaochen zip.exe";
        same = p.size() >= tail.size() && p.compare(p.size() - tail.size(), tail.size(), tail) == 0;
    }
    CloseHandle(ph);
    return same;
}

struct MainFindCtx { HWND out; };

static BOOL CALLBACK MainFindProc(HWND h, LPARAM lp)
{
    if (IsOurMainWindow(h))
    {
        ((MainFindCtx*)lp)->out = h;
        return FALSE;
    }
    return TRUE;
}

static HWND FindRunningInstance()
{
    MainFindCtx c{ nullptr };
    EnumWindows(MainFindProc, (LPARAM)&c);
    return c.out;
}

static void ForceForeground(HWND h)
{
    if (!h) return;

    HWND fg = GetForegroundWindow();
    DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD myThread = GetCurrentThreadId();
    bool attached = false;
    if (fgThread && fgThread != myThread)
        attached = AttachThreadInput(myThread, fgThread, TRUE) != FALSE;

    ShowWindow(h, SW_SHOW);
    if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
    SetForegroundWindow(h);
    BringWindowToTop(h);

    if (attached) AttachThreadInput(myThread, fgThread, FALSE);

    if (GetForegroundWindow() != h)
    {
        FLASHWINFO fi{ sizeof(fi), h, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0 };
        FlashWindowEx(&fi);
    }
}

static bool HandOffToRunning(const wstring& fileArg)
{
    HWND h = FindRunningInstance();
    if (!h) return false;

    if (!fileArg.empty())
    {
        std::string u8 = U8OfWide(fileArg);
        std::vector<char> buf(u8.begin(), u8.end());
        buf.push_back('\0');
        COPYDATASTRUCT cd{};
        cd.dwData = kCopyDataMagic;
        cd.cbData = (DWORD)buf.size();
        cd.lpData = buf.data();
        DWORD_PTR r = 0;
        SendMessageTimeoutW(h, WM_COPYDATA, 0, (LPARAM)&cd,
                            SMTO_ABORTIFHUNG | SMTO_BLOCK, 3000, &r);
    }

    DWORD_PTR r2 = 0;
    SendMessageTimeoutW(h, WM_SHOWME, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 3000, &r2);
    ForceForeground(h);
    return true;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

#ifdef XZ_SETUP
    // ---- 安装包入口：不在安装目录里就当安装向导跑，装好了就变回普通程序
    {
        int n = 0;
        wchar_t** av = CommandLineToArgvW(GetCommandLineW(), &n);
        bool argInstall = false, argQuiet = false, argUninstall = false;
        wstring dirArg;
        if (av)
        {
            for (int i = 1; i < n; ++i)
            {
                if (_wcsicmp(av[i], L"-install") == 0) argInstall = true;
                else if (_wcsicmp(av[i], L"-uninstall") == 0) argUninstall = true;
                else if (_wcsicmp(av[i], L"-quiet") == 0 || _wcsicmp(av[i], L"-q") == 0) argQuiet = true;
                else if (_wcsicmp(av[i], L"-dir") == 0 && i + 1 < n) dirArg = av[++i];
            }
            LocalFree(av);
        }

        // 卸载调用绝不能落进安装分支，否则会变成「又装一遍」
        if (argInstall || (!argUninstall && !InInstallDir()))
        {
            // 静默安装（部署 / 测试用）
            if (argQuiet)
            {
                LoadSettings();
                wstring d = dirArg.empty() ? DefaultInstallDir() : dirArg;
                CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
                wstring err = DoInstall(d);
                CoUninitialize();
                return err.empty() ? 0 : 1;
            }

            // 装到 Program Files 要管理员：先提权重启一次，后面全程在提权进程里跑
            if (!IsElevatedNow())
            {
                wstring self = ExePath();
                SHELLEXECUTEINFOW sei{};
                sei.cbSize = sizeof(sei);
                sei.lpVerb = L"runas";
                sei.lpFile = self.c_str();
                sei.lpParameters = L"-install";
                sei.nShow = SW_SHOWNORMAL;
                if (!ShellExecuteExW(&sei))
                {
                    MessageBoxW(nullptr, Tr(L"安装需要管理员权限，已经取消。"), L"XiaoChen Zip",
                                MB_ICONINFORMATION | MB_OK);
                }
                return 0;
            }

            LoadSettings();
            return RunSetup(dirArg);
        }
    }
#endif

    // 卸载入口：控制面板 / 开始菜单里的「卸载」都会带 -uninstall
    {
        int n = 0;
        wchar_t** av = CommandLineToArgvW(GetCommandLineW(), &n);
        if (av)
        {
            bool wantUninstall = false, wantQuiet = false;
            for (int i = 1; i < n; ++i)
            {
                if (_wcsicmp(av[i], L"-uninstall") == 0) wantUninstall = true;
                if (_wcsicmp(av[i], L"-quiet") == 0 || _wcsicmp(av[i], L"-q") == 0) wantQuiet = true;
            }
            LocalFree(av);
            if (wantUninstall)
            {
                LoadSettings();
                return RunUninstall(wantQuiet);
            }
        }
    }

    LoadSettings();
    LoadProCfg();

    // 装好之后自动核对「打开压缩包」指向的程序是不是自己，指错了就修回来
    FixAssocIfWrong();

    // 双击自己生成的自解压 exe：只开一个小窗解压，不走整套主界面
    if (DetectSfx())
        return RunSfxExtract();


    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return 1;

    bool hasConsole = ConsoleAvailable();

    // 先挑出各种开关，剩下的都当普通位置参数
    wstring fmtArg, passArg;
    vector<wstring> pos;
    bool modeOp = false;
    for (int i = 1; i < argc; ++i)
    {
        wstring a = CleanPath(wstring(argv[i]));
        if (a == L"-f" || a == L"--format")
        {
            if (i + 1 < argc) fmtArg = CleanPath(wstring(argv[++i]));
            continue;
        }
        if (a == L"-p" || a == L"--pass")
        {
            if (i + 1 < argc) passArg = CleanPath(wstring(argv[++i]));
            continue;
        }
        if (a == L"-q" || a == L"--quiet")
        {
            g_quiet = true;
            continue;
        }
        if (a == L"-shot" && i + 1 < argc)
        {
            g_shotPath = CleanPath(wstring(argv[++i]));
            continue;
        }
        // 提权重来接着解压：-xto "<包>" "<目标目录>"
        if (a == L"-xto" && i + 2 < argc)
        {
            g_elevZip  = CleanPath(wstring(argv[++i]));
            g_elevDest = CleanPath(wstring(argv[++i]));
            continue;
        }
        if (a == L"-x" || a == L"-l" || a == L"-r" || a == L"-s" ||
            a == L"-assoc" || a == L"-unassoc" ||
            a == L"-split" || a == L"-merge" || a == L"-sha" || a == L"-verify" ||
            a == L"-diff" || a == L"-profile" || a == L"-advise" || a == L"-search" ||
            a == L"-dedup" || a == L"-health" || a == L"-backup" || a == L"-vault")
            modeOp = true;
        pos.push_back(a);
    }
    if (!passArg.empty())
        g_password = passArg;

    // 没有动作参数：一律进图形界面（双击、关联打开都走这里）
    if (!modeOp && fmtArg.empty())
    {
        wstring init = pos.empty() ? wstring() : pos[0];
        LocalFree(argv);

        // 单实例：自检模式（-shot）不参与，其余情况先看有没有已经开着的
        if (g_shotPath.empty() && g_elevZip.empty())
        {
            g_singleMutex = CreateMutexW(nullptr, FALSE, L"XiaoChenZip.SingleInstance.v1");
            if (g_singleMutex && GetLastError() == ERROR_ALREADY_EXISTS)
            {
                // 已经有一个在跑（哪怕缩在托盘里）：把那个叫出来，自己退出，不再多一个后台进程
                for (int i = 0; i < 16; ++i)
                {
                    if (HandOffToRunning(init)) return 0;
                    Sleep(120);   // 对方可能刚启动、窗口还没建好
                }
                // 找不到它的窗口时才照常开一个，免得点了没反应
            }
        }

        return RunGui(init.empty() ? nullptr : init.c_str());
    }

    // 没有控制台（右键菜单调起来的）就别弹窗口，静默干完
    if (!hasConsole)
        g_quiet = true;

    if (!fmtArg.empty())
    {
        wstring low = fmtArg;
        for (auto& ch : low) ch = towlower(ch);
        // 短别名 -> 扩展名
        if (low == L"tgz")   low = L"tar.gz";
        if (low == L"tbz2" || low == L"tbz") low = L"tar.bz2";
        if (low == L"txz")   low = L"tar.xz";
        if (low == L"tzst")  low = L"tar.zst";
        if (low == L"tlzma") low = L"tar.lzma";
        if (low == L"taz")   low = L"tar.z";

        int idx = -1;
        for (int i = 0; i < kFmtCount; ++i)
        {
            wstring extLow = kFmts[i].ext;
            for (auto& ch : extLow) ch = towlower(ch);
            if (low == extLow) { idx = i; break; }
        }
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
            rc = ExtractAny(fs::path(pos[1]), dest);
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

    if (first == L"-s")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = ScanWithDefender(fs::path(pos[1]));
        LocalFree(argv);
        return rc;
    }

    if (first == L"-assoc" || first == L"-unassoc")
    {
        bool on = (first == L"-assoc");
        ApplyAssoc(on);
        Line(on ? Tr(L"已注册打开方式：右键压缩包会多出 XiaoChen Zip 的选项")
                : Tr(L"已取消注册。"));
        LocalFree(argv);
        return 0;
    }

    // ---- 高级工具的命令行入口（图形界面之外，脚本也能用）
    if (first == L"-split")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else
        {
            int mb = g_pro.volMB;
            if (pos.size() >= 3) mb = _wtoi(pos[2].c_str());
            if (mb < 1) mb = g_pro.volMB;
            rc = SplitPackage(fs::path(pos[1]), mb);
        }
        LocalFree(argv);
        return rc;
    }

    if (first == L"-merge")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = MergeVolumes(fs::path(pos[1]));
        LocalFree(argv);
        return rc;
    }

    if (first == L"-sha")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = MakeShaManifest(fs::path(pos[1]));
        LocalFree(argv);
        return rc;
    }

    if (first == L"-verify")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = VerifyShaManifest(fs::path(pos[1]));
        LocalFree(argv);
        return rc;
    }

    if (first == L"-diff")
    {
        int rc = 1;
        if (pos.size() < 3) Usage();
        else rc = ArchiveDiff(fs::path(pos[1]), fs::path(pos[2]));
        LocalFree(argv);
        return rc;
    }

    if (first == L"-profile")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = AdviseFor(fs::path(pos[1]), false);
        LocalFree(argv);
        return rc;
    }

    if (first == L"-advise")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = AdviseFor(fs::path(pos[1]), true);
        LocalFree(argv);
        return rc;
    }

    if (first == L"-search")
    {
        int rc = 1;
        if (pos.size() < 3) Usage();
        else rc = SearchInArchive(fs::path(pos[1]), pos[2]);
        LocalFree(argv);
        return rc;
    }

    if (first == L"-dedup")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = DedupReport(fs::path(pos[1]));
        LocalFree(argv);
        return rc;
    }

    if (first == L"-health")
    {
        int rc = 1;
        if (pos.size() < 2) Usage();
        else rc = HealthCheck(fs::path(pos[1]));
        LocalFree(argv);
        return rc;
    }

    if (first == L"-backup")
    {
        int rc = BackupRun(true);
        LocalFree(argv);
        return rc;
    }

    if (first == L"-vault")
    {
        VaultLoad();
        if (pos.size() >= 2 && pos[1] == L"add" && pos.size() >= 4)
        {
            VaultSet(pos[2], pos[3]);
            Line(FmtS(Tr(L"已存入保险库：%s"), { pos[2] }));
            LocalFree(argv);
            return 0;
        }
        if (pos.size() >= 2 && pos[1] == L"del" && pos.size() >= 3)
        {
            VaultRemove(pos[2]);
            Line(FmtS(Tr(L"已从保险库删除：%s"), { pos[2] }));
            LocalFree(argv);
            return 0;
        }
        if (pos.size() >= 3 && pos[1] == L"get")
        {
            wstring pass;
            bool found = VaultLookup(pos[2], pass);
            Line(found ? (Tr(L"匹配到的密码：") + pass) : Tr(L"保险库里没有匹配的密码"));
            LocalFree(argv);
            return found ? 0 : 1;
        }

        Line(FmtS(Tr(L"保险库里共 %s 条"), { std::to_wstring(g_vault.size()) }));
        for (const auto& e : g_vault)
            Line(L"  " + e.key + L"  →  " + wstring(e.pass.size(), L'*'));
        LocalFree(argv);
        return 0;
    }

    // 三个以上位置参数：前几个都是要压的内容，最后一个当输出包（多选打包的命令行写法）
    if (pos.size() > 2)
    {
        vector<fs::path> sources;
        for (size_t i = 0; i + 1 < pos.size(); ++i)
            sources.push_back(fs::path(pos[i]));
        int rc = CompressMany(sources, fs::path(pos.back()), true);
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
