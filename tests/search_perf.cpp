// <lang>
// <zh-CN>检索与比较增量性能：在 100 万文件快照上测过滤、递归搜索与比较耗时。
// 对照 W-hid-P4/P5 基线，确认无未批准退化。</zh-CN>
// <en>Search and comparison incremental performance on the 1M-file corpus.</en>
// </lang>
#include "compare.h"
#include "search.h"
#include "snapshot.h"

#include <chrono>
#include <cstdio>

using namespace hid;

template <typename Fn>
double elapsed_ms(Fn&& fn) {
    const auto t0 = std::chrono::steady_clock::now();
    fn();
    const auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        fwprintf(stderr, L"usage: search_perf.exe <dir>\n");
        return 1;
    }

    DirectorySnapshot snapshot;
    const double enum_ms = elapsed_ms([&] { EnumerateDirectory(argv[1], snapshot); });
    std::wprintf(L"enumerate: records=%zu ms=%.1f\n", snapshot.records.size(), enum_ms);

    SearchQuery query;
    query.text = L"test";
    query.mode = MatchMode::Substring;
    std::size_t filtered = 0;
    const double filter_ms = elapsed_ms([&] {
        filtered = FilterSnapshot(snapshot, query).size();
    });
    std::wprintf(L"filter: hits=%zu ms=%.1f\n", filtered, filter_ms);

    // 通配符过滤（W-hid-P26）：新路径需有基准，不能只测旧 Substring。
    query.text = L"file_*.txt";
    query.mode = MatchMode::Wildcard;
    std::size_t wildcard_hits = 0;
    const double wildcard_ms = elapsed_ms([&] {
        wildcard_hits = FilterSnapshot(snapshot, query).size();
    });
    std::wprintf(L"filter_wildcard: hits=%zu ms=%.1f\n", wildcard_hits, wildcard_ms);

    // 比较：同一快照与自身比较（最坏情况，全量配对）。
    CompareReport report;
    const double compare_ms = elapsed_ms([&] {
        report = CompareSnapshots(snapshot, snapshot, CompareField::SizeAndTime);
    });
    std::wprintf(L"compare: rows=%zu same=%zu ms=%.1f\n",
                 report.rows.size(), report.same, compare_ms);

    return 0;
}
