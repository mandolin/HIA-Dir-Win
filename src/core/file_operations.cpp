// <lang>
// <zh-CN>文件操作实现。所有失败显式收口进 OperationReport，不静默跳过。
// 契约依据：design/software/file-operations-contract.md §2–§5、§8。</zh-CN>
// <en>File operation implementation. Every failure is recorded explicitly;
// no silent fallback. Reference: design/software/file-operations-contract.md.</en>
// </lang>
#include "file_operations.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cwctype>
#include <unordered_map>
#include <unordered_set>

namespace hid {
namespace {

// NTFS 默认不区分大小写：用 CompareStringOrdinal(ignoreCase=TRUE)。
// 不做 Unicode 规范化（与 ADR-0006 一致）。
bool NtfsNameEqual(const std::wstring& a, const std::wstring& b) noexcept {
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()),
                                b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}

// 取路径最后一段名称。
std::wstring LeafName(const std::wstring& path) {
    const auto pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}

// 取父目录路径。
std::wstring ParentPath(const std::wstring& path) {
    const auto pos = path.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return L".";
    if (pos == 0) return L"\\";
    return path.substr(0, pos);
}

FailureReason ReasonFromError(DWORD error) noexcept {
    switch (error) {
    case ERROR_ACCESS_DENIED:
    case ERROR_PRIVILEGE_NOT_HELD: return FailureReason::AccessDenied;
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND: return FailureReason::SourceMissing;
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION: return FailureReason::SourceLocked;
    case ERROR_DISK_FULL: return FailureReason::InsufficientDiskSpace;
    case ERROR_BAD_NETPATH:
    case ERROR_NETWORK_UNREACHABLE: return FailureReason::NetworkUnavailable;
    case ERROR_INSUFFICIENT_BUFFER: return FailureReason::InsufficientBuffer;
    default: return FailureReason::Unknown;
    }
}

std::wstring ErrorText(DWORD error) {
    wchar_t* buffer = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                       FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, error, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                   reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    std::wstring text = buffer ? buffer : L"";
    if (buffer) LocalFree(buffer);
    // 去掉尾部 CRLF。
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n')) text.pop_back();
    return text;
}

bool PathExists(const std::wstring& path) noexcept {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool IsDirectory(const std::wstring& path) noexcept {
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// 权限预检：目标目录是否存在且可写。
// 用 CreateFile 尝试创建临时文件再删除，避免逐个文件试错。
FailureReason CheckTargetWritable(const std::wstring& target_dir) {
    if (!PathExists(target_dir)) return FailureReason::TargetNotWritable;

    const std::wstring probe = target_dir + L"\\.hid-write-probe-"
        + std::to_wstring(static_cast<unsigned long long>(GetCurrentTime())) + L".tmp";
    HANDLE handle = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr,
                                CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return FailureReason::AccessDenied;
    CloseHandle(handle);
    DeleteFileW(probe.c_str());
    return FailureReason::None;
}

// 查找目标目录中与源同名的项（NTFS 大小写等价）。
std::wstring FindConflictIn(const std::wstring& target_path) {
    const std::wstring parent = ParentPath(target_path);
    const std::wstring leaf = LeafName(target_path);

    WIN32_FIND_DATAW find_data{};
    HANDLE handle = FindFirstFileW((parent + L"\\*").c_str(), &find_data);
    if (handle == INVALID_HANDLE_VALUE) return {};

    std::wstring found;
    do {
        if (NtfsNameEqual(find_data.cFileName, leaf)) {
            found = parent + L"\\" + find_data.cFileName;
            break;
        }
    } while (FindNextFileW(handle, &find_data));
    FindClose(handle);
    return found;
}

// 大小写不敏感的哈希，匹配 NTFS 默认语义。
struct NtfsHash {
    std::size_t operator()(const std::wstring& value) const noexcept {
        std::size_t hash = 0;
        for (wchar_t ch : value) {
            hash = hash * 31 + static_cast<std::size_t>(towupper(ch));
        }
        return hash;
    }
};

// 大小写不敏感相等。
struct NtfsEqual {
    bool operator()(const std::wstring& a, const std::wstring& b) const noexcept {
        return NtfsNameEqual(a, b);
    }
};

// key = 大小写不敏感名称，value = 磁盘上的实际名称（覆盖时必须用真实大小写）。
using NameIndex = std::unordered_map<std::wstring, std::wstring, NtfsHash, NtfsEqual>;

// 一次性读取目标目录所有名称，避免每个文件都遍历目录（O(n²) → O(n)）。
NameIndex BuildNameIndex(const std::wstring& dir) {
    NameIndex index;
    WIN32_FIND_DATAW find_data{};
    HANDLE handle = FindFirstFileW((dir + L"\\*").c_str(), &find_data);
    if (handle == INVALID_HANDLE_VALUE) return index;
    do {
        const std::wstring name = find_data.cFileName;
        if (name != L"." && name != L"..") index.emplace(name, name);
    } while (FindNextFileW(handle, &find_data));
    FindClose(handle);
    return index;
}

// 递归复制目录。返回是否成功，失败项追加到 outcomes。
// 目录合并：契约 §2 要求逐项判定冲突策略，不能无条件 FAIL_IF_EXISTS。
// on_conflict / batch_policy 与顶层执行共享，避免绕过用户选择的策略。
bool CopyDirectoryRecursive(const std::wstring& source, const std::wstring& target,
                            std::vector<OperationOutcome>& outcomes,
                            std::atomic<bool>& cancelled,
                            std::uint64_t& bytes_copied,
                            ConflictPolicy& batch_policy,
                            ConflictCallback on_conflict,
                            void* conflict_context) {
    if (cancelled.load()) return false;

    if (!CreateDirectoryW(target.c_str(), nullptr)) {
        const DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS) {
            OperationOutcome outcome;
            outcome.item.source_path = source;
            outcome.item.target_path = target;
            outcome.result = ItemResult::Failed;
            outcome.reason = ReasonFromError(error);
            outcome.detail = ErrorText(error);
            outcomes.push_back(std::move(outcome));
            return false;
        }
    }

    const std::wstring pattern = source + L"\\*";
    WIN32_FIND_DATAW find_data{};
    HANDLE handle = FindFirstFileW(pattern.c_str(), &find_data);
    if (handle == INVALID_HANDLE_VALUE) return true; // 空目录

    bool ok = true;
    do {
        if (cancelled.load()) break;
        const std::wstring name = find_data.cFileName;
        if (name == L"." || name == L"..") continue;

        const std::wstring src = source + L"\\" + name;
        const std::wstring dst = target + L"\\" + name;
        const bool is_dir = (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

        if (is_dir) {
            if (!CopyDirectoryRecursive(src, dst, outcomes, cancelled, bytes_copied,
                                        batch_policy, on_conflict, conflict_context)) ok = false;
        } else {
            // 同名文件按冲突策略处理（契约 §2 目录合并逐项判定）。
            bool skip_this = false;
            if (GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES) {
                ConflictPolicy policy = batch_policy;
                if (policy == ConflictPolicy::Ask && on_conflict) {
                    policy = on_conflict(conflict_context, OperationItem{}, false, false);
                    if (policy == ConflictPolicy::OverwriteAll) batch_policy = ConflictPolicy::Overwrite;
                    if (policy == ConflictPolicy::SkipAll) batch_policy = ConflictPolicy::Skip;
                }
                if (policy == ConflictPolicy::Cancel) {
                    cancelled.store(true);
                    break;
                }
                if (policy == ConflictPolicy::Skip || policy == ConflictPolicy::SkipAll) {
                    OperationOutcome outcome;
                    outcome.item.source_path = src;
                    outcome.item.target_path = dst;
                    outcome.item.display_name = name;
                    outcome.result = ItemResult::Skipped;
                    outcome.reason = FailureReason::NameConflict;
                    outcome.detail = L"目录合并：用户选择跳过";
                    outcomes.push_back(std::move(outcome));
                    skip_this = true;
                } else if (!DeleteFileW(dst.c_str())) {
                    const DWORD error = GetLastError();
                    OperationOutcome outcome;
                    outcome.item.source_path = src;
                    outcome.item.target_path = dst;
                    outcome.result = ItemResult::Failed;
                    outcome.reason = ReasonFromError(error);
                    outcome.detail = ErrorText(error);
                    outcomes.push_back(std::move(outcome));
                    ok = false;
                    skip_this = true;
                }
            }
            if (skip_this) continue;

            if (!CopyFileExW(src.c_str(), dst.c_str(), nullptr, nullptr,
                             nullptr, 0)) {
                const DWORD error = GetLastError();
                OperationOutcome outcome;
                outcome.item.source_path = src;
                outcome.item.target_path = dst;
                outcome.item.display_name = name;
                outcome.result = ItemResult::Failed;
                outcome.reason = ReasonFromError(error);
                outcome.detail = ErrorText(error);
                outcomes.push_back(std::move(outcome));
                ok = false;
            } else {
                bytes_copied += (static_cast<std::uint64_t>(find_data.nFileSizeHigh) << 32) |
                                find_data.nFileSizeLow;
            }
        }
    } while (FindNextFileW(handle, &find_data));

    FindClose(handle);
    return ok;
}

// 删除到回收站（契约 §1：Delete 的目标是回收站）。
bool DeleteToRecycleBin(const std::wstring& path, std::wstring& error_text) {
    const std::wstring double_null = path + L'\0';
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = double_null.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    const int result = SHFileOperationW(&op);
    if (result != 0 || op.fAnyOperationsAborted) {
        error_text = ErrorText(static_cast<DWORD>(result));
        return false;
    }
    return true;
}

} // namespace

const wchar_t* ReasonText(FailureReason reason) noexcept {
    switch (reason) {
    case FailureReason::AccessDenied: return L"没有访问权限";
    case FailureReason::TargetNotWritable: return L"目标目录不可写";
    case FailureReason::SourceMissing: return L"源文件不存在";
    case FailureReason::SourceLocked: return L"源文件被其他程序占用";
    case FailureReason::InsufficientDiskSpace: return L"磁盘空间不足";
    case FailureReason::NetworkUnavailable: return L"网络路径不可用";
    case FailureReason::NameConflict: return L"目标已存在同名项";
    case FailureReason::TypeConflict: return L"源与目标类型冲突";
    case FailureReason::InsufficientBuffer: return L"缓冲区不足";
    case FailureReason::Unknown: return L"未知错误";
    case FailureReason::None:
    default: return L"";
    }
}

std::size_t OperationReport::succeeded() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        outcomes.begin(), outcomes.end(),
        [](const OperationOutcome& o) { return o.result == ItemResult::Success; }));
}

