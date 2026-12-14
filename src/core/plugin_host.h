// <lang>
// <zh-CN>插件宿主首证：manifest 校验、权限白名单、失败隔离与审计。
// 首证不加载真实插件二进制（C 类需逐项授权），只验证受控加载前的
// 治理闭环：缺字段/越权/超时/异常必须被宿主拦住且不污染状态。
// 设计依据：ADR-0010（Accepted）、W-hid-P30、C-hid-P5 非目标。</zh-CN>
// <en>Plugin host first proof: manifest validation, permission whitelist,
// failure isolation and audit. No real plugin binary is loaded.</en>
// </lang>
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace hid {

// ADR-0010 §2.3 权限。永久拒绝项不出现在白名单里。
enum class PluginPermission : std::uint8_t {
    FsRead = 0,
    FsWrite = 1,
    NetOutbound = 2,
    ShellExecute = 3,        // 永久拒绝
    ThemeSemantic = 4,       // 永久拒绝
    RegistryWrite = 5,       // 永久拒绝
    FileAssociation = 6,     // 永久拒绝
};

// ADR-0010 §2.2 manifest 必需字段。
struct PluginManifest {
    std::string id;
    std::string name;
    std::string version;
    std::string kind;             // provider / adapter / command；不含 script
    std::vector<std::string> capabilities;
    std::vector<std::string> permissions;
    std::string entry;            // 相对路径；禁止绝对路径与 URL
    std::string license;          // SPDX + 通知文件
    std::string sha256;           // 64 位十六进制
    std::string min_host_version;
};

// 加载判定。拒绝原因用于审计（ADR §2.5），不为静默跳过。
enum class PluginLoadStatus : std::uint8_t {
    Accepted = 0,
    RejectedMissingField,
    RejectedBadKind,
    RejectedBadEntry,
    RejectedForbiddenPermission,
    RejectedUndeclaredPermission,
    RejectedBadSha256,
    TimedOut,
    Crashed,
};

struct PluginLoadResult {
    PluginLoadStatus status = PluginLoadStatus::RejectedMissingField;
    std::string reason;
    bool accepted() const noexcept {
        return status == PluginLoadStatus::Accepted;
    }
};

// 审计事件：只记元数据，不记文件内容与路径中的个人信息（ADR §2.5）。
struct PluginAuditEvent {
    std::string plugin_id;
    std::string action;     // load / reject / timeout / crash
    std::string reason;
    std::int64_t elapsed_ms = 0;
};

// 最小 manifest 解析器：只读取扁平字符串与字符串数组字段，不递归、不转义。
// 首证边界：不支持嵌套对象/数字/bool；遇到不支持结构返回 false。
// 该限制写入 W-hid-P30 收口，不在首证阶段伪装成完整 JSON 实现。
bool ParseFlatManifest(const std::string& text, PluginManifest& out);

// 校验必需字段与硬约束（ADR §2.2/§2.3），返回首个拒绝原因。
PluginLoadResult ValidateManifest(const PluginManifest& manifest);

// 把权限字符串映射到枚举；未知字符串返回 nullopt（视为越权）。
std::optional<PluginPermission> ParsePermission(const std::string& text) noexcept;

// 权限是否被永久拒绝（ADR §2.3 硬约束）。
bool IsForbiddenPermission(PluginPermission permission) noexcept;

// 审计日志：追加一行结构化文本到 data/plugin-audit.log。
// 只写元数据；路径由调用方给出，首证不自动创建目录。
bool AppendAuditEvent(const std::string& log_path, const PluginAuditEvent& event);

// 受控执行首证：在预算内运行回调，超时或异常被收口，不阻塞宿主线程。
// 回调收到 shared cancel 标志：超时后宿主置位并 detach 工作线程，
// 协作式退出（不抢占）。不向宿主传播异常。返回是否成功。
// 限制：非协作回调超时后仍会运行至自行结束；登记于 W-hid-P30 收口。
bool RunWithIsolation(const std::function<bool(const std::atomic<bool>&)>& action,
                      std::int64_t timeout_ms,
                      PluginAuditEvent& out_event);

// 供测试使用的拒绝原因文本（中文优先，ADR-0006）。
const char* StatusText(PluginLoadStatus status) noexcept;

} // namespace hid
