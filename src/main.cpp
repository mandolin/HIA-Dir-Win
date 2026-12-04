// <lang>
// <zh-CN>HIA-Dir 主入口（W-hid-P4 骨架）。
// 创建窗口与 D2D 渲染器，构造 4 窗格工作区，处理布局切换快捷键
// （Ctrl+1/2/4/8/6 = 单/双/四/八/十六），渲染分割树与文件列表。
// 双语 ROP 注释：中文在前，英文紧随。</zh-CN>
// <en>HIA-Dir main entry (W-hid-P4 skeleton). Creates the window and D2D
// renderer, builds a four-pane workspace, handles layout shortcuts
// (Ctrl+1/2/4/8/6) and renders the split tree with file lists.</en>
// </lang>
#include "file_operations.h"
#include "hit_test.h"
#include "layout_tree.h"
#include "operation_queue.h"
#include "pane_state.h"
#include "renderer.h"
#include "snapshot.h"
#include "theme.h"

#include <windows.h>

#include <cstdio>
#include <fstream>
#include <unordered_map>

namespace {

struct AppState {
    hid::Workspace workspace;
    std::unordered_map<hid::PaneId, hid::PaneRenderData> render_data;
    hid::Renderer* renderer = nullptr;
    hid::ThemeId theme = hid::ThemeId::Light;
    hid::OperationQueue operations;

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

void ApplyPreset(hid::LayoutPreset preset) {
    g_app.workspace.layout = hid::LayoutTree::FromPreset(preset);
    g_app.workspace.reconcile_panes();

    // 快照由全局容器持有，指针在容器扩容后仍稳定（unique_ptr 管理堆对象）。
    static std::vector<std::unique_ptr<hid::DirectorySnapshot>> keeper;
    keeper.clear();
    g_app.render_data.clear();

    std::size_t index = 0;
    for (const auto& pane : g_app.workspace.panes) {
        auto* state = g_app.workspace.find_pane(pane.id);
        const std::wstring path = kDemoPaths[index % (sizeof(kDemoPaths) / sizeof(kDemoPaths[0]))];
        ++index;

        // 更新窗格的活动标签，使路径栏显示真实目录。
        if (state && !state->tabs.empty()) {
            state->tabs[state->active_tab].path = path;
            const auto slash = path.find_last_of(L"\\/");
            state->tabs[state->active_tab].name =
                slash == std::wstring::npos ? path : path.substr(slash + 1);
        }

        auto snapshot = std::make_unique<hid::DirectorySnapshot>();
        hid::EnumerateDirectory(path, *snapshot);
        keeper.push_back(std::move(snapshot));

        hid::PaneRenderData data;
        data.state = state;
        data.snapshot = keeper.back().get();
        g_app.render_data[pane.id] = data;
    }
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

    // 重新装配每个窗格的快照（与 ApplyPreset 相同的流程，但不重建布局）。
    static std::vector<std::unique_ptr<hid::DirectorySnapshot>> keeper;
    keeper.clear();
    g_app.render_data.clear();
    std::size_t index = 0;
    for (const auto& pane : g_app.workspace.panes) {
        auto* state = g_app.workspace.find_pane(pane.id);
        const std::wstring path = kDemoPaths[index++ % (sizeof(kDemoPaths) / sizeof(kDemoPaths[0]))];
        if (state && !state->tabs.empty()) {
            state->tabs[state->active_tab].path = path;
            const auto slash = path.find_last_of(L"\\/");
            state->tabs[state->active_tab].name =
                slash == std::wstring::npos ? path : path.substr(slash + 1);
        }
        auto snapshot = std::make_unique<hid::DirectorySnapshot>();
        hid::EnumerateDirectory(path, *snapshot);
        keeper.push_back(std::move(snapshot));
        hid::PaneRenderData data;
        data.state = state;
        data.snapshot = keeper.back().get();
        g_app.render_data[pane.id] = data;
    }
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

        // 非 Ctrl：Delete 删除到回收站，F2 重命名（首版单文件）。
        if (wparam == VK_DELETE) {
            SubmitFileOperation(hid::OperationKind::Delete);
            return 0;
        }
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
            row_count, metrics.row_height, metrics.header_height, metrics.tab_height);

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
            row_count, theme->metrics.row_height,
            theme->metrics.header_height, theme->metrics.tab_height);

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
        hid::OperationStatus status;
        if (g_app.operations.Poll(status)) {
            // 操作完成：源窗格与目标窗格都刷新（契约 §6）。
            // 首版简化为重新枚举所有窗格；USN 驱动刷新留后续周期。
            for (const auto& pane : g_app.workspace.panes) {
                const auto it = g_app.render_data.find(pane.id);
                if (it == g_app.render_data.end() || !it->second.snapshot) continue;
                hid::EnumerateDirectory(it->second.snapshot->path, *it->second.snapshot);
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

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    KillTimer(hwnd, 1);
    return static_cast<int>(msg.wParam);
}
