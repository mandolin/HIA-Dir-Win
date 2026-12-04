// <lang>
// <zh-CN>检索与比较契约测试：过滤、大小写规则、递归搜索、比较四分类。</zh-CN>
// <en>Search and comparison contract tests.</en>
// </lang>
#include "compare.h"
#include "snapshot.h"
#include "search.h"

#include <cstdio>
#include <filesystem>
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

    fs::remove_all(root);
    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
