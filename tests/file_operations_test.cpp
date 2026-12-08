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

    // ===== W-hid-P21 回归矩阵：契约 §2–§4 的负向与边界场景 =====
    // 前一段"冲突取消"把 cancelled 置为 true，矩阵必须重置，否则全部跳过。
    cancelled = false;
    fs::remove_all(dst);
    fs::create_directories(dst);

    // 规则：扩展名不同不冲突（a.txt vs a.md 是两个独立文件）。
    write_file(src / "ext.txt", "txt");
    write_file(dst / "ext.md", "md");
    items.clear();
    {
        OperationItem item;
        item.source_path = (src / "ext.txt").wstring();
        item.target_path = (dst / "ext.txt").wstring();
        item.display_name = L"ext.txt";
        items.push_back(item);
    }
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_overwrite, nullptr);
    check(report.succeeded() == 1 && read_file(dst / "ext.txt") == "txt",
          "matrix: different extension is not a conflict");
    check(read_file(dst / "ext.md") == "md",
          "matrix: different-extension target preserved");

    // 规则：Delete 的目标是回收站（契约 §1），不是永久删除。
    // 证据：操作成功 + 原路径消失 + 报告无失败；回收站内部由系统管理，
    // 本测试不直接断言 $Recycle.Bin 的内部结构（环境相关）。
    {
        const fs::path recycle_src = root / "recycle-me.txt";
        write_file(recycle_src, "recoverable");
        items.clear();
        OperationItem item;
        item.source_path = recycle_src.wstring();
        item.target_path = recycle_src.wstring();
        item.display_name = L"recycle-me.txt";
        items.push_back(item);
        cancelled = false;
        report = ExecuteOperation(OperationKind::Delete, items, cancelled,
                                  no_progress, nullptr, ask_overwrite, nullptr);
        check(report.succeeded() == 1 && !fs::exists(recycle_src),
              "matrix: delete removes source via recycle bin");
        check(!report.failed(), "matrix: delete reports no failure");
    }

    // 规则：Unicode NFC vs NFD 不冲突（NTFS 不做规范化，契约 §2）。
    // 用显式 UTF-16 转义构造，避免源码文件编码影响。
    {
        const std::wstring nfc = L"caf\u00e9.txt";
        const std::wstring nfd = L"cafe\u0301.txt";
        fs::remove_all(dst / nfc);
        fs::remove_all(dst / nfd);
        write_file(src / nfc, "nfc-source");
        write_file(dst / nfd, "nfd-target");
        items.clear();
        OperationItem item;
        item.source_path = (src / nfc).wstring();
        item.target_path = (dst / nfc).wstring();
        item.display_name = nfc;
        items.push_back(item);
        report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                                  no_progress, nullptr, ask_overwrite, nullptr);
        check(report.succeeded() == 1, "matrix: NFC vs NFD is not a conflict");
        check(fs::exists(dst / nfd) && read_file(dst / nfd) == "nfd-target",
              "matrix: NFD-named target preserved");
    }

    // 规则：目标为目录时不能覆盖（类型冲突），策略返回 Overwrite 也不应删除目录。
    fs::create_directories(dst / "typedir");
    write_file(src / "typedir", "source-file");
    items.clear();
    {
        OperationItem item;
        item.source_path = (src / "typedir").wstring();
        item.target_path = (dst / "typedir").wstring();
        item.display_name = L"typedir";
        items.push_back(item);
    }
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_overwrite, nullptr);
    check(fs::is_directory(dst / "typedir"),
          "matrix: file-over-directory never replaces directory");

    // 规则：目录对目录合并，逐项判定；同名文件按策略覆盖。
    fs::remove_all(src / "merged");
    fs::remove_all(dst / "merged");
    fs::create_directories(src / "merged" / "inner");
    fs::create_directories(dst / "merged" / "inner");
    write_file(src / "merged" / "a.txt", "new-a");
    write_file(dst / "merged" / "a.txt", "old-a");
    write_file(src / "merged" / "inner" / "b.txt", "new-b");
    items.clear();
    {
        OperationItem item;
        item.source_path = (src / "merged").wstring();
        item.target_path = (dst / "merged").wstring();
        item.display_name = L"merged";
        item.is_directory = true;  // 契约要求目录合并，不能当文件复制
        items.push_back(item);
    }
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_overwrite, nullptr);
    check(read_file(dst / "merged" / "a.txt") == "new-a",
          "matrix: directory merge applies overwrite policy");
    check(read_file(dst / "merged" / "inner" / "b.txt") == "new-b",
          "matrix: directory merge recurses into subdirs");

    // 规则：跳过策略保留目标原内容。
    write_file(src / "skipme.txt", "source");
    write_file(dst / "skipme.txt", "target");
    items.clear();
    {
        OperationItem item;
        item.source_path = (src / "skipme.txt").wstring();
        item.target_path = (dst / "skipme.txt").wstring();
        item.display_name = L"skipme.txt";
        items.push_back(item);
    }
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_skip, nullptr);
    check(read_file(dst / "skipme.txt") == "target",
          "matrix: skip policy preserves target");

    // 规则：源不存在时失败并给出明确原因，不静默跳过。
    items.clear();
    {
        OperationItem item;
        item.source_path = (src / "does-not-exist.txt").wstring();
        item.target_path = (dst / "does-not-exist.txt").wstring();
        item.display_name = L"does-not-exist.txt";
        items.push_back(item);
    }
    report = ExecuteOperation(OperationKind::Copy, items, cancelled,
                              no_progress, nullptr, ask_overwrite, nullptr);
    check(report.outcomes.size() == 1 &&
          report.outcomes[0].result == ItemResult::Failed,
          "matrix: missing source reports failure");
    check(!fs::exists(dst / "does-not-exist.txt"),
          "matrix: missing source creates no target");

    // 失败原因文案不为空
    for (int i = 1; i <= 10; ++i) {
        const auto* text = ReasonText(static_cast<FailureReason>(i));
        check(text != nullptr && text[0] != L'\0', "failure reason has text");
    }

    fs::remove_all(root);
    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
