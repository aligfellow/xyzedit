#include "gui/command_bar.h"

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>

#include "core/fragments.h"
#include "gui/theme.h"

namespace xyzedit {

// Fl_Input::position() was renamed to insert_position() in FLTK 1.4.
static inline void set_caret(Fl_Input* in, int pos) {
#if FL_MAJOR_VERSION > 1 || (FL_MAJOR_VERSION == 1 && FL_MINOR_VERSION >= 4)
    in->insert_position(pos);
#else
    in->position(pos);
#endif
}

// Custom input that forwards Up/Down/Escape to parent CommandBar
class CmdInput : public Fl_Input {
public:
    CommandBar* bar = nullptr;
    CmdInput(int x, int y, int w, int h) : Fl_Input(x, y, w, h) {}
    int handle(int event) override {
        if (event == FL_KEYBOARD) {
            int key = Fl::event_key();
            if (key == FL_Up || key == FL_Down || key == FL_Escape || key == FL_Tab) {
                if (bar) return bar->handle(event);
            }
            if (key == FL_Enter || key == FL_KP_Enter) {
                // Ensure callback fires even after programmatic value set
                do_callback();
                return 1;
            }
        }
        return Fl_Input::handle(event);
    }
};

CommandBar::CommandBar(int x, int y, int w, int h) : Fl_Group(x, y, w, h) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_CMDBAR));

    status_ = new Fl_Box(x, y, w, h, "");
    status_->box(FL_FLAT_BOX);
    status_->color(theme::fl_rgb(theme::BG_CMDBAR));
    status_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    status_->labelfont(FL_COURIER);
    status_->labelsize(16);
    status_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

    auto* ci = new CmdInput(x, y, w, h);
    ci->bar = this;
    input_ = ci;
    input_->box(FL_FLAT_BOX);
    input_->color(theme::fl_rgb(theme::BG_CMDBAR));
    input_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    input_->textfont(FL_COURIER);
    input_->textsize(16);
    input_->cursor_color(theme::fl_rgb(theme::TEXT_PRIMARY));
    input_->when(FL_WHEN_ENTER_KEY);
    input_->callback(input_cb, this);
    input_->hide();

    int info_w = 200;
    info_ = new Fl_Box(x + w - info_w, y, info_w, h, "");
    info_->box(FL_NO_BOX);
    info_->labelcolor(theme::fl_rgb(theme::TEXT_SECONDARY));
    info_->labelfont(FL_COURIER);
    info_->labelsize(16);
    info_->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);

    end();
    resizable(status_);
}

void CommandBar::retheme() {
    color(theme::fl_rgb(theme::BG_CMDBAR));
    status_->color(theme::fl_rgb(theme::BG_CMDBAR));
    status_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    input_->color(theme::fl_rgb(theme::BG_CMDBAR));
    input_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    input_->cursor_color(theme::fl_rgb(theme::TEXT_PRIMARY));
    info_->labelcolor(theme::fl_rgb(theme::TEXT_SECONDARY));
    redraw();
}

// Truncate to the box width with an ellipsis; the full text stays in the tooltip.
static std::string fit_label(const std::string& text, int maxw) {
    fl_font(FL_COURIER, 16);
    if (maxw <= 0 || fl_width(text.c_str()) <= maxw) return text;
    std::string t = text;
    while (!t.empty() && fl_width((t + "...").c_str()) > maxw) t.pop_back();
    return t + "...";
}

void CommandBar::set_status(const std::string& text) {
    if (command_active_) cancel_command();  // surface the message over a half-typed ':'
    status_->copy_label(fit_label(text, status_->w() - 8).c_str());
    status_->copy_tooltip(text.c_str());
    status_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    status_->redraw();
}

void CommandBar::set_info(const std::string& text) {
    info_->copy_label(text.c_str());
    info_->redraw();
}

void CommandBar::set_warning(const std::string& text) {
    if (command_active_) cancel_command();
    status_->copy_label(fit_label(text, status_->w() - 8).c_str());
    status_->copy_tooltip(text.c_str());
    status_->labelcolor(theme::fl_rgb(0xFF4444));
    status_->redraw();
}

