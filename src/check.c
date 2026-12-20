#include <switch.h>
#include <stdio.h>
#include <string.h>

static bool identify(char id[65]) {
    u64 pid = 0;
    if (R_FAILED(pmdmntInitialize())) return false;
    Result rc = pmdmntGetProcessId(&pid, 0x010000000000000BULL);
    pmdmntExit();
    if (R_FAILED(rc) || R_FAILED(ldrDmntInitialize())) return false;
    LoaderModuleInfo modules[4] = {0};
    s32 count = 0;
    rc = ldrDmntGetProcessModuleInfo(pid, modules, 4, &count);
    ldrDmntExit();
    if (R_FAILED(rc) || count < 1 || count > 4) return false;
    // The main executable follows rtld when the process has multiple modules.
    const u8 *build = modules[count > 1 ? 1 : 0].build_id;
    for (size_t i = 0; i < 32; ++i) snprintf(id + 2*i, 3, "%02X", build[i]);
    return true;
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState input;
    padInitializeDefault(&input);
    char id[65] = {0};
    printf("\n  SwitchWake  /  Bluetooth check\n\n");
    FILE *file = fopen("sdmc:/switch/SwitchWake.build", "wb");
    bool ok = file && identify(id);
    if (ok) ok = fwrite(id, 1, 64, file) == 64;
    if (file && fclose(file)) ok = false;
    if (ok) printf("  Build ID\n  %s\n\n  Saved. Return the SD card to your PC and run SwitchWake.\n", id);
    else printf("  Could not read the module or save the result. Do not install.\n");
    printf("\n  Press + to exit.\n");
    while (appletMainLoop()) {
        padUpdate(&input);
        if (padGetButtonsDown(&input) & HidNpadButton_Plus) break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    return 0;
}
