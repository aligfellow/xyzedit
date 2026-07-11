#pragma once

#include <FL/Fl_Group.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Input.H>

#include <functional>
#include <string>
#include <vector>

#include "core/completion.h"

namespace xyzedit {

class CommandBar : public Fl_Group {
public:
    CommandBar(int x, int y, int w, int h);

    // Re-apply theme colours after a live theme change.
    void retheme();

    // Status text (left side)
    void set_status(const std::string& text);

    // Mode/selection info (right side)
    void set_info(const std::string& text);

    // Warning (temporary, red text)
    void set_warning(const std::string& text);

    // Query if command input is active
    bool is_command_active() const { return command_active_; }

    // Show command input (triggered by ':')
    void activate_command();

    // Show command input pre-filled with text (for Edit button)
    void activate_command_with(const std::string& text);

    // Callback when command is submitted
    std::function<void(const std::string&)> on_command;

    // Last executed command (for repeat with '.')
    std::string last_command() const { return history_.empty() ? "" : history_.back(); }

    // Set fragment directory for tab completion
    void set_fragments_dir(const std::string& dir) { completer_.set_fragments_dir(dir); }

    int handle(int event) override;
    void resize(int x, int y, int w, int h) override;

private:
    Fl_Box* status_;
    Fl_Box* info_;
    Fl_Input* input_;
    bool command_active_ = false;

    // Command history
    std::vector<std::string> history_;
    int hist_pos_ = -1;
    static constexpr int MAX_HISTORY = 50;

    // Tab completion
    CmdCompleter completer_;

    void submit_command();
    void cancel_command();
    void history_up();
    void history_down();

    static void input_cb(Fl_Widget* w, void* data);
};

}  // namespace xyzedit