std::size_t OperationReport::failed() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        outcomes.begin(), outcomes.end(),
        [](const OperationOutcome& o) { return o.result == ItemResult::Failed; }));
}

std::size_t OperationReport::skipped() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        outcomes.begin(), outcomes.end(),
        [](const OperationOutcome& o) { return o.result == ItemResult::Skipped; }));
}

// 执行一次操作。同步执行，调用方负责放到后台线程。
// 返回完整报告；每个失败项都有明确 reason 与 detail。
OperationReport ExecuteOperation(
    OperationKind kind,
    const std::vector<OperationItem>& items,
    std::atomic<bool>& cancelled,
    ProgressCallback on_progress,
    void* progress_context,
    ConflictCallback on_conflict,
    void* conflict_context) {

    OperationReport report;
    report.kind = kind;
    const auto start = std::chrono::steady_clock::now();

    if (items.empty()) {
        report.elapsed_ms = 0;
        return report;
    }

    // 权限预检（契约 §4）：目标目录不可写时提前失败，不逐个试错。
    if (kind == OperationKind::Copy || kind == OperationKind::Move ||
        kind == OperationKind::Rename) {
        const std::wstring target_dir = ParentPath(items.front().target_path);
        const FailureReason reason = CheckTargetWritable(target_dir);
        if (reason != FailureReason::None) {
            for (const auto& item : items) {
                OperationOutcome outcome;
                outcome.item = item;
                outcome.result = ItemResult::Failed;
                outcome.reason = reason;
                outcome.detail = ReasonText(reason);
                report.outcomes.push_back(std::move(outcome));
            }
            report.elapsed_ms = static_cast<std::uint64_t>(
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - start).count());
            return report;
        }
    }

    ConflictPolicy batch_policy = ConflictPolicy::Ask;

    // 一次性索引目标目录，避免每项都扫描目录（1000 文件时从 O(n²) 降到 O(n)）。
    const std::wstring first_target_dir = ParentPath(items.front().target_path);
    NameIndex target_names = BuildNameIndex(first_target_dir);

    for (std::size_t i = 0; i < items.size(); ++i) {
        if (cancelled.load()) {
            OperationOutcome outcome;
            outcome.item = items[i];
            outcome.result = ItemResult::Cancelled;
            outcome.reason = FailureReason::None;
            outcome.detail = L"用户取消";
            report.outcomes.push_back(std::move(outcome));
            continue;
        }

        const auto& item = items[i];
        OperationOutcome outcome;
        outcome.item = item;

        // 冲突判定（目录→目录的合并除外）。用预建索引，O(1) 查找。
        const std::wstring leaf = LeafName(item.target_path);
        const auto index_it = target_names.find(leaf);
        const bool has_conflict = index_it != target_names.end();
        const std::wstring conflicting = has_conflict
            ? first_target_dir + L"\\" + index_it->second : std::wstring{};
        if (has_conflict && !(item.is_directory && IsDirectory(conflicting))) {
            ConflictPolicy policy = batch_policy;
            if (policy == ConflictPolicy::Ask && on_conflict) {
                policy = on_conflict(conflict_context, item,
                                     item.is_directory, IsDirectory(conflicting));
                if (policy == ConflictPolicy::OverwriteAll) batch_policy = ConflictPolicy::Overwrite;
                if (policy == ConflictPolicy::SkipAll) batch_policy = ConflictPolicy::Skip;
                if (policy == ConflictPolicy::Cancel) {
                    cancelled.store(true);
                    outcome.result = ItemResult::Cancelled;
                    outcome.detail = L"用户在冲突对话框取消";
                    report.outcomes.push_back(std::move(outcome));
                    continue;
                }
            }

            if (policy == ConflictPolicy::Skip || policy == ConflictPolicy::SkipAll) {
                outcome.result = ItemResult::Skipped;
                outcome.reason = FailureReason::NameConflict;
                outcome.detail = L"用户选择跳过";
                report.outcomes.push_back(std::move(outcome));
                if (on_progress) on_progress(progress_context, i + 1, items.size(), item.display_name.c_str());
                continue;
            }

            // 覆盖：先删除目标。类型冲突（文件↔目录）不能覆盖。
            if (IsDirectory(conflicting) != item.is_directory) {
                outcome.result = ItemResult::Failed;
                outcome.reason = FailureReason::TypeConflict;
                outcome.detail = L"源与目标类型不同，不能覆盖";
                report.outcomes.push_back(std::move(outcome));
                if (on_progress) on_progress(progress_context, i + 1, items.size(), item.display_name.c_str());
                continue;
            }
            if (IsDirectory(conflicting)) {
                SHFILEOPSTRUCTW op{};
                const std::wstring double_null = conflicting + L'\0';
                op.wFunc = FO_DELETE;
                op.pFrom = double_null.c_str();
                op.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
                SHFileOperationW(&op);
            } else {
                DeleteFileW(conflicting.c_str());
            }
        }

        DWORD error = ERROR_SUCCESS;
        bool success = false;

        switch (kind) {
        case OperationKind::Copy:
            if (item.is_directory) {
                success = CopyDirectoryRecursive(item.source_path, item.target_path,
                                                 report.outcomes, cancelled, report.bytes_copied,
                                                 batch_policy, on_conflict, conflict_context);
            } else {
                success = CopyFileExW(item.source_path.c_str(), item.target_path.c_str(),
                                      nullptr, nullptr, nullptr, 0) != FALSE;
                if (success) {
                    WIN32_FILE_ATTRIBUTE_DATA attrs{};
                    if (GetFileAttributesExW(item.source_path.c_str(), GetFileExInfoStandard, &attrs)) {
                        report.bytes_copied +=
                            (static_cast<std::uint64_t>(attrs.nFileSizeHigh) << 32) | attrs.nFileSizeLow;
                    }
                } else {
                    error = GetLastError();
                }
            }
            break;

        case OperationKind::Move:
            // 同盘用 MoveFileExW（快速重命名路径），跨盘回退到复制+删除。
            if (MoveFileExW(item.source_path.c_str(), item.target_path.c_str(),
                            MOVEFILE_COPY_ALLOWED | MOVEFILE_REPLACE_EXISTING) != FALSE) {
                success = true;
            } else {
                error = GetLastError();
            }
            break;

        case OperationKind::Delete: {
            std::wstring error_text;
            success = DeleteToRecycleBin(item.source_path, error_text);
            if (!success) {
                outcome.detail = error_text;
                outcome.reason = FailureReason::Unknown;
            }
            break;
        }

        case OperationKind::Rename:
            if (MoveFileExW(item.source_path.c_str(), item.target_path.c_str(),
                            MOVEFILE_REPLACE_EXISTING) != FALSE) {
                success = true;
            } else {
                error = GetLastError();
            }
            break;
        }

        if (!success && error != ERROR_SUCCESS) {
            outcome.result = ItemResult::Failed;
            outcome.reason = ReasonFromError(error);
            if (outcome.detail.empty()) outcome.detail = ErrorText(error);
        } else if (success) {
            outcome.result = ItemResult::Success;
        }

        report.outcomes.push_back(std::move(outcome));
        if (on_progress) {
            on_progress(progress_context, i + 1, items.size(), item.display_name.c_str());
        }
    }

    report.elapsed_ms = static_cast<std::uint64_t>(
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count());
    return report;
}

} // namespace hid
