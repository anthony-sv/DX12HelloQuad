cmake_minimum_required(VERSION 3.25)

# =============================================================================
# DX12HelloQuad — CMakeLists.txt
#
# Build System: CMake 3.25+ (required for full C++23 support and nice
# FetchContent ergonomics).
#
# Compiler: MSVC (Visual Studio 2022+) or Clang-CL on Windows.
# The project is Windows-only because Direct3D 12 is a Windows API.
# =============================================================================

project(DX12HelloQuad
    VERSION     1.0.0
    DESCRIPTION "A minimal Direct3D 12 Hello Quad demo in C++23"
    LANGUAGES   CXX
)

# ---- Platform guard ---------------------------------------------------------
# Direct3D 12 is a Windows-exclusive API. Fail loudly rather than producing a
# confusing linker error on Linux/macOS.
if(NOT WIN32)
    message(FATAL_ERROR
        "DX12HelloQuad targets Windows only (Direct3D 12 is not available on this platform)."
    )
endif()

# ---- C++ Standard -----------------------------------------------------------
set(CMAKE_CXX_STANDARD          23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS        OFF)   # Disable GNU/MSVC language extensions; strict ISO C++

# ---- Sources ----------------------------------------------------------------
set(DX12HQ_SOURCES
    src/main.cpp
    src/Application.cpp
    src/Window.cpp
    src/DX12Device.cpp
    src/CommandQueue.cpp
    src/DescriptorHeap.cpp
    src/SwapChain.cpp
    src/RootSignature.cpp
    src/Shader.cpp
    src/GpuBuffer.cpp
    src/PipelineState.cpp
    src/Renderer.cpp
)

set(DX12HQ_HEADERS
    src/DX12Common.hpp
    src/Application.hpp
    src/Window.hpp
    src/DX12Device.hpp
    src/CommandQueue.hpp
    src/DescriptorHeap.hpp
    src/SwapChain.hpp
    src/RootSignature.hpp
    src/Shader.hpp
    src/GpuBuffer.hpp
    src/PipelineState.hpp
    src/Renderer.hpp
)

# ---- Executable -------------------------------------------------------------
# The WIN32 keyword tells CMake to generate a WinMain entry point
# (subsystem:WINDOWS) instead of a console application, so no console
# window appears alongside the graphics window.
add_executable(DX12HelloQuad WIN32
    ${DX12HQ_SOURCES}
    ${DX12HQ_HEADERS}
)

# Make headers visible in IDEs (Visual Studio, CLion, etc.) via source groups
source_group("Source Files" FILES ${DX12HQ_SOURCES})
source_group("Header Files" FILES ${DX12HQ_HEADERS})

target_include_directories(DX12HelloQuad PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# ---- DirectX / Windows Libraries --------------------------------------------
# These are shipped with every Windows SDK; no FetchContent needed.
#
#   d3d12        — Core Direct3D 12 runtime
#   dxgi         — DirectX Graphics Infrastructure (adapters, swap chains)
#   d3dcompiler  — Runtime HLSL → DXBC shader compilation (D3DCompile API)
#   dxguid       — GUIDs for every COM interface (IID_PPV_ARGS macro depends on this)
target_link_libraries(DX12HelloQuad PRIVATE
    d3d12
    dxgi
    d3dcompiler
    dxguid
)

# ---- MSVC Compiler Options --------------------------------------------------
if(MSVC)
    target_compile_options(DX12HelloQuad PRIVATE
        /W4             # Warning level 4 — catches the vast majority of bugs
        /WX             # Treat all warnings as errors (zero-debt policy)
        /permissive-    # Strict ISO C++ conformance; disables MSVC non-standard extensions
        /Zc:__cplusplus # Report correct __cplusplus value (not stuck at 199711L)
        /Zc:preprocessor # Standards-conformant preprocessor
        /utf-8          # Interpret source and execution character set as UTF-8
        /MP             # Multi-processor compilation for faster builds
    )

    target_compile_definitions(DX12HelloQuad PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN   # Trim windows.h to just the core API
        NOMINMAX              # Don't let windows.h pollute std::min/std::max
        # Enable the D3D12 debug layer in Debug builds only
        $<$<CONFIG:Debug>:DX12_ENABLE_DEBUG_LAYER>
    )

    # Generate a .pdb file for Release builds too so crash dumps are useful
    target_link_options(DX12HelloQuad PRIVATE
        $<$<CONFIG:Release>:/DEBUG:FULL>
    )
endif()

# ---- IDE Helpers ------------------------------------------------------------
# Set the startup project in Visual Studio
set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT DX12HelloQuad)

# Print a friendly summary
message(STATUS "")
message(STATUS "=== DX12HelloQuad ===")
message(STATUS "  C++ Standard : ${CMAKE_CXX_STANDARD}")
message(STATUS "  Build Type   : ${CMAKE_BUILD_TYPE}")
message(STATUS "")
