#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <fstream>

#include "core/app_host.h"
#include "core/view_state.h"

using namespace xyzedit;

namespace {
// Minimal concrete AppHost for exercising shared logic without a GUI.
struct TestHost : public AppHost {
    ViewState view;
    std::vector<int> sel;
    std::string last_status, last_warning;
    void set_status(const std::string& s) override { last_status = s; }
    void set_warning(const std::string& s) override { last_warning = s; }
    void update_title() override {}
    void set_selection(const std::vector<int>& s) override { sel = s; }
    std::vector<int> get_selection() override { return sel; }
    void clear_selection() override { sel.clear(); }
    void quit() override {}
    void start_optimization(bool, XtbMethod, int, int, const std::string&, int) override {}
    ViewState& get_view() override { return view; }
    void do_redraw() override {}
    // Mimic the frontends' reset_view so open_file's camera reset is exercised
    // (viewport_size defaults to 800x600 for headless hosts).
    void on_frame_changed() override {
        sel.clear();
        view.reset(mol, 800, 600);
    }
};

Molecule water_at(double x) {
    Molecule m;
    m.add_atom(8, x, 0.0, 0.0);
    m.add_atom(1, x + 0.96, 0.0, 0.0);
    m.add_atom(1, x - 0.24, 0.93, 0.0);
    m.detect_bonds();
    return m;
}

// Install an in-memory 3-frame trajectory (bypasses file I/O).
void load_frames(TestHost& h, int n = 3) {
    h.frames.clear();
    for (int i = 0; i < n; ++i) h.frames.push_back(water_at(i * 0.1));
    h.frame_idx = 0;
    h.total_frames = n;
    h.mol = h.frames[0];
}
}  // namespace

TEST_CASE("read mode - toggle, sidebar snapshot/restore") {
    TestHost h;
    REQUIRE(h.mode == AppMode::Edit);
    REQUIRE(h.sidebar_visible);

    h.enter_read_mode();
    REQUIRE(h.in_read_mode());
    REQUIRE_FALSE(h.sidebar_visible);

    h.exit_read_mode();
    REQUIRE(h.mode == AppMode::Edit);
    REQUIRE(h.sidebar_visible);  // snapshot restored

    // A sidebar hidden by the user before entry stays hidden after exit.
    h.set_sidebar_visible(false);
    h.enter_read_mode();
    h.exit_read_mode();
    REQUIRE_FALSE(h.sidebar_visible);
}

TEST_CASE("read mode - entry clears pending fragment actions") {
    TestHost h;
    h.merge_pending = true;
    h.add_pending = true;
    h.swap_pending = true;
    h.swap_element = 6;
    h.enter_read_mode();
    REQUIRE_FALSE(h.merge_pending);
    REQUIRE_FALSE(h.add_pending);
    REQUIRE_FALSE(h.swap_pending);
    REQUIRE(h.swap_element == 0);
}

TEST_CASE("read mode - edits refused, queries and selection allowed") {
    TestHost h;
    load_frames(h);
    h.enter_read_mode();

    REQUIRE_FALSE(h.edits_allowed());

    h.execute_command(":del 1");
    REQUIRE(h.mol.size() == 3);  // refused
    REQUIRE(h.last_warning == "Read mode - press i to edit");

    h.execute_command(":d 0 1 1.5");  // set form = edit
    REQUIRE(h.last_warning == "Read mode - press i to edit");

    h.execute_command(":s 0,1");
    REQUIRE(h.sel == std::vector<int>{0, 1});

    h.last_warning.clear();
    h.execute_command(":d 0 1");  // query form is read-only
    REQUIRE(h.last_warning.empty());

    h.do_undo();
    REQUIRE(h.last_warning == "Read mode - press i to edit");
}

