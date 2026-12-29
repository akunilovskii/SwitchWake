#include "model.hpp"
#include <cassert>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

using namespace wake;
namespace wake {void failTransfer(int position);}

static const std::string patches = "atmosphere/exefs_patches/";
static const std::string patch = patches + "bluetooth_wake/" + BuildId + ".ips";
static const std::string stock = patches + "bluetooth_patches/" + BuildId + ".ips";
static const std::string mc = "atmosphere/contents/010000000000bd00/";
static const std::string title = "atmosphere/contents/4200000000005357/";
static const std::string cfg = "config/SwitchWake/";
static const Address one{0xa8,0x19,0x32,0x44,0x56,0x78};
static const Address two{0x12,0x34,0x56,0x78,0x9a,0xbc};

static Bytes read(const std::string& path) {
    std::ifstream stream(path, std::ios::binary);
    assert(stream);
    return {std::istreambuf_iterator<char>(stream), {}};
}

static void put(const std::string& path, const Bytes& bytes) {
    for (size_t i = 0; i < path.size(); ++i)
        if (path[i] == '/') mkdir(path.substr(0,i).c_str(), 0777);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    assert(out.good());
}

static void testCodec(const Resources& data) {
    assert(data.valid());
    Address addr{};
    assert(parseAddress("A8:19:32:44:56:78", addr) && addr == one);
    assert(parseAddress("12-34-56-78-9a-bc", addr) && addr == two);
    for (const char* text : {"1234","000000000000","ffffffffffff","123456789abg","AA:BB-CC:DD:EE:FF"})
        assert(!parseAddress(text,addr) && addr == two);
    assert(display(two) == "12:34:56:78:9A:BC");
    // Cross-check unaligned instructions, leading zeroes and high bytes against WakePatch.Encode.
    for (auto pair : {
        std::pair{"000100FE0080","d0aaf846bdea2ac8db1a4bd651504f91aa067cc3f4c02a0078839115e556c707"},
        std::pair{"FEFDFCFBFAF9","abc681c58b1cdf5bb395d88d24225ffe12f1916a54e4accf31d6fe681a607a83"},
        std::pair{"A81932445678","5ec5fe720d4c50488680f860e31a30a985648aba1641e15b53a7b3959d2397cc"},
        std::pair{"123456789ABC","eb296832a2082d29cf638a4ab41672e1794355df8b4c27b212de02a1fb54bbc5"},
        std::pair{"808000000001","f157ea71d5c7a21d794495c733dec078a1a242bc591337756032a02143f3613c"}}) {
        assert(parseAddress(pair.first, addr));
        assert(matches(encode(data.pattern,addr),pair.second));
    }
    assert(encode({},one).empty() && encode(data.pattern,{}).empty());
    auto other = Bytes{'I','P','S','3','2', 0,0,1,0, 0,0, 0,1,8, 'E','E','O','F'};
    assert(compatiblePatch(other,data.pattern));
    other[12] = 0;
    assert(!compatiblePatch(other,data.pattern));
    assert(!compatiblePatch(data.pattern,data.pattern));
    puts("Native IPS agrees with 5 Windows vectors. Invalid addresses and patch collisions rejected.");
}

static void testDiscovery() {
    Nearby scan;
    Report a{one,-80,false,{}};
    Report b{two,-44,false,{}};
    const uint8_t name[] = "8BitDo Ultimate 2";
    b.field(9, name, sizeof(name));
    scan.observe(b, 1);
    assert(scan.randomController && scan.devices.empty());
    for (unsigned type : {2,3,255}) scan.observe(b,type);
    assert(scan.devices.empty());
    scan.observe({},0);
    scan.observe(a,0);
    scan.observe(b,0);
    assert(scan.devices.size() == 2 && scan.devices.front().address == two);
    b.rssi = -56;
    b.name.clear();
    scan.observe(b,0);
    assert(scan.devices.front().rssi == -56 && scan.devices.front().name == "8BitDo Ultimate 2");
    const uint8_t appearance[]{0xc4,3};
    a.field(0x19,appearance,2);
    assert(a.gamepad);
    for (int i = 1; i <= 100; ++i) {
        Report other{{uint8_t(i),1,2,3,4,5},-45,false,{}};
        scan.observe(other,0);
    }
    assert(scan.devices.size() == 48);
    puts("Discovery deduplicates public devices, limits results and ignores random addresses.");
}

