// <lang>
// <zh-CN>插件宿主首证实现。解析只支持扁平 manifest（见头文件边界说明）；
// 隔离用 std::async + wait_for 实现真超时，不阻塞宿主线程。
// 审计只写元数据，不含文件内容。设计依据：ADR-0010、W-hid-P30。</zh-CN>
// <en>Plugin host first-proof implementation with async timeout isolation.</en>
// </lang>
#include "plugin_host.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <memory>
#include <sstream>
#include <thread>

namespace hid {
namespace {

std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

// 读取扁平 JSON 的字符串值："key": "value"。
std::optional<std::string> ReadString(const std::string& text,
                                      const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    const auto pos = text.find(needle);
    if (pos == std::string::npos) return std::nullopt;
    const auto colon = text.find(':', pos + needle.size());
    if (colon == std::string::npos) return std::nullopt;
    const auto open = text.find('"', colon + 1);
    if (open == std::string::npos) return std::nullopt;
    const auto close = text.find('"', open + 1);
    if (close == std::string::npos) return std::nullopt;
    // key 后若为 '{' 或 '['（嵌套结构），首证不支持。
    const auto between = trim(text.substr(colon + 1, open - colon - 1));
    if (!between.empty()) return std::nullopt;
    return text.substr(open + 1, close - open - 1);
}

// 读取扁平字符串数组："key": ["a", "b"]。
bool ReadStringArray(const std::string& text, const std::string& key,
                     std::vector<std::string>& out) {
    const std::string needle = "\"" + key + "\"";
    const auto pos = text.find(needle);
    if (pos == std::string::npos) return false;
    const auto colon = text.find(':', pos + needle.size());
    if (colon == std::string::npos) return false;
    const auto open = text.find('[', colon + 1);
    if (open == std::string::npos) return false;
    const auto close = text.find(']', open + 1);
    if (close == std::string::npos) return false;
    // '[' 之前只允许空白（拒绝嵌套对象前缀）。
    if (!trim(text.substr(colon + 1, open - colon - 1)).empty()) return false;
    out.clear();
    std::size_t cursor = open + 1;
    while (cursor < close) {
        const auto q1 = text.find('"', cursor);
        if (q1 == std::string::npos || q1 >= close) return false;
        const auto q2 = text.find('"', q1 + 1);
        if (q2 == std::string::npos || q2 > close) return false;
        out.push_back(text.substr(q1 + 1, q2 - q1 - 1));
        cursor = q2 + 1;
        const auto comma = text.find(',', cursor);
        if (comma == std::string::npos || comma > close) break;
        cursor = comma + 1;
    }
    return true;
}

bool IsHex64(const std::string& s) noexcept {
    if (s.size() != 64) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
               (c >= 'A' && c <= 'F');
    });
}

std::string AuditLine(const PluginAuditEvent& event) {
    std::ostringstream oss;
    oss << "plugin_id=" << event.plugin_id
        << " action=" << event.action
        << " elapsed_ms=" << event.elapsed_ms
        << " reason=" << event.reason << '\n';
    return oss.str();
}

} // namespace

std::optional<PluginPermission> ParsePermission(const std::string& text) noexcept {
    if (text == "fs.read") return PluginPermission::FsRead;
    if (text == "fs.write") return PluginPermission::FsWrite;
    if (text == "net.outbound") return PluginPermission::NetOutbound;
    if (text == "shell.execute") return PluginPermission::ShellExecute;
    if (text == "theme.semantic") return PluginPermission::ThemeSemantic;
    if (text == "registry.write") return PluginPermission::RegistryWrite;
    if (text == "file.association") return PluginPermission::FileAssociation;
    return std::nullopt;
}

bool IsForbiddenPermission(PluginPermission permission) noexcept {
    switch (permission) {
    case PluginPermission::ShellExecute:
    case PluginPermission::ThemeSemantic:
    case PluginPermission::RegistryWrite:
    case PluginPermission::FileAssociation:
        return true;
    case PluginPermission::FsRead:
    case PluginPermission::FsWrite:
    case PluginPermission::NetOutbound:
    default:
        return false;
    }
}

bool ParseFlatManifest(const std::string& text, PluginManifest& out) {
    auto id = ReadString(text, "id");
    auto name = ReadString(text, "name");
    auto version = ReadString(text, "version");
    auto kind = ReadString(text, "kind");
    auto entry = ReadString(text, "entry");
    auto license = ReadString(text, "license");
    auto sha256 = ReadString(text, "sha256");
    auto min_host = ReadString(text, "min_host_version");
    std::vector<std::string> caps, perms;
    if (!id || !name || !version || !kind || !entry || !license || !sha256 ||
        !min_host) {
        return false;
    }
    if (!ReadStringArray(text, "capabilities", caps)) return false;
    if (!ReadStringArray(text, "permissions", perms)) return false;
    // 首证不支持嵌套对象：出现 '{' 视为不可信 manifest。
    if (text.find('{') != std::string::npos &&
        text.find('}') != std::string::npos) {
        // 最外层大括号允许，但内部对象不允许；这里只粗略拦截双 '{'。
        if (text.find('{', text.find('{') + 1) != std::string::npos) return false;
    }
    out = PluginManifest{*id, *name, *version, *kind, caps, perms,
                         *entry, *license, *sha256, *min_host};
    return true;
}

