// <lang>
// <zh-CN>命中测试单测：验证窗格定位、行索引与分隔条命中。
// </zh-CN>
// <en>Hit-test unit tests: pane location, row index and splitter detection.</en>
// </lang>
#include "hit_test.h"

#include <cstdio>

using namespace hid;

static int failures = 0;
static void check(bool condition, const char* name) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

int main() {
    const LayoutTree four = LayoutTree::FromPreset(LayoutPreset::FourGrid);
    constexpr std::uint32_t w = 1200;
    constexpr std::uint32_t h = 800;
    constexpr float row_height = 20.0f;
    constexpr float header_height = 30.0f;
    constexpr float tab_height = 26.0f;
    constexpr std::size_t row_count = 100;

    // 左上窗格第一行（列表从 y=56 开始）。
    auto hit = HitTest(four, 100, 60, w, h, row_count,
                       row_height, header_height, tab_height);
    check(hit.kind == HitKind::FileRow, "top-left pane first row");
    check(hit.row_index == 0, "first row index is 0");

    // 右上窗格（x > 600）。
    hit = HitTest(four, 900, 60, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::FileRow, "top-right pane row");

    // 左下窗格（y > 400）。
    hit = HitTest(four, 100, 500, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::FileRow, "bottom-left pane row");

    // 垂直分隔条（x = 600±1）。
    hit = HitTest(four, 600, 300, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::Splitter, "vertical splitter hit");

    // 水平分隔条（y = 400±1）。
    hit = HitTest(four, 300, 400, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::Splitter, "horizontal splitter hit");

    // 头部区域不算文件行。
    hit = HitTest(four, 100, 10, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::PaneBackground, "header is pane background");

    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
