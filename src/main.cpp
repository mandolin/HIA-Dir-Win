// <lang>
// <zh-CN>HIA-Dir 主入口（W-hid-P4 骨架）。
// 创建窗口与 D2D 渲染器，构造 4 窗格工作区，处理布局切换快捷键
// （Ctrl+1/2/4/8/6 = 单/双/四/八/十六），渲染分割树与文件列表。
// 双语 ROP 注释：中文在前，英文紧随。</zh-CN>
// <en>HIA-Dir main entry (W-hid-P4 skeleton). Creates the window and D2D
// renderer, builds a four-pane workspace, handles layout shortcuts
// (Ctrl+1/2/4/8/6) and renders the split tree with file lists.</en>
// </lang>
#include "layout_tree.h"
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

void LoadWorkspace() {
    std::wifstream file(L"workspace.txt");
    if (!file) return;

    std::wstring tree_text;
    std::wstring line;
    while (std::getline(file, line)) {
        if (line.rfind(L"tree=", 0) == 0) tree_text = line.substr(5);
        if (line.rfind(L"focus=", 0) == 0) {
            try {
            g_app.workspace.focused_pane = static_cast<hid::PaneId>(std::stoul(line.substr(6)));
        } catch (...) {
            // 忽略损坏的焦点值，使用默认焦点。
        }
        }
    }
    if (tree_text.empty()) return;

    auto restored = hid::LayoutTree::deserialize(tree_text);
    if (!restored) return;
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
        ApplyPreset(hid::LayoutPreset::FourGrid);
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
                g_app.workspace.status_bar_mode);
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

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
