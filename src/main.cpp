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
#include <unordered_map>

namespace {

struct AppState {
    hid::Workspace workspace;
    std::unordered_map<hid::PaneId, hid::PaneRenderData> render_data;
    hid::Renderer* renderer = nullptr;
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

void ApplyPreset(hid::LayoutPreset preset) {
    g_app.workspace.layout = hid::LayoutTree::FromPreset(preset);
    g_app.workspace.reconcile_panes();

    // 每个窗格枚举同一目录作为首版演示数据。
    // 快照由全局容器持有，指针在容器扩容后仍稳定（unique_ptr 管理堆对象）。
    static std::vector<std::unique_ptr<hid::DirectorySnapshot>> keeper;
    keeper.clear();
    g_app.render_data.clear();

    for (const auto& pane : g_app.workspace.panes) {
        auto snapshot = std::make_unique<hid::DirectorySnapshot>();
        hid::EnumerateDirectory(L"C:\\Project\\HIA-Dir\\dev", *snapshot);
        keeper.push_back(std::move(snapshot));

        hid::PaneRenderData data;
        data.state = g_app.workspace.find_pane(pane.id);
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
        }
        return 0;
    }

    case WM_PAINT: {
        if (g_app.renderer) {
            g_app.renderer->Draw(
                g_app.workspace.layout,
                g_app.render_data,
                g_app.workspace.focused_pane,
                hid::ThemeId::Light,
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
