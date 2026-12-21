// Scripted IPC responses exercise the actual sleep loop without a console.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t Result, u32;
typedef uint64_t u64;
typedef enum { PscPmState_Awake, PscPmState_ReadyAwaken, PscPmState_ReadySleep, PscPmState_ReadySleepCritical, PscPmState_ReadyAwakenCritical, PscPmState_ReadyShutdown } PscPmState;
typedef enum { BtdrvBleEventType_ClientRegistration, BtdrvBleEventType_ClientConnection } BtdrvBleEventType;
typedef struct {
    struct { unsigned client_if, status, result; } client_registration;
    struct { unsigned client_if, status, result, conn_id; uint64_t address; } client_connection;
} BtdrvBleEventInfo;

#define SECOND 1000000000ULL
#define R_FAILED(rc) ((rc) != 0)
#define R_SUCCEEDED(rc) ((rc) == 0)
#define R_VALUE(rc) (rc)
#define KERNELRESULT(x) 99
#define waitMulti(index, timeout, ...) advance(index, timeout)

static uint64_t peer = 42;
static unsigned client;
static int power, opens, closes, cancels, acks;
static bool pending;
static u32 link;
static u64 cleanup, ticks;
static const char *script, *status;
static char op;
static Result failure, cancel_failure;

static u64 now(void) { return ticks; }
typedef uint8_t u8;
typedef int BtdrvBleConnectionInfo;
typedef enum { BtmState_RadioOff = 1, BtmState_MinorSlept = 2, BtmState_Slept = 4, BtmState_Initialized = 6, BtmState_Working = 7 } BtmState;
static int ble;
static unsigned attempts, driver_calls, event_calls, sleeps, enables;
static bool always_off, radio_on;
static Result btmInitialize(void) { return attempts == 0 ? 0x111 : 0; }
static Result btmGetState(BtmState *state) {
    *state = op == 'M' ? BtmState_MinorSlept : op == 'Z' ? BtmState_Slept : always_off ? BtmState_RadioOff : attempts == 1 ? BtmState_Initialized : BtmState_Working;
    return 0;
}
static Result btmsysInitialize(void) { return 0; }
static Result btmsysGetRadioOnOff(bool *on) { *on = radio_on; return 0; }
static Result btmBleGetConnectionState(BtdrvBleConnectionInfo *info, u8 count, u8 *used) {
    assert(info && count == 4);
    *used = op == 'B' || attempts == 2;
    return 0;
}
static Result btdrvInitialize(void) { ++driver_calls; return 0; }
static Result btdrvInitializeBle(int *event) { assert(event == &ble); ++event_calls; return 0; }
static Result btdrvEnableBle(void) { return ++enables == 1 ? 0x222 : 0; }
static void svcSleepThread(u64 ns) { assert(ns == 5 * SECOND); ++sleeps; }
static void report_probe(const char *stage, Result rc, unsigned detail, unsigned attempt) {
    assert(++attempts == attempt);
    if (attempt == 1) assert(!strcmp(stage, "btm-init") && rc == 0x111);
    else if (always_off) assert(!strcmp(stage, "radio-state") && detail == 1);
    else if (attempt == 2) assert(!strcmp(stage, "radio-off") && detail == 6);
    else if (attempt == 3) assert(!strcmp(stage, "ble-busy") && detail == 1);
    else if (attempt == 4) assert(!strcmp(stage, "ble-enable") && rc == 0x222);
    else assert(!strcmp(stage, "radio-ready") && !rc);
}
#include "radio_start.h"

static void report(const char *stage, Result rc) { (void)rc; status = stage; }
static Result advance(int *index, u64 timeout) {
    op = *script++;
    assert(op);
    if (op == 'T' || op == 'D') {
        assert(timeout == (op == 'T' ? 4 * SECOND : SECOND / 4));
        ticks += timeout;
        return 99;
    }
    *index = strchr("CLXNE4", op) != NULL;
    return 0;
}
static Result pscPmModuleGetRequest(int *pm, PscPmState *state, u32 *flags) {
    (void)pm;
    *flags = 0;
    *state = op == 'I' ? PscPmState_ReadyAwaken : op == 'K' ? PscPmState_ReadySleepCritical :
             op == 'W' ? PscPmState_ReadyAwakenCritical : op == 'Q' ? PscPmState_ReadyShutdown : op == 'A' ? PscPmState_Awake : PscPmState_ReadySleep;
    return 0;
}
static Result pscPmModuleAcknowledge(int *pm, PscPmState state) {
    (void)pm;
    (void)state;
    ++acks;
    return 0;
}
static Result btdrvGetBleManagedEventInfo(BtdrvBleEventInfo *info, size_t size, BtdrvBleEventType *type) {
    memset(info, 0, size);
    if (op == 'E') return 0xabc;
    *type = strchr("LNR45U", op) ? BtdrvBleEventType_ClientRegistration : BtdrvBleEventType_ClientConnection;
    info->client_registration.client_if = op == 'R' ? 255 : op == '4' ? 4 : strchr("5U", op) ? 5 : 7;
    info->client_registration.status = strchr("RNU", op) ? 0 : 1;
    info->client_registration.result = op == 'R' ? 0x37 : 0;
    info->client_connection.client_if = 7;
    info->client_connection.address = op == 'X' ? 13 : peer;
    info->client_connection.conn_id = 123;
    return 0;
}
static Result btdrvConnectGattServer(int id, uint64_t address, bool direct, int aruid) {
    assert(id == 7 && address == peer && !direct && !aruid);
    ++opens;
    return failure;
}
static Result btdrvCancelConnectGattServer(int id, uint64_t address, bool direct) {
    assert(id == 7 && address == peer && !direct);
    ++cancels;
    return cancel_failure;
}
static Result btdrvDisconnectGattServer(u32 id) {
    assert(id == 123);
    ++closes;
    return 0;
}

