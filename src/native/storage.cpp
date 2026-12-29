#include "model.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <sys/stat.h>
#include <strings.h>

namespace wake {
namespace {
#ifdef __SWITCH__
const std::string Root = "sdmc:/";
#else
const std::string Root = "./";
#endif
const std::string Config = "config/SwitchWake/";
const std::string Patches = "atmosphere/exefs_patches/";
const std::string PatchName = std::string(BuildId) + ".ips";
const std::string Title = "atmosphere/contents/4200000000005357/";
const std::string Mission = "atmosphere/contents/010000000000bd00/";
enum Slot { Peer, Patch, Fingerprint, Module, Boot, Status, Startup, Sleep, History, Count };
const std::array<std::string, Count> Names = {
    Config + "peer.bin", Patches + "bluetooth_wake/" + PatchName, Config + "patch.sha256",
    Title + "exefs.nsp", Title + "flags/boot2.flag", Config + "status.txt",
    Config + "startup.log", Config + "sleep.log", Config + "sleep-history.log"
};

struct File {
    bool exists = false;
    Bytes bytes;
    bool operator==(const File& rhs) const {return exists == rhs.exists && bytes == rhs.bytes;}
};
using Files = std::array<File, Count>;

bool readFile(const std::string& path, File& out, size_t limit = 1024 * 1024) {
    out = {};
    struct stat entry{};
    if (stat(path.c_str(), &entry) != 0) return errno == ENOENT;
    if (!S_ISREG(entry.st_mode) || entry.st_size < 0 || uint64_t(entry.st_size) > limit) return false;
    FILE* file = std::fopen(path.c_str(), "rb");
    if (!file) return false;
    out.exists = true;
    out.bytes.resize(entry.st_size);
    bool ok = (out.bytes.empty() || std::fread(out.bytes.data(), 1, out.bytes.size(), file) == out.bytes.size()) &&
              std::fgetc(file) == EOF && !std::ferror(file);
    return std::fclose(file) == 0 && ok;
}

bool same(const std::string& path, const File& expected) {
    File current;
    return readFile(path, current) && current == expected;
}

bool makeParents(const std::string& path) {
    for (size_t pos = Root.size(); (pos = path.find('/', pos)) != std::string::npos; ++pos) {
        const auto dir = path.substr(0, pos);
        if (mkdir(dir.c_str(), 0777) != 0 && errno != EEXIST) return false;
    }
    return true;
}

bool writeNew(const std::string& path, const Bytes& data) {
    if (!makeParents(path) || !same(path, {})) return false;
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) return false;
    bool ok = data.empty() || std::fwrite(data.data(), 1, data.size(), file) == data.size();
    return std::fclose(file) == 0 && ok && same(path, {true, data});
}

bool foreignPatch() {
    DIR* dir = opendir((Root + Patches).c_str());
    if (!dir) return true;
    bool conflict = false;
    while (!conflict) {
        errno = 0;
        auto item = readdir(dir);
        if (!item) {conflict = errno != 0; break;}
        const char* name = item->d_name;
        if (name[0] == '.' || !strcasecmp(name, "bluetooth_patches") || !strcasecmp(name, "bluetooth_wake")) continue;
        struct stat info{};
        if (stat((Root + Patches + name + "/" + PatchName).c_str(), &info) == 0 ||
            (errno != ENOENT && errno != ENOTDIR)) conflict = true;
    }
    closedir(dir);
    return conflict;
}

Files payload(const Resources& data, const Address& peer, bool enable) {
    Files files{};
    files[Peer] = {true, {peer.begin(), peer.end()}};
    files[Module] = {true, data.module};
    Bytes ips = encode(data.pattern, peer);
    if (enable) {
        files[Patch] = {true, ips};
        files[Boot].exists = true;
    }
    ips.insert(ips.end(), peer.begin(), peer.end());
    auto fingerprint = digest(ips);
    files[Fingerprint] = {true, {fingerprint.begin(), fingerprint.end()}};
    return files;
}

bool readManaged(Files& files) {
    for (unsigned i = 0; i < Count; ++i)
        if (!readFile(Root + Names[i], files[i])) return false;
    return true;
}

bool knownModule(const Bytes& bytes) {
    static constexpr const char* versions[] = {
        ModuleHash,
        "732b2c75835332fbb716c665159d9c07a54c25d75afb29e73a9cd678f0c970f6",
        "d77fcd12d5ea4c3e9365c7ac5308f571b8436ec47198657cad14eb0d8a605243",
        "cc05b4b2e43741b184e60cf3e6476fe6ac601a6045cd5689659c73d8f61f3949",
        "e4051a491069bc2778463fb059628307b4ffb834ec93aeb1de369a73a05cf711",
        "0191649a7a29fcd1a6b1e74c184ab4d972ecd142f0c04693bf8d622ea56e970c",
        "65603fddedcbea3f55a6ef52ca9edb02c00fdf5a9bbc9dac5eade12c7c362a11",
        "6faa7c8792186979fae62c0154086ba6c3212a114df9468b125029254b762ee3",
        "eadea1f2563bba0e8131b9e35aefccf80c329495e3b610daf539005781a0d900",
        "5d0d9117aa7cfb35d735c17af2b78bc635d99ebcfb894e1abd96d12344b5d43c"
    };
    return std::any_of(std::begin(versions), std::end(versions), [&](auto str){return matches(bytes, str);});
}

bool owned(const Resources& resources, const Files& files, State& state) {
    if (files[Status].exists && files[Status].bytes.size() < 80) {
        std::string status(files[Status].bytes.begin(), files[Status].bytes.end());
        if (status.find_first_not_of("abcdefghijklmnopqrstuvwxyz- 0123456789\r\n") == std::string::npos)
            state.status = status.substr(0, status.find_first_of("\r\n"));
    }
    if (!files[Peer].exists) {
        for (unsigned i = 0; i <= Boot; ++i) if (files[i].exists) return false;
        state.mode = Mode::Empty;
        return true;
    }
    if (files[Peer].bytes.size() != state.peer.size() || !knownModule(files[Module].bytes)) return false;
    Address address{};
    std::copy(files[Peer].bytes.begin(), files[Peer].bytes.end(), address.begin());
    if (!valid(address)) return false;
    auto expected = payload(resources, address, files[Boot].exists);
    expected[Module] = files[Module];
    for (unsigned i = 0; i <= Boot; ++i)
        if (!(files[i] == expected[i])) return false;
    state.peer = address;
    state.mode = files[Boot].exists ? Mode::Enabled : Mode::Disabled;
    return true;
}

Problem prerequisites(const Runtime& runtime, const Resources& data) {
    if (runtime.build.empty()) return Problem::CheckFailed;
    if (runtime.build != std::string(BuildId) + std::string(24, '0')) return Problem::Unsupported;
    File mc, legacy, companion, flag;
    if (!runtime.mission || !readFile(Root + Mission + "exefs.nsp", mc, 8 * 1024 * 1024) ||
        mc.bytes.empty() || matches(mc.bytes, "dfed0414ec5483b7eeb05587e67ba76784f3ba7c7c07bb6245e518d94bd35671") ||
        !readFile(Root + Mission + "flags/boot2.flag", flag) || !flag.exists ||
        !readFile(Root + "config/MissionControl/ble_wake_peer.bin", legacy) || legacy.exists)
        return Problem::MissionControl;
    if (!readFile(Root + Patches + "bluetooth_patches/" + PatchName, companion) ||
        !compatiblePatch(companion.bytes, data.pattern)) return Problem::Companion;
    return foreignPatch() ? Problem::ConflictingPatch : Problem::None;
}

bool logOwned(unsigned slot, const File& file) {
    if (!file.exists || file.bytes.empty()) return true;
    const auto& bytes = file.bytes;
    if (bytes.size() > 16384) return false;
    const std::string text(bytes.begin(), bytes.end());
    if (slot == Status) return text.size() < 80 && text.find(" 0x") != std::string::npos;
    if (slot == Startup) return text.rfind("attempt=", 0) == 0 || text.rfind("btm result=", 0) == 0;
    return text.rfind("cycle=", 0) == 0;
}

std::string reserveBackup() {
    const auto base = Root + "SwitchWake-backups/";
    if (!makeParents(base)) return {};
    char name[64];
    const time_t stamp = std::time(nullptr);
    for (int i = 0; i < 100; ++i) {
        std::snprintf(name, sizeof(name), "native-%lld-%02d", (long long)stamp, i);
        if (mkdir((base + name).c_str(), 0777) == 0) return base + name + "/";
        if (errno != EEXIST) return {};
    }
    return {};
}

#ifdef WAKE_TEST
int fault = 0;
#endif
bool transfer(const std::string& from, const std::string& to, const File& expected) {
#ifdef WAKE_TEST
    if (fault > 0 && --fault == 0) return false;
#endif
    return same(from, expected) && same(to, {}) && std::rename(from.c_str(), to.c_str()) == 0;
}

Outcome transact(const Files& old, const Files& next) {
    Outcome result;
    if (old == next) return result;
    result.issue = Problem::Storage;
    result.backup = reserveBackup();
    if (result.backup.empty()) return result;
    const auto stage = result.backup + "staged/";
    std::string manifest;
    std::vector<unsigned> changes;
    // Always retire the boot flag first and place it last, even on a peer change.
    for (unsigned i : {Boot, Patch, Module, Fingerprint, Peer, Status, Startup, Sleep, History}) {
        if (old[i] == next[i] && !(i == Boot && old[i].exists)) continue;
        const auto& path = Names[i];
        changes.push_back(i);
        manifest += (old[i].exists ? "saved " : "new ") + path + "\n";
        if (!makeParents(Root + path) || !makeParents(result.backup + path)) return result;
        if (next[i].exists && !writeNew(stage + path, next[i].bytes)) return result;
    }
    if (!writeNew(result.backup + "manifest.txt", {manifest.begin(), manifest.end()})) return result;
    std::vector<unsigned> saved, applied;
    auto restore = [&]() {
        for (auto it = applied.rbegin(); it != applied.rend(); ++it) {
            auto i = *it;
            if (!transfer(Root + Names[i], stage + Names[i], next[i])) return false;
        }
        for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
            auto i = *it;
            if (!transfer(result.backup + Names[i], Root + Names[i], old[i])) return false;
        }
        for (auto i : changes) if (!same(Root + Names[i], old[i])) return false;
        return true;
    };
    auto abort = [&]() {
        if (!restore()) result.issue = Problem::Rollback;
        return result;
    };
    for (auto i : changes) {
        if (old[i].exists) {
            if (!transfer(Root + Names[i], result.backup + Names[i], old[i])) return abort();
            saved.push_back(i);
            if (!same(result.backup + Names[i], old[i])) return abort();
        } else if (!same(Root + Names[i], {})) return abort();
    }
    for (auto it = changes.rbegin(); it != changes.rend(); ++it) {
        auto i = *it;
        if (!next[i].exists) continue;
        if (!transfer(stage + Names[i], Root + Names[i], next[i])) return abort();
        applied.push_back(i);
    }
    for (unsigned i = 0; i < Count; ++i)
        if ((i <= Boot || !(old[i] == next[i])) && !same(Root + Names[i], next[i])) return abort();
    result.issue = Problem::None;
    result.changed = true;
    return result;
}
} // namespace

