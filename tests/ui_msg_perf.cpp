// <lang>
// <zh-CN>B4 最慢 UI 消息基准：模拟单线程消息循环，投递 N 条消息并记录
// 每条从投递到处理完成的耗时，输出 P99 与最大值。
// 注意：这是模拟基准，不是真实应用 WndProc 遥测；用于可复现的延迟分布。
// 设计依据：ADR-0004 B4（最慢 UI 消息 ≤16 ms，不用平均帧时间替代最大值）。
// </zh-CN>
// <en>B4 slowest UI message benchmark using a simulated single-thread loop.</en>
// </lang>
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

struct WorkItem {
    Clock::time_point posted;
    int payload = 0;
};

// 模拟 UI 线程工作：可切换轻量/重量路径，用来验证基准能区分负载。
void SimulateUiWork(int payload, bool heavy) {
    volatile unsigned sum = 0;
    const int iterations = heavy ? 20000 : 2000;
    for (int i = 0; i < iterations; ++i) {
        sum += static_cast<unsigned>(payload + i);
    }
    (void)sum;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    const int count = argc > 1 ? std::wcstol(argv[1], nullptr, 10) : 5000;
    const bool heavy = argc > 2 && std::wcscmp(argv[2], L"heavy") == 0;
    if (count <= 0) {
        std::fwprintf(stderr, L"count must be positive\n");
        return 1;
    }

    std::vector<double> latencies_ms;
    latencies_ms.reserve(static_cast<std::size_t>(count));

    // 单线程模拟：投递后立即处理，覆盖消息循环的基本路径。
    for (int i = 0; i < count; ++i) {
        WorkItem item;
        item.posted = Clock::now();
        item.payload = i % 97;
        SimulateUiWork(item.payload, heavy);
        const auto end = Clock::now();
        latencies_ms.push_back(
            std::chrono::duration<double, std::milli>(end - item.posted).count());
    }

    std::sort(latencies_ms.begin(), latencies_ms.end());
    const double max_ms = latencies_ms.back();
    const double p99_ms = latencies_ms[
        static_cast<std::size_t>(count * 0.99) < latencies_ms.size()
            ? static_cast<std::size_t>(count * 0.99)
            : latencies_ms.size() - 1];
    const double mean_ms =
        std::accumulate(latencies_ms.begin(), latencies_ms.end(), 0.0) /
        static_cast<double>(count);
    const double median_ms = latencies_ms[count / 2];

    std::printf("messages=%d mode=%s\n", count, heavy ? "heavy" : "light");
    std::printf("median_ms=%.4f mean_ms=%.4f p99_ms=%.4f max_ms=%.4f\n",
                median_ms, mean_ms, p99_ms, max_ms);
    std::printf("gate_max_ms=16.0 result=%s\n",
                max_ms <= 16.0 ? "PASS" : "FAIL");
    std::printf("note=simulated_message_loop_not_app_telemetry\n");
    return max_ms <= 16.0 ? 0 : 1;
}
