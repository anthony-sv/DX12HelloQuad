#pragma once
// =============================================================================
// DescriptorHeap.hpp
//
// Wraps an ID3D12DescriptorHeap with convenient handle arithmetic.
//
// What is a Descriptor?
// ---------------------
//   A descriptor is a small (64–96 bytes) opaque structure that tells the GPU
//   how to interpret a resource:
//     • RTV (Render Target View)     — how to write pixels to a texture
//     • DSV (Depth Stencil View)     — how to write depth/stencil values
//     • SRV (Shader Resource View)   — how a shader reads a texture/buffer
//     • UAV (Unordered Access View)  — read/write access from a shader
//     • CBV (Constant Buffer View)   — how a shader reads a constant buffer
//     • Sampler                      — texture filtering/addressing settings
//
// What is a Descriptor Heap?
// --------------------------
//   A contiguous array of descriptors in GPU-accessible memory. Think of it
//   as an array-of-structs where each element is one descriptor. The GPU
//   locates a descriptor by:
//     heapBaseAddress + (descriptorIndex × descriptorIncrementSize)
//
//   There are two visibility modes:
//     • Shader-visible  — the GPU can bind descriptors from this heap directly
//                         in shaders (required for CBV/SRV/UAV and Samplers).
//     • CPU-only (non shader-visible) — RTVs and DSVs live here; they are
//                         bound via CPU handles, not GPU handles.
//
// Handle Types
// ------------
//   D3D12_CPU_DESCRIPTOR_HANDLE — opaque pointer used by the CPU
//   D3D12_GPU_DESCRIPTOR_HANDLE — opaque GPU virtual address (shader-visible heaps only)
// =============================================================================

#include "DX12Common.hpp"

class DescriptorHeap {
public:
    // -------------------------------------------------------------------------
    // Types
    // -------------------------------------------------------------------------

    /// Construction parameters.
    struct Desc {
        D3D12_DESCRIPTOR_HEAP_TYPE type;           ///< RTV, DSV, CBV_SRV_UAV, or Sampler
        uint32_t                   numDescriptors;  ///< Total slots to allocate
        bool                       shaderVisible;   ///< true for CBV/SRV/UAV and Sampler heaps
    };

    // -------------------------------------------------------------------------
    // Construction
    // -------------------------------------------------------------------------

    explicit DescriptorHeap(ID3D12Device* device, const Desc& desc);

    ~DescriptorHeap() = default;

    DescriptorHeap(const DescriptorHeap&)            = delete;
    DescriptorHeap& operator=(const DescriptorHeap&) = delete;

    // -------------------------------------------------------------------------
    // Accessors
    // -------------------------------------------------------------------------

    [[nodiscard]] ID3D12DescriptorHeap* Get() const noexcept { return m_heap.Get(); }

    /// CPU handle to descriptor at `index`.
    /// Use this when creating RTVs, DSVs, or writing to CBV/SRV/UAV heaps.
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE GetCPUHandle(uint32_t index) const noexcept;

    /// GPU handle to descriptor at `index`.
    /// Only valid for shader-visible heaps. Use when setting descriptor tables.
    [[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE GetGPUHandle(uint32_t index) const noexcept;

    [[nodiscard]] uint32_t GetCapacity()        const noexcept { return m_capacity;        }
    [[nodiscard]] UINT     GetDescriptorSize()  const noexcept { return m_descriptorSize;  }

private:
    ComPtr<ID3D12DescriptorHeap>  m_heap;

    D3D12_CPU_DESCRIPTOR_HANDLE   m_cpuBase{};   ///< CPU address of slot [0]
    D3D12_GPU_DESCRIPTOR_HANDLE   m_gpuBase{};   ///< GPU address of slot [0] (shader-visible)

    UINT     m_descriptorSize = 0u;
    uint32_t m_capacity       = 0u;
};
