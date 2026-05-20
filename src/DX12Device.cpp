// =============================================================================
// DX12Device.cpp — D3D12 device and adapter selection
// =============================================================================

#include "DX12Device.hpp"

// =============================================================================
// Constructor
// =============================================================================
DX12Device::DX12Device() {
    // Order matters: the debug layer must be enabled BEFORE device creation,
    // because enabling it after the device is created has no effect.
    EnableDebugLayer();
    CreateFactory();
    SelectAdapter();
    CreateDevice();
    CacheDescriptorSizes();

    std::println("[DX12Device] Device created successfully.");
}

// =============================================================================
// EnableDebugLayer
// =============================================================================
void DX12Device::EnableDebugLayer() {
#ifdef DX12_ENABLE_DEBUG_LAYER
    // The D3D12 debug layer adds validation of API usage (invalid state,
    // resource barriers, descriptor mismatches, etc.) and reports errors to
    // the debugger output and optionally triggers breakpoints.
    //
    // IMPORTANT: enabling the debug layer significantly slows down D3D12;
    // it is only active in Debug builds (controlled by the CMake config).
    if (SUCCEEDED(::D3D12GetDebugInterface(IID_PPV_ARGS(&m_debugController)))) {
        m_debugController->EnableDebugLayer();

        // GPU-Based Validation (GBV) catches more subtle bugs at the cost of
        // even greater overhead. Useful when diagnosing hard-to-reproduce errors.
        m_debugController->SetEnableGPUBasedValidation(TRUE);
        std::println("[DX12Device] Debug layer + GPU-Based Validation enabled.");
    } else {
        // This can fail if the "Graphics Tools" optional feature is not installed
        // (Settings → System → Optional Features → Graphics Tools on Windows 10/11).
        std::println("[DX12Device] WARNING: Debug layer unavailable (install Graphics Tools).");
    }
#endif
}

// =============================================================================
// CreateFactory
// =============================================================================
void DX12Device::CreateFactory() {
    // IDXGIFactory7 is the DXGI 1.6 factory interface.
    // DXGI (DirectX Graphics Infrastructure) is the layer between D3D12 and
    // the OS display system. It manages adapters, outputs, and swap chains.
    //
    // DXGI_CREATE_FACTORY_DEBUG: enables the DXGI debug layer (validates
    // swap chain creation, checks for improper COM reference counts, etc.).
    UINT factoryFlags = 0u;
#ifdef DX12_ENABLE_DEBUG_LAYER
    factoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
#endif

    ThrowIfFailed(
        ::CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&m_factory)),
        "CreateDXGIFactory2"
    );
}

// =============================================================================
// SelectAdapter
// =============================================================================
void DX12Device::SelectAdapter() {
    // IDXGIFactory6::EnumAdapterByGpuPreference (DXGI 1.6) lets us request the
    // HIGH_PERFORMANCE adapter, which is the discrete GPU on multi-GPU systems
    // (e.g. laptop with integrated Intel GPU + discrete NVIDIA/AMD GPU).
    //
    // We iterate starting at index 0 (best preference) until we find one that
    // supports D3D12, or fall back to the first available adapter.

    ComPtr<IDXGIFactory6> factory6;
    if (SUCCEEDED(m_factory->QueryInterface(IID_PPV_ARGS(&factory6)))) {
        for (UINT i = 0;
             factory6->EnumAdapterByGpuPreference(
                 i,
                 DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                 IID_PPV_ARGS(&m_adapter)) != DXGI_ERROR_NOT_FOUND;
             ++i)
        {
            // Verify this adapter supports D3D12. Passing nullptr as the device
            // pointer performs a capability check without actually creating a device.
            if (SUCCEEDED(::D3D12CreateDevice(
                    m_adapter.Get(),
                    D3D_FEATURE_LEVEL_11_0,
                    __uuidof(ID3D12Device),
                    nullptr)))
            {
                // Found a capable adapter — use it.
                DXGI_ADAPTER_DESC3 desc{};
                m_adapter->GetDesc3(&desc);
                std::println("[DX12Device] Selected adapter: {}",
                             std::wstring_view(desc.Description));
                return;
            }
            m_adapter.Reset(); // This adapter doesn't support DX12; try next
        }
    }

    // Fallback: enumerate without preference ordering (no IDXGIFactory6 support)
    for (UINT i = 0;
         m_factory->EnumAdapters1(i, reinterpret_cast<IDXGIAdapter1**>(m_adapter.GetAddressOf()))
             != DXGI_ERROR_NOT_FOUND;
         ++i)
    {
        if (SUCCEEDED(::D3D12CreateDevice(
                m_adapter.Get(),
                D3D_FEATURE_LEVEL_11_0,
                __uuidof(ID3D12Device),
                nullptr)))
        {
            std::println("[DX12Device] Selected adapter (fallback enumeration): index {}", i);
            return;
        }
        m_adapter.Reset();
    }

    throw std::runtime_error("DX12Device: No Direct3D 12-capable adapter found on this system.");
}