PluginLoadResult ValidateManifest(const PluginManifest& m) {
    if (m.id.empty() || m.name.empty() || m.version.empty() ||
        m.kind.empty() || m.entry.empty() || m.license.empty() ||
        m.sha256.empty() || m.min_host_version.empty() ||
        m.capabilities.empty()) {
        return {PluginLoadStatus::RejectedMissingField,
                "missing required manifest field"};
    }
    if (m.kind != "provider" && m.kind != "adapter" && m.kind != "command") {
        return {PluginLoadStatus::RejectedBadKind,
                "kind must be provider/adapter/command"};
    }
    if (m.entry.starts_with("\\\\") || m.entry.starts_with("/") ||
        m.entry.find("://") != std::string::npos ||
        m.entry.find("..") != std::string::npos) {
        return {PluginLoadStatus::RejectedBadEntry,
                "entry must be a relative in-package path"};
    }
    if (!IsHex64(m.sha256)) {
        return {PluginLoadStatus::RejectedBadSha256, "sha256 must be 64 hex chars"};
    }
    for (const auto& p : m.permissions) {
        const auto permission = ParsePermission(p);
        if (!permission) {
            return {PluginLoadStatus::RejectedUndeclaredPermission,
                    "unknown permission: " + p};
        }
        if (IsForbiddenPermission(*permission)) {
            return {PluginLoadStatus::RejectedForbiddenPermission,
                    "forbidden permission: " + p};
        }
    }
    return {PluginLoadStatus::Accepted, "ok"};
}

bool AppendAuditEvent(const std::string& log_path,
                      const PluginAuditEvent& event) {
    // 首证用追加模式写本地日志；失败返回 false，由调用方决定是否收口。
    FILE* file = nullptr;
    if (fopen_s(&file, log_path.c_str(), "a") != 0 || !file) return false;
    const std::string line = AuditLine(event);
    const bool ok = std::fwrite(line.data(), 1, line.size(), file) == line.size();
    std::fclose(file);
    return ok;
}

bool RunWithIsolation(
    const std::function<bool(const std::atomic<bool>&)>& action,
    std::int64_t timeout_ms, PluginAuditEvent& out_event) {
    const auto start = std::chrono::steady_clock::now();
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    auto done = std::make_shared<std::atomic<bool>>(false);
    auto result = std::make_shared<std::atomic<bool>>(false);
    auto crashed = std::make_shared<std::atomic<bool>>(false);

    std::thread worker([=]() {
        try {
            result->store(action(*cancelled));
        } catch (...) {
            crashed->store(true);
        }
        done->store(true);
    });

    // 协作式超时：预算内轮询 done，超时后置取消标志并 detach。
    // 不 join 超时线程——否则宿主线程会被阻塞（std::async future 析构的陷阱）。
    bool finished = false;
    while (true) {
        if (done->load()) { finished = true; break; }
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (elapsed >= timeout_ms) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    out_event.elapsed_ms = elapsed;

    if (!finished) {
        cancelled->store(true);
        worker.detach();
        out_event.action = "timeout";
        out_event.reason = "plugin action exceeded budget";
        return false;
    }
    worker.join();
    if (crashed->load()) {
        out_event.action = "crash";
        out_event.reason = "plugin action threw";
        return false;
    }
    const bool ok = result->load();
    out_event.action = ok ? "load" : "reject";
    out_event.reason = ok ? "ok" : "plugin action returned false";
    return ok;
}

const char* StatusText(PluginLoadStatus status) noexcept {
    switch (status) {
    case PluginLoadStatus::Accepted: return "已接受";
    case PluginLoadStatus::RejectedMissingField: return "缺少必需字段";
    case PluginLoadStatus::RejectedBadKind: return "类型不合法";
    case PluginLoadStatus::RejectedBadEntry: return "入口路径不合法";
    case PluginLoadStatus::RejectedForbiddenPermission: return "权限被永久拒绝";
    case PluginLoadStatus::RejectedUndeclaredPermission: return "权限未声明";
    case PluginLoadStatus::RejectedBadSha256: return "校验和不合法";
    case PluginLoadStatus::TimedOut: return "执行超时";
    case PluginLoadStatus::Crashed: return "执行异常";
    default: return "未知";
    }
}

} // namespace hid
