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
    struct { unsigned client_if, status, result, conn_id, reason; uint64_t address; } client_connection;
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
static u64 ticks;
static const char *script, *status;
static char op;
static Result failure, cancel_failure;
// Model the driver separately from the module. A physical disconnect can
// leave an accepted background open in the driver's connecting state.
static bool driver_open, busy_on_resume, reject_retry;
static unsigned accepted, busy_rejections;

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
    *used = op == 'B' || attempts == 2 || (busy_on_resume && op == 'D');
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
    if (op == 'G') {
        // Deliver 0x3e late, with only one second left for cleanup.
        assert(timeout == 4 * SECOND);
        ticks += 3 * SECOND;
        op = 'F';
    } else if (op == 'O') {
        assert(timeout == SECOND);
        ticks += timeout;
        return 99;
    }
    if (op == 'T' || op == 'D' || op == 'H') {
        // H is the remainder of the four-second window after a retry.
        assert(timeout == (op == 'T' ? 4 * SECOND : op == 'H' ? 15 * SECOND / 4 : SECOND / 4));
        ticks += timeout;
        return 99;
    }
    *index = strchr("CLXNE4FJYVP", op) != NULL;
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
    info->client_connection.client_if = op == 'Y' ? 4 : 7;
    info->client_connection.address = op == 'X' || op == 'P' ? 13 : peer;
    info->client_connection.conn_id = op == 'J' ? 456 : 123;
    if (strchr("FJYVP", op)) {
        info->client_connection.status = 2;
        info->client_connection.reason = op == 'V' ? 0x16 : 0x3e;
        if (op == 'V') driver_open = false;
    }
    if (op == 'N') driver_open = false;
    return 0;
}
static Result btdrvConnectGattServer(int id, uint64_t address, bool direct, int aruid) {
    assert(id == 7 && address == peer && !direct && !aruid);
    ++opens;
    if (failure) return failure;
    if (reject_retry && op == 'D') return 0x29e71;
    if (driver_open) {
        ++busy_rejections;
        return 0x29e71;
    }
    driver_open = true;
    ++accepted;
    return 0;
}
static Result btdrvCancelConnectGattServer(int id, uint64_t address, bool direct) {
    assert(id == 7 && address == peer && !direct);
    ++cancels;
    if (cancel_failure) return cancel_failure;
    if (!driver_open) return 0x29e71;
    driver_open = false;
    return 0;
}
static Result btdrvDisconnectGattServer(u32 id) {
    assert(id == 123);
    ++closes;
    driver_open = false;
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
    request = Idle;
    opens = closes = cancels = acks = 0;
    driver_open = false;
    accepted = busy_rejections = 0;
    cycle = 0;
    saved[0] = 0;
    cleanup = retry_at = ticks = 0;
    status = "";
    script = events;
    failure = rc;
    run();
    assert(!*script && !routed && !redirected);
}

// ISKW follows the four intermediate PSC states. Only a full return to
// Awake (A) starts the cleanup timer (T), followed by the event drain (D).
static void replay_sleep_history(void) {
    const unsigned phases[] = {2, 3, 2, 11, 2};
    char events[128] = "";
    for (unsigned i = 0; i < sizeof(phases) / sizeof(phases[0]); ++i) {
        for (unsigned j = 0; j < phases[i]; ++j) strcat(events, "ISKW");
        strcat(events, i == 0 ? "FIADHD" : "IATD");
    }
    simulate(strcat(events, "Q"), 0);
    assert(accepted == 6 && !busy_rejections && cancels == 6 && !closes && !driver_open);
    assert(strstr(saved, "cycle=5 client=7") && !strcmp(status, "awake"));
}

