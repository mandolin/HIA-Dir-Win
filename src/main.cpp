// <lang>
// <zh-CN>HIA-Dir 主入口（W-hid-P4 骨架）。
// 创建窗口与 D2D 渲染器，构造 4 窗格工作区，处理布局切换快捷键
// （Ctrl+1/2/4/8/6 = 单/双/四/八/十六），渲染分割树与文件列表。
// 双语 ROP 注释：中文在前，英文紧随。</zh-CN>
// <en>HIA-Dir main entry (W-hid-P4 skeleton). Creates the window and D2D
// renderer, builds a four-pane workspace, handles layout shortcuts
// (Ctrl+1/2/4/8/6) and renders the split tree with file lists.</en>
// </lang>
#include "generated/version.h"
#include "file_operations.h"
#include "hit_test.h"
#include "async_enumerator.h"
#include "compare.h"
#include "directory_watcher.h"
#include "layout_tree.h"
#include "operation_queue.h"
#include "search.h"
#include "pane_state.h"
#include "renderer.h"
#include "snapshot.h"
#include "theme.h"

#include <windows.h>

#include <cstdio>
#include <chrono>
#include <fstream>
#include <memory>
#include <thread>
#include <unordered_map>

namespace {

struct AppState {
    hid::Workspace workspace;
    std::unordered_map<hid::PaneId, hid::PaneRenderData> render_data;
    hid::Renderer* renderer = nullptr;
    hid::ThemeId theme = hid::ThemeId::Light;
    hid::OperationQueue operations;
    hid::AsyncEnumerator enumerator;
    hid::DirectoryWatcher watcher;
    // 当前展示的快照（含异步枚举完成后的替换），unique_ptr 保证指针稳定。
    std::unordered_map<hid::PaneId, std::unique_ptr<hid::DirectorySnapshot>> snapshots;

    // 鼠标拖动分隔条状态。
    bool dragging_splitter = false;
    std::size_t dragging_split_index = 0;
    // 命中时的分割区局部几何；拖动比例必须按它计算，不能用窗口全局坐标。
    float drag_left = 0;
    float drag_top = 0;
    float drag_width = 1;
    float drag_height = 1;

    // hover 的分隔条（用于高亮与光标反馈）。
    std::size_t hovered_splitter = static_cast<std::size_t>(-1);
    hid::SplitDirection hovered_direction = hid::SplitDirection::Horizontal;
    hid::SplitDirection dragging_direction = hid::SplitDirection::Horizontal;

    // 正在输入筛选文字的窗格（kInvalidPane 表示未输入）。
    hid::PaneId filter_target = hid::kInvalidPane;
    bool result_mode = false;  // 当前显示搜索/比较结果，Esc 恢复
    // 进入结果模式前保存的原快照指针，Esc 时恢复。
    std::unordered_map<hid::PaneId, hid::DirectorySnapshot*> saved_snapshots;