// =============================================================================
// CreateDevice
// =============================================================================
void DX12Device::CreateDevice() {
    // D3D_FEATURE_LEVEL_12_1 is the highest level available on any DX12-capable
    // GPU released after 2015. It includes tiled resources, conservative raster,
    // and typed UAV loads — all useful for a real renderer.
    //
    // We try 12_1 first, then fall back through 12_0 and 11_0 so the demo runs
    // on older GPUs that only support 11_0 feature level with a DX12 driver.
    constexpr D3D_FEATURE_LEVEL k_featureLevels[] = {
        D3D_FEATURE_LEVEL_12_2,   // DirectX 12 Ultimate (Ampere/RDNA2+)
        D3D_FEATURE_LEVEL_12_1,   // DX12 + wave operations
        D3D_FEATURE_LEVEL_12_0,   // DX12 baseline
        D3D_FEATURE_LEVEL_11_0,   // DX11 with DX12 driver (Intel HD Graphics, etc.)
    };

    for (D3D_FEATURE_LEVEL level : k_featureLevels) {
        if (SUCCEEDED(::D3D12CreateDevice(
                m_adapter.Get(),
                level,
                IID_PPV_ARGS(&m_device))))
        {
            std::println("[DX12Device] Feature level: 0x{:04X}", std::to_underlying(level));
            break;
        }
    }

    if (!m_device) {
        throw std::runtime_error("DX12Device: D3D12CreateDevice failed for all feature levels.");
    }

#ifdef DX12_ENABLE_DEBUG_LAYER
    // Configure the debug info queue to break into the debugger on errors
    // and warnings, so we catch DX12 misuse immediately rather than seeing
    // mysterious rendering artefacts later.
    ComPtr<ID3D12InfoQueue> infoQueue;
    if (SUCCEEDED(m_device->QueryInterface(IID_PPV_ARGS(&infoQueue)))) {
        infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE);
        infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR,      TRUE);
        infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_WARNING,    TRUE);

        // Suppress some noisy-but-harmless messages in Debug builds
        D3D12_MESSAGE_ID suppressIds[] = {
            // Happens when you clear a render target with a colour that is
            // also the clear value baked into the resource — not an error.
            D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE,
        };
        D3D12_INFO_QUEUE_FILTER filter{};
        filter.DenyList.NumIDs  = static_cast<UINT>(std::size(suppressIds));
        filter.DenyList.pIDList = suppressIds;
        infoQueue->PushStorageFilter(&filter);
    }
#endif
}

// =============================================================================
// CacheDescriptorSizes
// =============================================================================
void DX12Device::CacheDescriptorSizes() {
    // Descriptor sizes are hardware-dependent and can differ between Intel,
    // AMD, and NVIDIA GPUs. We query them once and cache the results.
    //
    // These sizes are used to stride through descriptor heaps:
    //   cpuHandle.ptr += descriptorSize * index
    for (UINT i = 0; i < D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES; ++i) {
        m_descriptorSizes[i] = m_device->GetDescriptorHandleIncrementSize(
            static_cast<D3D12_DESCRIPTOR_HEAP_TYPE>(i)
        );
    }
}

// =============================================================================
// GetDescriptorSize
// =============================================================================
UINT DX12Device::GetDescriptorSize(D3D12_DESCRIPTOR_HEAP_TYPE type) const noexcept {
    const auto index = static_cast<std::size_t>(type);
    assert(index < m_descriptorSizes.size());
    return m_descriptorSizes[index];
}
