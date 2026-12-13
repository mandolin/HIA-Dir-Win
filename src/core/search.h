// <lang>
// <zh-CN>检索核心：即时过滤（窗格级，只作用于当前快照）与递归搜索。
// 过滤不重新枚举；递归搜索在后台线程执行，结果写入线程安全结构。
// 大小写规则与 NTFS 一致（CompareStringOrdinal ignoreCase=TRUE），
// 不做 Unicode 规范化（ADR-0006）。
// 设计依据：W-hid-P6 规划、design/software/view-modes.md。</zh-CN>
// <en>Search core: instant filter over a snapshot and recursive search.
// Reference: W-hid-P6 plan, design/software/view-modes.md.</en>
// </lang>
#pragma once

#include "snapshot.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace hid {

// 搜索范围：仅当前目录 / 递归子目录。
enum class SearchScope : std::uint8_t { CurrentDirectory = 0, Recursive = 1 };

// 匹配方式。
enum class MatchMode : std::uint8_t {
    Substring = 0,  // 名称包含
    Prefix = 1,     // 名称前缀
    Exact = 2,      // 全名相等（大小写不敏感）
    Wildcard = 3,   // 通配符 * / ?，用 PathMatchSpecW（W-hid-P26）
};

// 过滤条件。
struct SearchQuery {
    std::wstring text;
    MatchMode mode = MatchMode::Substring;
    SearchScope scope = SearchScope::CurrentDirectory;
    bool match_case = false;   // 默认大小写不敏感
};

// 搜索命中项。
struct SearchHit {
    std::wstring full_path;
    std::wstring name;
    std::uint64_t frn = 0;
    std::uint64_t size = 0;
    std::uint64_t last_write = 0;
    bool is_directory = false;
    std::uint32_t depth = 0;
};

// 即时过滤：返回匹配记录的索引数组，不修改快照。
// 空查询返回全部索引。
std::vector<std::size_t> FilterSnapshot(const DirectorySnapshot& snapshot,
                                        const SearchQuery& query);

// 名称匹配（供过滤与递归搜索共用）。
bool NameMatches(const std::wstring& name, const std::wstring& pattern,
                 MatchMode mode, bool match_case) noexcept;

// 递归搜索状态，供后台线程与 UI 共享。
struct SearchState {
    std::atomic<bool> running{false};
    std::atomic<bool> cancelled{false};
    std::atomic<std::size_t> directories_visited{0};
    std::atomic<std::size_t> hits_found{0};
    std::vector<SearchHit> hits;   // 仅后台线程写，完成后 UI 读
    SearchQuery query;
};

// 递归搜索（同步，调用方放到后台线程）。结果写入 state.hits。
void RecursiveSearch(const std::wstring& root, SearchState& state);

} // namespace hid
