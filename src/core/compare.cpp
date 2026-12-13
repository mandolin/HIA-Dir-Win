// <lang>
// <zh-CN>比较核心实现。NTFS 大小写等价名称匹配，不做 Unicode 规范化。设计依据：design/software/file-operations-contract.md §2、W-hid-P6。</zh-CN>
// <en>Comparison core implementation.</en>
// </lang>
#include "compare.h"

#include <windows.h>

#include <algorithm>
#include <unordered_map>

namespace hid {

void CompareReport::recount() noexcept {
    left_only = right_only = different = same = 0;
    for (const auto& row : rows) {
        switch (row.result) {
        case CompareResult::LeftOnly: ++left_only; break;
        case CompareResult::RightOnly: ++right_only; break;
        case CompareResult::Different: ++different; break;
        case CompareResult::Same: ++same; break;
        }
    }
}

CompareReport CompareSnapshots(const DirectorySnapshot& left,
                               const DirectorySnapshot& right,
                               CompareField field) {
    CompareReport report;

    // 索引：大小写不敏感名称 → 记录下标。
    // 用排序 + 二分避免自定义 hash 与 CompareStringOrdinal 不一致的风险。
    struct Entry {
        std::wstring name;
        std::size_t index;
    };

    auto build_entries = [](const DirectorySnapshot& snapshot) {
        std::vector<Entry> entries;
        entries.reserve(snapshot.records.size());
        for (std::size_t i = 0; i < snapshot.records.size(); ++i) {
            entries.push_back({std::wstring(snapshot.name_of(snapshot.records[i])), i});
        }
        std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
            return CompareStringOrdinal(a.name.data(), static_cast<int>(a.name.size()),
                                        b.name.data(), static_cast<int>(b.name.size()),
                                        TRUE) == CSTR_LESS_THAN;
        });
        return entries;
    };

    const auto left_entries = build_entries(left);
    const auto right_entries = build_entries(right);

    // 合并遍历两个有序列表。
    std::size_t li = 0, ri = 0;
    while (li < left_entries.size() || ri < right_entries.size()) {
        CompareRow row;

        if (ri >= right_entries.size() ||
            (li < left_entries.size() &&
             CompareStringOrdinal(left_entries[li].name.data(),
                                  static_cast<int>(left_entries[li].name.size()),
                                  right_entries[ri].name.data(),
                                  static_cast<int>(right_entries[ri].name.size()),
                                  TRUE) == CSTR_LESS_THAN)) {
            const auto& rec = left.records[left_entries[li].index];
            row.name = left_entries[li].name;
            row.left_frn = rec.frn;
            row.left_size = rec.size;
            row.left_time = rec.last_write;
            row.result = CompareResult::LeftOnly;
            ++li;
        } else if (li >= left_entries.size() ||
                   CompareStringOrdinal(left_entries[li].name.data(),
                                        static_cast<int>(left_entries[li].name.size()),
                                        right_entries[ri].name.data(),
                                        static_cast<int>(right_entries[ri].name.size()),
                                        TRUE) == CSTR_GREATER_THAN) {
            const auto& rec = right.records[right_entries[ri].index];
            row.name = right_entries[ri].name;
            row.right_frn = rec.frn;
            row.right_size = rec.size;
            row.right_time = rec.last_write;
            row.result = CompareResult::RightOnly;
            ++ri;
        } else {
            // 名称等价：检查字段差异。
            const auto& lrec = left.records[left_entries[li].index];
            const auto& rrec = right.records[right_entries[ri].index];
            row.name = left_entries[li].name;
            row.left_frn = lrec.frn;
            row.right_frn = rrec.frn;
            row.left_size = lrec.size;
            row.right_size = rrec.size;
            row.left_time = lrec.last_write;
            row.right_time = rrec.last_write;

            bool different = false;
            switch (field) {
            case CompareField::NameOnly: different = false; break;
            case CompareField::Size: different = lrec.size != rrec.size; break;
            case CompareField::ModifiedTime: different = lrec.last_write != rrec.last_write; break;
            case CompareField::SizeAndTime:
                different = lrec.size != rrec.size || lrec.last_write != rrec.last_write;
                break;
            }
            row.result = different ? CompareResult::Different : CompareResult::Same;
            ++li;
            ++ri;
        }

        report.rows.push_back(std::move(row));
    }

    report.recount();
    return report;
}

const wchar_t* ResultText(CompareResult result) noexcept {
    switch (result) {
    case CompareResult::LeftOnly: return L"仅左";
    case CompareResult::RightOnly: return L"仅右";
    case CompareResult::Different: return L"不同";
    case CompareResult::Same:
    default: return L"相同";
    }
}

std::vector<std::size_t> RowsWithResult(const CompareReport& report,
                                        CompareResult result) {
    std::vector<std::size_t> rows;
    for (std::size_t i = 0; i < report.rows.size(); ++i) {
        if (report.rows[i].result == result) rows.push_back(i);
    }
    return rows;
}

std::vector<std::size_t> DifferenceRows(const CompareReport& report) {
    std::vector<std::size_t> rows;
    rows.reserve(report.left_only + report.right_only + report.different);
    for (std::size_t i = 0; i < report.rows.size(); ++i) {
        if (report.rows[i].result != CompareResult::Same) rows.push_back(i);
    }
    return rows;
}

std::size_t NextDifference(const CompareReport& report, std::size_t from) {
    if (report.rows.empty()) return std::wstring::npos;
    for (std::size_t step = 1; step <= report.rows.size(); ++step) {
        const std::size_t i = (from + step) % report.rows.size();
        if (report.rows[i].result != CompareResult::Same) return i;
    }
    return std::wstring::npos;
}

} // namespace hid
