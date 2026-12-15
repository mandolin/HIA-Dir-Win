// <lang>
// <zh-CN>目录变更监听：用 ReadDirectoryChangesW 异步监听每个窗格当前目录。
// 外部程序改动文件时也触发对应窗格刷新（契约 E9）。
// 变更事件只标记"脏"，实际枚举仍由 AsyncEnumerator 在后台执行。
// </zh-CN>
// <en>Directory change watcher using ReadDirectoryChangesW (contract E9).</en>
// </lang>
#pragma once

#include "pane_state.h"

#include <windows.h>

#include <atomic>
#include <memory>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace hid {

struct DirtyPane {
    PaneId pane_id = 0;
    std::uint64_t sequence = 0;
};

class DirectoryWatcher {
public:
    DirectoryWatcher() = default;
    ~DirectoryWatcher();

    DirectoryWatcher(const DirectoryWatcher&) = delete;
    DirectoryWatcher& operator=(const DirectoryWatcher&) = delete;

    // 监听/停止监听一个窗格目录。
    void Watch(PaneId pane, const std::wstring& path);
    void Unwatch(PaneId pane);

    // UI 线程取出脏窗格序列。
    std::vector<DirtyPane> PollDirty();

private:
    struct WatchEntry {
        PaneId pane = 0;
        std::wstring path;
        HANDLE handle = INVALID_HANDLE_VALUE;
        std::thread thread;
        std::atomic<bool> stop{false};
    };

    std::mutex mutex_;
    std::unordered_map<PaneId, std::unique_ptr<WatchEntry>> watches_;
    std::vector<DirtyPane> dirty_;
    std::atomic<std::uint64_t> sequence_{0};
    std::atomic<bool> shutdown_{false};

    void WatchThread(WatchEntry* entry);
    // 停止一个监视项并 join 其线程。调用方必须持有 mutex_；
    // WatchThread 在 stop 时直接返回、不再申请 mutex_，因此锁内 join 安全。
    void StopEntryLocked(WatchEntry* entry) noexcept;
};

} // namespace hid