    // 剪贴板（首版只保存 FRN + 源路径，进程内有效）。
    hid::OperationKind clipboard_kind = hid::OperationKind::Copy;
    std::vector<hid::OperationItem> clipboard_items;
};

AppState g_app;

// 快捷键映射：Ctrl+1 → 单窗格，Ctrl+2 → 双窗格，Ctrl+4 → 四宫格，
// Ctrl+8 → 八窗格，Ctrl+6 → 十六窗格（数字键语义：6=4×4）。
bool LayoutFromKey(WPARAM key, hid::LayoutPreset& preset) {
    switch (key) {
    case '1': preset = hid::LayoutPreset::Single; return true;
    case '2': preset = hid::LayoutPreset::TwoHorizontal; return true;
    case '4': preset = hid::LayoutPreset::FourGrid; return true;
    case '8': preset = hid::LayoutPreset::EightGrid; return true;
    case '6': preset = hid::LayoutPreset::SixteenGrid; return true;
    default: return false;
    }
}

// 首版演示目录：每个窗格默认打开不同位置，验证窗格状态隔离。
static const wchar_t* kDemoPaths[] = {
    L"C:\\Project\\HIA-Dir\\dev",
    L"C:\\Project\\HIA-Dir\\design",
    L"C:\\Project\\HIA-Dir\\docs",
    L"C:\\Project\\HIA-Dir\\tools",
    L"C:\\Project\\HIA-Dir\\temp",
    L"C:\\Windows\\System32",
    L"C:\\Users\\admin\\Documents",
    L"C:\\Users\\admin\\Downloads",
};

// 按当前布局装配窗格：空快照占位 + 异步枚举请求。
// ApplyPreset 与 LoadWorkspace 共用，避免两条装配路径产生不一致。
void PopulatePanes() {
    // 异步枚举：先放空快照占位，UI 立即响应；后台线程枚举完成后
    // 由 WM_TIMER 取回结果替换。避免 16 窗格启动时同步阻塞数秒。
    g_app.render_data.clear();
    g_app.snapshots.clear();
    // 快照已全部释放，结果模式保存的原快照指针同时失效；
    // 不清空则 Esc 恢复时会 use-after-free（布局切换崩溃修复）。
    g_app.saved_snapshots.clear();
    g_app.result_mode = false;
    g_app.enumerator.CancelAll();

    std::size_t index = 0;
    for (const auto& pane : g_app.workspace.panes) {
        auto* state = g_app.workspace.find_pane(pane.id);
        const std::wstring path = kDemoPaths[index % (sizeof(kDemoPaths) / sizeof(kDemoPaths[0]))];
        ++index;

        if (state && !state->tabs.empty()) {
            state->tabs[state->active_tab].path = path;
            const auto slash = path.find_last_of(L"\\/");
            state->tabs[state->active_tab].name =
                slash == std::wstring::npos ? path : path.substr(slash + 1);
        }

        auto snapshot = std::make_unique<hid::DirectorySnapshot>();
        snapshot->path = path;
        auto* raw = snapshot.get();
        g_app.snapshots[pane.id] = std::move(snapshot);

        hid::PaneRenderData data;
        data.state = state;
        data.snapshot = raw;
        g_app.render_data[pane.id] = data;

        g_app.enumerator.Request(pane.id, path);
        g_app.watcher.Watch(pane.id, path);
    }
}

void ApplyPreset(hid::LayoutPreset preset) {
    g_app.workspace.layout = hid::LayoutTree::FromPreset(preset);
    g_app.workspace.reconcile_panes();
    PopulatePanes();
}

// 布局持久化：写入/读取用户目录下的 JSON 文本文件（首版用序列化字符串）。
void SaveWorkspace() {
    const std::wstring text = L"tree=" + g_app.workspace.layout.serialize() +
        L"\nfocus=" + std::to_wstring(g_app.workspace.focused_pane);
    std::wofstream file(L"workspace.txt", std::ios::trunc);
    file << text;
}

bool LoadWorkspace() {
    std::wifstream file(L"workspace.txt");
    if (!file) return false;

    std::wstring tree_text;
    std::wstring line;
    while (std::getline(file, line)) {
        if (line.rfind(L"tree=", 0) == 0) tree_text = line.substr(5);
        if (line.rfind(L"focus=", 0) == 0) {
            try {
                g_app.workspace.focused_pane =
                    static_cast<hid::PaneId>(std::stoul(line.substr(6)));
            } catch (...) {
                // 忽略损坏的焦点值，使用默认焦点。
            }
        }
    }
    if (tree_text.empty()) return false;

    auto restored = hid::LayoutTree::deserialize(tree_text);
    if (!restored) return false;
    g_app.workspace.layout = std::move(*restored);
    g_app.workspace.reconcile_panes();

    PopulatePanes();
    return true;
}

// 从窗格的选中项构建操作项列表。目标为焦点窗格当前目录。
std::vector<hid::OperationItem> BuildItemsFromSelection(
    hid::PaneId source_pane, const std::wstring& target_dir) {
    std::vector<hid::OperationItem> items;
    const auto it = g_app.render_data.find(source_pane);
    if (it == g_app.render_data.end() || !it->second.state || !it->second.snapshot) return items;

    const auto& snapshot = *it->second.snapshot;
    for (const auto& record : snapshot.records) {
        if (it->second.state->selected_frns.find(record.frn) ==
            it->second.state->selected_frns.end()) continue;

        hid::OperationItem item;
        const auto name = snapshot.name_of(record);
        item.display_name = std::wstring(name);
        item.is_directory = record.is_directory;
        item.source_path = snapshot.path + L"\\" + item.display_name;
        item.target_path = target_dir + L"\\" + item.display_name;
        items.push_back(std::move(item));
    }
    return items;
}

// 提交操作到后台队列。
void SubmitFileOperation(hid::OperationKind kind) {
    if (g_app.operations.IsRunning()) return;

    const auto source_pane = g_app.workspace.focused_pane;
    const auto* state = g_app.workspace.find_pane(source_pane);
    const auto it = g_app.render_data.find(source_pane);
    if (!state || it == g_app.render_data.end() || !it->second.snapshot) return;
    if (state->selected_frns.empty()) return;

    // 目标目录取另一窗格（复制/移动到相邻窗格是核心用法）。
    std::wstring target_dir = state->current_path();
    for (const auto& [id, data] : g_app.render_data) {
        if (id != source_pane && data.snapshot) {
            target_dir = data.snapshot->path;
            break;
        }
    }

    auto items = BuildItemsFromSelection(source_pane, target_dir);
    if (!items.empty()) g_app.operations.Submit(kind, std::move(items));
}

// 结果快照的生命周期持有者（切换结果时清空）。
static std::vector<std::unique_ptr<hid::DirectorySnapshot>> g_result_keeper;

// 后台递归搜索完成标志与结果（UI 线程在 WM_TIMER 中消费）。
static std::atomic<bool> g_search_done{false};
static std::vector<hid::SearchHit> g_search_hits;
static std::atomic<bool> g_compare_done{false};
static hid::DirectorySnapshot g_compare_snapshot;

// 从 SearchHit 列表构造一个可显示的快照。
hid::DirectorySnapshot MakeResultSnapshot(const std::vector<hid::SearchHit>& hits) {
    hid::DirectorySnapshot snapshot;
    snapshot.path = L"<搜索结果>";
    snapshot.records.reserve(hits.size());
    for (const auto& hit : hits) {
        hid::FileRecord record{};
        record.frn = hit.frn;
        record.size = hit.size;
        record.last_write = hit.last_write;
        record.is_directory = hit.is_directory;
        const auto old = snapshot.string_pool.size();
        snapshot.string_pool.resize(old + hit.name.size());
        std::copy(hit.name.begin(), hit.name.end(), snapshot.string_pool.begin() + old);
        record.name_offset = static_cast<std::uint32_t>(old);
        record.name_length = static_cast<std::uint32_t>(hit.name.size());
        snapshot.records.push_back(record);
    }
    return snapshot;
}

// 进入结果模式：保存原快照，替换焦点窗格的显示内容。
void EnterResultMode(hid::DirectorySnapshot&& result) {
    const auto pane = g_app.workspace.focused_pane;
    const auto it = g_app.render_data.find(pane);
    if (it == g_app.render_data.end()) return;

    if (!g_app.result_mode) {
        g_app.saved_snapshots.clear();
        g_app.saved_snapshots[pane] = it->second.snapshot;
        g_app.result_mode = true;
    }
    g_result_keeper.push_back(
        std::make_unique<hid::DirectorySnapshot>(std::move(result)));
    it->second.snapshot = g_result_keeper.back().get();
}

// Ctrl+Shift+F：后台递归搜索，完成后在焦点窗格显示结果。
void StartRecursiveSearch() {
    const auto pane = g_app.workspace.focused_pane;
    const auto it = g_app.render_data.find(pane);
    if (it == g_app.render_data.end() || !it->second.snapshot) return;
    const std::wstring root = it->second.snapshot->path;

    auto state = std::make_shared<hid::SearchState>();
    state->query.text = L"";  // 空模式匹配所有名称（列出全部，供过滤）
    state->query.mode = hid::MatchMode::Substring;

    g_search_done.store(false);
    g_search_hits.clear();

    std::thread([state, root]() {
        hid::RecursiveSearch(root, *state);
        // 只写全局结果，UI 线程在 WM_TIMER 里读取，避免跨线程碰 UI 状态。
        g_search_hits = state->hits;
        g_search_done.store(true);
    }).detach();
}

// Ctrl+Shift+C：比较焦点窗格与另一个窗格。
hid::DirectorySnapshot MakeCompareResultSnapshot(const hid::CompareReport& report) {
    hid::DirectorySnapshot result;
    result.path = L"<比较结果>";
    result.enumerated = true;
    for (const auto& row : report.rows) {
        hid::FileRecord record{};
        record.frn = row.left_frn ? row.left_frn : row.right_frn;
        record.is_directory = false;
        const std::wstring label = row.name + L"  [" + hid::ResultText(row.result) + L"]";
        const auto old = result.string_pool.size();
        result.string_pool.resize(old + label.size());
        std::copy(label.begin(), label.end(), result.string_pool.begin() + old);
        record.name_offset = static_cast<std::uint32_t>(old);
        record.name_length = static_cast<std::uint32_t>(label.size());
        result.records.push_back(record);
    }
    return result;
}

void StartCompare() {
    const auto pane = g_app.workspace.focused_pane;
    const auto it = g_app.render_data.find(pane);
    if (it == g_app.render_data.end() || !it->second.snapshot) return;

    hid::DirectorySnapshot* other = nullptr;
    for (const auto& [id, data] : g_app.render_data) {
        if (id != pane && data.snapshot) { other = data.snapshot; break; }
    }
    if (!other) return;

    // 拷贝快照到后台线程，避免 UI 线程在比较期间修改数据。
    // 100 万文件比较实测 1200 ms，必须异步。
    auto left = std::make_shared<hid::DirectorySnapshot>(*it->second.snapshot);
    auto right = std::make_shared<hid::DirectorySnapshot>(*other);
    g_compare_done.store(false);

    std::thread([left, right]() {
        auto report = hid::CompareSnapshots(*left, *right,
                                            hid::CompareField::SizeAndTime);
        g_compare_snapshot = MakeCompareResultSnapshot(report);
        g_compare_done.store(true);
    }).detach();
}

// Esc：退出筛选或结果模式，恢复原目录。
void ExitFilterOrResult() {
    if (g_app.filter_target != hid::kInvalidPane) {
        auto* state = g_app.workspace.find_pane(g_app.filter_target);
        if (state) state->filter_text.clear();
        g_app.filter_target = hid::kInvalidPane;
    }
    if (g_app.result_mode) {
        for (const auto& [pane, snapshot] : g_app.saved_snapshots) {
            const auto it = g_app.render_data.find(pane);
            if (it != g_app.render_data.end() && snapshot) it->second.snapshot = snapshot;
        }
        g_app.saved_snapshots.clear();
        g_app.result_mode = false;
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_CREATE: {
        g_app.renderer = new hid::Renderer(hwnd);
        if (!g_app.renderer->Initialize()) {
            delete g_app.renderer;
            g_app.renderer = nullptr;
            return -1;
        }
        // 启动时自动恢复上次保存的布局；没有存档才用 4 格默认。
        // 这样 Ctrl+G 保存的布局在重启后仍然生效。
        if (!LoadWorkspace()) ApplyPreset(hid::LayoutPreset::FourGrid);
        return 0;
    }

    case WM_KEYDOWN: {
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (ctrl) {
            hid::LayoutPreset preset;
            if (LayoutFromKey(wparam, preset)) {
                ApplyPreset(preset);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // Ctrl+Tab：焦点按窗格顺序循环。
            if (wparam == VK_TAB) {
                g_app.workspace.focused_pane = hid::navigate_focus(
                    g_app.workspace.layout, g_app.workspace.focused_pane,
                    (GetKeyState(VK_SHIFT) & 0x8000) == 0);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // Ctrl+T：目录树三态循环（共用 / 每窗格独立 / 不用）。
            if (wparam == 'T') {
                const int next = (static_cast<int>(g_app.workspace.tree_mode) + 1) % 3;
                g_app.workspace.tree_mode = static_cast<hid::TreeMode>(next);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // Ctrl+S：状态栏三态循环（仅全局 / 仅窗格 / 两者）。
            if (wparam == 'S') {
                const int next = (static_cast<int>(g_app.workspace.status_bar_mode) + 1) % 3;
                g_app.workspace.status_bar_mode = static_cast<hid::StatusBarMode>(next);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // Ctrl+D：切换主题（浅色 / 深色 / 品牌）。
            if (wparam == 'D') {
                const int next = (static_cast<int>(g_app.theme) + 1) % 3;
                g_app.theme = static_cast<hid::ThemeId>(next);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // Ctrl+F：聚焦筛选框，进入即时过滤输入模式。
            if (wparam == 'F') {
                if (GetKeyState(VK_SHIFT) & 0x8000) {
                    StartRecursiveSearch();   // Ctrl+Shift+F
                } else {
                    g_app.filter_target = g_app.workspace.focused_pane;
                }
                return 0;
            }
            if (wparam == 'C' && (GetKeyState(VK_SHIFT) & 0x8000)) {
                StartCompare();               // Ctrl+Shift+C
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // Ctrl+G：保存工作区布局（Grid）；Ctrl+H：恢复（History）。
            // 避开 Ctrl+S（状态栏）、Ctrl+W（系统关闭窗口）、Ctrl+R（刷新）。
            if (wparam == 'G') { SaveWorkspace(); return 0; }
            if (wparam == 'H') {
                LoadWorkspace();
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // Ctrl+C / Ctrl+X：把选中项放入进程内剪贴板。
            if (wparam == 'C' || wparam == 'X') {
                g_app.clipboard_kind = wparam == 'C'
                    ? hid::OperationKind::Copy : hid::OperationKind::Move;
                g_app.clipboard_items.clear();
                for (const auto& [id, data] : g_app.render_data) {
                    if (id == g_app.workspace.focused_pane && data.snapshot) {
                        g_app.clipboard_items = BuildItemsFromSelection(
                            id, data.snapshot->path);
                        break;
                    }
                }
                return 0;
            }
            // Ctrl+V：粘贴到焦点窗格。目标目录为焦点窗格当前目录。
            if (wparam == 'V') {
                if (!g_app.operations.IsRunning() && !g_app.clipboard_items.empty()) {
                    auto items = g_app.clipboard_items;
                    const auto* state = g_app.workspace.find_pane(g_app.workspace.focused_pane);
                    if (state) {
                        const std::wstring target = state->current_path();
                        for (auto& item : items) {
                            const auto leaf = item.display_name;
                            item.target_path = target + L"\\" + leaf;
                        }
                        g_app.operations.Submit(g_app.clipboard_kind, std::move(items));
                    }
                }
                return 0;
            }
            return 0;
        }

        // 非 Ctrl：Delete 删除到回收站；Esc 退出筛选/结果模式。
        if (wparam == VK_DELETE) {
            SubmitFileOperation(hid::OperationKind::Delete);
            return 0;
        }
        if (wparam == VK_ESCAPE) {
            ExitFilterOrResult();
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        return 0;
    }

    case WM_CHAR: {
        if (g_app.filter_target == hid::kInvalidPane) return 0;
        auto* state = g_app.workspace.find_pane(g_app.filter_target);
        if (!state) return 0;

        if (wparam == VK_BACK) {
            if (!state->filter_text.empty()) state->filter_text.pop_back();
        } else if (wparam == VK_RETURN) {
            g_app.filter_target = hid::kInvalidPane;  // Enter 确认并退出输入
        } else if (wparam == VK_ESCAPE) {
            ExitFilterOrResult();
        } else if (wparam >= 0x20 && wparam < 0x7F) {
            state->filter_text.push_back(static_cast<wchar_t>(wparam));
        }
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }

    case WM_LBUTTONDOWN: {
        const int x = LOWORD(lparam);
        const int y = HIWORD(lparam);
        RECT client{};
        GetClientRect(hwnd, &client);
        const auto* theme = &hid::BuiltinTheme(g_app.theme);
        const auto& metrics = theme->metrics;

        // 行数取焦点窗格的快照（简化：每个窗格行数相近）。
        std::size_t row_count = 0;
        const auto it = g_app.render_data.find(g_app.workspace.focused_pane);
        if (it != g_app.render_data.end() && it->second.snapshot) {
            row_count = it->second.snapshot->records.size();
        }

        const auto hit = hid::HitTest(
            g_app.workspace.layout, x, y,
            static_cast<std::uint32_t>(client.right - client.left),
            static_cast<std::uint32_t>(client.bottom - client.top),
            row_count, metrics,
            g_app.workspace.status_bar_mode == hid::StatusBarMode::PerPane ||
            g_app.workspace.status_bar_mode == hid::StatusBarMode::Both);

        if (hit.kind == hid::HitKind::Splitter) {
            g_app.dragging_splitter = true;
            g_app.dragging_split_index = hit.splitter_index;
            g_app.drag_left = hit.splitter_left;
            g_app.drag_top = hit.splitter_top;
            g_app.drag_width = (std::max)(1.0f, hit.splitter_width);
            g_app.drag_height = (std::max)(1.0f, hit.splitter_height);
            g_app.dragging_direction = hit.splitter_direction;
            SetCapture(hwnd);
            return 0;
        }

        if (hit.kind == hid::HitKind::FileRow) {
            auto* state = g_app.workspace.find_pane(hit.pane_id);
            const auto data_it = g_app.render_data.find(hit.pane_id);
            if (state && data_it != g_app.render_data.end() && data_it->second.snapshot) {
                const auto& record = data_it->second.snapshot->records[hit.row_index];
                const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

                if (ctrl) {
                    // Ctrl+点击：切换选中。
                    if (state->selected_frns.find(record.frn) != state->selected_frns.end()) {
                        state->selected_frns.erase(record.frn);
                    } else {
                        state->selected_frns.insert(record.frn);
                    }
                } else if (shift) {
                    // Shift+点击：范围选择（以焦点行为锚点）。
                    const auto first = (std::min)(state->scroll_position, hit.row_index);
                    const auto last = (std::max)(state->scroll_position, hit.row_index);
                    const auto& snapshot = *data_it->second.snapshot;
                    for (std::size_t i = first; i <= last && i < snapshot.records.size(); ++i) {
                        state->selected_frns.insert(snapshot.records[i].frn);
                    }
                } else {
                    state->selected_frns.clear();
                    state->selected_frns.insert(record.frn);
                }
                state->focused_frn = record.frn;
            }
        }

        if (g_app.workspace.focused_pane != hit.pane_id) {
            g_app.workspace.focused_pane = hit.pane_id;
        }
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }

    case WM_MOUSEMOVE: {
        const int x = LOWORD(lparam);
        const int y = HIWORD(lparam);

        if (g_app.dragging_splitter) {
            // 用命中时保存的分割区局部几何计算比例，而不是窗口全局坐标。
            const auto splits = const_cast<hid::LayoutTree&>(g_app.workspace.layout).split_nodes();
            if (g_app.dragging_split_index < splits.size()) {
                const auto* node = splits[g_app.dragging_split_index];
                const float ratio = node->direction == hid::SplitDirection::Horizontal
                    ? (static_cast<float>(x) - g_app.drag_left) / g_app.drag_width
                    : (static_cast<float>(y) - g_app.drag_top) / g_app.drag_height;
                g_app.workspace.layout.set_ratio_at(g_app.dragging_split_index, ratio);
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        }

        // 非拖动：检测 hover 的分隔条。命中区比可见线宽（见 hit_test.cpp），
        // 光标由 WM_SETCURSOR 根据方向设置。hover 变化时立即重绘，零延迟。
        RECT client{};
        GetClientRect(hwnd, &client);
        const auto* theme = &hid::BuiltinTheme(g_app.theme);
        std::size_t row_count = 0;
        const auto it = g_app.render_data.find(g_app.workspace.focused_pane);
        if (it != g_app.render_data.end() && it->second.snapshot) {
            row_count = it->second.snapshot->records.size();
        }
        const auto hit = hid::HitTest(
            g_app.workspace.layout, x, y,
            static_cast<std::uint32_t>(client.right - client.left),
            static_cast<std::uint32_t>(client.bottom - client.top),
            row_count, theme->metrics,
            g_app.workspace.status_bar_mode == hid::StatusBarMode::PerPane ||
            g_app.workspace.status_bar_mode == hid::StatusBarMode::Both);

        const std::size_t new_hover = hit.kind == hid::HitKind::Splitter
            ? hit.splitter_index : static_cast<std::size_t>(-1);
        const auto new_direction = hit.kind == hid::HitKind::Splitter
            ? hit.splitter_direction : g_app.hovered_direction;
        if (new_hover != g_app.hovered_splitter || new_direction != g_app.hovered_direction) {
            g_app.hovered_splitter = new_hover;
            g_app.hovered_direction = new_direction;
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
    }

    case WM_SETCURSOR: {
        // 双向箭头表示"可拖动"，比手型（可点击）语义更准确。
        // 与 VS Code sash 一致：垂直分割条 ↔，水平分割条 ↕。
        if (LOWORD(lparam) == HTCLIENT) {
            const bool on_splitter = g_app.dragging_splitter ||
                g_app.hovered_splitter != static_cast<std::size_t>(-1);
            if (on_splitter) {
                const auto direction = g_app.dragging_splitter
                    ? g_app.dragging_direction : g_app.hovered_direction;
                SetCursor(LoadCursor(nullptr, direction == hid::SplitDirection::Horizontal
                    ? IDC_SIZEWE : IDC_SIZENS));
                return TRUE;
            }
        }
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }

    case WM_MOUSELEAVE: {
        if (g_app.hovered_splitter != static_cast<std::size_t>(-1)) {
            g_app.hovered_splitter = static_cast<std::size_t>(-1);
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
    }

    case WM_LBUTTONUP: {
        if (g_app.dragging_splitter) {
            g_app.dragging_splitter = false;
            ReleaseCapture();
        }
        return 0;
    }

    case WM_PAINT: {
        if (g_app.renderer) {
            g_app.renderer->Draw(
                g_app.workspace.layout,
                g_app.render_data,
                g_app.workspace.focused_pane,
                g_app.theme,
                g_app.workspace.tree_mode,
                g_app.workspace.status_bar_mode,
                g_app.hovered_splitter);
        }
        ValidateRect(hwnd, nullptr);
        return 0;
    }

    case WM_SIZE: {
        if (g_app.renderer) {
            g_app.renderer->Resize(LOWORD(lparam), HIWORD(lparam));
        }
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }

    case WM_TIMER: {
        // 后台递归搜索完成：在 UI 线程切换为结果视图。
        if (g_search_done.load()) {
            g_search_done.store(false);
            if (!g_search_hits.empty()) {
                EnterResultMode(MakeResultSnapshot(g_search_hits));
            }
            g_search_hits.clear();
            InvalidateRect(hwnd, nullptr, TRUE);
        }

        // 后台比较完成：在 UI 线程切换结果视图。
        if (g_compare_done.load()) {
            g_compare_done.store(false);
            EnterResultMode(hid::DirectorySnapshot(std::move(g_compare_snapshot)));
            InvalidateRect(hwnd, nullptr, TRUE);
        }

        // 目录变更通知（E9）：外部程序改动也触发对应窗格异步刷新。
        for (const auto& dirty : g_app.watcher.PollDirty()) {
            const auto it = g_app.render_data.find(dirty.pane_id);
            if (it != g_app.render_data.end() && it->second.snapshot &&
                !it->second.snapshot->path.empty() &&
                it->second.snapshot->path[0] != L'<') {
                g_app.enumerator.Request(dirty.pane_id, it->second.snapshot->path);
            }
        }

        // 异步枚举完成：在 UI 线程替换快照，不阻塞消息循环。
        auto enum_results = g_app.enumerator.PollCompleted();
        for (auto& result : enum_results) {
            const auto it = g_app.render_data.find(result.pane_id);
            if (it == g_app.render_data.end() || !result.snapshot) continue;
            auto* raw = result.snapshot.get();
            g_app.snapshots[result.pane_id] = std::move(result.snapshot);
            it->second.snapshot = raw;
        }
        if (!enum_results.empty()) InvalidateRect(hwnd, nullptr, TRUE);

        hid::OperationStatus status;
        if (g_app.operations.Poll(status)) {
            // 操作完成：异步重新枚举（契约 §6）。结果模式下跳过，
            // 因为 <搜索结果>/<比较结果> 不是真实目录。
            if (!g_app.result_mode) {
                for (const auto& [pane_id, data] : g_app.render_data) {
                    if (data.snapshot && !data.snapshot->path.empty() &&
                        data.snapshot->path[0] != L'<') {
                        g_app.enumerator.Request(pane_id, data.snapshot->path);
                    }
                }
            }
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
    }

    case WM_DESTROY:
        delete g_app.renderer;
        g_app.renderer = nullptr;
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show_command) {
    constexpr wchar_t kClassName[] = L"HIA-Dir-Window";

    // 版本来自单一锚点生成的头；窗口标题保持 HIA-Dir（品牌规则 B1）。
    OutputDebugStringW(L"HIA-Dir version " HID_VERSION_STRING L"\n");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kClassName;
    // IDC_ARROW 是 MAKEINTRESOURCE 宏（LPSTR），LoadCursor 宏会按 UNICODE
    // 自动选择 W/A 版本，避免手工转换导致的截断警告。
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, kClassName, L"HIA-Dir", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1200, 800,
        nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 1;

    ShowWindow(hwnd, show_command);
    UpdateWindow(hwnd);

    // 设置定时器轮询后台操作进度，保证 UI 不阻塞。
    SetTimer(hwnd, 1, 100, nullptr);

    // UI 消息延迟采样（E10）：记录每条消息的处理耗时，
    // 退出时写 ui-latency.txt 供复核。16 ms 来自 ADR-0004 预算。
    std::size_t message_count = 0;
    std::size_t over_budget = 0;
    double max_ms = 0.0;
    double total_ms = 0.0;

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        const auto t0 = std::chrono::steady_clock::now();
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        const auto t1 = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        ++message_count;
        total_ms += ms;
        if (ms > 16.0) ++over_budget;
        if (ms > max_ms) max_ms = ms;
    }

    KillTimer(hwnd, 1);

    // 采样结果落盘，便于跨会话复核（不在 UI 线程做重活）。
    std::wofstream latency(L"ui-latency.txt", std::ios::trunc);
    latency << L"messages=" << message_count << L"\n"
            << L"over_16ms=" << over_budget << L"\n"
            << L"max_ms=" << max_ms << L"\n"
            << L"avg_ms=" << (message_count ? total_ms / message_count : 0.0) << L"\n";

    return static_cast<int>(msg.wParam);
}
