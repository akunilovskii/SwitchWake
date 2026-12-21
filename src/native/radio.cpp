#include "radio.hpp"
#include <algorithm>
#include <cstring>

namespace wake {
Runtime queryRuntime() {
    Runtime out;
    Result rc = pmdmntInitialize();
    if (R_FAILED(rc)) {out.error = rc; return out;}
    u64 pid = 0;
    out.running = R_SUCCEEDED(pmdmntGetProcessId(&pid, 0x4200000000005357ULL));
    out.mission = R_SUCCEEDED(pmdmntGetProcessId(&pid, 0x010000000000bd00ULL));
    rc = pmdmntGetProcessId(&pid, 0x010000000000000bULL);
    pmdmntExit();
    if (R_SUCCEEDED(rc)) rc = ldrDmntInitialize();
    if (R_FAILED(rc)) {out.error = rc; return out;}
    LoaderModuleInfo modules[4]{};
    s32 count = 0;
    rc = ldrDmntGetProcessModuleInfo(pid, modules, 4, &count);
    ldrDmntExit();
    if (R_SUCCEEDED(rc) && count >= 1 && count <= 4)
        out.build = hex(modules[count > 1 ? 1 : 0].build_id, 32);
    out.error = rc;
    return out;
}

static Result radioSwitch(bool& on) {
    Result rc = btmsysInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = btmsysGetRadioOnOff(&on);
        btmsysExit();
        if (R_SUCCEEDED(rc)) return rc;
    }
    // A running sysmodule may hold the last btm:sys session. Read the user's
    // Bluetooth setting as a fallback. Never change airplane mode or power.
    rc = setsysInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = setsysGetBluetoothEnableFlag(&on);
        setsysExit();
    }
    return rc;
}

static Problem radioAvailable(Result& rc) {
    BtmState state{};
    BtdrvBleConnectionInfo links[4]{};
    u8 count = 0;
    bool knownState = false;
    bool checkedLinks = false;
    rc = btmInitialize();
    if (R_SUCCEEDED(rc)) {
        knownState = R_SUCCEEDED(btmGetState(&state));
        checkedLinks = R_SUCCEEDED(btmBleGetConnectionState(links, 4, &count));
        btmExit();
    }
    if (knownState && (state == BtmState_RadioOff || state == BtmState_RadioOffMinorSlept ||
                       state == BtmState_RadioOffSlept)) return Problem::Bluetooth;
    if (!knownState || state != BtmState_Working) {
        bool on = false;
        rc = radioSwitch(on);
        if (R_FAILED(rc)) return Problem::RadioQuery;
        if (!on) return Problem::Bluetooth;
    }
    if (!checkedLinks) {
        // btm:u is the applet-facing interface and uses the caller's resource ID.
        rc = btmuInitialize();
        if (R_SUCCEEDED(rc)) {
            rc = btmuBleGetConnectionState(links, 4, &count);
            btmuExit();
        }
        if (R_FAILED(rc)) return Problem::LinkQuery;
    }
    return count ? Problem::Busy : Problem::None;
}

Problem Scanner::stop() {
    Result stopResult = 0, filterResult = 0;
    if (scanning) stopResult = btdrvStopBleScan();
    // The system owns its filter list. Never clear it, register a GATT client or redirect events.
    if (unfiltered) filterResult = btdrvEnableBleScanFilter(true);
    if (attached) eventClose(&event);
    if (driver) btdrvExit();
    if (foreground) appletSetFocusHandlingMode(AppletFocusHandlingMode_SuspendHomeSleep);
    driver = attached = scanning = unfiltered = foreground = false;
    remaining = 0;
    if (R_FAILED(stopResult) || R_FAILED(filterResult)) {
        detail = R_FAILED(stopResult) ? stopResult : filterResult;
        return Problem::ScanStop;
    }
    return Problem::None;
}

Problem Scanner::fail(Problem problem, Result code) {
    detail = code;
    Problem cleanup = stop();
    return cleanup == Problem::None ? problem : cleanup;
}

Problem Scanner::start(bool moduleRunning) {
    detail = 0;
    Result rc = 0;
    Problem available = radioAvailable(rc);
    if (available != Problem::None) return fail(available, rc);
    rc = appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);
    if (R_FAILED(rc)) return fail(Problem::Scan, rc);
    foreground = true;
    rc = btdrvInitialize();
    if (R_FAILED(rc)) return fail(Problem::Scan, rc);
    driver = true;
    rc = btdrvInitializeBle(&event);
    if (R_FAILED(rc)) return fail(Problem::Scan, rc);
    attached = true;
    // Avoid re-registering clients while the boot module is alive.
    if (!moduleRunning) {
        rc = btdrvEnableBle();
        if (R_FAILED(rc)) return fail(Problem::Scan, rc);
    }
    rc = btdrvEnableBleScanFilter(false);
    if (R_FAILED(rc)) return fail(Problem::Scan, rc);
    unfiltered = true;
    rc = btdrvStartBleScan();
    if (R_FAILED(rc)) return fail(Problem::Scan, rc);
    scanning = true;
    remaining = Duration;
    started = armGetSystemTick();
    return Problem::None;
}

Problem Scanner::poll(Nearby& results) {
    if (!scanning) return Problem::None;
    const auto elapsed = armTicksToNs(armGetSystemTick() - started) / 1000000000ULL;
    if (elapsed >= Duration || appletGetFocusState() != AppletFocusState_InFocus) return stop();
    remaining = Duration - elapsed;
    // Bound each pass so input and exit requests cannot starve in a crowded room.
    for (int i = 0; i < 32; ++i) {
        Result rc = eventWait(&event, i == 0 ? 5000000 : 0);
        if (R_VALUE(rc) == KERNELRESULT(TimedOut)) break;
        if (R_FAILED(rc)) return fail(Problem::Scan, rc);
        BtdrvBleEventInfo info{};
        BtdrvBleEventType type{};
        rc = btdrvGetBleManagedEventInfo(&info, sizeof(info), &type);
        if (R_FAILED(rc)) return fail(Problem::Scan, rc);
        if (type != BtdrvBleEventType_ScanResult) continue;
        const auto& scan = info.scan_result;
        if (scan.result) return fail(Problem::Scan, scan.result);
        if (scan.status == 1) {
            scanning = false;
            return stop();
        }
        if (scan.status != 2 || scan.count > 10) continue;
        Report report;
        std::memcpy(report.address.data(), scan.address.address, report.address.size());
        report.rssi = scan.rssi;
        for (size_t n = 0; n < scan.count; ++n) {
            const auto& field = scan.ad_list[n];
            if (field.size <= sizeof(field.data)) report.field(field.type, field.data, field.size);
        }
        results.observe(report, scan.ble_addr_type);
    }
    return Problem::None;
}
} // namespace wake
