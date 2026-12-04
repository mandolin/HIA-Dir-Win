// <lang>
// <zh-CN>窗口截图工具：按窗口标题查找窗口并用 PrintWindow 捕获为 BMP。
// 用于 W-hid-P4 的渲染视觉验证，不进入产品代码。
// </zh-CN>
// <en>Window capture tool using PrintWindow for W-hid-P4 visual verification.</en>
// </lang>
#include <windows.h>
#include <cstdio>
#include <cwchar>

struct FindContext {
    const wchar_t* title;
    HWND found = nullptr;
};

static BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lparam) {
    auto* ctx = reinterpret_cast<FindContext*>(lparam);
    wchar_t text[256] = {};
    GetWindowTextW(hwnd, text, 256);
    if (std::wcsstr(text, ctx->title)) {
        ctx->found = hwnd;
        return FALSE;
    }
    return TRUE;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) {
        fwprintf(stderr, L"usage: capture.exe <window-title> <output.bmp>\n");
        return 1;
    }

    FindContext ctx{argv[1], nullptr};
    EnumWindows(EnumProc, reinterpret_cast<LPARAM>(&ctx));
    if (!ctx.found) {
        fwprintf(stderr, L"window not found: %s\n", argv[1]);
        return 1;
    }

    RECT rect{};
    GetWindowRect(ctx.found, &rect);
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;

    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
    HGDIOBJ old = SelectObject(memory, bitmap);

    if (!PrintWindow(ctx.found, memory, 0)) {
        fwprintf(stderr, L"PrintWindow failed: %lu\n", GetLastError());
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

    wprintf(L"captured %dx%d -> %s\n", width, height, argv[2]);
    return 0;
}
