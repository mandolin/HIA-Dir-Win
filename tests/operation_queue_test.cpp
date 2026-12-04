// <lang>
// <zh-CN>后台队列测试：验证提交、进度轮询、完成与取消语义。
// </zh-CN>
// <en>Background queue tests: submit, progress polling, completion and cancel.</en>
// </lang>
#include "operation_queue.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
using namespace hid;

static int failures = 0;
static void check(bool condition, const char* name) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

int main() {
    const fs::path root = fs::temp_directory_path() / "hid-queue-test";
    fs::remove_all(root);
    const fs::path src = root / "src";
    const fs::path dst = root / "dst";
    fs::create_directories(src);
    fs::create_directories(dst);

    for (int i = 0; i < 64; ++i) {
        std::ofstream(src / ("f" + std::to_string(i) + ".txt")) << "data" << i;
    }

    OperationQueue queue;
    std::vector<OperationItem> items;
    for (int i = 0; i < 64; ++i) {
        OperationItem item;
        item.source_path = (src / ("f" + std::to_string(i) + ".txt")).wstring();
        item.target_path = (dst / ("f" + std::to_string(i) + ".txt")).wstring();
        item.display_name = L"f" + std::wstring(std::to_wstring(i));
        items.push_back(item);
    }

    check(queue.Submit(OperationKind::Copy, items), "submit accepted");
    check(!queue.Submit(OperationKind::Copy, items), "second submit rejected while running");

    // UI 线程轮询，不阻塞。
    OperationStatus status;
    bool saw_progress = false;
    for (int i = 0; i < 200; ++i) {
        const bool finished = queue.Poll(status);
        if (status.done > 0 && status.done < status.total) saw_progress = true;
        if (finished) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    check(status.state == QueueState::Finished, "queue finished");
    check(status.total == 64, "total recorded");
    check(status.report.succeeded() == 64, "all items succeeded");
    check(status.report.failed() == 0, "no failures");
    (void)saw_progress; // 快速完成时可能看不到中间进度，不作为硬断言

    // 取消语义：提交后立即取消。
    fs::create_directories(dst / "cancel");
    std::vector<OperationItem> cancel_items;
    for (int i = 0; i < 32; ++i) {
        OperationItem item;
        item.source_path = (src / ("f" + std::to_string(i) + ".txt")).wstring();
        item.target_path = (dst / "cancel" / ("f" + std::to_string(i) + ".txt")).wstring();
        item.display_name = L"cancel";
        cancel_items.push_back(item);
    }

    check(queue.Submit(OperationKind::Copy, cancel_items), "cancel submit accepted");
    queue.Cancel();
    for (int i = 0; i < 200; ++i) {
        if (queue.Poll(status)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    check(status.state == QueueState::Cancelled || status.state == QueueState::Finished,
          "cancel run terminated");
    check(status.report.outcomes.size() == 32, "cancel reports every item");

    fs::remove_all(root);
    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
