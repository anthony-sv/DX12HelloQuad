// =============================================================================
// Window.cpp — Win32 window implementation
// =============================================================================

#include "Window.hpp"

// =============================================================================
// Constructor
// =============================================================================
Window::Window(const Desc& desc)
    : m_width(desc.width)
    , m_height(desc.height)
{
    const HINSTANCE hInstance = ::GetModuleHandleW(nullptr);

    // -------------------------------------------------------------------------
    // 1. Register a Win32 Window Class
    // -------------------------------------------------------------------------
    // A "window class" is a reusable template shared by all windows of the
    // same class within a process. It defines default properties: the window
    // procedure (WndProc), icon, cursor, and background brush.
    // We register once per Window object, and unregister on destruction.
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW; // Invalidate and redraw on resize
    wc.lpfnWndProc   = WndProc;                 // Our message dispatch function
    wc.cbClsExtra    = 0;
    wc.cbWndExtra    = 0;
    wc.hInstance     = hInstance;
    wc.hIcon         = ::LoadIconW(nullptr, IDI_APPLICATION);
    wc.hCursor       = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;                 // DX12 will clear the background
    wc.lpszMenuName  = nullptr;
    wc.lpszClassName = k_className;
    wc.hIconSm       = wc.hIcon;

    m_classAtom = ::RegisterClassExW(&wc);
    if (m_classAtom == 0) {
        throw std::runtime_error("Window: RegisterClassExW failed.");
    }

    // -------------------------------------------------------------------------
    // 2. Adjust Window Rectangle
    // -------------------------------------------------------------------------
    // CreateWindowEx receives the *total* window size (including title bar and
    // borders), not the drawable client area. AdjustWindowRect inflates a client
    // rectangle by the chrome thickness for the given window style.
    RECT rc = {
        0, 0,
        static_cast<LONG>(m_width),
        static_cast<LONG>(m_height)
    };
    ::AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);

    const int windowW = rc.right  - rc.left;
    const int windowH = rc.bottom - rc.top;

    // -------------------------------------------------------------------------
    // 3. Create the Window
    // -------------------------------------------------------------------------
    // The last parameter (lpParam) is forwarded to WM_CREATE as
    // CREATESTRUCT::lpCreateParams. We pass `this` so WndProc can store
    // the Window pointer in GWLP_USERDATA before any other messages arrive.
    m_hwnd = ::CreateWindowExW(
        0,                              // No extended styles
        k_className,
        desc.title.c_str(),
        WS_OVERLAPPEDWINDOW,            // Standard title bar, borders, min/max buttons
        CW_USEDEFAULT, CW_USEDEFAULT,   // Let Windows pick the initial position
        windowW, windowH,
        nullptr,                        // No parent (top-level window)
        nullptr,                        // No menu
        hInstance,
        this                            // Forwarded to WM_CREATE → stored in GWLP_USERDATA
    );

    if (!m_hwnd) {
        throw std::runtime_error("Window: CreateWindowExW failed.");
    }

    ::ShowWindow(m_hwnd, SW_SHOWDEFAULT);
    ::UpdateWindow(m_hwnd);             // Send WM_PAINT immediately to avoid a white flash
}

// =============================================================================
// Destructor
// =============================================================================
Window::~Window() {
    if (m_hwnd) {
        ::DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    if (m_classAtom) {
        ::UnregisterClassW(k_className, ::GetModuleHandleW(nullptr));
        m_classAtom = 0;
    }
}

// =============================================================================
// ProcessMessages
// =============================================================================
bool Window::ProcessMessages() {
    MSG msg{};
    // PeekMessage is non-blocking: it returns immediately even if the queue is
    // empty. We drain ALL pending messages per call so the GPU isn't starved
    // while the OS accumulates resize/keyboard events.
    while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            return false;           // Signal to the main loop: time to exit
        }
        ::TranslateMessage(&msg);   // Synthesise WM_CHAR from WM_KEYDOWN
        ::DispatchMessageW(&msg);   // Route to WndProc
    }
    return true;
}

// =============================================================================
// WndProc (static)
// =============================================================================
// Win32 requires a plain C-style function pointer for the window procedure.
// We work around the lack of `this` by:
//   • Storing the Window* in GWLP_USERDATA during WM_CREATE.
//   • Reading it back for every subsequent message.
LRESULT CALLBACK Window::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    Window* self = nullptr;

    if (msg == WM_CREATE) {
        // CREATESTRUCT is filled by CreateWindowExW. Its lpCreateParams member
        // is exactly what we passed as the last argument to CreateWindowExW.
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<Window*>(cs->lpCreateParams);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<Window*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->HandleMessage(hwnd, msg, wParam, lParam);
    }
    // Before WM_CREATE we have no `self`, fall through to default handling.
    return ::DefWindowProcW(hwnd, msg, wParam, lParam);
}

// =============================================================================
// HandleMessage
// =============================================================================
LRESULT Window::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {

    case WM_DESTROY:
        // The user closed the window (via X button, Alt-F4, etc.).
        // PostQuitMessage puts WM_QUIT into the message queue which causes
        // ProcessMessages() to return false on the next call.
        ::PostQuitMessage(0);
        return 0;

    case WM_SIZE: {
        // lParam encodes the new client dimensions:
        //   LOWORD(lParam) = width, HIWORD(lParam) = height
        const uint32_t newW = LOWORD(lParam);
        const uint32_t newH = HIWORD(lParam);

        // Only forward genuine changes; WM_SIZE fires with the same dimensions
        // on minimise/restore cycles.
        if ((newW != m_width || newH != m_height) && newW > 0 && newH > 0) {
            m_width  = newW;
            m_height = newH;
            if (m_callback) {
                m_callback->OnResize(newW, newH);
            }
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (m_callback) {
            m_callback->OnKeyDown(static_cast<uint32_t>(wParam));
        }
        // Escape key closes the application
        if (wParam == VK_ESCAPE) {
            ::PostQuitMessage(0);
        }
        return 0;

    case WM_KEYUP:
        if (m_callback) {
            m_callback->OnKeyUp(static_cast<uint32_t>(wParam));
        }
        return 0;

    default:
        return ::DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}
