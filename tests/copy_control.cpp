// <lang>
// <zh-CN>对照测试：直接 CopyFileW 循环 1000 次，量化文件操作 API 本身的开销。</zh-CN>
// <en>Control test: plain CopyFileW loop to measure API overhead.</en>
// </lang>
#include <windows.h>
#include <cstdio>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

int main() {
    const fs::path root = fs::temp_directory_path() / "hid-copy-control";
    const fs::path src = root / "src";
    const fs::path dst = root / "dst";
    fs::remove_all(root);
    fs::create_directories(src);
    fs::create_directories(dst);

    const std::string payload(4096, 'x');
    for (int i = 0; i < 1000; ++i) {
        std::ofstream(src / ("f" + std::to_string(i) + ".bin"), std::ios::binary) << payload;
    }

    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000; ++i) {
        const auto from = src / ("f" + std::to_string(i) + ".bin");
        const auto to = dst / ("f" + std::to_string(i) + ".bin");
        CopyFileW(from.wstring().c_str(), to.wstring().c_str(), FALSE);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const auto ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    std::printf("plain CopyFileW 1000 files: %.1f ms\n", ms);
    fs::remove_all(root);
    return 0;
}
