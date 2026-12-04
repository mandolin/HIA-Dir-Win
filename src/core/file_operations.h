// <lang>
// <zh-CN>文件操作契约类型：操作种类、冲突策略、单项结果与汇总。
// 契约依据：design/software/file-operations-contract.md §2–§5。</zh-CN>
// <en>File operation contract types: kinds, conflict policies, per-item
// results and summaries. Reference: design/software/file-operations-contract.md.</en>
// </lang>
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace hid {

enum class OperationKind : std::uint8_t { Copy, Move, Delete, Rename };

// 冲突处理策略。Ask 表示需要 UI 询问；其余为本批次统一策略。
enum class ConflictPolicy : std::uint8_t {
    Ask = 0,
    Overwrite = 1,
    Skip = 2,
    OverwriteAll = 3,
    SkipAll = 4,
    Cancel = 5,
};

// 操作结果码。所有失败必须显式收口，不允许静默跳过。
enum class ItemResult : std::uint8_t {
    Success,
    Skipped,
    Failed,
    Cancelled,
};

// 失败原因（对应契约 §4）。
enum class FailureReason : std::uint8_t {
    None,
    AccessDenied,
    TargetNotWritable,
    SourceMissing,
    SourceLocked,
    InsufficientDiskSpace,
    NetworkUnavailable,
    NameConflict,
    TypeConflict,
    InsufficientBuffer,
    Unknown,
};

const wchar_t* ReasonText(FailureReason reason) noexcept;

// 单个操作项。
struct OperationItem {
    std::wstring source_path;       // 源文件或目录完整路径
    std::wstring target_path;       // 目标完整路径（Rename 时为新名）
    std::wstring display_name;      // 用于进度显示
    bool is_directory = false;
};

// 单项执行结果。
struct OperationOutcome {
    OperationItem item;
    ItemResult result = ItemResult::Success;
    FailureReason reason = FailureReason::None;
    std::wstring detail;            // 补充信息（如系统错误文本）
};

// 操作整体结果。
struct OperationReport {
    OperationKind kind = OperationKind::Copy;
    std::vector<OperationOutcome> outcomes;
    std::uint64_t bytes_copied = 0;
    std::uint64_t elapsed_ms = 0;

    std::size_t succeeded() const noexcept;
    std::size_t failed() const noexcept;
    std::size_t skipped() const noexcept;
    bool has_failures() const noexcept { return failed() > 0; }
};

// 进度回调：done/total 为项数，current 是当前文件名。
using ProgressCallback = void (*)(void* context, std::size_t done,
                                  std::size_t total, const wchar_t* current);

// 冲突询问回调：返回用户选择的策略。
using ConflictCallback = ConflictPolicy (*)(void* context,
                                             const OperationItem& item,
                                             bool source_is_dir,
                                             bool target_is_dir);

// 执行一次操作。同步执行，调用方负责放到后台线程。
// 返回完整报告；每个失败项都有明确 reason 与 detail，不静默跳过。
OperationReport ExecuteOperation(
    OperationKind kind,
    const std::vector<OperationItem>& items,
    std::atomic<bool>& cancelled,
    ProgressCallback on_progress,
    void* progress_context,
    ConflictCallback on_conflict,
    void* conflict_context);

} // namespace hid
