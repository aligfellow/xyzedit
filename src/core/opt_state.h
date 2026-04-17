#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "core/history.h"
#include "core/molecule.h"
#include "core/optimizer.h"

namespace xyzedit {

// Async geometry-optimization state machine.
// Owns the worker thread, mutexes, and result buffers.
struct OptState {
    std::thread thread;
    std::mutex mutex;
    std::mutex preview_mutex;
    std::atomic<bool> running{false};
    std::atomic<bool> cancel{false};
    bool result_ready = false;
    OptimizeResult result;
    Molecule base_mol;
    bool live_applied = false;
    int last_preview_iter = -1;
    bool preview_ready = false;
    Molecule preview_mol;
    int preview_iter = -1;
    int anim_frame = 0;
    std::string status_prefix;
    std::string last_error_detail;

    // Apply pending preview to mol. Returns true if applied.
    bool apply_preview(Molecule& mol, const std::string& filepath);

    // Finalize completed optimization. Returns result status.
    enum class FinishResult { NOT_READY, CANCELLED, FAILED, OK };
    FinishResult finish(Molecule& mol, const std::string& filepath, History& history);

    // Launch optimization thread.
    void start(const Molecule& mol, OptimizeOptions opts,
               std::function<void()> wake_ui = nullptr);

    ~OptState() { if (thread.joinable()) thread.join(); }
};

}  // namespace xyzedit
