// <lang>
// <zh-CN>窗格状态实现。工作区保存/恢复时需要与布局树同步：
// 保留既有 PaneId 的状态，新增窗格初始化，移除窗格丢弃状态。设计依据：design/software/layout-model.md §2.3。
// </zh-CN>
// <en>Pane state implementation. Workspace save/restore reconciles pane
// states with the layout tree by stable PaneId.</en>
// </lang>
#include "pane_state.h"

#include <algorithm>
#include <utility>

namespace hid {

std::wstring PaneState::current_path() const {
    if (active_tab < tabs.size()) return tabs[active_tab].path;
    return {};
}

PaneState* Workspace::find_pane(PaneId id) noexcept {
    for (auto& pane : panes) {
        if (pane.id == id) return &pane;
    }
    return nullptr;
}

const PaneState* Workspace::find_pane(PaneId id) const noexcept {
    return const_cast<Workspace*>(this)->find_pane(id);
}

void Workspace::reconcile_panes() {
    const auto ids = layout.pane_ids();

    // 丢弃布局中不存在的窗格状态。
    std::erase_if(panes, [&](const PaneState& pane) {
        return std::find(ids.begin(), ids.end(), pane.id) == ids.end();
    });

    // 为新增窗格创建初始状态。
    for (const PaneId id : ids) {
        if (find_pane(id)) continue;

        PaneState pane;
        pane.id = id;
        PaneTab tab;
        // 默认打开此电脑；后续可由配置覆盖。
        tab.name = L"此电脑";
        tab.path = L"shell:MyComputerFolder";
        pane.tabs.push_back(std::move(tab));
        pane.history.push_back(tab.path);
        pane.history_index = 0;
        panes.push_back(std::move(pane));
    }

    // 焦点必须指向存在的窗格。
    if (find_pane(focused_pane) == nullptr) {
        focused_pane = ids.empty() ? 0 : ids.front();
    }
}

} // namespace hid
