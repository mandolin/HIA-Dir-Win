// <lang>
// <zh-CN>检索核心实现。名称匹配用 CompareStringOrdinal，与 NTFS 默认
// 大小写不敏感语义一致；不做 Unicode 规范化（ADR-0006）。
// 递归搜索用显式栈避免深层目录导致递归栈溢出。</zh-CN>
// <en>Search core implementation. Name matching uses CompareStringOrdinal
// for NTFS-compatible case-insensitive semantics.</en>
// </lang>
#include "search.h"

#include <windows.h>

#include <algorithm>
#include <utility>

namespace hid {
namespace {

// 大小写不敏感子串查找（CompareStringOrdinal 语义，不转写 Unicode）。
bool ContainsOrdinal(const std::wstring& text, const std::wstring& pattern,
                     bool match_case) noexcept {
    if (pattern.empty()) return true;
    if (pattern.size() > text.size()) return false;

    for (std::size_t i = 0; i + pattern.size() <= text.size(); ++i) {
        const int result = CompareStringOrdinal(
            text.data() + i, static_cast<int>(pattern.size()),
            pattern.data(), static_cast<int>(pattern.size()),
            match_case ? FALSE : TRUE);
        if (result == CSTR_EQUAL) return true;
    }
    return false;
}

// 通配符匹配：* 匹配任意长度（含空），? 匹配单个字符。
// 线性双指针算法，无回溯；大小写规则由 match_case 控制（W-hid-P26）。
bool WildcardMatches(const std::wstring& name, const std::wstring& pattern,
                     bool match_case) noexcept {
    std::size_t n = 0, p = 0;
    std::size_t star = std::wstring::npos;
    std::size_t star_match = 0;

    auto equal = [&](wchar_t a, wchar_t b) noexcept {
        if (a == b) return true;
        if (match_case) return false;
        const wchar_t la[2] = {a, 0};
        const wchar_t lb[2] = {b, 0};
        return CompareStringOrdinal(la, 1, lb, 1, TRUE) == CSTR_EQUAL;
    };

    while (n < name.size()) {
        if (p < pattern.size() && (pattern[p] == L'?' || equal(name[n], pattern[p]))) {
            ++n; ++p;
        } else if (p < pattern.size() && pattern[p] == L'*') {
            star = p++;
            star_match = n;
        } else if (star != std::wstring::npos) {
            p = star + 1;
            n = ++star_match;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == L'*') ++p;
    return p == pattern.size();
}

} // namespace

bool NameMatches(const std::wstring& name, const std::wstring& pattern,
                 MatchMode mode, bool match_case) noexcept {
    if (pattern.empty()) return true;

    switch (mode) {
    case MatchMode::Exact:
        return CompareStringOrdinal(name.data(), static_cast<int>(name.size()),
                                    pattern.data(), static_cast<int>(pattern.size()),
                                    match_case ? FALSE : TRUE) == CSTR_EQUAL;

    case MatchMode::Prefix:
        if (name.size() < pattern.size()) return false;
        return CompareStringOrdinal(name.data(), static_cast<int>(pattern.size()),
                                    pattern.data(), static_cast<int>(pattern.size()),
                                    match_case ? FALSE : TRUE) == CSTR_EQUAL;

    case MatchMode::Wildcard:
        // 自实现 * / ? 匹配，不引入 shlwapi 依赖（W-hid-P26）。
        // 大小写规则与其余模式一致，由 match_case 控制。
        return WildcardMatches(name, pattern, match_case);

    case MatchMode::Substring:
    default:
        return ContainsOrdinal(name, pattern, match_case);
    }
}

std::vector<std::size_t> FilterSnapshot(const DirectorySnapshot& snapshot,
                                        const SearchQuery& query) {
    std::vector<std::size_t> result;
    result.reserve(snapshot.records.size());

    for (std::size_t i = 0; i < snapshot.records.size(); ++i) {
        const auto& record = snapshot.records[i];
        if (NameMatches(std::wstring(snapshot.name_of(record)), query.text,
                        query.mode, query.match_case)) {
            result.push_back(i);
        }
    }
    return result;
}

void RecursiveSearch(const std::wstring& root, SearchState& state) {
    state.running.store(true);
    // 不重置 cancelled：调用方可在启动前设置取消意图（如测试或用户取消）。
    state.directories_visited.store(0);
    state.hits_found.store(0);
    state.hits.clear();

    struct Frame {
        std::wstring path;
        std::uint32_t depth;
    };

    std::vector<Frame> stack;
    stack.push_back({root, 0});

    while (!stack.empty() && !state.cancelled.load()) {
        const Frame frame = std::move(stack.back());
        stack.pop_back();

        DirectorySnapshot snapshot;
        if (!EnumerateDirectory(frame.path, snapshot)) continue;
        state.directories_visited.fetch_add(1);

        std::vector<std::wstring> child_dirs;
        for (const auto& record : snapshot.records) {
            const auto name = snapshot.name_of(record);
            if (NameMatches(std::wstring(name), state.query.text,
                            state.query.mode, state.query.match_case)) {
                SearchHit hit;
                hit.full_path = frame.path + L"\\" + std::wstring(name);
                hit.name = name;
                hit.frn = record.frn;
                hit.size = record.size;
                hit.last_write = record.last_write;
                hit.is_directory = record.is_directory;
                hit.depth = frame.depth;
                state.hits.push_back(std::move(hit));
                state.hits_found.fetch_add(1);
            }
            if (record.is_directory && name != L"." && name != L"..") {
                child_dirs.push_back(frame.path + L"\\" + std::wstring(name));
            }
        }

        // 后进先出：反序压栈以保持枚举顺序。
        for (auto it = child_dirs.rbegin(); it != child_dirs.rend(); ++it) {
            stack.push_back({*it, frame.depth + 1});
        }
    }

    state.running.store(false);
}

} // namespace hid
