// <lang>
// <zh-CN>目录监视器生命周期回归：同一窗格反复切换路径，旧监听线程
// 必须被 stop + join 后才能销毁，否则 joinable thread 析构触发
// std::terminate（进程 fastfail 0xC0000409）。
// 复现用户 Ctrl+1/2/4/8/6 连续切换后闪退的场景（C-hid-P6-S1）。
// </zh-CN>
// <en>Directory watcher lifecycle regression for rapid path switching.</en>
// </lang>
#include "directory_watcher.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>

namespace fs = std::filesystem;

static int failures = 0;
static void check(bool ok, const char* label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) ++failures;
}

int main() {
    // 用两个真实存在的目录交替 Watch，模拟布局切换时同一 pane 换路径。
    const fs::path root = fs::temp_directory_path() / "hid-watcher-regression";
    const fs::path a = root / "a";
    const fs::path b = root / "b";
    fs::create_directories(a);
    fs::create_directories(b);

    {
        hid::DirectoryWatcher watcher;
        for (int i = 0; i < 40; ++i) {
            watcher.Watch(1, (i % 2 == 0 ? a : b).wstring());
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        // 若旧线程未被 join，此处析构会 terminate，进程直接 fastfail。
        check(true, "watcher: 40 rapid path switches survive");
        watcher.Unwatch(1);
        check(true, "watcher: unwatch after switches survives");
    }
    check(true, "watcher: destructor after switches survives");

    fs::remove_all(root);
    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
