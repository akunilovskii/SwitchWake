#include <switch.h>
#include <stdio.h>
#include <string.h>

u32 __nx_applet_type = AppletType_None;
u32 __nx_fs_num_sessions = 1;
static char heap[0x60000] __attribute__((aligned(0x1000)));
void __libnx_initheap(void) {
    extern char *fake_heap_start, *fake_heap_end;
    fake_heap_start = heap;
    fake_heap_end = heap + sizeof(heap);
}

void __appInit(void) {
    SetSysFirmwareVersion version;
    if (R_FAILED(smInitialize()) || R_FAILED(setsysInitialize()) ||
        R_FAILED(setsysGetFirmwareVersion(&version))) svcExitProcess();
    hosversionSet(MAKEHOSVERSION(version.major, version.minor, version.micro));
    setsysExit();
    if (R_FAILED(fsInitialize()) || R_FAILED(fsdevMountSdmc())) svcExitProcess();
}

void __appExit(void) {
    fsdevUnmountAll();
    fsExit();
    smExit();
}

#define CONFIG "sdmc:/config/SwitchWake/"
#define PATCH "sdmc:/atmosphere/exefs_patches/bluetooth_wake/532B667232B3992A0A3D007AA85E4944C4138D15.ips"
#define SECOND 1000000000ULL

static BtdrvAddress peer;
static Event ble;
static PscPmModule power;
static u8 client;
static u32 link = UINT32_MAX;
static bool pending;
static u64 cleanup;

static void report(const char *stage, Result rc) {
    FILE *file = fopen(CONFIG "status.txt", "w");
    if (!file) return;
    fprintf(file, "%s 0x%x\n", stage, (unsigned)rc);
    fclose(file);
}

static bool configured(void) {
    FILE *file = fopen(CONFIG "peer.bin", "rb");
    if (!file) return false;
    bool ok = fread(&peer, 1, 6, file) == 6 && fgetc(file) == EOF;
    fclose(file);
    if (!ok || !memcmp(&peer, "\0\0\0\0\0\0", 6) || !memcmp(&peer, "\xff\xff\xff\xff\xff\xff", 6)) return false;
    file = fopen(PATCH, "rb");
    if (!file) return false;
    u8 digest[32], expected[32], data[4096 + 6];
    size_t size = fread(data, 1, 4096, file);
    fclose(file);
    if (!size || size == 4096) return false;
    memcpy(data + size, &peer, 6);
    sha256CalculateHash(digest, data, size + 6);
    file = fopen(CONFIG "patch.sha256", "rb");
    if (!file) return false;
    ok = fread(expected, 1, sizeof(expected), file) == sizeof(expected);
    fclose(file);
    return ok && !memcmp(digest, expected, sizeof(expected));
}

static bool compatible(void) {
    static const u8 build[32] = {
        0x53,0x2b,0x66,0x72,0x32,0xb3,0x99,0x2a,0x0a,0x3d,
        0x00,0x7a,0xa8,0x5e,0x49,0x44,0xc4,0x13,0x8d,0x15
    };
    u64 pid;
    if (R_FAILED(pmdmntInitialize())) return false;
    Result rc = pmdmntGetProcessId(&pid, 0x010000000000bd00ULL);
    if (R_SUCCEEDED(rc)) rc = pmdmntGetProcessId(&pid, 0x010000000000000bULL);
    pmdmntExit();
    if (R_FAILED(rc) || R_FAILED(ldrDmntInitialize())) return false;
    LoaderModuleInfo modules[4];
    s32 count = 0;
    rc = ldrDmntGetProcessModuleInfo(pid, modules, 4, &count);
    ldrDmntExit();
    return R_SUCCEEDED(rc) && count > 0 && count <= 4 &&
        !memcmp(modules[count > 1 ? 1 : 0].build_id, build, sizeof(build));
}

static u64 now(void) { return armTicksToNs(armGetSystemTick()); }

static void report_probe(const char *stage, Result rc, unsigned detail, unsigned attempt) {
    report(stage, rc);
    FILE *file = fopen(CONFIG "startup.log", attempt == 1 ? "w" : "a");
    if (!file) return;
    fprintf(file, "attempt=%u stage=%s result=0x%x detail=%u\n", attempt, stage, (unsigned)rc, detail);
    fclose(file);
}

#include "radio_start.h"

// MissionControl forwards a second BLE event after the system has handled it.
// Never redirect the system queue or use an ID saved from a previous boot.
static bool register_client(void) {
    const BtdrvGattAttributeUuid uuid = {16, {0x53,0x57,0x41,0x4b,0x45,0x2d,0x42,0x4c,
                                             0x85,0x08,0x71,0x5b,0x61,0xab,0x78,0x13}};
    // Do not repeat a submitted registration if its acknowledgement was lost.
    Result rc = btdrvRegisterGattClient(&uuid);
    if (R_FAILED(rc)) { report("registration-error", rc); return false; }
    u64 end = now() + 5 * SECOND;
    for (;;) {
        u64 time = now();
        if (time >= end) { report("registration-timeout", KERNELRESULT(TimedOut)); return false; }
        rc = eventWait(&ble, end - time);
        if (R_FAILED(rc)) {
            report(R_VALUE(rc) == KERNELRESULT(TimedOut) ? "registration-timeout" : "registration-wait", rc);
            return false;
        }
        BtdrvBleEventInfo info;
        BtdrvBleEventType type;
        rc = btdrvGetBleManagedEventInfo(&info, sizeof(info), &type);
        if (R_FAILED(rc)) { report("registration-read", rc); return false; }
        if (type != BtdrvBleEventType_ClientRegistration) continue;
        if (info.client_registration.result) {
            report("registration-rejected", info.client_registration.result);
            return false;
        }
        if (info.client_registration.status != 1) continue;
        client = info.client_registration.client_if;
        if (client && client != 0xff) return true;
        break;
    }
    report("registration-unconfirmed", 0);
    return false;
}

#include "wake_loop.h"

int main(void) {
    // Let BTM attach to the primary event before requesting the forwarded event.
    svcSleepThread(30 * SECOND);
    if (!configured()) { report("invalid-config", 0); return 0; }
    if (!compatible()) { report("unsupported-or-missing-service", 0); return 0; }
    if (!start_radio()) return 0;
    if (!register_client()) return 0;
    const u32 deps[] = {PscPmModuleId_Fs, PscPmModuleId_Bluetooth, PscPmModuleId_Btm};
    Result rc = pscmInitialize();
    if (R_FAILED(rc)) { report("power-init", rc); return 0; }
    rc = pscmGetPmModule(&power, (PscPmModuleId)0x5357, deps, 3, true);
    if (R_SUCCEEDED(rc)) {
        report("ready", 0);
        run();
        pscPmModuleFinalize(&power);
        pscPmModuleClose(&power);
    } else report("power-error", rc);
    return 0;
}
