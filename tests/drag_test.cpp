// <lang>
// <zh-CN>拖动分隔条端到端验证：在客户区坐标 (x1,y1) 按下，
// 拖到 (x2,y2) 释放，然后截图。用于复现"拖下排改上排"的问题。</zh-CN>
// <en>End-to-end splitter drag verification tool.</en>
// </lang>
#include <windows.h>
#include <cstdio>
#include <cwchar>

struct FindContext { const wchar_t* title; HWND found = nullptr; };

static BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lparam) {
    auto* ctx = reinterpret_cast<FindContext*>(lparam);
    wchar_t class_name[128] = {};
    GetClassNameW(hwnd, class_name, 128);
    if (std::wcscmp(class_name, L"HIA-Dir-Window") != 0) return TRUE;
    wchar_t text[256] = {};
    GetWindowTextW(hwnd, text, 256);
    if (std::wcscmp(text, ctx->title) == 0) { ctx->found = hwnd; return FALSE; }
    return TRUE;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 6) {
        fwprintf(stderr, L"usage: drag_test.exe <title> <x1> <y1> <x2> <y2> [out.bmp]\n");
        return 1;
    }
    FindContext ctx{argv[1], nullptr};
    EnumWindows(EnumProc, reinterpret_cast<LPARAM>(&ctx));
    if (!ctx.found) return 1;

    ShowWindow(ctx.found, SW_RESTORE);
    SetForegroundWindow(ctx.found);
    Sleep(300);

    // 客户区尺寸：窗口外框 1200 含边框，直接按客户区比例定位分割条。
    RECT client_rect{};
    GetClientRect(ctx.found, &client_rect);
    const int cw = client_rect.right - client_rect.left;
    const int ch = client_rect.bottom - client_rect.top;
    wprintf(L"client=%dx%d\n", cw, ch);

    int x1 = _wtoi(argv[2]);
    int y1 = _wtoi(argv[3]);
    int x2 = _wtoi(argv[4]);
    int y2 = _wtoi(argv[5]);
    // 特殊值 -1 表示按比例自动定位（4 格下排垂直分隔条）。
    if (x1 == -1) x1 = cw / 2;
    if (y1 == -1) y1 = ch * 3 / 4;
    if (x2 == -1) x2 = cw * 2 / 3;
    if (y2 == -1) y2 = ch * 3 / 4;
    wprintf(L"drag (%d,%d) -> (%d,%d)\n", x1, y1, x2, y2);

    // 只移动不按下：验证 hover 高亮与光标，不触发拖动。
    if (x1 == -2) {
        PostMessage(ctx.found, WM_MOUSEMOVE, 0, MAKELPARAM(cw / 2, ch * 3 / 4));
        Sleep(300);
    } else {
    // 直接向窗口投递客户区坐标的鼠标消息，避免屏幕坐标换算偏差。
    PostMessage(ctx.found, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
    Sleep(100);
    for (int step = 1; step <= 10; ++step) {
        const int x = x1 + (x2 - x1) * step / 10;
        const int y = y1 + (y2 - y1) * step / 10;
        PostMessage(ctx.found, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y));
        Sleep(30);
    }
    PostMessage(ctx.found, WM_LBUTTONUP, 0, MAKELPARAM(x2, y2));
    Sleep(300);
    }

    if (argc >= 7) {
        RECT r{};
        GetWindowRect(ctx.found, &r);
        const int w = r.right - r.left;
        const int h = r.bottom - r.top;
        HDC screen = GetDC(nullptr);
        HDC mem = CreateCompatibleDC(screen);
        HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
        HGDIOBJ old = SelectObject(mem, bmp);
        BitBlt(mem, 0, 0, w, h, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);

        BITMAPINFOHEADER header{};
        header.biSize = sizeof(header);
        header.biWidth = w;
        header.biHeight = -h;
        header.biPlanes = 1;
        header.biBitCount = 32;
        header.biCompression = BI_RGB;
        const std::size_t size = static_cast<std::size_t>(w) * h * 4;
        auto* pixels = new BYTE[size];
        GetDIBits(mem, bmp, 0, h, pixels, reinterpret_cast<BITMAPINFO*>(&header), DIB_RGB_COLORS);
        FILE* file = nullptr;
        _wfopen_s(&file, argv[6], L"wb");
        if (file) {
            BITMAPFILEHEADER fh{};
            fh.bfType = 0x4D42;
            fh.bfOffBits = sizeof(fh) + sizeof(header);
            fh.bfSize = static_cast<DWORD>(fh.bfOffBits + size);
            fwrite(&fh, sizeof(fh), 1, file);
            fwrite(&header, sizeof(header), 1, file);
            fwrite(pixels, 1, size, file);
            fclose(file);
        }
        delete[] pixels;
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
        wprintf(L"captured -> %s\n", argv[6]);
    }
    return 0;
}
