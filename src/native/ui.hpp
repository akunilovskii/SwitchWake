#pragma once
#include "model.hpp"
#include <string>
#include <vector>

namespace wake {
enum class Page { Home, Prepare, Scan, List, Review, Confirm, Done, Failure, Restart };
enum class Choice {
    Search, Begin, Finish, Select, Manual, Change, Enable, Disable, Remove, Confirm, Back,
    Home, Refresh, Restart, Reboot, Exit, Language
};
struct Row {
    Choice action;
    std::string label;
    std::string note;
    bool destructive = false;
    int index = -1;
};
struct View {
    State state;
    Page page = Page::Home;
    bool ru = false;
    Action action = Action::Install;
    Nearby nearby;
    Report picked;
    Problem problem = Problem::None;
    uint32_t detail = 0;
    unsigned remaining = 0;
    int selected = 0;
    bool changed = false;
    std::string backup;

    const char* t(const char* en, const char* russian) const {return ru ? russian : en;}
    void go(Page next) {page = next; selected = 0;}
    void fail(Problem error, uint32_t code = 0) {problem = error; detail = code; go(Page::Failure);}
    std::vector<Row> rows() const;
    void move(int direction);
    std::string title() const;
    std::string instructions() const;
    std::string help(Problem issue) const;
    std::string heading() const;
    std::string status() const;
    bool managed() const {return state.mode == Mode::Enabled || state.mode == Mode::Disabled;}
};

constexpr int Width = 1280, Height = 720;
struct Hit {
    int x, y, w, h;
    Choice action;
    int index;
    bool contains(int px, int py) const {return px >= x && px < x+w && py >= y && py < y+h;}
};
struct Canvas;
Canvas* makeCanvas(const void* font, size_t size);
void closeCanvas(Canvas* canvas);
std::vector<Hit> render(Canvas& canvas, uint32_t* pixels, unsigned stride, const View& view);
} // namespace wake
