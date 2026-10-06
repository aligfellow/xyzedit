#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cstdio>
#include <fstream>

#include "core/app_host.h"
#include "core/view_state.h"

using namespace xyzedit;
using Catch::Matchers::WithinAbs;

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

TEST_CASE("atom clipboard - five selected atoms survive file changes and paste as one undo") {
    const char* a = "test_clipboard_a.xyz";
    const char* b = "test_clipboard_b.xyz";
    { std::ofstream(a) << "6\nsource\nC 0 0 0\nH 1 0 0\nO 2 1 0\nN 2 0 0\nF 4 0 0\nCl 3 1 0\n"; }
    { std::ofstream(b) << "1\ntarget\nC 0 0 0\n"; }
    TestHost h;
    h.input_files = {a, b};
    h.file_idx = 0;
    REQUIRE(h.open_file(a));
    std::remove(a);
    // Preserve deliberate bonds, including a bond to an unselected atom.
    h.mol.adj.assign(h.mol.size(), {});
    h.mol.add_bond(5, 3);
    h.mol.add_bond(3, 1);
    h.mol.add_bond(1, 0);
    h.mol.add_bond(0, 2);
    h.mol.add_bond(2, 4);
    const auto source_atoms = h.mol.atoms;
    const std::vector<int> copied = {5, 3, 1, 0, 2};
    h.sel = {5, 3, 1, 0, 2, 5, -1, 99};  // duplicates and stale indices are ignored
    h.enter_read_mode();
    REQUIRE(h.dispatch_action(InputAction::CopySelection));
    REQUIRE(h.last_status == "Copied 5 atoms");
    REQUIRE(h.mol.size() == 6);
    h.mol.atoms[5].x = 99;  // the clipboard must hold a snapshot

    h.execute_command(":n");
    std::remove(b);
    REQUIRE(h.filepath == b);
    REQUIRE(h.sel.empty());
    h.dispatch_action(InputAction::CopySelection);
    REQUIRE(h.last_warning == "Select atoms to copy");  // keep the previous copy
    h.dispatch_action(InputAction::PasteSelection);
    REQUIRE(h.mol.size() == 1);
    REQUIRE(h.last_warning == "Read mode - press i to edit");
    h.exit_read_mode();
    h.opt.running = true;
    h.dispatch_action(InputAction::PasteSelection);
    h.opt.running = false;
    REQUIRE(h.mol.size() == 1);
    REQUIRE(h.last_warning == "Optimization running - please wait");

    h.merge_pending = h.add_pending = h.swap_pending = true;
    h.nudge_active_ = true;
    h.view.rotation = Mat3::rotation_z(0.5 * M_PI);
    const double old_pan_x = h.view.pan_x;
    const double old_pan_y = h.view.pan_y;
    const double zoom = h.view.zoom;
    REQUIRE(h.dispatch_action(InputAction::PasteSelection));
    REQUIRE(h.mol.size() == 6);
    REQUIRE(h.mol.modified);
    REQUIRE(h.sel == std::vector<int>{1, 2, 3, 4, 5});
    REQUIRE_FALSE(h.merge_pending);
    REQUIRE_FALSE(h.add_pending);
    REQUIRE_FALSE(h.swap_pending);
    REQUIRE_FALSE(h.nudge_active_);
    REQUIRE(h.mol.adj[0].empty());  // no bonds to the destination, even at overlapping coordinates
    for (int i = 0; i < 5; ++i) {
        const auto& pasted = h.mol.atoms[i + 1];
        const auto& original = source_atoms[copied[i]];
        REQUIRE(pasted.Z == original.Z);
        REQUIRE_THAT(pasted.x, WithinAbs(original.x, 1e-12));
        REQUIRE_THAT(pasted.y, WithinAbs(original.y, 1e-12));
        REQUIRE_THAT(pasted.z, WithinAbs(original.z, 1e-12));
        REQUIRE(h.mol.adj[i + 1].size() == ((i == 0 || i == 4) ? 1 : 2));
        if (i < 4) REQUIRE(h.mol.has_bond(i + 1, i + 2));
    }
    const Vec3 center{h.view.center_x, h.view.center_y, h.view.center_z};
    const Vec3 projected = h.view.rotation * (Vec3{0, 0, 0} - center);
    REQUIRE_THAT(h.view.pan_x + projected.x * zoom, WithinAbs(old_pan_x, 1e-10));
    REQUIRE_THAT(h.view.pan_y - projected.y * zoom, WithinAbs(old_pan_y, 1e-10));

    h.do_undo();
    REQUIRE(h.mol.size() == 1);
    REQUIRE_FALSE(h.mol.modified);
    h.do_redo();
    REQUIRE(h.mol.size() == 6);
    h.dispatch_action(InputAction::PasteSelection);
    REQUIRE(h.mol.size() == 11);
    REQUIRE(h.sel == std::vector<int>{6, 7, 8, 9, 10});
    h.do_undo();
    REQUIRE(h.mol.size() == 6);
}

TEST_CASE("atom clipboard - frame changes and host lifetime do not change the copy") {
    {
        TestHost source;
        load_frames(source);
        source.sel = {0, 1, 2};
        source.enter_read_mode();
        source.dispatch_action(InputAction::CopySelection);
        source.execute_command(":j 3");
        source.exit_read_mode();
        source.dispatch_action(InputAction::PasteSelection);
        REQUIRE(source.mol.size() == 6);
        REQUIRE(source.sel == std::vector<int>{3, 4, 5});
        REQUIRE(source.mol.atoms[3].x == 0);
        REQUIRE(source.frames[2].size() == 3);  // only the displayed frame is edited
        source.execute_command(":j 3");  // revisiting the current frame keeps the paste and undo
        REQUIRE(source.mol.size() == 6);
        source.opt.running = true;
        source.execute_command(":p");
        source.opt.running = false;
        REQUIRE(*source.frame_idx == 2);
        REQUIRE(source.mol.size() == 6);
        REQUIRE(source.last_warning == "Optimization running - please wait");
        source.do_undo();
        REQUIRE(source.mol.size() == 3);
    }
    TestHost target;
    target.dispatch_action(InputAction::PasteSelection);
    REQUIRE(target.mol.size() == 3);
    REQUIRE(target.sel == std::vector<int>{0, 1, 2});
    REQUIRE(target.mol.has_bond(0, 1));
    REQUIRE(target.mol.has_bond(0, 2));
    REQUIRE(target.mol.atoms[0].x == 0);
    target.do_undo();
    REQUIRE(target.mol.empty());
    target.do_redo();
    REQUIRE(target.mol.size() == 3);
}
