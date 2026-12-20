// Scripted IPC responses exercise the actual sleep loop without a console.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t Result, u32;
typedef uint64_t u64;
typedef enum { PscPmState_Awake, PscPmState_ReadySleep, PscPmState_ReadyShutdown } PscPmState;
typedef enum { BtdrvBleEventType_ClientRegistration, BtdrvBleEventType_ClientConnection } BtdrvBleEventType;
typedef struct {
    struct { unsigned client_if; } client_registration;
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
static Result failure;

static u64 now(void) { return ticks; }
static bool idle_radio(void) { return op != 'B'; }
static void report(const char *stage, Result rc) { (void)rc; status = stage; }
static Result advance(int *index, u64 timeout) {
    op = *script++;
    assert(op);
    if (op == 'T') {
        assert(timeout == 4 * SECOND);
        ticks += timeout;
        return 99;
    }
    *index = strchr("CLX", op) != NULL;
    return 0;
}
static Result pscPmModuleGetRequest(int *pm, PscPmState *state, u32 *flags) {
    (void)pm;
    *flags = 0;
    *state = op == 'Q' ? PscPmState_ReadyShutdown : op == 'A' ? PscPmState_Awake : PscPmState_ReadySleep;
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
    *type = op == 'L' ? BtdrvBleEventType_ClientRegistration : BtdrvBleEventType_ClientConnection;
    info->client_registration.client_if = 7;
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
    return 0;
}
static Result btdrvDisconnectGattServer(u32 id) {
    assert(id == 123);
    ++closes;
    return 0;
}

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
    assert(!*script);
}

int main(void) {
    simulate("SATSACTQ", 0);
    assert(opens == 2 && cancels == 1 && closes == 1 && acks == 5);
    simulate("SXSATQ", 0);
    assert(opens == 1 && cancels == 1 && !closes);
    simulate("SLATQ", 0);
    assert(!client && !cancels && !closes && !strcmp(status, "client-lost"));
    simulate("BAQ", 0);
    assert(!opens && acks == 3);
    simulate("SATQ", 5);
    assert(!pending && !strcmp(status, "arm-error"));
    puts("Sleep, resume, wrong peer, client loss, busy radio and failure tests passed.");
}
