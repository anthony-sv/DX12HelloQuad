#pragma once
// =============================================================================
// PipelineState.hpp
//
// Wraps an ID3D12PipelineState — the compiled, immutable GPU pipeline object.
//
// What is a Pipeline State Object (PSO)?
// ----------------------------------------
//   A PSO bakes together ALL mutable GPU pipeline state into a single immutable
//   object that the driver can pre-compile into native GPU microcode. It includes:
//
//     • Root signature         — how resources are bound to shaders
//     • Vertex / pixel shaders — compiled bytecode
//     • Input layout           — vertex buffer attribute descriptions
//     • Blend state            — how output pixels are blended with existing pixels
//     • Rasteriser state       — fill mode, cull mode, depth bias, etc.
//     • Depth/stencil state    — depth test and write configuration
//     • Render target formats  — pixel format(s) of the render target(s)
//     • Depth-stencil format
//     • Sample count           — MSAA configuration
//     • Primitive topology type — triangle, line, point, patch
//
//   PSO creation can take 10–50 ms on first compile (driver-specific). This is
//   why games pre-warm PSOs during loading screens rather than creating them
//   on the fly during gameplay (which would cause frame-rate hitches).
//
//   For this demo we create one PSO at startup and use it for every draw call.
// =============================================================================

#include "DX12Common.hpp"
#include "Shader.hpp"
#include "RootSignature.hpp"

class GraphicsPipelineState {
public:
    // -------------------------------------------------------------------------
    // Types
    // -------------------------------------------------------------------------

    /// All parameters needed to create the PSO.
    /// Keeping parameters in a struct (not individual constructor arguments)
    /// prevents argument-order bugs and scales when more fields are added.
    struct Desc {
        ID3D12RootSignature*                   rootSignature;
        D3D12_SHADER_BYTECODE                  vs;
        D3D12_SHADER_BYTECODE                  ps;
        std::span<const D3D12_INPUT_ELEMENT_DESC> inputLayout;
        DXGI_FORMAT                            rtvFormat;
        // For future extension: DSV format, blend state overrides, etc.
    };

    // -------------------------------------------------------------------------
    // Construction
    // -------------------------------------------------------------------------

    explicit GraphicsPipelineState(ID3D12Device* device, const Desc& desc);

    ~GraphicsPipelineState() = default;

    GraphicsPipelineState(const GraphicsPipelineState&)            = delete;
    GraphicsPipelineState& operator=(const GraphicsPipelineState&) = delete;

    // -------------------------------------------------------------------------
    // Accessors
    // -------------------------------------------------------------------------

    [[nodiscard]] ID3D12PipelineState* Get() const noexcept { return m_pso.Get(); }

private:
    ComPtr<ID3D12PipelineState> m_pso;
};
