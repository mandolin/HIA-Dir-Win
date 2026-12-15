// <lang>
// <zh-CN>目录快照：一次批量枚举的完整结果，扁平记录 + 字符串池。
// 视图只操作索引，不反复分配对象。批量 API 依据 ADR-0004：
// GetFileInformationByHandleEx(FileFullDirectoryInfo)。
// 设计依据：design/software/layout-model.md §4、view-modes.md §5。</zh-CN>
// <en>Directory snapshot: batched enumeration into flat records plus a
// string pool. Views operate on indexes, not allocated objects.
// Design reference: ADR-0004, design/software/view-modes.md §5.</en>
// </lang>
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hid {

// 快照 revision：每次构造分配新值，进程内单调递增，永不复用。
inline std::uint64_t NextRevision() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return counter.fetch_add(1, std::memory_order_relaxed) + 1;
}

// 扁平文件记录，固定大小，便于批量存储。
struct FileRecord {
    std::uint64_t frn = 0;           // 文件引用号，作为稳定标识
    std::uint64_t size = 0;
    std::uint64_t last_write = 0;    // FILETIME
    std::uint32_t attributes = 0;
    std::uint32_t name_offset = 0;   // 相对字符串池的字节偏移
    std::uint32_t name_length = 0;   // UTF-16 字符数
    bool is_directory = false;
};

// 目录快照：一次枚举的结果。
struct DirectorySnapshot {
    // 全局唯一标识。堆地址会被复用，视图缓存必须按 revision 判断失效，
    // 不能按指针地址（W-hid-P30-S1 崩溃修复）。
    std::uint64_t revision = NextRevision();

    std::wstring path;
    std::vector<FileRecord> records;
    std::vector<wchar_t> string_pool;
    std::uint64_t usn = 0;              // 枚举完成时的 USN 游标
    std::uint64_t enumerate_ms = 0;     // 枚举耗时（性能记录）
    bool enumerated = false;            // 是否已完成一次枚举（区分"枚举中"与"空目录"）

    // 取文件名（不分配，返回指向字符串池的视图）。
    std::wstring_view name_of(const FileRecord& record) const noexcept {
        if (record.name_offset >= string_pool.size()) return {};
        return {string_pool.data() + record.name_offset, record.name_length};
    }

    void clear() noexcept {
        revision = NextRevision();  // 内容重置即视为新快照，缓存必须失效
        path.clear();
        records.clear();
        string_pool.clear();
        usn = 0;
        enumerate_ms = 0;
        enumerated = false;
    }
};

// 同步枚举目录到快照（调用方负责放到后台线程）。
// 返回 false 表示打开目录失败（权限/路径不存在）。
bool EnumerateDirectory(const std::wstring& path, DirectorySnapshot& out);

} // namespace hid
