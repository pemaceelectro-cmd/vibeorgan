#include "Configuration/SessionSerializer.h"
#include "MIDI/MidiInput.h"
#include "UI/SettingsView.h"

#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <string>

namespace {
using namespace vpo::ui;
constexpr wchar_t windowClass[] = L"VibeOrganVPOWindow";
constexpr UINT_PTR refreshTimer = 1;

float dpiScale(HWND window) {
    return GetDpiForWindow(window) / 96.f;
}

SIZE frameFor(HWND window, int width, int height) {
    RECT frame{0, 0, width, height};
    AdjustWindowRectExForDpi(&frame, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE)),
                            FALSE, 0, GetDpiForWindow(window));
    return {frame.right - frame.left, frame.bottom - frame.top};
}

struct WindowState {
    SettingsView view;
    std::optional<Canvas> canvas;
};

POINT messagePoint(LPARAM value) {
    return {GET_X_LPARAM(value), GET_Y_LPARAM(value)};
}

POINT clientPoint(HWND window, LPARAM value) {
    auto point = messagePoint(value);
    ScreenToClient(window, &point);
    return point;
}

bool promotedMouseEvent() {
    return (GetMessageExtraInfo() & 0xFFFFFF00) == 0xFF515700;
}

LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    auto *state = reinterpret_cast<WindowState *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<WindowState *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (message == WM_CREATE && state) {
        state->canvas.emplace(window);
        SetTimer(window, refreshTimer, 16, nullptr);
        return 0;
    }
    if (!state || !state->canvas)
        return DefWindowProcW(window, message, w, l);
    auto &canvas = *state->canvas;

    switch (message) {
    case WM_GETMINMAXINFO: {
        const auto frame = frameFor(window, static_cast<int>(minimumWidth),
                                    static_cast<int>(minimumHeight));
        MONITORINFO limits{sizeof(limits)};
        auto *info = reinterpret_cast<MINMAXINFO *>(l);
        info->ptMinTrackSize = {frame.cx, frame.cy};
        if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &limits)) {
            info->ptMinTrackSize.x =
                std::min(frame.cx, limits.rcWork.right - limits.rcWork.left);
            info->ptMinTrackSize.y =
                std::min(frame.cy, limits.rcWork.bottom - limits.rcWork.top);
        }
        return 0;
    }
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) {
            canvas.Resize(dpiScale(window));
            state->view.Layout(canvas);
        }
        return 0;
    case WM_DPICHANGED: {
        const auto &r = *reinterpret_cast<const RECT *>(l);
        SetWindowPos(window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        canvas.Resize(dpiScale(window));
        state->view.Layout(canvas);
        return 0;
    }
    case WM_TIMER:
        if (w == refreshTimer && !IsIconic(window))
            state->view.Tick(canvas);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        canvas.Paint(dc, paint.rcPaint);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_COMMAND:
        if (HIWORD(w) == CBN_SELCHANGE)
            state->view.ChoiceChanged(reinterpret_cast<HWND>(l));
        break;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX: {
        const auto dc = reinterpret_cast<HDC>(w);
        SetTextColor(dc, RGB(235, 235, 235));
        SetBkColor(dc, RGB(36, 36, 36));
        SetDCBrushColor(dc, RGB(36, 36, 36));
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
        if (!promotedMouseEvent()) {
            SetCapture(window);
            canvas.PointerDown(0, messagePoint(l));
        }
        return 0;
    case WM_MOUSEMOVE:
        if (!promotedMouseEvent()) {
            TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, window, 0};
            TrackMouseEvent(&tracking);
            canvas.PointerMove(0, messagePoint(l));
        }
        return 0;
    case WM_LBUTTONUP:
        if (!promotedMouseEvent() && GetCapture() == window) {
            canvas.PointerUp(0, messagePoint(l));
            if (GetCapture() == window)
                ReleaseCapture();
        }
        return 0;
    case WM_CONTEXTMENU:
        // Keyboard requests (-1, -1) and child windows keep the default behaviour.
        if (const auto screen = messagePoint(l);
            reinterpret_cast<HWND>(w) == window && (screen.x != -1 || screen.y != -1)) {
            canvas.ContextMenu(clientPoint(window, l), screen);
            return 0;
        }
        break;
    case WM_MOUSELEAVE:
        canvas.ClearHover();
        return 0;
    case WM_MOUSEWHEEL:
        canvas.Wheel(clientPoint(window, l), GET_WHEEL_DELTA_WPARAM(w) / float(WHEEL_DELTA));
        return 0;
    case WM_POINTERDOWN:
        canvas.PointerDown(GET_POINTERID_WPARAM(w), clientPoint(window, l));
        return 0;
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        const auto id = GET_POINTERID_WPARAM(w);
        if (IS_POINTER_FLAG_SET_WPARAM(w, POINTER_MESSAGE_FLAG_CANCELED))
            canvas.CancelPointer(id);
        else if (message == WM_POINTERUP)
            canvas.PointerUp(id, clientPoint(window, l));
        else
            canvas.PointerMove(id, clientPoint(window, l));
        return 0;
    }
    case WM_POINTERCAPTURECHANGED:
        canvas.CancelPointer(GET_POINTERID_WPARAM(w));
        return 0;
    case WM_CAPTURECHANGED:
        canvas.CancelPointer(0);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE)
            canvas.CancelPointers();
        break;
    case WM_CANCELMODE:
        canvas.CancelPointers();
        break;
    case WM_DESTROY:
        KillTimer(window, refreshTimer);
        canvas.CancelPointers();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

