#include "../radio.hpp"
#include "../ui.hpp"
#include <cstdio>

using namespace wake;
static void restored() {
    assert(!mock.driver && !mock.event && mock.filter && !mock.noSuspend);
    mock = {};
}
int main() {
    Scanner scanner;
    Nearby devices;
    auto active = queryRuntime();
    assert(active.running && active.mission && active.build.substr(0,2) == "53" && active.build.size() == 64);
    mock.queryError = 42;
    assert(queryRuntime().error == 42 && queryRuntime().build.empty());
    restored();

    mock.btmError = 0x615;
    mock.sysError = 0x615;
    assert(scanner.start(true) == Problem::None && mock.enables == 0);
    assert(scanner.stop() == Problem::None);
    restored();
    mock.btmError = mock.userError = 0x615;
    assert(scanner.start(true) == Problem::LinkQuery && scanner.detail == 0x615 && !mock.starts);
    restored();
    mock.sysError = mock.settingsError = 0x615;
    assert(scanner.start(true) == Problem::RadioQuery && scanner.detail == 0x615 && !mock.starts);
    restored();
    mock.on = false;
    assert(scanner.start(false) == Problem::Bluetooth && !mock.starts);
    restored();
    mock.linked = true;
    assert(scanner.start(true) == Problem::Busy && !mock.starts);
    restored();
    mock.enableError = 17;
    assert(scanner.start(false) == Problem::Scan && scanner.detail == 17 && !mock.starts);
    restored();
    mock.scanError = 23;
    assert(scanner.start(false) == Problem::Scan && scanner.detail == 23 && !mock.stops);
    restored();

    assert(scanner.start(true) == Problem::None && mock.enables == 0);
    BtdrvBleEventInfo report{};
    report.scan_result.status = 2;
    report.scan_result.address.address[5] = 42;
    report.scan_result.count = 1;
    report.scan_result.ad_list[0] = {6,9,{'8','B','i','t','D','o'}};
    report.scan_result.rssi = -48;
    report.scan_result.ble_addr_type = 1;
    mock.queue.push_back(report);
    report.scan_result.ble_addr_type = 0;
    mock.queue.push_back(report);
    report.scan_result.count = 11;
    mock.queue.push_back(report);
    assert(scanner.poll(devices) == Problem::None && scanner.remaining);
    assert(devices.randomController && devices.devices.size() == 1 && devices.devices.front().name == "8BitDo");
    assert(display(devices.devices[0].address) == "00:00:00:00:00:2A");
    mock.ticks = 16000000000ULL;
    assert(scanner.poll(devices) == Problem::None && !scanner.remaining && mock.stops == 1);
    restored();

    assert(scanner.start(false) == Problem::None && mock.enables == 1);
    mock.focused = false;
    assert(scanner.poll(devices) == Problem::None && mock.stops == 1);
    restored();
    assert(scanner.start(true) == Problem::None);
    mock.getError = 23;
    mock.queue.push_back(report);
    assert(scanner.poll(devices) == Problem::Scan && scanner.detail == 23 && mock.stops == 1);
    restored();
    assert(scanner.start(true) == Problem::None);
    report.scan_result.status = 1;
    mock.queue.push_back(report);
    assert(scanner.poll(devices) == Problem::None && !scanner.remaining && mock.stops == 0);
    restored();
    assert(scanner.start(true) == Problem::None);
    mock.stopError = 5;
    assert(scanner.stop() == Problem::ScanStop && scanner.detail == 5);
    restored();

    View view;
    view.state.mode = Mode::Empty;
    assert(view.rows()[0].action == Choice::Begin);
    view.state.issue = Problem::Unsupported;
    assert(view.rows()[0].action == Choice::Refresh);
    view.state.mode = Mode::Enabled;
    assert(view.rows()[1].action == Choice::Disable);
    view.go(Page::Confirm);
    view.action = Action::Remove;
    assert(view.rows()[0].action == Choice::Back && view.rows()[1].destructive);
    view.go(Page::Restart);
    assert(view.rows()[0].action == Choice::Back);
    puts("Scanner error, event, timeout, focus loss, filter restoration and UI safety checks passed.");
}
