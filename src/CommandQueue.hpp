#pragma once
// =============================================================================
// CommandQueue.hpp
//
// Wraps an ID3D12CommandQueue together with an ID3D12Fence for GPU/CPU sync.
//
// Background: How Does GPU Synchronisation Work in D3D12?
// --------------------------------------------------------
//   The CPU records commands into a command list, then submits that list to
//   the command queue with ExecuteCommandLists(). The GPU executes commands
//   asynchronously — the CPU call returns immediately and the GPU catches up
//   at its own pace.
//
//   A Fence is a GPU ↔ CPU synchronisation primitive:
//     • The GPU writes a 64-bit value into the fence when it reaches a Signal().
//     • The CPU can wait for a specific fence value via WaitForFenceValue(),
//       which blocks the calling thread until the GPU writes that value.
//
//   Typical pattern (per-frame):
//     1. CPU records frame N into a command list.
//     2. CPU calls ExecuteCommandList() → GPU starts rendering frame N.
//     3. CPU calls Signal() → GPU will write fenceValue=N when done with frame N.
//     4. CPU stores N in the frame context.
//     5. Next time we want to use frame N's allocator (3 frames later), the CPU
//        calls WaitForFenceValue(N) to ensure the GPU has finished with it.
//
//   This is the "frames in flight" triple-buffering pattern that lets the CPU
//   stay ahead of the GPU without ever running more than k_frameCount frames ahead.
// =============================================================================

#include "DX12Common.hpp"

class CommandQueue {
public:
    // -------------------------------------------------------------------------
    // Construction / Destruction
    // -------------------------------------------------------------------------

    /// Create a command queue of the specified type on `device`.
    ///
    /// Types:
    ///   D3D12_COMMAND_LIST_TYPE_DIRECT  — Graphics + Compute + Copy
    ///   D3D12_COMMAND_LIST_TYPE_COMPUTE — Compute + Copy only (async compute)
    ///   D3D12_COMMAND_LIST_TYPE_COPY    — Copy only (DMA engine)
    ///
    /// @throws DX12Exception on failure.
    explicit CommandQueue(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type);

    ~CommandQueue();

    CommandQueue(const CommandQueue&)            = delete;
    CommandQueue& operator=(const CommandQueue&) = delete;

    // -------------------------------------------------------------------------
    // Command Execution
    // -------------------------------------------------------------------------

    /// Submit a completed (closed) command list to the GPU and return the
    /// fence value you must wait for before recycling its command allocator.
    ///
    /// @param cmdList  A closed ID3D12GraphicsCommandList.
    /// @return         A monotonically-increasing fence value. Store it in the
    ///                 FrameContext and call WaitForFenceValue() before reuse.
    [[nodiscard]] uint64_t ExecuteCommandList(ID3D12GraphicsCommandList* cmdList);

    // -------------------------------------------------------------------------
    // Synchronisation
    // -------------------------------------------------------------------------

    /// Signal the fence with the next available value.
    /// @return The signalled fence value.
    [[nodiscard]] uint64_t Signal();

    /// Block the calling CPU thread until the GPU writes `fenceValue` into the fence.
    /// No-op if the GPU has already reached or passed `fenceValue`.
    void WaitForFenceValue(uint64_t fenceValue);

    /// Block until ALL work currently submitted to the queue has completed.
    /// Equivalent to Signal() + WaitForFenceValue(). Use when tearing down
    /// resources (shutdown, resize) where you need the GPU fully idle.
    void Flush();

    // -------------------------------------------------------------------------
    // Accessors
    // -------------------------------------------------------------------------

    [[nodiscard]] ID3D12CommandQueue* Get() const noexcept { return m_queue.Get(); }

private:
    ComPtr<ID3D12CommandQueue> m_queue;
    ComPtr<ID3D12Fence>        m_fence;

    /// Fence values are monotonically increasing; we track the last value
    /// we signalled and the last value the GPU has completed.
    uint64_t m_nextFenceValue     = 1u; ///< Next value to signal with
    uint64_t m_completedFenceValue = 0u; ///< Cached GPU completion point

    /// Win32 event — WaitForSingleObject blocks the CPU thread on this event
    /// until the GPU fires it by reaching the requested fence value.
    HANDLE m_fenceEvent = nullptr;

    /// Mutex guards m_nextFenceValue for thread-safe Signal() calls.
    /// In a real engine, you might submit work from multiple threads.
    std::mutex m_mutex;
};