TEST_CASE("read mode - frame stepping preserves camera, prunes stale selection") {
    TestHost h;
    load_frames(h);
    h.frames[2].remove_atom(2);  // frame 3 is smaller (reactive trajectory)
    h.enter_read_mode();

    h.view.zoom = 123.0;
    h.view.rotation = Mat3::rotation_x(0.7);
    h.sel = {0, 2};

    h.dispatch_action(InputAction::NextFrame);
    REQUIRE(*h.frame_idx == 1);
    REQUIRE(h.view.zoom == 123.0);            // camera held across the step
    REQUIRE(h.sel == std::vector<int>{0, 2}); // selection survives same-size frames
    REQUIRE(h.last_status.substr(0, 9) == "Frame 2/3");

    h.dispatch_action(InputAction::NextFrame);
    REQUIRE(*h.frame_idx == 2);
    REQUIRE(h.sel == std::vector<int>{0});    // atom 2 no longer exists

    h.dispatch_action(InputAction::NextFrame);
    REQUIRE(h.last_warning == "Last frame");  // clamped, no wrap

    h.dispatch_action(InputAction::PrevFrame);
    REQUIRE(*h.frame_idx == 1);
}

TEST_CASE("file crossing - :n/:p keep the camera, :e re-fits") {
    const char* a = "test_read_mode_a.xyz";
    const char* b = "test_read_mode_b.xyz";
    { std::ofstream f(a); f << "2\nmol a\nH 0 0 0\nH 0.7 0 0\n"; }
    { std::ofstream f(b); f << "3\nmol b\nO 0 0 0\nH 0.96 0 0\nH -0.24 0.93 0\n"; }

    TestHost h;
    h.input_files = {a, b};
    h.file_idx = 0;
    h.open_file(a);

    h.view.zoom = 123.0;
    h.view.rotation = Mat3::rotation_x(0.7);
    h.view.pan_x = 15;
    h.view.pan_y = -8;
    const Mat3 rot = h.view.rotation;

    h.execute_command(":n");                    // crosses into file b
    REQUIRE(h.filepath == b);
    REQUIRE(h.view.zoom == 123.0);              // camera held across the file switch
    REQUIRE(h.view.rotation.m == rot.m);
    REQUIRE(h.view.pan_x == 15.0);
    REQUIRE(h.view.pan_y == -8.0);
    double cx, cy, cz;
    h.mol.centroid(cx, cy, cz);
    REQUIRE(h.view.center_x == cx);             // rotation center tracks the new molecule
    REQUIRE(h.view.center_y == cy);

    h.execute_command(":p");                    // and back
    REQUIRE(h.filepath == a);
    REQUIRE(h.view.zoom == 123.0);
    REQUIRE(h.view.rotation.m == rot.m);

    h.execute_command(std::string(":e ") + b);  // explicit open re-fits
    REQUIRE(h.filepath == b);
    ViewState fitted;
    fitted.reset(h.mol, 800, 600);
    REQUIRE(h.view.zoom == fitted.zoom);
    REQUIRE(h.view.rotation.m == Mat3::identity().m);

    std::remove(a);
    std::remove(b);
}

TEST_CASE("ResetView - f re-fits the camera but keeps the selection") {
    TestHost h;
    h.mol = water_at(0);
    h.sel = {0, 1};
    h.view.zoom = 123.0;
    h.view.rotation = Mat3::rotation_x(0.7);
    h.view.pan_x = 15;
    h.view.pan_y = -8;

    REQUIRE(h.dispatch_action(InputAction::ResetView));

    ViewState fitted;
    fitted.reset(h.mol, 800, 600);              // headless default viewport
    REQUIRE(h.view.zoom == fitted.zoom);
    REQUIRE(h.view.rotation.m == Mat3::identity().m);
    REQUIRE(h.view.pan_x == 0.0);
    REQUIRE(h.view.pan_y == 0.0);
    REQUIRE(h.sel == std::vector<int>{0, 1});   // unlike a new file, selection survives
}

TEST_CASE("read mode - geometry readout appended to frame status") {
    TestHost h;
    load_frames(h);
    h.enter_read_mode();
    h.sel = {0, 1};
    h.dispatch_action(InputAction::NextFrame);
    REQUIRE(h.last_status.find("Frame 2/3") == 0);
    REQUIRE(h.last_status.find("dist") != std::string::npos);
}

