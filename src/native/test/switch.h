#pragma once
// Host-side libnx subset for running the production scanner against scripted events.
#include <cassert>
#include <cstdint>
#include <cstring>
#include <deque>

using Result = uint32_t;
using u64 = uint64_t;
using u8 = uint8_t;
using s32 = int32_t;
#define R_SUCCEEDED(x) ((x) == 0)
#define R_FAILED(x) ((x) != 0)
#define R_VALUE(x) (x)
#define KERNELRESULT(x) 99

struct Event {};
struct LoaderModuleInfo {u8 build_id[32];};
struct BtdrvBleConnectionInfo {};
struct BtdrvBleAdvertisement {u8 size, type, data[29];};
struct BtdrvBleEventInfo {
    struct {
        uint32_t result;
        u8 status, device_type, ble_addr_type;
        struct {u8 address[6];} address;
        BtdrvBleAdvertisement ad_list[10];
        u8 count;
        int rssi;
    } scan_result;
};

enum BtdrvBleEventType { BtdrvBleEventType_ScanResult = 6 };
enum BtmState { BtmState_RadioOff=1, BtmState_RadioOffMinorSlept=3, BtmState_RadioOffSlept=5, BtmState_Initialized = 6, BtmState_Working = 7 };
enum { AppletFocusHandlingMode_NoSuspend, AppletFocusHandlingMode_SuspendHomeSleep,
       AppletFocusState_InFocus, AppletFocusState_Background };

struct Mock {
    bool on = true, linked = false, focused = true, filter = true, event = false, driver = false;
    bool noSuspend = false, mission = true, running = true;
    Result enableError = 0, scanError = 0, stopError = 0, getError = 0, queryError = 0;
    Result btmError = 0, sysError = 0, settingsError = 0, userError = 0;
    unsigned starts = 0, stops = 0, enables = 0;
    u64 ticks = 0;
    std::deque<BtdrvBleEventInfo> queue;
};
inline Mock mock;

inline Result pmdmntInitialize() {return mock.queryError;}
inline void pmdmntExit() {}
inline Result pmdmntGetProcessId(u64* pid,u64 title) {
    *pid = title;
    if (title == 0x4200000000005357ULL) return !mock.running;
    if (title == 0x010000000000bd00ULL) return !mock.mission;
    return title != 0x010000000000000bULL;
}
inline Result ldrDmntInitialize(){return 0;}
inline void ldrDmntExit(){}
inline Result ldrDmntGetProcessModuleInfo(u64 pid, LoaderModuleInfo* modules, unsigned count, s32* used) {
    assert(pid == 0x010000000000000bULL && count >= 2);
    *used = 2;
    modules[1].build_id[0] = 0x53;
    return 0;
}
inline Result btmInitialize(){return mock.btmError;}
inline void btmExit(){}
inline Result btmGetState(BtmState* state){*state = BtmState_Initialized; return 0;}
inline Result btmsysInitialize(){return mock.sysError;}
inline void btmsysExit(){}
inline Result btmsysGetRadioOnOff(bool* value){*value = mock.on; return 0;}
inline Result btmBleGetConnectionState(BtdrvBleConnectionInfo*, u8, u8* used){*used = mock.linked; return 0;}
inline Result appletSetFocusHandlingMode(int mode) {mock.noSuspend = mode == AppletFocusHandlingMode_NoSuspend; return 0;}
inline int appletGetFocusState(){return mock.focused ? AppletFocusState_InFocus : AppletFocusState_Background;}
inline Result btdrvInitialize(){mock.driver = true; return 0;}
inline void btdrvExit(){assert(!mock.event); mock.driver = false;}
inline Result btdrvInitializeBle(Event*) {mock.event = true; return 0;}
inline void eventClose(Event*) {mock.event = false;}
inline Result btdrvEnableBle() {++mock.enables; return mock.enableError;}
inline Result btdrvEnableBleScanFilter(bool value) {mock.filter = value; return 0;}
inline Result btdrvStartBleScan(){assert(!mock.filter && mock.event); ++mock.starts; return mock.scanError;}
inline Result btdrvStopBleScan(){++mock.stops; return mock.stopError;}
inline u64 armGetSystemTick(){return mock.ticks;}
inline u64 armTicksToNs(u64 ticks){return ticks;}
inline Result eventWait(Event*,u64) {assert(mock.event); return mock.queue.empty() ? 99 : 0;}
inline Result btdrvGetBleManagedEventInfo(void* data, size_t length, BtdrvBleEventType* type) {
    if (mock.getError) return mock.getError;
    *type = BtdrvBleEventType_ScanResult;
    std::memcpy(data, &mock.queue.front(), length);
    mock.queue.pop_front();
    return 0;
}

inline Result setsysInitialize() {return mock.settingsError;}
inline void setsysExit() {}
inline Result setsysGetBluetoothEnableFlag(bool* out) {*out = mock.on; return 0;}
inline Result btmuInitialize() {return mock.userError;}
inline void btmuExit() {}
inline Result btmuBleGetConnectionState(BtdrvBleConnectionInfo*, u8, u8* used) {*used = mock.linked; return 0;}
