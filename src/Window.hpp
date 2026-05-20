#pragma once
// =============================================================================
// Window.hpp
//
// Manages a Win32 HWND (window handle) and the Windows message pump.
//
// Single Responsibility
// ---------------------
//   This class is *only* responsible for:
//     1. Creating and destroying a Win32 window.
//     2. Running the message pump (processing WM_* messages).
//     3. Forwarding resize / key events to an IWindowCallback observer.
//
//   It knows nothing about Direct3D 12. You could replace it with an
//   SDL_Window or GLFW window without touching a single line of DX12 code.
//
// Observer Pattern
// ----------------
//   IWindowCallback decouples the window from its observer (the Renderer).
//   The window calls back without knowing who's listening.
// =============================================================================

#include "DX12Common.hpp"

// =============================================================================
// IWindowCallback — Pure Interface (Observer)
// =============================================================================

/// Abstract callback interface for window events.
/// Implement this in any class that needs to react to window changes.
class IWindowCallback {
public:
    virtual ~IWindowCallback() = default;

    /// Fired when the client area is resized (WM_SIZE).
    /// Renderers must recreate size-dependent resources (swap chain, viewport, …).
    virtual void OnResize(uint32_t newWidth, uint32_t newHeight) = 0;

    /// Fired on WM_KEYDOWN. vkCode is the Win32 virtual key code (VK_ESCAPE, etc.).
    virtual void OnKeyDown(uint32_t vkCode) = 0;

    /// Fired on WM_KEYUP.
    virtual void OnKeyUp(uint32_t vkCode) = 0;
};

// =============================================================================
// Window
// =============================================================================

class Window {
public:
    // -------------------------------------------------------------------------
    // Types
    // -------------------------------------------------------------------------

    /// Aggregate describing the desired window properties.
    /// Designated initialisers (C++20) make call sites self-documenting:
    ///   Window::Desc{ .title = L"My App", .width = 800, .height = 600 }
    struct Desc {
        std::wstring title  = L"DX12 Hello Quad";
        uint32_t     width  = 1280u;
        uint32_t     height =  720u;
    };

    // -------------------------------------------------------------------------
    // Construction / Destruction
    // -------------------------------------------------------------------------

    /// Create, register, and show a Win32 window matching `desc`.
    /// @throws std::runtime_error if the window class cannot be registered
    ///         or the window cannot be created.
    explicit Window(const Desc& desc);

    /// Destroy the window and unregister the window class.
    ~Window();

    // Non-copyable and non-movable: the HWND is tied to `this` via GWLP_USERDATA.
    Window(const Window&)            = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&)                 = delete;
    Window& operator=(Window&&)      = delete;

    // -------------------------------------------------------------------------
    // Message Pump
    // -------------------------------------------------------------------------

    /// Drain all pending Win32 messages from the queue.
    /// Must be called every frame BEFORE submitting GPU work.
    ///
    /// @return true  — keep running.
    ///         false — WM_QUIT was received; the application should exit.
    [[nodiscard]] bool ProcessMessages();

    // -------------------------------------------------------------------------
    // Accessors
    // -------------------------------------------------------------------------

    [[nodiscard]] HWND     GetHandle() const noexcept { return m_hwnd;   }
    [[nodiscard]] uint32_t GetWidth()  const noexcept { return m_width;  }
    [[nodiscard]] uint32_t GetHeight() const noexcept { return m_height; }

    // -------------------------------------------------------------------------
    // Observer Registration
    // -------------------------------------------------------------------------

    /// Register a callback observer. Pass nullptr to unregister.
    /// Does NOT transfer ownership — the caller keeps the object alive.
    void SetCallback(IWindowCallback* callback) noexcept { m_callback = callback; }

private:
    // -------------------------------------------------------------------------
    // Win32 Internals
    // -------------------------------------------------------------------------

    /// Static Win32 window procedure (required to be a plain function by the API).
    /// Retrieves the Window* stored in GWLP_USERDATA and forwards to HandleMessage.
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    /// Instance-level message handler. Called from the static WndProc.
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    // -------------------------------------------------------------------------
    // Data Members
    // -------------------------------------------------------------------------

    HWND             m_hwnd      = nullptr; ///< Win32 window handle
    uint32_t         m_width     = 0u;      ///< Current client width  (pixels)
    uint32_t         m_height    = 0u;      ///< Current client height (pixels)
    ATOM             m_classAtom = 0;       ///< Registered window-class identifier
    IWindowCallback* m_callback  = nullptr; ///< Non-owning observer pointer

    /// Window class name — must be unique per process.
    static constexpr wchar_t k_className[] = L"DX12HelloQuadWindowClass";
};
