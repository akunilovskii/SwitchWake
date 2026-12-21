#include "model.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#ifdef __SWITCH__
#include <switch.h>
#else
extern "C" unsigned char* SHA256(const unsigned char*, size_t, unsigned char*);
#endif

namespace wake {
std::string hex(const uint8_t* data, size_t size, bool colon) {
    constexpr char digit[] = "0123456789ABCDEF";
    std::string text;
    for (size_t i = 0; i < size; ++i) {
        if (colon && i) text += ':';
        text += digit[data[i] >> 4];
        text += digit[data[i] & 15];
    }
    return text;
}

std::string display(const Address& address) {
    return hex(address.data(), address.size(), true);
}

bool valid(const Address& address) {
    return std::any_of(address.begin(), address.end(), [](auto b){return b != 0;}) &&
           std::any_of(address.begin(), address.end(), [](auto b){return b != 255;});
}

bool parseAddress(const std::string& text, Address& address) {
    if (text.size() != 12 && text.size() != 17) return false;
    Address parsed{};
    size_t pos = 0;
    for (unsigned i = 0; i < 6; ++i) {
        if (i && text.size() == 17) {
            if ((text[2] != ':' && text[2] != '-') || text[pos++] != text[2]) return false;
        }
        for (int n = 0; n < 2; ++n) {
            unsigned char c = text[pos++];
            if (!std::isxdigit(c)) return false;
            parsed[i] = parsed[i] * 16 + (c <= '9' ? c - '0' : std::toupper(c) - 'A' + 10);
        }
    }
    if (!valid(parsed)) return false;
    address = parsed;
    return true;
}

Digest digest(const Bytes& data) {
    Digest hash{};
#ifdef __SWITCH__
    sha256CalculateHash(hash.data(), data.data(), data.size());
#else
    SHA256(data.data(), data.size(), hash.data());
#endif
    return hash;
}

bool matches(const Bytes& data, const std::string& expected) {
    const auto hash = digest(data);
    auto actual = hex(hash.data(), hash.size());
    std::transform(actual.begin(), actual.end(), actual.begin(), [](char c){return std::tolower(c);});
    return actual == expected;
}

bool Resources::valid() const {
    return matches(module, ModuleHash) && matches(pattern, TemplateHash);
}

Bytes encode(const Bytes& pattern, const Address& peer) {
    if (!valid(peer) || !matches(pattern, TemplateHash)) return {};
    Bytes result = pattern;
    // These unaligned file offsets include the IPS32 headers. Keep opcode and register bits.
    auto immediate = [&](unsigned offset, uint32_t value) {
        uint32_t instruction;
        std::memcpy(&instruction, result.data() + offset, sizeof(instruction));
        instruction = (instruction & ~(0xffffu << 5)) | (value << 5);
        std::memcpy(result.data() + offset, &instruction, sizeof(instruction));
    };
    constexpr unsigned groups[][3] = {{425,429,443}, {1913,1917,1931}, {2453,2457,2493}, {2705,2709,2723}};
    for (const auto& group : groups)
        for (unsigned i = 0; i < 3; ++i)
            immediate(group[i], peer[2*i] | (peer[2*i+1] << 8));
    immediate(1509, peer[0] | (peer[1] << 8));
    immediate(1523, peer[2]);
    // The radio uses HCI byte order and a Thumb MOVW for the upper two bytes.
    const unsigned high = (peer[0] << 8) | peer[1];
    const uint16_t halves[] = {
        uint16_t(0xf240 | (high >> 12) | ((high & 0x800) >> 1)),
        uint16_t(0x0300 | ((high & 0x700) << 4) | (high & 0xff))
    };
    std::memcpy(&result[2885], halves, sizeof(halves));
    std::reverse_copy(peer.begin() + 2, peer.end(), result.begin() + 2953);
    return result;
}

struct Range { uint64_t start, end; };

static bool ranges(const Bytes& ips, std::vector<Range>& out) {
    if (ips.size() < 16 || std::memcmp(ips.data(), "IPS32", 5) ||
        std::memcmp(ips.data() + ips.size() - 4, "EEOF", 4)) return false;
    const size_t end = ips.size() - 4;
    for (size_t i = 5; i < end;) {
        if (end - i < 6) return false;
        uint64_t start = 0;
        for (int n = 0; n < 4; ++n) start = start * 256 + ips[i++];
        unsigned count = ips[i] * 256 + ips[i+1];
        i += 2;
        if (!count) {
            if (end - i < 3) return false;
            count = ips[i] * 256 + ips[i+1];
            i += 3;
        } else {
            if (end - i < count) return false;
            i += count;
        }
        if (!count || start < 0x100 || start + count > 0x100000000ULL) return false;
        out.push_back({start, start + count});
    }
    return !out.empty();
}

bool compatiblePatch(const Bytes& companion, const Bytes& pattern) {
    std::vector<Range> stock, installed;
    if (!ranges(companion, stock) || !ranges(pattern, installed)) return false;
    for (auto a : stock)
        for (auto b : installed)
            if (a.start < b.end && b.start < a.end) return false;
    return true;
}

void Report::field(uint8_t type, const uint8_t* data, size_t length) {
    length = std::min<size_t>(length, 29);
    if (type == 0x09 || (type == 0x08 && name.empty())) {
        // Never render device-supplied control sequences or invalid UTF-8.
        name.clear();
        for (size_t i = 0; i < length && data[i]; ++i)
            if (data[i] >= 32 && data[i] <= 126) name += char(data[i]);
    }
    if (type == 0x19 && length == 2 && data[1] == 3 && (data[0] == 0xc4 || data[0] == 0xc3))
        gamepad = true;
    if (type == 0x02 || type == 0x03)
        for (size_t i = 0; i+1 < length; i += 2)
            if (data[i] == 0x12 && data[i+1] == 0x18) gamepad = true;
}

void Nearby::observe(const Report& report, unsigned addressType) {
    if (!valid(report.address)) return;
    auto name = report.name;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c){return std::tolower(c);});
    const bool looksLikePad = report.gamepad || name.find("8bitdo") != std::string::npos ||
        name.find("xbox") != std::string::npos || name.find("gamepad") != std::string::npos ||
        name.find("controller") != std::string::npos;
    if (addressType != 0) {
        if (looksLikePad) randomController = true;
        return;
    }
    auto it = std::find_if(devices.begin(), devices.end(), [&](const auto& d){return d.address == report.address;});
    if (it == devices.end()) {
        if (devices.size() >= 48) {
            if (!looksLikePad || devices.back().gamepad) return;
            devices.pop_back();
        }
        devices.push_back(report);
        it = devices.end() - 1;
    }
    it->gamepad |= looksLikePad;
    it->rssi = report.rssi;
    if (!report.name.empty()) it->name = report.name;
    // Keep stable order within a group. An updated RSSI must never move the selected row.
    std::stable_partition(devices.begin(), devices.end(), [](const Report& d){return d.gamepad;});
}
} // namespace wake
