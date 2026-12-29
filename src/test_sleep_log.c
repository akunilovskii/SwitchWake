#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define CONFIG ""
#include "sleep_log.h"

int main(void) {
    char data[5 * SLEEP_TRACE_SIZE] = {0};
    save_sleep("cycle=9 client=5\nconnect=0x29e71\n");
    save_sleep("cycle=1\nclient-event=startup cycle=0\n");
    assert(read_cycles("sleep-history.log", data, sizeof(data), 4));
    assert(!strcmp(data, "cycle=9 client=5\nconnect=0x29e71\n"));
    save_sleep("cycle=2\n");
    save_sleep("cycle=3\n");
    save_sleep("cycle=4\n");
    save_sleep("cycle=5\n");
    data[read_cycles("sleep-history.log", data, sizeof(data), 4)] = 0;
    assert(!strcmp(data, "cycle=4\ncycle=3\ncycle=2\ncycle=1\nclient-event=startup cycle=0\n"));
    data[read_cycles("sleep.log", data, sizeof(data), 1)] = 0;
    assert(!strcmp(data, "cycle=5\n"));
    char full[SLEEP_TRACE_SIZE];
    memset(full, 'x', sizeof(full));
    memcpy(full, "cycle=6\n", 8);
    full[sizeof(full)-2] = '\n';
    full[sizeof(full)-1] = 0;
    for (int i = 0; i < 7; ++i) save_sleep(full);
    assert(read_cycles("sleep-history.log", data, sizeof(data), 4) == 4 * strlen(full));
    puts("Five-cycle sleep history tests passed.");
}
