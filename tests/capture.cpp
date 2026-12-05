// <lang>
// <zh-CN>窗口截图工具：按窗口标题查找窗口并用 PrintWindow 捕获为 BMP。
// 用于 W-hid-P4 的渲染视觉验证，不进入产品代码。
// </zh-CN>
// <en>Window capture tool using PrintWindow for W-hid-P4 visual verification.</en>
// </lang>
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <cwctype>

struct FindContext {
    const wchar_t* title;
    HWND found = nullptr;
};

static BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lparam) {
    auto* ctx = reinterpret_cast<FindContext*>(lparam);
    // 用窗口类名精确识别我们的应用，避免与标题含 "HIA-Dir" 的
    // VS Code 窗口混淆。
    wchar_t class_name[128] = {};
    GetClassNameW(hwnd, class_name, 128);
    if (std::wcscmp(class_name, L"HIA-Dir-Window") == 0) {
        wchar_t text[256] = {};
        GetWindowTextW(hwnd, text, 256);
        if (std::wcscmp(text, ctx->title) == 0) {
            ctx->found = hwnd;
            return FALSE;
        }
    }
    return TRUE;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) {
        fwprintf(stderr, L"usage: capture.exe <window-title> <output.bmp> [keys]\n");
        return 1;
    }

    FindContext ctx{argv[1], nullptr};
    EnumWindows(EnumProc, reinterpret_cast<LPARAM>(&ctx));
    if (!ctx.found) {
        fwprintf(stderr, L"window not found: %s\n", argv[1]);
        return 1;
    }

    // D2D 内容是 GPU 合成的，PrintWindow 抓不到（会得到全黑）。
    // 改为把窗口置前后从屏幕 DC 用 BitBlt 抓取实际呈现结果。
    // 临时置顶：SetForegroundWindow 在某些会话下不会真正把窗口提到最前，
    // 导致 BitBlt 抓到其他窗口的叠加碎片。截图后恢复原 Z 序。
    ShowWindow(ctx.found, SW_RESTORE);
    SetWindowPos(ctx.found, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(ctx.found);
    SetActiveWindow(ctx.found);
    SetFocus(ctx.found);
    Sleep(500); // 等待窗口真正置前并完成一帧绘制

    // 可选参数：截图前发送的按键。大写字母 = Ctrl+键（如 "T" = Ctrl+T），
    // 小写字母 = 普通字符输入（如 "Fmd" = Ctrl+F 后输入 "md"）。
    // 用于验证三态切换、筛选输入等 UI 状态。
    if (argc >= 4) {
        for (const wchar_t* key = argv[3]; *key; ++key) {
            const wchar_t ch = *key;
            if (ch == L'~') {
                // 下一个大写字母按 Ctrl+Shift+键。
                ++key;
                if (!*key) break;
                keybd_event(VK_CONTROL, 0, 0, 0);
                keybd_event(VK_SHIFT, 0, 0, 0);
                keybd_event(static_cast<WORD>(*key), 0, 0, 0);
                keybd_event(static_cast<WORD>(*key), 0, KEYEVENTF_KEYUP, 0);
                keybd_event(VK_SHIFT, 0, KEYEVENTF_KEYUP, 0);
                keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
            } else if (ch >= L'A' && ch <= L'Z') {
                keybd_event(VK_CONTROL, 0, 0, 0);
                keybd_event(static_cast<WORD>(ch), 0, 0, 0);
                keybd_event(static_cast<WORD>(ch), 0, KEYEVENTF_KEYUP, 0);
                keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
            } else if (ch >= L'a' && ch <= L'z') {
                // 文本输入直接投递 WM_CHAR，避免键盘焦点不在目标窗口。
                PostMessage(ctx.found, WM_CHAR, static_cast<WPARAM>(ch), 0);
            } else if (ch == L'|') {
                PostMessage(ctx.found, WM_KEYDOWN, VK_ESCAPE, 0);
                PostMessage(ctx.found, WM_KEYUP, VK_ESCAPE, 0);
            }
            Sleep(120);
        }
        Sleep(300);
    }

    RECT rect{};
    GetWindowRect(ctx.found, &rect);
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;

    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
    HGDIOBJ old = SelectObject(memory, bitmap);

    if (!BitBlt(memory, 0, 0, width, height, screen,
                rect.left, rect.top, SRCCOPY | CAPTUREBLT)) {
        fwprintf(stderr, L"BitBlt failed: %lu\n", GetLastError());
        return 1;
    }

    BITMAPINFOHEADER header{};
    header.biSize = sizeof(header);
    header.biWidth = width;
    header.biHeight = -height; // 顶向下
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;

    const std::size_t size = static_cast<std::size_t>(width) * height * 4;
    auto* pixels = new BYTE[size];
    GetDIBits(memory, bitmap, 0, height, pixels,
              reinterpret_cast<BITMAPINFO*>(&header), DIB_RGB_COLORS);

    FILE* file = nullptr;
    _wfopen_s(&file, argv[2], L"wb");
    if (file) {
        BITMAPFILEHEADER file_header{};
        file_header.bfType = 0x4D42;
        file_header.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        file_header.bfSize = static_cast<DWORD>(file_header.bfOffBits + size);
        fwrite(&file_header, sizeof(file_header), 1, file);
        fwrite(&header, sizeof(header), 1, file);
        fwrite(pixels, 1, size, file);
        fclose(file);
    }

    delete[] pixels;
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);

    // 恢复普通 Z 序，避免影响用户桌面。
    SetWindowPos(ctx.found, HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE);

    wprintf(L"captured %dx%d -> %s\n", width, height, argv[2]);
    return 0;
}
