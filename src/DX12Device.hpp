#pragma once
// =============================================================================
// DX12Device.hpp
//
// Encapsulates DXGI adapter enumeration and ID3D12Device creation.
//
// Responsibilities (Single Responsibility Principle)
// --------------------------------------------------
//   • Enable the D3D12 debug layer (Debug builds only).
//   • Create the IDXGIFactory7 (the entry point for all DXGI operations).
//   • Enumerate GPU adapters and select the highest-performance discrete GPU.
//   • Create the ID3D12Device at the highest supported feature level.
//   • Cache descriptor increment sizes (queried once, reused everywhere).
//
// Not responsible for
// -------------------
//   Command queues, swap chains, descriptor heaps — those live in their
//   own classes and receive the device via constructor injection.
// =============================================================================

#include "DX12Common.hpp"

class DX12Device {
public:
    // -------------------------------------------------------------------------
    // Construction / Destruction
    // -------------------------------------------------------------------------

    /// Initialise the D3D12 device subsystem.
    /// Selects the highest-performance adapter, enables the debug layer in
    /// Debug builds, and caches descriptor sizes.
    ///
    /// @throws DX12Exception on any DirectX failure.
    DX12Device();

    ~DX12Device() = default;

    // Non-copyable; the device is a unique, heavy-weight object.
    DX12Device(const DX12Device&)            = delete;
    DX12Device& operator=(const DX12Device&) = delete;

    // Movable if you want to transfer ownership (uncommon but valid).
    DX12Device(DX12Device&&)            = default;
    DX12Device& operator=(DX12Device&&) = default;

    // -------------------------------------------------------------------------
    // Accessors
    // -------------------------------------------------------------------------

    /// The core D3D12 device. Every DX12 object is created from this.
    [[nodiscard]] ID3D12Device*  GetDevice()  const noexcept { return m_device.Get();  }

    /// The DXGI factory. Used to create swap chains and enumerate outputs.
    [[nodiscard]] IDXGIFactory7* GetFactory() const noexcept { return m_factory.Get(); }

    /// The selected GPU adapter (informational; rarely needed after device creation).
    [[nodiscard]] IDXGIAdapter4* GetAdapter() const noexcept { return m_adapter.Get(); }

    /// Cached size (in bytes) of one descriptor in a heap of `type`.
    ///
    /// Descriptor sizes are hardware-specific and must be queried from the device.
    /// Caching avoids repeated API calls during descriptor-handle arithmetic.
    [[nodiscard]] UINT GetDescriptorSize(D3D12_DESCRIPTOR_HEAP_TYPE type) const noexcept;

private:
    // -------------------------------------------------------------------------
    // Initialisation Steps
    // -------------------------------------------------------------------------

    void EnableDebugLayer();   ///< Opt-in to the D3D12 validation layer
    void CreateFactory();      ///< IDXGIFactory7 (DXGI entry point)
    void SelectAdapter();      ///< Enumerate adapters, pick highest-performance GPU
    void CreateDevice();       ///< ID3D12Device at best supported feature level
    void CacheDescriptorSizes(); ///< Query and store per-heap-type sizes

    // -------------------------------------------------------------------------
    // Data Members
    // -------------------------------------------------------------------------

    ComPtr<IDXGIFactory7>  m_factory;
    ComPtr<IDXGIAdapter4>  m_adapter;
    ComPtr<ID3D12Device>   m_device;

    // The debug controller is only created in Debug builds.
    // Keeping it alive prevents the validation layer from being unloaded early.
    ComPtr<ID3D12Debug1>   m_debugController;

    // Descriptor increment sizes, indexed by D3D12_DESCRIPTOR_HEAP_TYPE.
    // D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES == 4:
    //   [0] CBV_SRV_UAV, [1] SAMPLER, [2] RTV, [3] DSV
    std::array<UINT, D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES> m_descriptorSizes{};
};
