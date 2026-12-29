#pragma once

#define SLEEP_TRACE_SIZE 2048

// Keep sleep.log readable by existing tools. Archive its previous contents
// before replacing it, including the last cycle from a previous boot.
static size_t read_cycles(const char *path, char *data, size_t capacity, unsigned limit) {
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    size_t size = fread(data, 1, capacity, file);
    bool failed = ferror(file);
    fclose(file);
    if (failed || !size || data[size - 1] != '\n') return 0;

    size_t start = 0;
    unsigned count = 0;
    for (size_t i = 0; i < size; ++i) {
        if (i && data[i - 1] != '\n') continue;
        if (size - i >= 6 && !memcmp(data + i, "cycle=", 6)) {
            if (i - start >= SLEEP_TRACE_SIZE) return start;
            if (count == limit) return i;
            start = i;
            ++count;
        } else if (!i) return 0;
    }
    return size - start < SLEEP_TRACE_SIZE ? size : start;
}

static void save_sleep(const char *trace) {
    static char history[5 * SLEEP_TRACE_SIZE];
    const char *latest = CONFIG "sleep.log";
    const char *archive = CONFIG "sleep-history.log";
    size_t size = read_cycles(latest, history, SLEEP_TRACE_SIZE, 1);
    if (size) {
        size += read_cycles(archive, history + size, sizeof(history) - size, 3);
        FILE *file = fopen(archive, "wb");
        if (file) {
            fwrite(history, 1, size, file);
            fclose(file);
        }
    }
    FILE *file = fopen(latest, "wb");
    if (!file) return;
    fputs(trace, file);
    fclose(file);
}
