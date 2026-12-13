// <lang>
// <zh-CN>比较核心：按名称/大小/修改时间比较两个目录快照。
// 名称匹配用 NTFS 大小写等价规则；不做 Unicode 规范化（ADR-0006）。
// 结果分四类：仅左、仅右、不同、相同。
// 设计依据：W-hid-P6 规划、design/software/file-operations-contract.md §2。</zh-CN>
// <en>Comparison core: compare two directory snapshots by name, size and
// modified time. NTFS case-equivalent name matching.</en>
// </lang>
#pragma once

#include "snapshot.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace hid {

enum class CompareField : std::uint8_t {
    NameOnly = 0,       // 仅按名称比较（存在性）
    Size = 1,           // 名称 + 大小
    ModifiedTime = 2,   // 名称 + 修改时间
    SizeAndTime = 3,    // 名称 + 大小 + 修改时间
};

enum class CompareResult : std::uint8_t {
    LeftOnly = 0,
    RightOnly = 1,
    Different = 2,
    Same = 3,
};

struct CompareRow {
    std::wstring name;          // 显示名（优先左，其次右）
    std::uint64_t left_frn = 0;
    std::uint64_t right_frn = 0;
    std::uint64_t left_size = 0;
    std::uint64_t right_size = 0;
    std::uint64_t left_time = 0;
    std::uint64_t right_time = 0;
    CompareResult result = CompareResult::Same;
};

struct CompareReport {
    std::vector<CompareRow> rows;
    std::size_t left_only = 0;
    std::size_t right_only = 0;
    std::size_t different = 0;
    std::size_t same = 0;

    void recount() noexcept;
};

// 比较两个快照。结果按名称（大小写不敏感）排序。
CompareReport CompareSnapshots(const DirectorySnapshot& left,
                               const DirectorySnapshot& right,
                               CompareField field);

const wchar_t* ResultText(CompareResult result) noexcept;

// 差异导航（W-hid-P26）：按类别筛选行索引，或在不相等的行间循环跳转。
// 只读，不改变报告；返回的索引可直接用于 UI 选中。
std::vector<std::size_t> RowsWithResult(const CompareReport& report,
                                        CompareResult result);
std::vector<std::size_t> DifferenceRows(const CompareReport& report);
// from 为当前行索引，返回下一个差异行索引（循环）；无差异时返回 npos。
std::size_t NextDifference(const CompareReport& report, std::size_t from);

} // namespace hid