struct Arguments {
    std::optional<std::filesystem::path> organ;
    std::filesystem::path session;
};

Arguments parseArguments() {
    Arguments result;
    int count = 0;
    wchar_t **values = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; values && i < count; ++i) {
        const std::wstring value = values[i];
        if (value == L"--session" && i + 1 < count)
            result.session = values[++i];
        else
            result.organ = std::filesystem::path(value);
    }
    if (values)
        LocalFree(values);
    if (result.session.empty())
        result.session = vpo::SessionSerializer::lastSessionPath();
    return result;
}
}

// Runs the window until it closes. The controller saves the session and closes the audio
// stream when it is destroyed, before this function returns.
int run(HINSTANCE instance, int show) {
    const auto arguments = parseArguments();
    vpo::ui::ControllerOptions options;
    options.sessionPath = arguments.session;
    options.organ = arguments.organ;
    vpo::ui::ConsoleController controller(vpo::makeSystemMidiBackend(), options);
    WindowState state{vpo::ui::SettingsView(controller), std::nullopt};

    WNDCLASSEXW type{sizeof(type)};
    type.lpfnWndProc = windowProcedure;
    type.hInstance = instance;
    type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    type.hIconSm = type.hIcon;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = windowClass;
    int exitCode = 1;
    if (RegisterClassExW(&type)) {
        const auto window = CreateWindowExW(0, windowClass, L"VibeOrgan VPO", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                            CW_USEDEFAULT, CW_USEDEFAULT, 1280, 800, nullptr,
                                            nullptr, instance, &state);
        if (window) {
            MONITORINFO monitor{sizeof(monitor)};
            GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
            const auto &work = monitor.rcWork;
            const auto frame = frameFor(window, static_cast<int>(1280 * dpiScale(window)),
                                        static_cast<int>(800 * dpiScale(window)));
            const int width = std::min(frame.cx, work.right - work.left);
            const int height = std::min(frame.cy, work.bottom - work.top);
            SetWindowPos(window, nullptr, work.left + (work.right - work.left - width) / 2,
                         work.top + (work.bottom - work.top - height) / 2, width, height,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            ShowWindow(window, show);
            UpdateWindow(window);

            MSG message{};
            int result;
            while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
                // Ctrl+R starts or stops a WAV recording, wherever the focus is in the window.
                if (message.message == WM_KEYDOWN && message.wParam == 'R' &&
                    (GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000) &&
                    !(GetKeyState(VK_SHIFT) & 0x8000) && !(message.lParam & (1 << 30)) &&
                    (message.hwnd == window || GetAncestor(message.hwnd, GA_ROOT) == window)) {
                    controller.post(vpo::ui::ToggleRecording{});
                    continue;
                }
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            if (result == 0)
                exitCode = static_cast<int>(message.wParam);
        }
    }
    return exitCode;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Gdiplus::GdiplusStartupInput graphicsOptions;
    ULONG_PTR graphicsToken = 0;
    if (Gdiplus::GdiplusStartup(&graphicsToken, &graphicsOptions, nullptr) != Gdiplus::Ok)
        return 1;
    const int exitCode = run(instance, show);
    Gdiplus::GdiplusShutdown(graphicsToken);
    // See VpoAudioHost::controlPanelOpened: skip the DLL exit handlers after a driver window.
    if (vpo::VpoAudioHost::controlPanelOpened())
        TerminateProcess(GetCurrentProcess(), static_cast<UINT>(exitCode));
    return exitCode;
}
