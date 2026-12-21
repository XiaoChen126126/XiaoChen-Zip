// XiaoChen Zip 卸载器
//
// 独立的一个小 exe，专门干一件事：问一句「真要卸吗」，然后把活儿交给
// 安装目录里的 XiaoChen Zip.exe -uninstall（那边有完整的清理流程：
// 快捷方式、右键关联、注册表卸载项、设置文件、程序目录）。
//
// 之所以做成独立的小壳而不是把整套卸载逻辑抄一遍：主程序里那份逻辑
// 已经在用了，抄一份就会出现两套代码、以后改一处忘一处。

#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <wchar.h>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR lpCmdLine, int)
{
    // 支持 -quiet（被控制面板的静默卸载调用时不弹确认）
    bool quiet = (lpCmdLine && (wcsstr(lpCmdLine, L"-quiet") || wcsstr(lpCmdLine, L"-q")));

    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);

    wchar_t dir[MAX_PATH] = {};
    wcscpy_s(dir, self);
    wchar_t* slash = wcsrchr(dir, L'\\');
    if (slash) *slash = 0;

    wchar_t mainExe[MAX_PATH] = {};
    swprintf_s(mainExe, L"%s\\XiaoChen Zip.exe", dir);

    if (GetFileAttributesW(mainExe) == INVALID_FILE_ATTRIBUTES)
    {
        MessageBoxW(nullptr,
                    L"这个文件夹里找不到 XiaoChen Zip.exe。\n\n"
                    L"卸载程序要和 XiaoChen Zip.exe 放在同一个文件夹里才能用。\n"
                    L"如果只想彻底删掉它，把这个文件夹整个删除即可。",
                    L"卸载 XiaoChen Zip", MB_ICONWARNING | MB_OK);
        return 1;
    }

    if (!quiet)
    {
        const wchar_t* msg =
            L"确定要卸载 XiaoChen Zip 吗？\n\n"
            L"会清掉：程序文件、桌面和开始菜单快捷方式、压缩包的右键打开方式、设置文件。";
        if (MessageBoxW(nullptr, msg, L"卸载 XiaoChen Zip",
                        MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return 0;
    }

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.lpFile = mainExe;
    sei.lpParameters = L"-uninstall -quiet";
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei))
    {
        MessageBoxW(nullptr,
                    L"启动卸载流程失败，可能被杀毒软件拦住了。\n"
                    L"可以重试一次，或者直接删掉安装文件夹。",
                    L"卸载 XiaoChen Zip", MB_ICONERROR | MB_OK);
        return 1;
    }
    return 0;
}