static void check_long_sleep_log(void) {
    char events[96] = "";
    for (unsigned i = 0; i < 20; ++i) strcat(events, "ISKW");
    simulate(strcat(events, "IATQ"), 0x29e71);
    assert(opens == 40 && strstr(saved, "connects=40 last=arm-error:0x29e71"));
    assert(saved[strlen(saved) - 1] == '\n');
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
    assert(opens == 2 && request == Idle);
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
    assert(!client && request == Idle && opens == 1 && strstr(saved, "client-event=invalidated"));
    simulate("SNATLSATDQ", 0);
    assert(client == 7 && opens == 2 && cancels == 1 && strstr(saved, "client-event=recovered"));
    cancel_failure = 8;
    simulate("SATCDDQ", 0);
    assert(client == 7 && closes == 1 && cancels == 1 && strstr(saved, "cancel-retry=0x8"));
    simulate("SATDQ", 0);
    assert(cancels == 2);
    assert(!client && request == Idle && !strcmp(status,"release-error") && strstr(saved,"release-failed"));
    cancel_failure = 0;
    simulate("SNATQ", 0);
    assert(!client && !cancels && !closes && !strcmp(status, "client-lost"));
    simulate("BATQ", 0);
    assert(!opens && acks == 3 && !strcmp(status, "ble-busy"));
    simulate("SATQ", 5);
    assert(request == Idle && !strcmp(status, "arm-error"));
    // The console went through an intermediate resume and reported only
    // Disconnected (F), without a preceding Connected notification.
    simulate("ISKWISKWFIADHDQ", 0);
    assert(cancels == 2 && !driver_open && strstr(saved, "resume-connect=0x0"));
    assert(strstr(saved, "reason=0x3e") && strstr(saved, "cancel-after-close=0x0"));
    replay_sleep_history();
    // V closes the driver request as well. Its cancel refusal must not
    // invalidate the confirmed client or hide later connect failures.
    simulate("SCVATDQ", 0);
    assert(cancels == 1 && !closes && client == 7 && strstr(saved, "cancel-after-close=0x29e71"));
    simulate("SVATDSFADHDQ", 0);
    assert(accepted == 3 && client == 7 && !busy_rejections);
    simulate("SCFATDQ", 0);
    assert(cancels == 1 && !closes && !driver_open);
    simulate("SCATVDDQ", 0);
    assert(cancels == 1 && closes == 1 && !driver_open && strstr(saved, "reason=0x16"));
    // First awake link succeeds, then two 0x3e events. Model both possible
    // outcomes of the extra attempt: a live link and another failure.
    simulate("ISKWISKWCIATVDD" "ISKWFIADCHVDD" "ISKWISKWFIADFHD" "Q", 0);
    assert(accepted == 5 && !busy_rejections && closes == 2 && cancels == 5);
    assert(strstr(saved, "cycle=3 client=7") && strstr(saved, "cancel-after-close=0x0"));
    assert(ticks == 4 * 3 * SECOND + 5 * SECOND / 4);
    simulate("SAFDCHVDDQ", 0);
    assert(accepted == 2 && closes == 1 && strstr(saved, "connection status=0"));
    simulate("SAGODQ", 0);
    assert(accepted == 1 && cancels == 1 && !strstr(saved, "resume-connect"));
    simulate("SJFATDQ", 0);
    assert(accepted == 1 && cancels == 1 && !strstr(saved, "resume-connect"));
    simulate("SFANTQ", 0);
    assert(accepted == 1 && !client && !retry_at);
    simulate("SFASATDQ", 0);
    assert(accepted == 2 && !busy_rejections && !retry_at);
    busy_on_resume = true;
    simulate("SFADHQ", 0);
    assert(accepted == 1 && !driver_open && strstr(saved, "resume-skip"));
    busy_on_resume = false;
    reject_retry = true;
    simulate("SFADHQ", 0);
    assert(client && !driver_open && strstr(saved, "resume-connect=0x29e71"));
    simulate("SFADHSATDQ", 0);
    assert(accepted == 2 && !driver_open && !strcmp(status, "awake"));
    reject_retry = false;
    puts("One-shot link retry, busy radio, interrupted resume and original deadline passed.");
    // Mismatched link ID (J), client (Y) and peer (P) cannot retire our link.
    simulate("SCJYPATDQ", 0);
    assert(closes == 1 && !cancels && !strstr(saved, "cancel-after-close"));
    simulate("SPYATDQ", 0);
    assert(cancels == 1 && !strstr(saved, "connection status=") && !strstr(saved, "cancel-after-close"));
    simulate("SFNATQ", 0);
    assert(!client && !closes && !cancels);
    simulate("ISKWFISKIATDQ", 0);
    assert(accepted == 2 && cancels == 2 && !busy_rejections);
    simulate("ISFKWIATDQ", 0);
    assert(accepted == 2 && cancels == 2 && !busy_rejections);
    simulate("SFCSATDQ", 0);
    assert(accepted == 1 && !cancels && closes == 1);
    check_long_sleep_log();
    simulate("SKATQ", 0x29e71);
    assert(!accepted && !cancels && !closes && !strcmp(status, "arm-error"));
    puts("Background request cleanup, disconnect races and five wake cycles passed.");
    puts("Sleep, resume, wrong peer, client loss, busy radio and failure tests passed.");
}
