// <lang>
// <zh-CN>批量复制吞吐与内存峰值测试。生成 1000 个文件的样本，
// 用后台队列执行复制，记录耗时、吞吐（MB/s）与进程内存峰值。
// 参考 dev/benchmarks/c/bulk-copy.c 的口径。</zh-CN>
// <en>Batch copy throughput and peak memory test.</en>
// </lang>
#include "file_operations.h"

#include <windows.h>
#include <psapi.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;
using namespace hid;

static ConflictPolicy overwrite(void*, const OperationItem&, bool, bool) {
    return ConflictPolicy::Overwrite;
}
static void no_progress(void*, std::size_t, std::size_t, const wchar_t*) {}

std::size_t peak_memory_kb() {
    PROCESS_MEMORY_COUNTERS counters{};
    GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters));
    return counters.PeakWorkingSetSize / 1024;
}

int main() {
    const fs::path root = fs::temp_directory_path() / "hid-copy-bench";
    const fs::path src = root / "src";
    const fs::path dst = root / "dst";
    fs::remove_all(root);
    fs::create_directories(src);
    fs::create_directories(dst);

    // 每个文件 4 KiB，共 4 MiB。
    constexpr int kFileCount = 1000;
    constexpr std::size_t kFileSize = 4096;
    const std::string payload(kFileSize, 'x');
    for (int i = 0; i < kFileCount; ++i) {
        std::ofstream file(src / ("f" + std::to_string(i) + ".bin"), std::ios::binary);
        file << payload;
    }

    std::vector<OperationItem> items;
    items.reserve(kFileCount);
    for (int i = 0; i < kFileCount; ++i) {
        OperationItem item;
        item.source_path = (src / ("f" + std::to_string(i) + ".bin")).wstring();
        item.target_path = (dst / ("f" + std::to_string(i) + ".bin")).wstring();
        item.display_name = L"f" + std::wstring(std::to_wstring(i));
        items.push_back(std::move(item));
    }

    const std::size_t mem_before = peak_memory_kb();
    std::atomic<bool> cancelled{false};
    const auto report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                                         no_progress, nullptr, overwrite, nullptr);
    const std::size_t mem_after = peak_memory_kb();

    const double seconds = static_cast<double>(report.elapsed_ms) / 1000.0;
    const double mb = static_cast<double>(report.bytes_copied) / (1024.0 * 1024.0);
    const double throughput = seconds > 0 ? mb / seconds : 0.0;

    std::printf("files=%zu succeeded=%zu failed=%zu\n",
                items.size(), report.succeeded(), report.failed());
    std::printf("bytes=%llu elapsed_ms=%llu throughput_mbs=%.2f\n",
                static_cast<unsigned long long>(report.bytes_copied),
                static_cast<unsigned long long>(report.elapsed_ms),
                throughput);
    std::printf("peak_memory_before_kb=%zu peak_memory_after_kb=%zu delta_kb=%zu\n",
                mem_before, mem_after, mem_after - mem_before);

    fs::remove_all(root);
    return report.failed() == 0 ? 0 : 1;
}
