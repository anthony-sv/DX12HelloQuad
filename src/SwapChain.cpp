// =============================================================================
// SwapChain.cpp — DXGI swap chain implementation
// =============================================================================

#include "SwapChain.hpp"

// =============================================================================
// Constructor
// =============================================================================
SwapChain::SwapChain(const Desc& desc, ID3D12Device* device)
    : m_width(desc.width)
    , m_height(desc.height)
{
    // ---- Check for variable-refresh-rate tearing support --------------------
    // DXGI_FEATURE_PRESENT_ALLOW_TEARING enables FreeSync / G-Sync in
    // borderless-fullscreen mode. We detect it at creation and use it
    // when the caller requests non-vsync presentation.
    ComPtr<IDXGIFactory5> factory5;
    if (SUCCEEDED(desc.factory->QueryInterface(IID_PPV_ARGS(&factory5)))) {
        BOOL tearingSupport = FALSE;
        if (SUCCEEDED(factory5->CheckFeatureSupport(
                DXGI_FEATURE_PRESENT_ALLOW_TEARING,
                &tearingSupport, sizeof(tearingSupport))))
        {
            m_tearingSupported = (tearingSupport == TRUE);
        }
    }
    std::println("[SwapChain] Tearing supported: {}", m_tearingSupported);

    // ---- Swap chain description ---------------------------------------------
    DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
    swapChainDesc.Width       = m_width;
    swapChainDesc.Height      = m_height;
    swapChainDesc.Format      = k_backBufferFormat;
    swapChainDesc.Stereo      = FALSE;
    // MSAA is not supported in flip-model swap chains. Multi-sample rendering
    // in DX12 requires rendering to an MSAA offscreen texture and then
    // resolving (ResolveSubresource) to the back buffer. For this demo: no MSAA.
    swapChainDesc.SampleDesc  = { 1u, 0u };
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.BufferCount = k_frameCount;
    swapChainDesc.Scaling     = DXGI_SCALING_STRETCH;
    // FLIP_DISCARD: modern flip presentation. Contents of back buffer are
    // discarded after Present() (hence "Discard"). This is the required mode
    // for DX12 applications on Windows 10 and later.
    swapChainDesc.SwapEffect  = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    swapChainDesc.AlphaMode   = DXGI_ALPHA_MODE_UNSPECIFIED;
    swapChainDesc.Flags       = m_tearingSupported
                                    ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING
                                    : 0u;

    // CreateSwapChainForHwnd takes the command *queue*, not the device.
    // DXGI implicitly synchronises with queue completion at Present time.
    ComPtr<IDXGISwapChain1> swapChain1;
    ThrowIfFailed(
        desc.factory->CreateSwapChainForHwnd(
            desc.queue,
            desc.hwnd,
            &swapChainDesc,
            nullptr,       // No fullscreen desc (windowed only in this demo)
            nullptr,       // No output restriction
            &swapChain1
        ),
        "CreateSwapChainForHwnd"
    );

    // Disable DXGI's automatic Alt+Enter fullscreen toggle; we handle it
    // manually (or not at all in this demo) to avoid surprises.
    ThrowIfFailed(
        desc.factory->MakeWindowAssociation(desc.hwnd, DXGI_MWA_NO_ALT_ENTER),
        "MakeWindowAssociation"
    );

    ThrowIfFailed(
        swapChain1->QueryInterface(IID_PPV_ARGS(&m_swapChain)),
        "QueryInterface IDXGISwapChain4"
    );

    // ---- Create the RTV descriptor heap for the back buffers ---------------
    // We need exactly k_frameCount RTVs — one for each back buffer.
    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{};
    rtvHeapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvHeapDesc.NumDescriptors = k_frameCount;
    rtvHeapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE; // RTVs are CPU-only
    rtvHeapDesc.NodeMask       = 0u;

    ThrowIfFailed(
        device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&m_rtvHeap)),
        "CreateDescriptorHeap (RTV)"
    );

    m_rtvDescriptorSize = device->GetDescriptorHandleIncrementSize(
        D3D12_DESCRIPTOR_HEAP_TYPE_RTV
    );

    FetchBackBuffers();
    CreateRTVs(device);
}