void CommandBar::activate_command() {
    command_active_ = true;
    hist_pos_ = -1;
    status_->hide();
    input_->value(":");
    set_caret(input_, 1);
    input_->show();
    input_->take_focus();
    redraw();
}

void CommandBar::activate_command_with(const std::string& text) {
    command_active_ = true;
    hist_pos_ = -1;
    status_->hide();
    std::string val = ":" + text;
    input_->value(val.c_str());
    set_caret(input_, static_cast<int>(val.size()));
    input_->show();
    input_->take_focus();
    redraw();
}

void CommandBar::submit_command() {
    std::string cmd = input_->value();
    cancel_command();
    if (!cmd.empty() && cmd[0] == ':') cmd = cmd.substr(1);
    if (!cmd.empty()) {
        // Add to history (avoid duplicating last entry)
        if (history_.empty() || history_.back() != cmd) {
            history_.push_back(cmd);
            if (static_cast<int>(history_.size()) > MAX_HISTORY) {
                history_.erase(history_.begin());
            }
        }
        if (on_command) on_command(cmd);
    }
}

void CommandBar::cancel_command() {
    command_active_ = false;
    input_->hide();
    input_->value("");
    status_->show();
    if (window()) window()->take_focus();
    redraw();
}

void CommandBar::history_up() {
    if (history_.empty()) return;
    if (hist_pos_ < 0) {
        hist_pos_ = static_cast<int>(history_.size()) - 1;
    } else if (hist_pos_ > 0) {
        --hist_pos_;
    }
    std::string val = ":" + history_[hist_pos_];
    input_->value(val.c_str());
    set_caret(input_, static_cast<int>(val.size()));
}

void CommandBar::history_down() {
    if (history_.empty() || hist_pos_ < 0) return;
    if (hist_pos_ < static_cast<int>(history_.size()) - 1) {
        ++hist_pos_;
        std::string val = ":" + history_[hist_pos_];
        input_->value(val.c_str());
        set_caret(input_, static_cast<int>(val.size()));
    } else {
        hist_pos_ = -1;
        input_->value(":");
        set_caret(input_, 1);
    }
}

int CommandBar::handle(int event) {
    // Intercept keys BEFORE children (Fl_Input eats arrow keys otherwise)
    if (command_active_ && (event == FL_KEYBOARD || event == FL_SHORTCUT)) {
        int key = Fl::event_key();
        if (key == FL_Escape) {
            cancel_command();
            return 1;
        }
        if (key == FL_Up) {
            history_up();
            return 1;
        }
        if (key == FL_Down) {
            history_down();
            return 1;
        }
        if (key == FL_Tab && !fragments_dir_.empty()) {
            // Tab completion for :f <partial> and :frag <partial>
            std::string val = input_->value();
            if (!val.empty() && val[0] == ':') val = val.substr(1);
            size_t space_pos = val.find(' ');
            if (space_pos != std::string::npos) {
                std::string verb = val.substr(0, space_pos);
                if (verb == "f" || verb == "frag") {
                    std::string prefix = val.substr(space_pos + 1);
                    auto names = list_fragments(fragments_dir_);
                    std::vector<std::string> matches;
                    for (auto& n : names)
                        if (prefix.empty() || n.substr(0, prefix.size()) == prefix)
                            matches.push_back(n);
                    if (!matches.empty()) {
                        tab_idx_ = (tab_idx_ + 1) % static_cast<int>(matches.size());
                        std::string completed = ":" + verb + " " + matches[tab_idx_];
                        input_->value(completed.c_str());
                        set_caret(input_, static_cast<int>(completed.size()));
                    }
                    return 1;
                }
            }
            return 1;
        }
        // Reset tab completion on any other key
        if (key != FL_Tab) tab_idx_ = -1;
    }
    return Fl_Group::handle(event);
}

void CommandBar::resize(int X, int Y, int W, int H) {
    Fl_Group::resize(X, Y, W, H);
    int info_w = 200;
    status_->resize(X, Y, W, H);
    input_->resize(X, Y, W, H);
    info_->resize(X + W - info_w, Y, info_w, H);
}

void CommandBar::input_cb(Fl_Widget*, void* data) {
    auto* bar = static_cast<CommandBar*>(data);
    bar->submit_command();
}

}  // namespace xyzedit
