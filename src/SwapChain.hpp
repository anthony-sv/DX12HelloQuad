#pragma once
// =============================================================================
// SwapChain.hpp
//
// Manages the DXGI swap chain, back buffers, and their Render Target Views.
//
// What is a Swap Chain?
// ---------------------
//   A swap chain is a ring buffer of textures (back buffers) that the GPU
//   renders into and the display system presents to the monitor. The typical
//   flow is:
//
//     while (running) {
//         GPU renders into back buffer[i]
//         Present() → back buffer[i] is displayed, i advances to i+1
//     }
//
//   "Flip" presentation (DXGI_SWAP_EFFECT_FLIP_DISCARD) hands the buffer
//   directly to the display compositor with zero-copy, which is the modern
//   and required mode for Windows 10/11 DX12 applications.
//
// Responsibilities
// ----------------
//   • Wrap IDXGISwapChain4 (DXGI 1.5).
//   • Own the per-back-buffer RTV descriptor heap.
//   • Fetch back buffer resources and create RTVs for each.
//   • Handle resize (destroy + recreate back buffers on WM_SIZE).
//   • Present the rendered frame with optional V-Sync.
// =============================================================================

#include "DX12Common.hpp"

class SwapChain {
public:
    // -------------------------------------------------------------------------
    // Types
    // -------------------------------------------------------------------------

    /// Parameters needed to create the swap chain.
    struct Desc {
        HWND               hwnd;    ///< Window to render into
        IDXGIFactory7*     factory; ///< DXGI factory (from DX12Device)
        ID3D12CommandQueue* queue;  ///< Direct command queue (must be DIRECT type)
        uint32_t           width;
        uint32_t           height;
    };

    // -------------------------------------------------------------------------
    // Construction / Destruction
    // -------------------------------------------------------------------------

    /// Create the swap chain and allocate the RTV heap.
    /// @throws DX12Exception on failure.
    SwapChain(const Desc& desc, ID3D12Device* device);

    ~SwapChain() = default;

    SwapChain(const SwapChain&)            = delete;
    SwapChain& operator=(const SwapChain&) = delete;

    // -------------------------------------------------------------------------
    // Resize
    // -------------------------------------------------------------------------

    /// Call when the window is resized (from IWindowCallback::OnResize).
    /// Releases all back buffer references, resizes the swap chain buffers,
    /// and recreates the RTVs.
    ///
    /// The GPU MUST be idle before calling this (Flush the command queue first).
    void Resize(ID3D12Device* device, uint32_t newWidth, uint32_t newHeight);

    // -------------------------------------------------------------------------
    // Per-Frame Operations
    // -------------------------------------------------------------------------

    /// Present the current back buffer to the screen.
    /// @param vsync  If true: wait for vertical blanking (60 fps cap, low tearing).
    ///               If false: present immediately (uncapped fps, possible tearing).
    void Present(bool vsync = true);

    // -------------------------------------------------------------------------
    // Accessors
    // -------------------------------------------------------------------------

    /// Index of the back buffer the swap chain will render to next.
    /// MUST be queried BEFORE recording any draw commands into that buffer.
    [[nodiscard]] uint32_t GetCurrentBackBufferIndex() const noexcept;

    /// The GPU resource for back buffer `index`.
    [[nodiscard]] ID3D12Resource* GetBackBuffer(uint32_t index) const noexcept;

    /// CPU handle to the RTV for back buffer `index`.
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE GetRTV(uint32_t index) const noexcept;

    [[nodiscard]] uint32_t GetWidth()  const noexcept { return m_width;  }
    [[nodiscard]] uint32_t GetHeight() const noexcept { return m_height; }

private:
    void CreateRTVs(ID3D12Device* device);
    void FetchBackBuffers();

    ComPtr<IDXGISwapChain4> m_swapChain;

    // We own the RTV heap for the back buffers. k_frameCount RTVs, one per buffer.
    ComPtr<ID3D12DescriptorHeap>                           m_rtvHeap;
    UINT                                                    m_rtvDescriptorSize = 0u;

    std::array<ComPtr<ID3D12Resource>, k_frameCount>        m_backBuffers;
    std::array<D3D12_CPU_DESCRIPTOR_HANDLE, k_frameCount>   m_rtvHandles{};

    uint32_t m_width  = 0u;
    uint32_t m_height = 0u;

    /// Variable-refresh-rate (VRR) tearing support flag.
    /// When true, we pass DXGI_PRESENT_ALLOW_TEARING on non-vsync presents
    /// to enable FreeSync / G-Sync in fullscreen-borderless mode.
    bool m_tearingSupported = false;
};