static Result eventWait(int *event, u64 timeout) {
    assert(event == &ble && *script);
    op = *script++;
    ticks += op == 'T' ? timeout : 1000000;
    return op == 'T' ? 99 : 0;
}
static void trace_registration(u32 result, unsigned id, unsigned status) {
    assert(!result || (id == 255 && !status));
}
#include "registration.h"

static void registration_test(const char *events, unsigned expected) {
    client = 0;
    script = events;
    assert(select_client() == (expected != 0));
    assert(!*script && client == expected);
}

static bool routed;
static Result redirect_error;
static Result redirect_ble(bool enable) {
    assert(routed != enable);
    if (enable && redirect_error) return redirect_error;
    routed = enable;
    return 0;
}

static char saved[2048];
static void save_sleep(const char *data) { strcpy(saved, data); }
#include "wake_loop.h"

static void simulate(const char *events, Result rc) {
    client = 7;
    link = UINT32_MAX;
    pending = false;
    opens = closes = cancels = acks = 0;
    cleanup = ticks = 0;
    status = "";
    script = events;
    failure = rc;
    run();
    assert(!*script && !routed && !redirected);
}

int main(void) {
    always_off = true;
    assert(!start_radio() && attempts == 25 && sleeps == 24 && !driver_calls);
    always_off = false;
    attempts = sleeps = 0;
    assert(start_radio() && attempts == 5 && sleeps == 4);
    assert(driver_calls == 1 && event_calls == 1 && enables == 2);
    puts("Radio startup retries, timeouts and diagnostic stages passed.");
    registration_test("RRR45T", 5);
    registration_test("45UT", 0);
    registration_test("RRRT", 0);
    registration_test("T", 0);
    registration_test("45RLT", 7);
    puts("Boot client selection, invalidation and missing-client tests passed.");
    simulate("ISKWIATDQ", 0);
    assert(opens == 1 && cancels == 1 && strstr(saved, "connect=0x0") && strstr(saved, "psc=4"));
    simulate("MATDQ", 0);
    assert(opens == 1 && strstr(saved, "btm=2"));
    simulate("ZATDQ", 0);
    assert(opens == 1 && strstr(saved, "btm=4"));
    always_off = true;
    simulate("ISKATQ", 0);
    assert(!opens && !strcmp(status, "radio-state"));
    always_off = false;
    simulate("SKATQ", 5);
    assert(opens == 2 && !pending);
    simulate("SATDSACTDQ", 0);
    assert(opens == 2 && cancels == 1 && closes == 1 && acks == 5);
    simulate("SXSATDQ", 0);
    assert(opens == 1 && cancels == 1 && !closes);
    simulate("SQ", 0);
    assert(opens == 1 && cancels == 1);
    redirect_error = 5;
    simulate("SATQ", 0);
    assert(!opens && !strcmp(status, "redirect-error"));
    redirect_error = 0;
    simulate("SLATDSATDSATDQ", 0);
    assert(client == 7 && opens == 3 && cancels == 3 && strstr(saved, "client-event=confirmed"));
    simulate("SEATDSATDQ", 0);
    assert(client == 7 && opens == 2 && cancels == 2 && strstr(saved, "result=0xabc"));
    simulate("SNAT4SATQ", 0);
    assert(!client && !pending && opens == 1 && strstr(saved, "client-event=invalidated"));
    simulate("SNATLSATDQ", 0);
    assert(client == 7 && opens == 2 && cancels == 1 && strstr(saved, "client-event=recovered"));
    cancel_failure = 8;
    simulate("SATCDDQ", 0);
    assert(client == 7 && closes == 1 && cancels == 1 && strstr(saved, "cancel-retry=0x8"));
    simulate("SATDQ", 0);
    assert(cancels == 2);
    assert(!client && !pending && !strcmp(status,"release-error") && strstr(saved,"release-failed"));
    cancel_failure = 0;
    simulate("SNATQ", 0);
    assert(!client && !cancels && !closes && !strcmp(status, "client-lost"));
    simulate("BATQ", 0);
    assert(!opens && acks == 3 && !strcmp(status, "ble-busy"));
    simulate("SATQ", 5);
    assert(!pending && !strcmp(status, "arm-error"));
    puts("Sleep, resume, wrong peer, client loss, busy radio and failure tests passed.");
}
