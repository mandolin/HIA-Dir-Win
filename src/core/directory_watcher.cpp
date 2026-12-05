// <lang>
// <zh-CN>目录变更监听实现。ReadDirectoryChangesW 阻塞等待，收到事件后
// 只标记窗格为脏；枚举由 AsyncEnumerator 后台完成，UI 线程不阻塞。设计依据：design/software/file-operations-contract.md §6（E9）。</zh-CN>
// <en>Directory watcher implementation.</en>
// </lang>
#include "directory_watcher.h"

#include <algorithm>

namespace hid {

DirectoryWatcher::~DirectoryWatcher() {
    shutdown_.store(true);
    std::vector<WatchEntry*> entries;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& [pane, entry] : watches_) {
            entry->stop.store(true);
            if (entry->handle != INVALID_HANDLE_VALUE) {
                CancelIo(entry->handle);
                CloseHandle(entry->handle);
                entry->handle = INVALID_HANDLE_VALUE;
            }
            entries.push_back(entry.get());
        }
    }
    for (auto* entry : entries) {
        if (entry->thread.joinable()) entry->thread.join();
    }
}

void DirectoryWatcher::Watch(PaneId pane, const std::wstring& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = watches_.find(pane);
    if (it != watches_.end()) {
        if (it->second->path == path && !it->second->stop.load()) return;
        // 路径变化：停止旧监听（不 erase，等线程自行退出后由析构统一清理）。
        it->second->stop.store(true);
        if (it->second->handle != INVALID_HANDLE_VALUE) {
            CancelIo(it->second->handle);
            CloseHandle(it->second->handle);
            it->second->handle = INVALID_HANDLE_VALUE;
        }
    }

    auto entry = std::make_unique<WatchEntry>();
    entry->pane = pane;
    entry->path = path;
    entry->handle = CreateFileW(
        path.c_str(), FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (entry->handle == INVALID_HANDLE_VALUE) return;

    WatchEntry* raw = entry.get();
    watches_[pane] = std::move(entry);
    raw->thread = std::thread(&DirectoryWatcher::WatchThread, this, raw);
}

void DirectoryWatcher::Unwatch(PaneId pane) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = watches_.find(pane);
    if (it == watches_.end()) return;
    // 不 erase：WatchThread 持有 entry 裸指针，必须等它退出后才能释放。
    // 标记停止 + 关闭句柄唤醒阻塞的 ReadDirectoryChangesW。
    it->second->stop.store(true);
    if (it->second->handle != INVALID_HANDLE_VALUE) {
        CancelIo(it->second->handle);
        CloseHandle(it->second->handle);
        it->second->handle = INVALID_HANDLE_VALUE;
    }
}

void DirectoryWatcher::WatchThread(WatchEntry* entry) {
    alignas(8) BYTE buffer[16 * 1024];
    constexpr DWORD kFlags = FILE_NOTIFY_CHANGE_FILE_NAME |
                             FILE_NOTIFY_CHANGE_DIR_NAME |
                             FILE_NOTIFY_CHANGE_SIZE |
                             FILE_NOTIFY_CHANGE_LAST_WRITE;

    while (!entry->stop.load() && !shutdown_.load()) {
        DWORD returned = 0;
        OVERLAPPED overlapped{};
        overlapped.hEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

        BOOL ok = ReadDirectoryChangesW(entry->handle, buffer, sizeof(buffer),
                                        FALSE, kFlags, &returned,
                                        &overlapped, nullptr);
        if (!ok) {
            CloseHandle(overlapped.hEvent);
            if (entry->stop.load() || shutdown_.load()) return;
            Sleep(100);
            continue;
        }

        DWORD bytes = 0;
        const BOOL completed = GetOverlappedResult(entry->handle, &overlapped,
                                                   &bytes, TRUE);
        CloseHandle(overlapped.hEvent);
        if (!completed || entry->stop.load() || shutdown_.load()) return;

        if (bytes > 0) {
            std::lock_guard<std::mutex> lock(mutex_);
            dirty_.push_back({entry->pane, sequence_.fetch_add(1)});
        }
    }
}

std::vector<DirtyPane> DirectoryWatcher::PollDirty() {
    std::lock_guard<std::mutex> lock(mutex_);
    auto result = std::move(dirty_);
    dirty_.clear();
    return result;
}

} // namespace hid