// =============================================================================
// Resize
// =============================================================================
void SwapChain::Resize(ID3D12Device* device, uint32_t newWidth, uint32_t newHeight) {
    // Release all references to the back buffers. The swap chain cannot resize
    // if any COM reference to its buffers is still alive.
    for (auto& bb : m_backBuffers) {
        bb.Reset();
    }

    m_width  = newWidth;
    m_height = newHeight;

    // ResizeBuffers changes the dimensions without recreating the entire swap chain.
    // Pass 0 for width/height to use the current window client area.
    ThrowIfFailed(
        m_swapChain->ResizeBuffers(
            k_frameCount,
            m_width, m_height,
            k_backBufferFormat,
            m_tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u
        ),
        "SwapChain ResizeBuffers"
    );

    FetchBackBuffers();
    CreateRTVs(device);

    std::println("[SwapChain] Resized to {}x{}", m_width, m_height);
}

// =============================================================================
// Present
// =============================================================================
void SwapChain::Present(bool vsync) {
    const UINT syncInterval = vsync ? 1u : 0u;
    // DXGI_PRESENT_ALLOW_TEARING: waive the V-Sync wait (needs tearing support
    // AND must be used with syncInterval=0).
    const UINT presentFlags  = (!vsync && m_tearingSupported)
                                    ? DXGI_PRESENT_ALLOW_TEARING
                                    : 0u;

    ThrowIfFailed(m_swapChain->Present(syncInterval, presentFlags), "Present");
}

// =============================================================================
// GetCurrentBackBufferIndex
// =============================================================================
uint32_t SwapChain::GetCurrentBackBufferIndex() const noexcept {
    // GetCurrentBackBufferIndex() returns the index of the next back buffer
    // that Present() will display. Call this at the START of each frame.
    return m_swapChain->GetCurrentBackBufferIndex();
}

// =============================================================================
// GetBackBuffer / GetRTV
// =============================================================================
ID3D12Resource* SwapChain::GetBackBuffer(uint32_t index) const noexcept {
    assert(index < k_frameCount);
    return m_backBuffers[index].Get();
}

D3D12_CPU_DESCRIPTOR_HANDLE SwapChain::GetRTV(uint32_t index) const noexcept {
    assert(index < k_frameCount);
    return m_rtvHandles[index];
}

// =============================================================================
// FetchBackBuffers (private)
// =============================================================================
void SwapChain::FetchBackBuffers() {
    for (uint32_t i = 0; i < k_frameCount; ++i) {
        // GetBuffer() returns a reference to the i-th back buffer texture.
        // We store it in a ComPtr to keep it alive and give it to CreateRTV.
        ThrowIfFailed(
            m_swapChain->GetBuffer(i, IID_PPV_ARGS(&m_backBuffers[i])),
            std::format("GetBuffer[{}]", i)
        );
    }
}

// =============================================================================
// CreateRTVs (private)
// =============================================================================
void SwapChain::CreateRTVs(ID3D12Device* device) {
    // Walk the RTV heap and write one descriptor per back buffer.
    const D3D12_CPU_DESCRIPTOR_HANDLE heapStart =
        m_rtvHeap->GetCPUDescriptorHandleForHeapStart();

    for (uint32_t i = 0; i < k_frameCount; ++i) {
        m_rtvHandles[i] = {
            heapStart.ptr + static_cast<SIZE_T>(i) * m_rtvDescriptorSize
        };

        // CreateRenderTargetView writes a descriptor that tells the GPU:
        //   "when you render to this RTV, write pixels into this texture,
        //    using this format and this mip level / array slice."
        //
        // Passing nullptr for pDesc uses default interpretation (format from
        // the resource, all mips/slices) which is correct for swap chain buffers.
        device->CreateRenderTargetView(
            m_backBuffers[i].Get(),
            nullptr,            // Default RTV descriptor (matches resource format)
            m_rtvHandles[i]
        );
    }
}
