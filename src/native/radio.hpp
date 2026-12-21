#pragma once
#include "model.hpp"
#include <switch.h>

namespace wake {
Runtime queryRuntime();
class Scanner {
    Event event{};
    bool driver = false;
    bool attached = false;
    bool unfiltered = false;
    bool scanning = false;
    bool foreground = false;
    uint64_t started = 0;
    Problem fail(Problem problem, Result code);
public:
    static constexpr unsigned Duration = 16;
    uint32_t detail = 0;
    unsigned remaining = 0;
    Scanner() = default;
    Scanner(const Scanner&) = delete;
    Scanner& operator=(const Scanner&) = delete;
    ~Scanner() { stop(); }
    Problem start(bool moduleRunning);
    Problem poll(Nearby& results);
    Problem stop();
};
} // namespace wake