TEST_CASE("playback - tick advances, stops at last frame, Space replays") {
    TestHost h;
    load_frames(h);
    h.enter_read_mode();

    h.toggle_play();
    REQUIRE(h.playing);
    REQUIRE(h.play_tick());
    REQUIRE(*h.frame_idx == 1);
    REQUIRE(h.play_tick());
    REQUIRE(*h.frame_idx == 2);
    REQUIRE_FALSE(h.play_tick());  // end of file: stops, never crosses files
    REQUIRE_FALSE(h.playing);
    REQUIRE(h.last_status == "End - Space replays");

    h.toggle_play();               // Space at the end replays from frame 1
    REQUIRE(h.playing);
    REQUIRE(*h.frame_idx == 0);
}

TEST_CASE("playback - manual stepping pauses, speed ladder clamps") {
    TestHost h;
    load_frames(h, 5);
    h.enter_read_mode();
    h.toggle_play();
    REQUIRE(h.playing);

    h.dispatch_action(InputAction::NextFrame);  // manual nav pauses first
    REQUIRE_FALSE(h.playing);

    REQUIRE(h.play_fps == 20.0);  // default: 20 fps
    h.play_speed(1);
    REQUIRE(h.play_fps == 40.0);
    h.play_speed(1);
    REQUIRE(h.play_fps == 40.0);  // clamped at the top
    for (int i = 0; i < 8; ++i) h.play_speed(-1);
    REQUIRE(h.play_fps == 1.0);   // clamped at the bottom
}

TEST_CASE("playback - :play validates fps and enters read mode from edit") {
    TestHost h;
    load_frames(h);
    REQUIRE(h.mode == AppMode::Edit);

    h.execute_command(":play 500");
    REQUIRE(h.last_warning == "Usage: :play [fps] (0.2-60)");
    REQUIRE(h.play_fps == 20.0);
    REQUIRE_FALSE(h.playing);

    h.execute_command(":play nan");  // NaN defeats range comparisons - must be refused
    REQUIRE(h.last_warning == "Usage: :play [fps] (0.2-60)");
    REQUIRE(h.play_fps == 20.0);
    REQUIRE_FALSE(h.playing);

    h.execute_command(":play 5");
    REQUIRE(h.in_read_mode());
    REQUIRE(h.playing);
    REQUIRE(h.play_fps == 5.0);
}

TEST_CASE("playback - :play on a single-frame file stays in edit mode") {
    TestHost h;
    h.mol = water_at(0);
    h.total_frames = 1;
    h.execute_command(":play");
    REQUIRE(h.mode == AppMode::Edit);      // no silent mode switch
    REQUIRE(h.sidebar_visible);
    REQUIRE_FALSE(h.playing);
    REQUIRE(h.last_warning == "Not a multi-frame file");
}

TEST_CASE("read mode - single frame: play refused, exit still works") {
    TestHost h;
    h.mol = water_at(0);
    h.total_frames = 1;
    h.enter_read_mode();
    h.toggle_play();
    REQUIRE_FALSE(h.playing);
    REQUIRE(h.last_warning == "Not a multi-frame file");
    REQUIRE(h.read_hud_text() == "READ");
    h.exit_read_mode();
    REQUIRE(h.mode == AppMode::Edit);
}

TEST_CASE("read mode - multi-frame open auto-enters; exit leaves frame loaded") {
    const char* path = "test_read_mode_traj.xyz";
    {
        std::ofstream f(path);
        for (int i = 0; i < 3; ++i)
            f << "2\nframe " << i + 1 << "\nH 0 0 0\nH 0.7 0 " << i * 0.1 << "\n";
    }
    TestHost h;
    h.open_file(path);
    REQUIRE(h.total_frames == 3);
    REQUIRE(h.in_read_mode());
    REQUIRE_FALSE(h.sidebar_visible);

    h.execute_command(":read");   // toggle back out
    REQUIRE(h.mode == AppMode::Edit);
    REQUIRE(h.sidebar_visible);
    REQUIRE(h.mol.size() == 2);

    h.execute_command(":r");      // short alias toggles too
    REQUIRE(h.in_read_mode());
    std::remove(path);
}

TEST_CASE("read mode - :sb toggles chrome and stays exempt from mode gating") {
    TestHost h;
    load_frames(h);
    h.enter_read_mode();
    REQUIRE_FALSE(h.sidebar_visible);
    h.execute_command(":sb");
    REQUIRE(h.sidebar_visible);
    h.execute_command(":sidebar");
    REQUIRE_FALSE(h.sidebar_visible);
}
