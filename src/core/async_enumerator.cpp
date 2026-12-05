// <lang>
// <zh-CN>异步枚举管理器实现。单工作线程串行处理请求，避免 16 窗格同时
// 枚举造成磁盘争用；新请求使同窗格的旧结果失效。设计依据：ADR-0004 与 W-hid-P7 异步化要求。</zh-CN>
// <en>Async enumerator implementation with a single serial worker.</en>
// </lang>
#include "async_enumerator.h"

#include <utility>

namespace hid {

AsyncEnumerator::~AsyncEnumerator() {
    shutdown_.store(true);
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void AsyncEnumerator::Request(PaneId pane, const std::wstring& path) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        cancel_all_.store(false);
        const std::uint64_t generation = ++generations_[pane];
        pending_.push_back({pane, path, generation});
        busy_.fetch_add(1);
    }
    cv_.notify_one();
}

void AsyncEnumerator::WorkerLoop() {
    for (;;) {
        EnumRequest request;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] {
                return shutdown_.load() || !pending_.empty();
            });
            if (shutdown_.load()) return;

            if (cancel_all_.load()) {
                busy_.store(pending_.size());
                pending_.clear();
                continue;
            }
            request = std::move(pending_.front());
            pending_.pop_front();
        }

        auto snapshot = std::make_unique<DirectorySnapshot>();
        const bool ok = EnumerateDirectory(request.path, *snapshot);

        {
            std::lock_guard<std::mutex> lock(mutex_);
            // 只保留最新 generation 的结果，丢弃过期请求。
            auto current = generations_.find(request.pane_id);
            if (current != generations_.end() &&
                current->second == request.generation) {
                completed_.push_back({request.pane_id, request.generation,
                                      std::move(snapshot), ok});
            }
        }
        busy_.fetch_sub(1);
    }
}

std::vector<EnumResult> AsyncEnumerator::PollCompleted() {
    std::vector<EnumResult> results;
    std::lock_guard<std::mutex> lock(mutex_);
    while (!completed_.empty()) {
        results.push_back(std::move(completed_.front()));
        completed_.pop_front();
    }
    return results;
}

bool AsyncEnumerator::IsBusy() const noexcept {
    return busy_.load() > 0;
}

} // namespace hid