int main() {
    const Resources data{read("module.nsp"),read("wake.template")};
    testCodec(data);
    testDiscovery();
    Runtime rt{true,false,std::string(BuildId) + std::string(24,'0'),0};
    auto state = [&]{return inspect(data,rt);};
    auto doAction = [&](Action act, Address target = {}){return apply(data,rt,state(),act,target);};
    auto before = state();
    assert(before.issue == Problem::MissionControl);
    put(mc + "exefs.nsp",{3,1});
    put(mc + "flags/boot2.flag",{});
    assert(state().issue == Problem::Companion);
    put(stock,{'I','P','S','3','2',0,0,1,0,0,1,8,'E','E','O','F'});
    assert(state().issue == Problem::None && state().mode == Mode::Empty);
    auto good = rt;
    rt.build[0] = '0';
    assert(doAction(Action::Install,one).issue == Problem::Unsupported);
    rt = good;
    assert(doAction(Action::Install,{}).issue == Problem::InvalidAddress);
    for (int i = 1; i <= 5; ++i) {
        failTransfer(i);
        assert(doAction(Action::Install,one).issue == Problem::Storage);
        assert(state().mode == Mode::Empty);
    }
    auto installed = doAction(Action::Install,one);
    assert(installed.changed && !installed.backup.empty());
    assert(state().mode == Mode::Enabled && state().peer == one);
    assert(read(patch) == encode(data.pattern,one));
    assert(read(title + "exefs.nsp") == data.module);
    assert(!doAction(Action::Install,one).changed);
    assert(apply(data,rt,before,Action::Install,two).issue == Problem::Changed);
    for (int i = 1; i <= 8; ++i) {
        failTransfer(i);
        assert(doAction(Action::Install,two).issue == Problem::Storage);
        assert(state().mode == Mode::Enabled && state().peer == one);
    }
    auto switched = doAction(Action::Install,two);
    assert(switched.changed && read(switched.backup + patch) == encode(data.pattern,one));
    assert(state().peer == two);
    put(patch,{1,2});
    assert(doAction(Action::Remove).issue == Problem::ForeignFiles && read(patch).size() == 2);
    put(patch,encode(data.pattern,two));
    put(patches+"other/"+BuildId+".ips",{4});
    assert(doAction(Action::Install,one).issue == Problem::ConflictingPatch);
    assert(std::rename((patches+"other/"+BuildId+".ips").c_str(),"elsewhere") == 0);
    rt.build.clear();
    assert(doAction(Action::Disable).changed && state().mode == Mode::Disabled);
    assert(access(patch.c_str(), F_OK) && access((title+"flags/boot2.flag").c_str(),F_OK));
    assert(doAction(Action::Enable).issue == Problem::CheckFailed);
    rt = good;
    assert(doAction(Action::Enable).changed && state().peer == two);
    put(cfg+"sleep.log",{'c','y','c','l','e','=','1'});
    put(cfg+"sleep-history.log",{'c','y','c','l','e','=','9','\n'});
    put(cfg+"mine.txt",{1,2,3});
    put(cfg+"status.txt",{'o','k',' ','0','x','0','\n'});
    put(cfg+"startup.log",{'m','i','n','e'});
    for (int i = 1; i <= 8; ++i) {
        failTransfer(i);
        assert(doAction(Action::Remove).issue == Problem::Storage);
        assert(state().mode == Mode::Enabled && state().peer == two);
    }
    auto removal = doAction(Action::Remove);
    assert(removal.changed && state().mode == Mode::Empty);
    assert(read(removal.backup+cfg+"sleep.log").size() == 7);
    assert(read(removal.backup+cfg+"sleep-history.log").size() == 8);
    assert(read(cfg+"startup.log").size() == 4 && read(cfg+"mine.txt").size() == 3);
    assert(read(mc+"exefs.nsp") == Bytes({3,1}) && read(stock).size() == 16);
    puts("SD install, switch, enable, disable, uninstall, backup and rollback tests passed.");
}
