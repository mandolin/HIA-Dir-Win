// <lang>
// <zh-CN>命中测试结果：把屏幕坐标映射到窗格与窗格内的元素。
// 用于鼠标交互（点击选中、分隔条拖动、按钮）。设计依据：design/software/layout-model.md §2。
// </zh-CN>
// <en>Hit-test result mapping screen coordinates to a pane and its elements.</en>
// </lang>
#pragma once

#include "layout_tree.h"
#include "pane_state.h"
#include "theme.h"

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

// 列表几何的单一来源（ADR-0008 T5）：渲染与命中测试共用这两个函数，
// 避免 metric 覆盖后三处计算分叉。
// list_top = pane.top + header_height + tab_height
// list_bottom = pane.bottom - status_height（若窗格状态栏启用）
float RowTopInPane(float pane_top, const Metrics& metrics,
                   bool pane_status_visible) noexcept;
float ListBottomInPane(float pane_bottom, const Metrics& metrics,
                       bool pane_status_visible) noexcept;

// 可见行数：按给定列表区域与行高计算，渲染与命中共用。
std::size_t VisibleRowCount(float list_top, float list_bottom,
                            float row_height) noexcept;

// 对给定布局树与坐标做命中测试。width/height 为窗格区域客户区尺寸。
// 几何计算必须与 renderer.cpp 的 DrawNode/DrawPane 一致。
HitResult HitTest(const LayoutTree& layout,
                  int x, int y,
                  std::uint32_t width, std::uint32_t height,
                  std::size_t row_count,
                  const Metrics& metrics,
                  bool pane_status_visible);

} // namespace hid
