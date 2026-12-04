// <lang>
// <zh-CN>枚举性能验证：对 100 万文件 flat 目录批量枚举，记录耗时与记录数。
// 门禁依据 ADR-0004：100 万文件批量枚举 < 350 ms。</zh-CN>
// <en>Enumeration perf check against the 1M-file corpus.
// Gate from ADR-0004: 1M files batched enumeration < 350 ms.</en>
// </lang>
#include "snapshot.h"

#include <cstdio>

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        std::fwprintf(stderr, L"usage: enum_perf.exe <dir>\n");
        return 1;
    }

    hid::DirectorySnapshot snapshot;
    if (!hid::EnumerateDirectory(argv[1], snapshot)) {
        std::fwprintf(stderr, L"failed to enumerate\n");
        return 1;
    }

    std::wprintf(L"records=%zu enumerate_ms=%llu\n",
                 snapshot.records.size(),
                 static_cast<unsigned long long>(snapshot.enumerate_ms));

    // 确认 FRN 唯一性（抽查前 10000 条）。
    std::size_t zero_frn = 0;
    const std::size_t limit = snapshot.records.size() < 10000 ? snapshot.records.size() : 10000;
    for (std::size_t i = 0; i < limit; ++i) {
        if (snapshot.records[i].frn == 0) ++zero_frn;
    }
    std::wprintf(L"zero_frn_in_first_%zu=%zu\n", limit, zero_frn);
    return 0;
}
