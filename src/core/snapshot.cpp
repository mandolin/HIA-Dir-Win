// <lang>
// <zh-CN>目录批量枚举实现。用 GetFileInformationByHandleEx(FileIdBothDirectoryInfo)
// 一次读多条记录，避免逐条 FindNextFile + malloc。
// 选 FileIdBothDirectoryInfo 而非 FileFullDirectoryInfo：前者含 FileId（FRN），
// 是选中状态跨重命名保持稳定的关键。
// 参考：dev/benchmarks/c/bulk.c。设计依据：design/software/view-modes.md §5、ADR-0004。</zh-CN>
// <en>Batched directory enumeration using GetFileInformationByHandleEx.
// Reference: dev/benchmarks/c/bulk.c (1M files in 283 ms).</en>
// </lang>
#include "snapshot.h"

#include <windows.h>

#include <chrono>
#include <cstddef>
#include <cstring>

namespace hid {
namespace {

constexpr DWORD kBufferSize = 64 * 1024;

} // namespace

bool EnumerateDirectory(const std::wstring& path, DirectorySnapshot& out) {
    out.clear();
    out.path = path;

    const auto start = std::chrono::steady_clock::now();

    HANDLE handle = CreateFileW(
        path.c_str(),
        FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS,
        nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;

    // 预留空间：避免 100 万文件时反复扩容。
    out.records.reserve(4096);
    out.string_pool.reserve(64 * 1024);

    alignas(8) std::byte buffer[kBufferSize];

    for (;;) {
        BOOL ok = GetFileInformationByHandleEx(
            handle, FileIdBothDirectoryInfo, buffer, kBufferSize);
        if (!ok) break;

        // GetFileInformationByHandleEx 不返回实际写入字节数；
        // 用 NextEntryOffset == 0 标识本批最后一条记录。
        const auto* info = reinterpret_cast<const FILE_ID_BOTH_DIR_INFO*>(buffer);

        for (;;) {
            FileRecord record{};
            const auto file_id = (static_cast<std::uint64_t>(info->FileId.HighPart) << 32) |
                                 static_cast<std::uint64_t>(info->FileId.LowPart);
            record.frn = file_id;
            record.size = (static_cast<std::uint64_t>(info->EndOfFile.HighPart) << 32) |
                          info->EndOfFile.LowPart;
            record.last_write = (static_cast<std::uint64_t>(info->LastWriteTime.HighPart) << 32) |
                                info->LastWriteTime.LowPart;
            record.attributes = info->FileAttributes;
            record.is_directory = (info->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

            if (info->FileNameLength > 0) {
                const auto old_size = out.string_pool.size();
                const auto char_count = info->FileNameLength / sizeof(wchar_t);
                // resize + memcpy 批量追加，避免逐字符 insert 的 100 万次函数调用。
                out.string_pool.resize(old_size + char_count);
                std::memcpy(out.string_pool.data() + old_size, info->FileName,
                            info->FileNameLength);
                record.name_offset = static_cast<std::uint32_t>(old_size);
                record.name_length = static_cast<std::uint32_t>(char_count);
            }

            // 排除 . 与 ..：它们不是真实文件项，过滤和比较都不应计入。
            const bool dot_entry = record.name_length == 1 &&
                info->FileName[0] == L'.';
            const bool dotdot_entry = record.name_length == 2 &&
                info->FileName[0] == L'.' && info->FileName[1] == L'.';
            if (!dot_entry && !dotdot_entry) out.records.push_back(record);

            if (info->NextEntryOffset == 0) break;
            info = reinterpret_cast<const FILE_ID_BOTH_DIR_INFO*>(
                reinterpret_cast<const std::byte*>(info) + info->NextEntryOffset);
        }
    }

    CloseHandle(handle);
    out.enumerated = true;

    const auto finish = std::chrono::steady_clock::now();
    out.enumerate_ms = static_cast<std::uint64_t>(
        std::chrono::duration<double, std::milli>(finish - start).count());
    return true;
}

} // namespace hid
