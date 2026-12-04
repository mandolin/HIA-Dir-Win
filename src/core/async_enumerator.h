// <lang>
// <zh-CN>异步枚举管理器：把批量枚举放到后台线程，UI 线程只取已完成结果。
// 解决启动/切换布局/操作后刷新时的同步枚举阻塞（100 万文件约 2 秒）。
// 设计依据：ADR-0004 16 ms UI 预算、W-hid-P7 异步化要求。</zh-CN>
// <en>Async enumerator: batch enumeration on worker threads; the UI thread
// only polls completed results. Reference: ADR-0004 16ms UI budget.</en>
// </lang>
#pragma once

#include "pane_state.h"
#include "snapshot.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace hid {

struct EnumRequest {
    PaneId pane_id = 0;
    std::wstring path;
    std::uint64_t generation = 0;  // 新请求使旧结果失效
};

struct EnumResult {
    PaneId pane_id = 0;
    std::uint64_t generation = 0;
    std::unique_ptr<DirectorySnapshot> snapshot;
    bool success = false;
};

class AsyncEnumerator {
public:
    AsyncEnumerator() : worker_(&AsyncEnumerator::WorkerLoop, this) {}
    ~AsyncEnumerator();

    AsyncEnumerator(const AsyncEnumerator&) = delete;
    AsyncEnumerator& operator=(const AsyncEnumerator&) = delete;

    // 请求枚举。同一窗格的旧请求会被新请求取代（generation 递增）。
    void Request(PaneId pane, const std::wstring& path);

    // 取消所有在途请求（不等待线程结束）。
    void CancelAll() noexcept { cancel_all_.store(true); }

    // UI 线程轮询：取出所有已完成且仍有效的result。
    std::vector<EnumResult> PollCompleted();

    // 是否有在途任务。
    bool IsBusy() const noexcept;

private:
    std::mutex mutex_;
    std::unordered_map<PaneId, std::uint64_t> generations_;
    std::deque<EnumRequest> pending_;
    std::deque<EnumResult> completed_;
    std::atomic<bool> cancel_all_{false};
    std::atomic<bool> shutdown_{false};
    std::atomic<std::size_t> busy_{0};
    std::condition_variable cv_;
    std::thread worker_;

    void WorkerLoop();
};

} // namespace hid
