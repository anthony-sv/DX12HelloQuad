// =============================================================================
// PipelineState.cpp — Graphics Pipeline State Object creation
// =============================================================================

#include "PipelineState.hpp"

// =============================================================================
// Constructor
// =============================================================================
GraphicsPipelineState::GraphicsPipelineState(ID3D12Device* device, const Desc& desc) {
    // ---- Blend State --------------------------------------------------------
    // Alpha blending configuration for the render target.
    // For our opaque quad: disable blending, write all four channels (RGBA).
    D3D12_BLEND_DESC blendDesc{};
    blendDesc.AlphaToCoverageEnable  = FALSE; // No MSAA alpha-to-coverage
    blendDesc.IndependentBlendEnable = FALSE; // All RTs use RenderTarget[0] settings
    {
        auto& rt                = blendDesc.RenderTarget[0];
        rt.BlendEnable           = FALSE; // No source/destination blending
        rt.LogicOpEnable         = FALSE; // No bitwise logic operations
        rt.SrcBlend              = D3D12_BLEND_ONE;
        rt.DestBlend             = D3D12_BLEND_ZERO;
        rt.BlendOp               = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha         = D3D12_BLEND_ONE;
        rt.DestBlendAlpha        = D3D12_BLEND_ZERO;
        rt.BlendOpAlpha          = D3D12_BLEND_OP_ADD;
        rt.LogicOp               = D3D12_LOGIC_OP_NOOP;
        rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; // Write R, G, B, A
    }

    // ---- Rasteriser State ---------------------------------------------------
    // Controls how triangles are rasterised (filled, wireframe, culling, etc.).
    D3D12_RASTERIZER_DESC rasterizerDesc{};
    rasterizerDesc.FillMode              = D3D12_FILL_MODE_SOLID; // Filled triangles
    rasterizerDesc.CullMode              = D3D12_CULL_MODE_BACK;  // Cull back faces
    // In DX12 (and DX11), the default front face is CLOCKWISE when looking at
    // the screen. Our quad vertices are specified in clockwise order.
    rasterizerDesc.FrontCounterClockwise = FALSE;
    rasterizerDesc.DepthBias             = D3D12_DEFAULT_DEPTH_BIAS;        // 0
    rasterizerDesc.DepthBiasClamp        = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;  // 0.0f
    rasterizerDesc.SlopeScaledDepthBias  = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS; // 0.0f
    rasterizerDesc.DepthClipEnable       = TRUE;  // Clip vertices outside [0, 1] depth
    rasterizerDesc.MultisampleEnable     = FALSE; // No MSAA
    rasterizerDesc.AntialiasedLineEnable = FALSE;
    rasterizerDesc.ForcedSampleCount     = 0u;
    rasterizerDesc.ConservativeRaster    = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;

    // ---- Depth / Stencil State ----------------------------------------------
    // We have no depth buffer in this demo (no DSV, no depth testing).
    // Disabling depth testing entirely avoids having to create a DSV heap.
    D3D12_DEPTH_STENCIL_DESC depthStencilDesc{};
    depthStencilDesc.DepthEnable      = FALSE; // No depth test
    depthStencilDesc.DepthWriteMask   = D3D12_DEPTH_WRITE_MASK_ZERO;
    depthStencilDesc.DepthFunc        = D3D12_COMPARISON_FUNC_LESS;
    depthStencilDesc.StencilEnable    = FALSE; // No stencil test
    depthStencilDesc.StencilReadMask  = D3D12_DEFAULT_STENCIL_READ_MASK;
    depthStencilDesc.StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK;

    // ---- Assemble the full PSO descriptor -----------------------------------
    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
    psoDesc.pRootSignature        = desc.rootSignature;
    psoDesc.VS                    = desc.vs;
    psoDesc.PS                    = desc.ps;
    psoDesc.DS                    = {};   // No domain shader
    psoDesc.HS                    = {};   // No hull shader
    psoDesc.GS                    = {};   // No geometry shader
    psoDesc.StreamOutput          = {};   // No stream output
    psoDesc.BlendState            = blendDesc;
    psoDesc.SampleMask            = UINT_MAX; // All samples active
    psoDesc.RasterizerState       = rasterizerDesc;
    psoDesc.DepthStencilState     = depthStencilDesc;
    psoDesc.InputLayout           = {
        desc.inputLayout.data(),
        static_cast<UINT>(desc.inputLayout.size())
    };
    // Strip restart: relevant for STRIP topology. We use LIST topology (no strip).
    psoDesc.IBStripCutValue       = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
    // TRIANGLE_LIST: interpret every 3 indices as an independent triangle.
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    psoDesc.NumRenderTargets      = 1u;           // One colour output
    psoDesc.RTVFormats[0]         = desc.rtvFormat; // Must match the swap chain format
    psoDesc.DSVFormat             = DXGI_FORMAT_UNKNOWN; // No depth buffer
    psoDesc.SampleDesc            = { 1u, 0u };   // No MSAA
    psoDesc.NodeMask              = 0u;
    psoDesc.CachedPSO             = {};            // No PSO cache (simplified demo)
    psoDesc.Flags                 = D3D12_PIPELINE_STATE_FLAG_NONE;

    ThrowIfFailed(
        device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_pso)),
        "CreateGraphicsPipelineState"
    );
}
