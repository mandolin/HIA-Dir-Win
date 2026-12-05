// <lang>
// <zh-CN>命中测试结果：把屏幕坐标映射到窗格与窗格内的元素。
// 用于鼠标交互（点击选中、分隔条拖动、按钮）。设计依据：design/software/layout-model.md §2。
// </zh-CN>
// <en>Hit-test result mapping screen coordinates to a pane and its elements.</en>
// </lang>
#pragma once

#include "layout_tree.h"
#include "pane_state.h"

#include <cstddef>

namespace hid {

enum class HitKind : std::uint8_t {
    None,
    PaneBackground,
    FileRow,
    Splitter,
};

struct HitResult {
    HitKind kind = HitKind::None;
    PaneId pane_id = 0;
    std::size_t row_index = 0;      // FileRow 时有效
    std::size_t splitter_index = 0; // Splitter 时有效

    // 命中 Splitter 时，该 Split 节点的实际绘制区域。
    // 拖动比例必须按这个局部区域计算，用窗口全局坐标会错位。
    float splitter_left = 0;
    float splitter_top = 0;
    float splitter_width = 0;
    float splitter_height = 0;
    SplitDirection splitter_direction = SplitDirection::Horizontal;
};

// 对给定布局树与坐标做命中测试。width/height 为窗格区域客户区尺寸。
// 几何计算必须与 renderer.cpp 的 DrawNode/DrawPane 一致。
HitResult HitTest(const LayoutTree& layout,
                  int x, int y,
                  std::uint32_t width, std::uint32_t height,
                  std::size_t row_count,
                  float row_height,
                  float header_height,
                  float tab_height);

} // namespace hid
