// <lang>
// <zh-CN>窗格状态：每个窗格独立持有路径、标签、排序、筛选、视图、树与选中。
// 焦点是全局唯一的，不属于 PaneState。
// 设计依据：design/software/layout-model.md §2.3、§2.0。</zh-CN>
// <en>Per-pane state: path, tabs, sort, filter, view, tree and selection.
// Focus is global and intentionally not part of PaneState.
// Design reference: design/software/layout-model.md §2.3.</en>
// </lang>
#pragma once

#include "layout_tree.h"

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace hid {

// 视图模式：0=Details, 1=Icons, 2=Columns。
enum class ViewMode : std::uint8_t { Details = 0, Icons = 1, Columns = 2 };

// 排序字段。
enum class SortField : std::uint8_t { Name = 0, Size = 1, Type = 2, Modified = 3 };

// 目录树模式（全局设置，非窗格状态，定义在此便于引用）。
enum class TreeMode : std::uint8_t { Shared = 0, PerPane = 1, None = 2 };

// 状态栏模式（全局设置）。
enum class StatusBarMode : std::uint8_t { Global = 0, PerPane = 1, Both = 2 };

// 单个标签：保存显示名与路径。
struct PaneTab {
    std::wstring name;
    std::wstring path;
};

// 单个窗格的可持久化状态。
struct PaneState {
    PaneId id = kInvalidPane;

    // 导航。
    std::vector<PaneTab> tabs;
    std::size_t active_tab = 0;
    std::vector<std::wstring> history;
    std::size_t history_index = 0;

    // 视图。
    ViewMode view_mode = ViewMode::Details;
    SortField sort_field = SortField::Name;
    bool sort_ascending = true;

    // 筛选与搜索。
    std::wstring filter_text;

    // 树（PerPane 模式下生效）。
    bool tree_open = true;
    // 用户选择在窄窗格下仍强制展开独立树（高分辨率大屏需求）。
    bool force_tree = false;
    std::unordered_set<std::wstring> expanded_tree_nodes;

    // 选中项以文件引用号（FRN）为键，避免重命名后状态错乱。
    std::unordered_set<std::uint64_t> selected_frns;
    std::uint64_t focused_frn = 0;

    // 滚动位置（像素/索引，视图各自解释）。
    std::size_t scroll_position = 0;

    // 当前路径（由活动标签派生，缓存以便快速访问）。
    std::wstring current_path() const;
};

// 命名工作区：布局 + 所有窗格状态 + 全局显示设置。
struct Workspace {
    std::uint32_t version = 1;
    std::wstring name = L"Default";
    LayoutTree layout;
    std::vector<PaneState> panes;
    PaneId focused_pane = 0;

    TreeMode tree_mode = TreeMode::Shared;
    StatusBarMode status_bar_mode = StatusBarMode::Global;
    bool show_menu_bar = true;
    bool show_tool_bar = true;
    bool force_per_pane_tree = false;  // 用户选择优先于窄窗格保护

    // 按 PaneId 查找状态；不存在时返回 nullptr。
    PaneState* find_pane(PaneId id) noexcept;
    const PaneState* find_pane(PaneId id) const noexcept;

    // 布局变化后同步窗格状态集合：保留既有 ID 的状态，新增的初始化，移除的丢弃。
    void reconcile_panes();
};

} // namespace hid
