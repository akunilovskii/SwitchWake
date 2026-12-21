#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace wake {
using Bytes = std::vector<uint8_t>;
using Address = std::array<uint8_t, 6>;
using Digest = std::array<uint8_t, 32>;

inline constexpr char Version[] = "0.5.0";
inline constexpr char BuildId[] = "532B667232B3992A0A3D007AA85E4944C4138D15";
inline constexpr char ModuleHash[] = "e4051a491069bc2778463fb059628307b4ffb834ec93aeb1de369a73a05cf711";
inline constexpr char TemplateHash[] = "11da1891ec74c021895d26d3845e7f7f2402dd0c355a0305d682859cabc342f6";

std::string hex(const uint8_t* data, size_t size, bool colon = false);
std::string display(const Address& address);
bool valid(const Address& address);
bool parseAddress(const std::string& text, Address& address);
Digest digest(const Bytes& bytes);
bool matches(const Bytes& bytes, const std::string& expected);
Bytes encode(const Bytes& pattern, const Address& peer);
bool compatiblePatch(const Bytes& companion, const Bytes& pattern);

struct Report {
    Address address{};
    int rssi = -127;
    bool gamepad = false;
    std::string name;
    void field(uint8_t type, const uint8_t* data, size_t length);
};

struct Nearby {
    std::vector<Report> devices;
    bool randomController = false;
    void observe(const Report& report, unsigned addressType);
};

enum class Mode { Empty, Enabled, Disabled, Unknown };
enum class Problem {
    None, Unsupported, CheckFailed, MissionControl, Companion, ConflictingPatch,
    ForeignFiles, Storage, Payload, Changed, Rollback, Bluetooth,
    Busy, RadioQuery, LinkQuery, Scan, ScanStop, Keyboard, InvalidAddress, Power
};
enum class Action { Install, Enable, Disable, Remove };
struct State {
    Mode mode = Mode::Unknown;
    Problem issue = Problem::None;
    Address peer{};
    std::string status;
    bool running = false;
    bool matches(const State& other) const {
        return mode == other.mode && peer == other.peer && issue == other.issue;
    }
};
struct Runtime {
    bool mission = false;
    bool running = false;
    std::string build;
    uint32_t error = 0;
};
struct Resources {
    Bytes module;
    Bytes pattern;
    bool valid() const;
};
struct Outcome {
    Problem issue = Problem::None;
    std::string backup;
    bool changed = false;
};
State inspect(const Resources& data, const Runtime& runtime);
Outcome apply(const Resources& data, const Runtime& runtime, const State& expected, Action action, Address target);
} // namespace wake
