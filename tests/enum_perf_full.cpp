// <lang>
// <zh-CN>对照：用 FileFullDirectoryInfo（无 FRN）枚举，量化短名+FRN 字段开销。</zh-CN>
// <en>Control: enumerate with FileFullDirectoryInfo (no FRN) to quantify
// the cost of the extra short-name/FRN fields.</en>
// </lang>
#include <windows.h>
#include <cstdio>

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 1;
    HANDLE h = CreateFileW(argv[1], FILE_LIST_DIRECTORY,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 1;

    LARGE_INTEGER freq, t0, t1;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);

    alignas(8) BYTE buffer[65536];
    DWORD count = 0;
    for (;;) {
        if (!GetFileInformationByHandleEx(h, FileFullDirectoryInfo, buffer, sizeof(buffer))) break;
        auto* info = reinterpret_cast<FILE_FULL_DIR_INFO*>(buffer);
        for (;;) {
            ++count;
            if (info->NextEntryOffset == 0) break;
            info = reinterpret_cast<FILE_FULL_DIR_INFO*>(reinterpret_cast<BYTE*>(info) + info->NextEntryOffset);
        }
    }
    QueryPerformanceCounter(&t1);
    CloseHandle(h);
    double ms = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
    wprintf(L"FileFullDirectoryInfo records=%lu ms=%.1f\n", count, ms);
    return 0;
}
