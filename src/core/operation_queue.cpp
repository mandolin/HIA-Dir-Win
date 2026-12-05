// <lang>
// <zh-CN>后台操作队列实现。进度写入原子变量，UI 轮询读取；
// 冲突询问通过回调传入（首版默认 OverwriteAll，UI 对话框在后续接入）。设计依据：design/software/file-operations-contract.md §5。
// </zh-CN>
// <en>Background operation queue implementation.</en>
// </lang>
#include "operation_queue.h"

#include <utility>

namespace hid {

OperationQueue::~OperationQueue() {
    if (worker_.joinable()) {
        cancel_flag_.store(true);
        worker_.join();
    }
}

void OperationQueue::ProgressThunk(void* context, std::size_t done,
                                   std::size_t total, const wchar_t* current) {
    auto* self = static_cast<OperationQueue*>(context);
    self->total_.store(total);
    self->done_.store(done);
    {
        std::lock_guard<std::mutex> lock(self->status_mutex_);
        self->current_file_ = current ? current : L"";
    }
}

ConflictPolicy OperationQueue::ConflictThunk(void* context, const OperationItem&,
                                             bool, bool) {
    (void)context;
    // 首版默认策略：覆盖。UI 冲突对话框接入后由用户选择替换此回调。
    // 不静默跳过——覆盖是显式策略，且结果会进入报告。
    return ConflictPolicy::Overwrite;
}

bool OperationQueue::Submit(OperationKind kind, std::vector<OperationItem> items) {
    // 允许从 Idle/Finished/Cancelled 提交；只在 Running 时拒绝。
    QueueState expected = state_.load();
    for (;;) {
        if (expected == QueueState::Running) return false;
        if (state_.compare_exchange_weak(expected, QueueState::Running)) break;
    }

    cancel_flag_.store(false);
    done_.store(0);
    total_.store(items.size());
    submitted_kind_.store(kind);
    {
        std::lock_guard<std::mutex> lock(status_mutex_);
        current_file_.clear();
        final_report_ = {};
    }

    if (worker_.joinable()) worker_.join();
    worker_ = std::thread(&OperationQueue::WorkerMain, this, kind, std::move(items));
    return true;
}

void OperationQueue::WorkerMain(OperationKind kind, std::vector<OperationItem> items) {
    auto report = ExecuteOperation(kind, items, cancel_flag_,
                                   &OperationQueue::ProgressThunk, this,
                                   &OperationQueue::ConflictThunk, this);

    {
        std::lock_guard<std::mutex> lock(status_mutex_);
        final_report_ = std::move(report);
    }
    state_.store(cancel_flag_.load() ? QueueState::Cancelled : QueueState::Finished);
}

bool OperationQueue::Poll(OperationStatus& out) {
    out.state = state_.load();
    out.kind = submitted_kind_.load();
    out.done = done_.load();
    out.total = total_.load();

    std::lock_guard<std::mutex> lock(status_mutex_);
    out.current_file = current_file_;
    if (out.state == QueueState::Finished || out.state == QueueState::Cancelled) {
        out.report = final_report_;
        return true;
    }
    return false;
}

} // namespace hid