#ifdef WAKE_TEST
void failTransfer(int position) { fault = position; }
#endif

State inspect(const Resources& data, const Runtime& runtime) {
    State result;
    result.running = runtime.running;
    Files files{};
    if (!data.valid()) result.issue = Problem::Payload;
    else if (!readManaged(files)) result.issue = Problem::Storage;
    else if (!owned(data, files, result)) result.issue = Problem::ForeignFiles;
    else result.issue = prerequisites(runtime, data);
    return result;
}

Outcome apply(const Resources& data, const Runtime& runtime, const State& expected, Action action, Address target) {
    Files old{};
    auto error = [](Problem p){return Outcome{p, {}, false};};
    if (!data.valid()) return error(Problem::Payload);
    if (!readManaged(old)) return error(Problem::Storage);
    State current;
    if (!owned(data, old, current)) return error(Problem::ForeignFiles);
    if (current.mode != expected.mode || current.peer != expected.peer) return error(Problem::Changed);
    const bool active = action == Action::Install || action == Action::Enable;
    if (action != Action::Install && current.mode == Mode::Empty) return error(Problem::Changed);
    if (active) {
        Problem p = prerequisites(runtime, data);
        if (p != Problem::None) return error(p);
    }
    if (action != Action::Install) target = current.peer;
    if (!valid(target)) return error(Problem::InvalidAddress);
    Files next{};
    if (action != Action::Remove) next = payload(data, target, active);
    for (unsigned i = Status; i < Count; ++i) {
        if (action != Action::Remove || !logOwned(i, old[i])) next[i] = old[i];
    }
    return transact(old, next);
}
} // namespace wake
