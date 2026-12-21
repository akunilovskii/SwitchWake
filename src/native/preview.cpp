// Exercise the same UI renderer on a host font without requiring Switch hardware.
#include "ui.hpp"
#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>

using namespace wake;
int main(int argc,char** argv) {
    assert(argc == 2);
    std::ifstream font("/font.ttf",std::ios::binary);
    const Bytes bytes{std::istreambuf_iterator<char>(font),{}};
    auto* canvas=makeCanvas(bytes.data(),bytes.size());
    assert(canvas);
    std::vector<uint32_t> pixels(Width*Height);
    int index=0;
    auto frame=[&](View& view) {
        auto hits=render(*canvas,pixels.data(),Width,view);
        assert(!hits.empty());
        for (const auto& hit : hits) {
            assert(hit.x >= 0 && hit.x+hit.w <= Width && hit.y>=0 && hit.y+hit.h <= Height);
            if (hit.index>=0) assert(hit.y + hit.h < 631);
        }
        const auto rows=view.rows();
        assert(std::any_of(hits.begin(),hits.end(),[&](const auto& hit){
            return hit.index == view.selected && hit.action == rows.at(view.selected).action;
        }));
        if (std::string(argv[1])=="all" || index==std::atoi(argv[1])) {
            std::ofstream file("/screens/" + std::to_string(index)+".rgba",std::ios::binary);
            file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size()*4);
            assert(file.good());
        }
        ++index;
    };
    for (bool ru : {true,false}) {
        View v;
        v.ru=ru;
        v.state.mode=Mode::Empty;
        frame(v);
        v.go(Page::Scan);
        v.remaining=10;
        frame(v);
        v.picked={{0xa8,0x19,0x32,0x44,0x56,0x78},-41,true,"8BitDo Ultimate 2 Wireless"};
        v.nearby.devices.push_back(v.picked);
        v.nearby.devices.push_back({{0x10,0x20,0x30,0x40,0x50,0x60},-74,true,"Xbox Wireless Controller"});
        v.go(Page::List);
        frame(v);
        v.go(Page::Review);
        frame(v);
        v.go(Page::Done);
        v.changed=true;
        v.backup="sdmc:/SwitchWake-backups/native-1797800000-00/";
        frame(v);
        v.go(Page::Home);
        v.state.mode=Mode::Enabled;
        v.state.running=true;
        v.state.status="ready 0x0";
        v.state.peer=v.picked.address;
        frame(v);
        v.action=Action::Remove;
        v.go(Page::Confirm);
        frame(v);
        v.state.mode=Mode::Empty;
        v.state.issue=Problem::Unsupported;
        v.go(Page::Home);
        frame(v);
        v.nearby.devices.clear();
        v.nearby.randomController=true;
        v.go(Page::List);
        frame(v);
        v.go(Page::Prepare);
        frame(v);
        v.fail(Problem::Rollback);
        frame(v);
        v.go(Page::Restart);
        frame(v);
        v.go(Page::List);
        for (int i=0;i<48;++i) v.nearby.devices.push_back(v.picked);
        v.move(-1);
        frame(v);
    }
    closeCanvas(canvas);
    std::cerr << index << " UI previews verified\n";
}
