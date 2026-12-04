// <lang>
// <zh-CN>文件操作契约测试：覆盖 E1–E8 的关键判据。
// 在临时目录创建样本，执行操作，断言结果与原因码。
// 契约依据：design/software/file-operations-contract.md §8。</zh-CN>
// <en>Contract tests for file operations covering E1–E8 acceptance cases.
// Reference: design/software/file-operations-contract.md §8.</en>
// </lang>
#include "file_operations.h"

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace hid;

static int failures = 0;

static void check(bool condition, const char* name) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

static void write_file(const fs::path& path, const std::string& content) {
    std::ofstream file(path, std::ios::binary);
    file << content;
}

static std::string read_file(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

static ConflictPolicy ask_overwrite(void*, const OperationItem&, bool, bool) {
    return ConflictPolicy::Overwrite;
}
static ConflictPolicy ask_skip(void*, const OperationItem&, bool, bool) {
    return ConflictPolicy::Skip;
}
static ConflictPolicy ask_cancel(void*, const OperationItem&, bool, bool) {
    return ConflictPolicy::Cancel;
}
static void no_progress(void*, std::size_t, std::size_t, const wchar_t*) {}

int main() {
    const fs::path root = fs::temp_directory_path() / "hid-contract-test";
    fs::remove_all(root);
    const fs::path src = root / "src";
    const fs::path dst = root / "dst";
    fs::create_directories(src);
    fs::create_directories(dst);

    // ===== E1：复制 3 个文件，无冲突 =====
    write_file(src / "a.txt", "alpha");
    write_file(src / "b.txt", "beta");
    write_file(src / "c.txt", "gamma");

    std::atomic<bool> cancelled{false};
    std::vector<OperationItem> items;
    for (const char* name : {"a.txt", "b.txt", "c.txt"}) {
        OperationItem item;
        item.source_path = (src / name).wstring();
        item.target_path = (dst / name).wstring();
        item.display_name = fs::path(name).wstring();
        items.push_back(item);
    }

    auto report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                                   no_progress, nullptr, ask_overwrite, nullptr);
    check(report.succeeded() == 3 && report.failed() == 0, "E1 copy 3 files");
    check(read_file(dst / "a.txt") == "alpha", "E1 content identical");
    check(fs::exists(src / "a.txt"), "E1 source unchanged");

    // ===== E2/E4：同名冲突 + 大小写等价，跳过 =====
    fs::remove_all(dst);
    fs::create_directories(dst);
    write_file(dst / "A.TXT", "original"); // 大小写不同也应冲突

    items.clear();
    OperationItem conflict_item;
    conflict_item.source_path = (src / "a.txt").wstring();
    conflict_item.target_path = (dst / "a.txt").wstring();
    conflict_item.display_name = L"a.txt";
    items.push_back(conflict_item);

    cancelled = false;
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_skip, nullptr);
    check(report.skipped() == 1, "E2/E4 case-insensitive conflict skipped");
    check(read_file(dst / "A.TXT") == "original", "E2 target preserved");

    // ===== E3：全部覆盖 =====
    cancelled = false;
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_overwrite, nullptr);
    check(report.succeeded() == 1, "E3 overwrite succeeded");
    check(read_file(dst / "A.TXT") == "alpha", "E3 target replaced");

    // ===== E6：取消不回滚 =====
    fs::remove_all(dst);
    fs::create_directories(dst);
    items.clear();
    for (const char* name : {"a.txt", "b.txt", "c.txt"}) {
        OperationItem item;
        item.source_path = (src / name).wstring();
        item.target_path = (dst / name).wstring();
        item.display_name = fs::path(name).wstring();
        items.push_back(item);
    }
    cancelled = true; // 一开始即取消：全部标记 Cancelled，已完成的为 0
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_overwrite, nullptr);
    check(report.outcomes.size() == 3, "E6 cancel reports every item");
    check(std::all_of(report.outcomes.begin(), report.outcomes.end(),
                      [](const OperationOutcome& o) { return o.result == ItemResult::Cancelled; }),
          "E6 every item marked cancelled");
    check(fs::is_empty(dst), "E6 no partial writes when cancelled upfront");

    // ===== E5：目标目录不可写 → 预检失败，不逐个试错 =====
    const fs::path no_dir = root / "no-such-target";
    items.clear();
    OperationItem bad_item;
    bad_item.source_path = (src / "a.txt").wstring();
    bad_item.target_path = (no_dir / "a.txt").wstring();
    bad_item.display_name = L"a.txt";
    items.push_back(bad_item);
    cancelled = false;
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_overwrite, nullptr);
    check(report.failed() == 1, "E5 unwritable target fails");
    check(report.outcomes[0].reason == FailureReason::AccessDenied ||
          report.outcomes[0].reason == FailureReason::TargetNotWritable,
          "E5 explicit failure reason");
    check(!fs::exists(no_dir / "a.txt"), "E5 no partial write");

    // ===== E7/E8：移动（同盘快速路径） =====
    write_file(src / "move-me.txt", "movable");
    items.clear();
    OperationItem move_item;
    move_item.source_path = (src / "move-me.txt").wstring();
    move_item.target_path = (dst / "move-me.txt").wstring();
    move_item.display_name = L"move-me.txt";
    items.push_back(move_item);
    cancelled = false;
    report = ExecuteOperation(OperationKind::Move, items, cancelled,
                              no_progress, nullptr, ask_overwrite, nullptr);
    check(report.succeeded() == 1, "E7 move succeeded");
    check(!fs::exists(src / "move-me.txt"), "E8 source no longer has file");
    check(read_file(dst / "move-me.txt") == "movable", "E8 target has file");

    // ===== 冲突取消：停止后续，不回滚 =====
    fs::remove_all(dst);
    fs::create_directories(dst);
    write_file(dst / "b.txt", "keep");
    items.clear();
    for (const char* name : {"b.txt", "c.txt"}) {
        OperationItem item;
        item.source_path = (src / name).wstring();
        item.target_path = (dst / name).wstring();
        item.display_name = fs::path(name).wstring();
        items.push_back(item);
    }
    cancelled = false;
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_cancel, nullptr);
    check(report.outcomes.size() == 2, "conflict-cancel reports both items");
    check(report.outcomes[0].result == ItemResult::Cancelled, "conflict-cancel first is cancelled");
    check(read_file(dst / "b.txt") == "keep", "conflict-cancel target preserved");

    // ===== 失败原因文案不为空 =====
    for (int i = 1; i <= 10; ++i) {
        const auto* text = ReasonText(static_cast<FailureReason>(i));
        check(text != nullptr && text[0] != L'\0', "failure reason has text");
    }

    fs::remove_all(root);
    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
