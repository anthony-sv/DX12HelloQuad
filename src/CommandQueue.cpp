// =============================================================================
// CommandQueue.cpp — Command queue and fence-based GPU synchronisation
// =============================================================================

#include "CommandQueue.hpp"

// =============================================================================
// Constructor
// =============================================================================
CommandQueue::CommandQueue(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type) {
    // ---- Create the command queue -------------------------------------------
    // A command queue serialises and submits work (command lists) to the GPU.
    // PRIORITY_NORMAL is appropriate for the main render queue.
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type     = type;
    queueDesc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
    queueDesc.Flags    = D3D12_COMMAND_QUEUE_FLAG_NONE;
    queueDesc.NodeMask = 0u; // Single GPU

    ThrowIfFailed(
        device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_queue)),
        "CreateCommandQueue"
    );

    // ---- Create the fence ---------------------------------------------------
    // A fence is a 64-bit monotonically-increasing counter shared between the
    // CPU and GPU. We start at 0 and increment each time we signal.
    ThrowIfFailed(
        device->CreateFence(0u, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)),
        "CreateFence"
    );

    // ---- Create the fence event ---------------------------------------------
    // This Win32 event is signalled by the GPU when it writes a fence value
    // we are waiting for. The CPU calls WaitForSingleObject() on this event,
    // which puts the thread to sleep (yields the CPU) until the GPU fires it.
    // This is far more efficient than busy-waiting (spinning).
    m_fenceEvent = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_fenceEvent) {
        throw std::runtime_error("CommandQueue: CreateEventW failed.");
    }
}

// =============================================================================
// Destructor
// =============================================================================
CommandQueue::~CommandQueue() {
    // Before destroying the queue objects, drain any in-flight GPU work.
    // Failing to do so causes the runtime to report live-object warnings
    // (and potentially crashes if the GPU accesses freed memory).
    Flush();

    if (m_fenceEvent) {
        ::CloseHandle(m_fenceEvent);
        m_fenceEvent = nullptr;
    }
}

// =============================================================================
// ExecuteCommandList
// =============================================================================
uint64_t CommandQueue::ExecuteCommandList(ID3D12GraphicsCommandList* cmdList) {
    // The command list must have been closed (via Close()) before submission.
    // Executing an open command list is a debug-layer error.
    ID3D12CommandList* rawList = cmdList;
    m_queue->ExecuteCommandLists(1u, &rawList);

    // Signal the fence AFTER the execute call. The GPU will write this value
    // when it finishes processing everything in the queue up to this point.
    return Signal();
}

// =============================================================================
// Signal
// =============================================================================
uint64_t CommandQueue::Signal() {
    // Grab the next fence value atomically (multiple threads might call this).
    std::scoped_lock lock(m_mutex);
    const uint64_t fenceValue = m_nextFenceValue++;

    // Queue a GPU-side signal. This is non-blocking: the GPU will write the
    // value into the fence when it reaches this point in the command stream.
    ThrowIfFailed(m_queue->Signal(m_fence.Get(), fenceValue), "Queue::Signal");

    return fenceValue;
}

// =============================================================================
// WaitForFenceValue
// =============================================================================
void CommandQueue::WaitForFenceValue(uint64_t fenceValue) {
    // GetCompletedValue() returns the highest fence value the GPU has written
    // so far. If the GPU is already past our target, no wait needed.
    if (m_fence->GetCompletedValue() >= fenceValue) {
        return;
    }

    // Program the fence to signal our event when it reaches fenceValue.
    // Then put this CPU thread to sleep until the GPU does so.
    ThrowIfFailed(
        m_fence->SetEventOnCompletion(fenceValue, m_fenceEvent),
        "SetEventOnCompletion"
    );

    // Wait indefinitely (INFINITE) — a production engine would use a timeout
    // and handle device removal (e.g., TDR, driver crash) gracefully.
    ::WaitForSingleObjectEx(m_fenceEvent, INFINITE, FALSE);
}

// =============================================================================
// Flush
// =============================================================================
void CommandQueue::Flush() {
    // Signal the fence with the current "end of queue" value, then wait.
    // After this call returns, the GPU has completed ALL work submitted so far.
    WaitForFenceValue(Signal());
}
