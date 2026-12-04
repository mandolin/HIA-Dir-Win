// <lang>
// <zh-CN>后台操作队列：把 ExecuteOperation 放到工作线程，UI 线程只轮询
// 原子进度，不阻塞。契约 §5：后台执行、取消=停止不回滚、进度显示。
// 设计依据：design/software/file-operations-contract.md §5、ADR-0004。</zh-CN>
// <en>Background operation queue: runs ExecuteOperation on a worker thread;
// the UI thread only polls atomic progress. Reference: contract §5, ADR-0004.</en>
// </lang>
#pragma once

#include "file_operations.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

namespace hid {

// 操作状态。
enum class QueueState : std::uint8_t { Idle, Running, Finished, Cancelled };

// UI 侧看到的操作快照（线程安全读取）。
struct OperationStatus {
    QueueState state = QueueState::Idle;
    OperationKind kind = OperationKind::Copy;
    std::size_t done = 0;
    std::size_t total = 0;
    std::wstring current_file;
    OperationReport report;  // Finished/Cancelled 后有效
};

// 后台操作队列。同一时刻只运行一个操作（避免并发写同一目录）。
class OperationQueue {
public:
    OperationQueue() = default;
    ~OperationQueue();

    OperationQueue(const OperationQueue&) = delete;
    OperationQueue& operator=(const OperationQueue&) = delete;

    // 提交操作。若已有操作在运行，返回 false。
    bool Submit(OperationKind kind, std::vector<OperationItem> items);

    // 请求取消（停止后续项，不回滚已完成项）。
    void Cancel() noexcept { cancel_flag_.store(true); }

    // UI 线程轮询：取当前状态快照。返回是否有新结果。
    bool Poll(OperationStatus& out);

    // 是否正在运行。
    bool IsRunning() const noexcept {
        return state_.load() == QueueState::Running;
    }

private:
    std::atomic<QueueState> state_{QueueState::Idle};
    std::atomic<bool> cancel_flag_{false};
    std::atomic<std::size_t> done_{0};
    std::atomic<std::size_t> total_{0};
    std::atomic<OperationKind> submitted_kind_{OperationKind::Copy};

    std::mutex status_mutex_;
    std::wstring current_file_;
    OperationReport final_report_;

    std::thread worker_;

    static void ProgressThunk(void* context, std::size_t done,
                              std::size_t total, const wchar_t* current);
    static ConflictPolicy ConflictThunk(void* context, const OperationItem& item,
                                        bool source_is_dir, bool target_is_dir);

    void WorkerMain(OperationKind kind, std::vector<OperationItem> items);
};

} // namespace hid
