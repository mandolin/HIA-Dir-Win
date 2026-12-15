// <lang>
// <zh-CN>检索与比较契约测试：过滤、大小写规则、递归搜索、比较四分类。</zh-CN>
// <en>Search and comparison contract tests.</en>
// </lang>
#include "compare.h"
#include "snapshot.h"
#include "search.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace hid;

static int failures = 0;
static void check(bool condition, const char* name) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

// 用真实目录构造快照（批量枚举路径已验证）。
static DirectorySnapshot SnapshotOf(const fs::path& dir) {
    DirectorySnapshot snapshot;
    EnumerateDirectory(dir.wstring(), snapshot);
    return snapshot;
}

int main() {
    // 布局切换崩溃回归：释放快照后立即新建同类型对象，堆地址常被复用。
    // revision 必须不同，视图缓存才能正确失效（否则旧索引越界崩溃）。
    {
        std::vector<std::unique_ptr<DirectorySnapshot>> held;
        std::vector<std::uint64_t> revisions;
        for (int i = 0; i < 32; ++i) {
            auto s = std::make_unique<DirectorySnapshot>();
            revisions.push_back(s->revision);
            held.push_back(std::move(s));
        }
        held.clear();  // 释放全部快照
        for (int i = 0; i < 32; ++i) {
            auto fresh = std::make_unique<DirectorySnapshot>();
            check(std::find(revisions.begin(), revisions.end(), fresh->revision) ==
                      revisions.end(),
                  "snapshot revision: never reused after freed");
        }
        DirectorySnapshot reused;
        const auto before = reused.revision;
        reused.clear();
        check(reused.revision != before, "snapshot revision: clear invalidates");
    }
    const fs::path root = fs::temp_directory_path() / "hid-search-test";
    fs::remove_all(root);
    const fs::path left = root / "left";
    const fs::path right = root / "right";
    fs::create_directories(left / "sub");
    fs::create_directories(right);

    // 左：report.txt, data.bin, sub/nested.txt
    std::ofstream(left / "report.txt") << "report";
    std::ofstream(left / "data.bin") << std::string(100, 'x');
    std::ofstream(left / "sub" / "nested.txt") << "nested";
    // 右：REPORT.TXT（大小写不同）、data.bin（大小不同）、right-only.md
    std::ofstream(right / "REPORT.TXT") << "report";
    std::ofstream(right / "data.bin") << std::string(200, 'x');
    std::ofstream(right / "right-only.md") << "right";

    // ===== 过滤 =====
    const auto left_snap = SnapshotOf(left);
    SearchQuery query;
    query.text = L"TXT";           // 小写模式，应匹配 report.txt
    query.mode = MatchMode::Substring;
    query.match_case = false;
    auto filtered = FilterSnapshot(left_snap, query);
    check(filtered.size() == 1, "instant filter case-insensitive");

    query.match_case = true;
    filtered = FilterSnapshot(left_snap, query);
    check(filtered.empty(), "instant filter case-sensitive");

    query.text.clear();
    filtered = FilterSnapshot(left_snap, query);
    check(filtered.size() == left_snap.records.size(), "empty query returns all");

    // ===== 递归搜索 =====
    SearchState state;
    state.query.text = L"nested";
    state.query.mode = MatchMode::Substring;
    RecursiveSearch(left.wstring(), state);
    check(!state.running.load(), "recursive search completed");
    check(state.hits_found.load() >= 1, "recursive search found nested file");
    bool found_nested = false;
    for (const auto& hit : state.hits) {
        if (hit.name == L"nested.txt" && hit.depth == 1) found_nested = true;
    }
    check(found_nested, "recursive hit has correct depth");

    // 取消语义
    SearchState cancelled_state;
    cancelled_state.query.text = L"txt";
    cancelled_state.cancelled.store(true);
    RecursiveSearch(left.wstring(), cancelled_state);
    check(cancelled_state.hits.empty(), "cancelled search returns no hits");

    // ===== 比较 =====
    const auto right_snap = SnapshotOf(right);
    auto report = CompareSnapshots(left_snap, right_snap, CompareField::NameOnly);
    std::printf("INFO left=%zu right=%zu rows=%zu same=%zu L=%zu R=%zu diff=%zu\n",
                left_snap.records.size(), right_snap.records.size(),
                report.rows.size(), report.same, report.left_only,
                report.right_only, report.different);
    check(report.same == 2, "name-only compare: same count");
    check(report.left_only == 1 && report.right_only == 1,
          "name-only compare: left/right only");

    report = CompareSnapshots(left_snap, right_snap, CompareField::Size);
    check(report.different == 1, "size compare detects difference");
    check(report.same == 1, "size compare keeps equal pair");

    // 大小写等价：report.txt vs REPORT.TXT 应视为同名
    bool has_report_pair = false;
    for (const auto& row : report.rows) {
        if (row.name == L"report.txt" && row.left_frn != 0 && row.right_frn != 0) {
            has_report_pair = true;
        }
    }
    check(has_report_pair, "case-insensitive name pairing in compare");

    // ===== W-hid-P26：通配符匹配 =====
    check(NameMatches(L"report.txt", L"*.txt", MatchMode::Wildcard, false),
          "wildcard: *.txt matches report.txt");
    check(!NameMatches(L"report.txt", L"*.md", MatchMode::Wildcard, false),
          "wildcard: *.md rejects report.txt");
    check(NameMatches(L"a1.txt", L"a?.txt", MatchMode::Wildcard, false),
          "wildcard: ? matches one char");
    check(!NameMatches(L"a12.txt", L"a?.txt", MatchMode::Wildcard, false),
          "wildcard: ? rejects two chars");
    check(NameMatches(L"notes.md", L"N*", MatchMode::Wildcard, false),
          "wildcard: case-insensitive by default");
    check(!NameMatches(L"notes.md", L"N*", MatchMode::Wildcard, true),
          "wildcard: match_case honored");
    check(NameMatches(L"abc", L"a*b*c", MatchMode::Wildcard, false),
          "wildcard: multiple stars");

    // ===== W-hid-P26：差异导航 =====
    {
        const auto left_rows = RowsWithResult(report, CompareResult::LeftOnly);
        check(left_rows.size() == report.left_only, "navigate: left-only row count");
        const auto diffs = DifferenceRows(report);
        const std::size_t expected_diffs =
            report.left_only + report.right_only + report.different;
        check(diffs.size() == expected_diffs, "navigate: all differences listed");

        // 循环跳转：反复调用应循环访问全部差异行，不越界、不漏项。
        // 用集合去重：差异数为 n 时，访问 n 次后应恰好覆盖 n 个不同索引。
        std::size_t cursor = report.rows.empty() ? 0 : report.rows.size() - 1;
        std::vector<std::size_t> visited;
        for (std::size_t i = 0; i < expected_diffs; ++i) {
            const std::size_t next = NextDifference(report, cursor);
            if (next == std::wstring::npos) break;
            visited.push_back(next);
            cursor = next;
        }
        std::sort(visited.begin(), visited.end());
        visited.erase(std::unique(visited.begin(), visited.end()), visited.end());
        check(visited == diffs, "navigate: cyclic jump covers all differences");
    }

    fs::remove_all(root);
    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
