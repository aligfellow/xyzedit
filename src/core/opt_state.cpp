#include "core/opt_state.h"

namespace xyzedit {

bool OptState::apply_preview(Molecule& mol, const std::string& filepath) {
    Molecule prev;
    int iter = -1;
    bool ready = false;
    {
        std::lock_guard<std::mutex> lock(preview_mutex);
        if (preview_ready) {
            prev = preview_mol;
            iter = preview_iter;
            preview_ready = false;
            ready = true;
        }
    }
    if (!ready) return false;

    mol = std::move(prev);
    mol.filename = filepath;
    mol.modified = base_mol.modified;
    live_applied = true;
    if (iter >= 0) last_preview_iter = iter;
    return true;
}

OptState::FinishResult OptState::finish(Molecule& mol, const std::string& filepath,
                                         History& history) {
    OptimizeResult res;
    bool ready = false;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (result_ready) {
            res = std::move(result);
            result_ready = false;
            ready = true;
        }
    }
    if (!ready) return FinishResult::NOT_READY;

    if (thread.joinable()) thread.join();

    // Reset preview state
    {
        std::lock_guard<std::mutex> lock(preview_mutex);
        preview_ready = false;
        preview_iter = -1;
    }

    if (!res.ok) {
        if (live_applied) {
            mol = base_mol;
            mol.filename = filepath;
        }
        live_applied = false;
        last_preview_iter = -1;

        if (res.cancelled) return FinishResult::CANCELLED;

        last_error_detail = res.msg;
        return FinishResult::FAILED;
    }

    // Success — push undo
    last_error_detail.clear();
    if (live_applied) history.push(base_mol);
    else history.push(mol);  // push current state before replacing

    mol = std::move(res.mol);
    mol.filename = filepath;
    mol.modified = true;
    live_applied = false;
    last_preview_iter = -1;
    return FinishResult::OK;
}

void OptState::start(const Molecule& mol, OptimizeOptions opts,
                     std::function<void()> wake_ui) {
    if (thread.joinable()) thread.join();

    cancel.store(false, std::memory_order_release);
    base_mol = mol;
    live_applied = false;
    last_preview_iter = -1;
    anim_frame = 0;
    running = true;
    {
        std::lock_guard<std::mutex> lock(mutex);
        result_ready = false;
    }
    {
        std::lock_guard<std::mutex> lock(preview_mutex);
        preview_ready = false;
        preview_iter = -1;
    }

    opts.live_preview = true;
    opts.preview_interval_ms = 180;
    opts.cancel = &cancel;
    opts.on_preview = [this, wake_ui](const Molecule& prev, int iter) {
        {
            std::lock_guard<std::mutex> lock(preview_mutex);
            preview_mol = prev;
            preview_iter = iter;
            preview_ready = true;
        }
        if (wake_ui) wake_ui();
    };

    Molecule snapshot = mol;
    thread = std::thread([this, snapshot, opts, wake_ui]() mutable {
        auto res = optimize_geometry(snapshot, opts);
        {
            std::lock_guard<std::mutex> lock(mutex);
            result = std::move(res);
            result_ready = true;
            running = false;
        }
        if (wake_ui) wake_ui();
    });
}

}  // namespace xyzedit
