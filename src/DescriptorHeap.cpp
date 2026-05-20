// =============================================================================
// DescriptorHeap.cpp — Descriptor heap implementation
// =============================================================================

#include "DescriptorHeap.hpp"

// =============================================================================
// Constructor
// =============================================================================
DescriptorHeap::DescriptorHeap(ID3D12Device* device, const Desc& desc)
    : m_capacity(desc.numDescriptors)
{
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type           = desc.type;
    heapDesc.NumDescriptors = desc.numDescriptors;
    // Shader-visible heaps are accessible from shaders via GPU virtual address.
    // CPU-only heaps (RTVs, DSVs) do not need to be shader-visible.
    heapDesc.Flags          = desc.shaderVisible
                                ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE
                                : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    heapDesc.NodeMask       = 0u; // Single-GPU

    ThrowIfFailed(
        device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_heap)),
        "CreateDescriptorHeap"
    );

    // Cache the base addresses and descriptor stride.
    // All subsequent handle arithmetic is: base + index * stride.
    m_cpuBase         = m_heap->GetCPUDescriptorHandleForHeapStart();
    m_descriptorSize  = device->GetDescriptorHandleIncrementSize(desc.type);

    if (desc.shaderVisible) {
        m_gpuBase = m_heap->GetGPUDescriptorHandleForHeapStart();
    }
}

// =============================================================================
// GetCPUHandle
// =============================================================================
D3D12_CPU_DESCRIPTOR_HANDLE DescriptorHeap::GetCPUHandle(uint32_t index) const noexcept {
    assert(index < m_capacity && "DescriptorHeap: index out of range");
    return { m_cpuBase.ptr + static_cast<SIZE_T>(index) * m_descriptorSize };
}

// =============================================================================
// GetGPUHandle
// =============================================================================
D3D12_GPU_DESCRIPTOR_HANDLE DescriptorHeap::GetGPUHandle(uint32_t index) const noexcept {
    assert(index < m_capacity && "DescriptorHeap: index out of range (or heap is not shader-visible)");
    // m_gpuBase.ptr will be 0 for non-shader-visible heaps; callers should
    // not request GPU handles from those heaps.
    return { m_gpuBase.ptr + static_cast<UINT64>(index) * m_descriptorSize };
}
