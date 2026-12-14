// <lang>
// <zh-CN>插件宿主首证测试：正例、四类负向、审计与性能预算。
// 负向必须通过宿主拦截，不向上传播异常，不污染状态。
// 设计依据：ADR-0010 §2.2–§2.6、W-hid-P30。</zh-CN>
// <en>Plugin host first-proof tests with four negative cases.</en>
// </lang>
#include "plugin_host.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <thread>

namespace fs = std::filesystem;
using namespace hid;

static int failures = 0;

static void check(bool ok, const char* label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) ++failures;
}

static std::string MakeManifest(const std::string& kind = "command",
                                const std::string& perms = "[\"fs.read\"]") {
    return std::string(R"({"id":"hia.command.sample","name":"Sample",)")
           + R"("version":"1.0.0","kind":")" + kind + R"(",)"
           + R"("capabilities":["sample.run"],"permissions":)" + perms + R"(,)"
           + R"("entry":"plugins/sample.txt","license":"MIT",)"
           + R"("sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",)"
           + R"("min_host_version":"0.1.0"})";
}

int main() {
    // 正例：解析 + 校验通过。
    PluginManifest m;
    check(ParseFlatManifest(MakeManifest(), m), "parse: valid manifest");
    check(ValidateManifest(m).accepted(), "validate: accepted manifest");

    // 负例 1：缺字段 / 损坏 manifest。
    PluginManifest bad;
    check(!ParseFlatManifest(R"({"id":"x","name":"y"})", bad),
          "negative1: truncated manifest rejected");
    PluginManifest missing = m;
    missing.sha256.clear();
    check(ValidateManifest(missing).status ==
              PluginLoadStatus::RejectedMissingField,
          "negative1: missing field rejected");
    check(!ParseFlatManifest(MakeManifest("command", "[\"fs.read\"]")
                             + std::string("{\"nested\":true}"), bad),
          "negative1: nested object rejected (first-proof limit)");

    // 负例 2：越权 + 永久拒绝项。
    check(ParsePermission("shell.execute").has_value() &&
              IsForbiddenPermission(*ParsePermission("shell.execute")),
          "negative2: shell.execute is forbidden");
    for (const char* p : {"theme.semantic", "registry.write", "file.association"}) {
        check(IsForbiddenPermission(*ParsePermission(p)),
              (std::string("negative2: forbidden ") + p).c_str());
    }
    PluginManifest over = m;
    over.permissions = {"shell.execute"};
    check(ValidateManifest(over).status ==
              PluginLoadStatus::RejectedForbiddenPermission,
          "negative2: forbidden permission rejected");
    PluginManifest unknown = m;
    unknown.permissions = {"magic.unknown"};
    check(ValidateManifest(unknown).status ==
              PluginLoadStatus::RejectedUndeclaredPermission,
          "negative2: unknown permission rejected");
    PluginManifest badkind = m;
    badkind.kind = "script";
    check(ValidateManifest(badkind).status == PluginLoadStatus::RejectedBadKind,
          "negative2: script kind rejected");

    // 负例 3：超时被收口，不阻塞宿主。
    PluginAuditEvent timeout_event;
    const auto t0 = std::chrono::steady_clock::now();
    const bool timed_out = RunWithIsolation(
        [](const std::atomic<bool>& cancelled) {
            while (!cancelled.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            return false;
        }, 30, timeout_event);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    check(!timed_out && timeout_event.action == "timeout",
          "negative3: timeout isolated");
    check(elapsed < 500, "negative3: host not blocked by timeout");

    // 负例 4：异常被隔离，不向上传播。
    PluginAuditEvent crash_event;
    const bool crashed = RunWithIsolation(
        [](const std::atomic<bool>&) -> bool {
            throw std::runtime_error("plugin crash");
        }, 1000, crash_event);
    check(!crashed && crash_event.action == "crash",
          "negative4: exception isolated");
    const bool still_alive = ValidateManifest(m).accepted();
    check(still_alive, "negative4: host state not polluted");

    // 审计：只写元数据。
    const std::string log = (fs::temp_directory_path() / "hid-plugin-audit-test.log").string();
    std::error_code ec;
    fs::remove(log, ec);
    check(AppendAuditEvent(log, timeout_event), "audit: event appended");
    const auto content = [&]() {
        FILE* f = nullptr;
        if (fopen_s(&f, log.c_str(), "r") != 0 || !f) return std::string();
        char buf[512] = {};
        const auto n = std::fread(buf, 1, sizeof(buf) - 1, f);
        std::fclose(f);
        return std::string(buf, n);
    }();
    check(content.find("action=timeout") != std::string::npos,
          "audit: metadata recorded");
    fs::remove(log, ec);

    // 性能：10 次 manifest 校验 + 审计事件构造 < 50 ms。
    const auto p0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 10; ++i) {
        PluginManifest tmp;
        ParseFlatManifest(MakeManifest(), tmp);
        ValidateManifest(tmp);
        PluginAuditEvent ev;
        ev.plugin_id = tmp.id;
        ev.action = "load";
    }
    const auto parse_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - p0).count();
    std::printf("INFO validate_10_ms=%lld\n", static_cast<long long>(parse_ms));
    check(parse_ms < 50, "perf: 10 manifest validations < 50ms");

    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
