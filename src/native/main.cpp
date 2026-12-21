#include "ui.hpp"
#include "radio.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <switch.h>

extern "C" {
extern const uint8_t _binary_module_nsp_start[], _binary_module_nsp_end[];
extern const uint8_t _binary_wake_template_start[], _binary_wake_template_end[];
}

namespace wake {
static bool russian() {
    u64 language = 0;
    if (R_FAILED(setInitialize())) return false;
    SetLanguage code{};
    bool ok = R_SUCCEEDED(setGetSystemLanguage(&language)) &&
              R_SUCCEEDED(setMakeLanguage(language, &code));
    setExit();
    return ok && code == SetLanguage_RU;
}

class Wizard {
    Resources payload{{_binary_module_nsp_start,_binary_module_nsp_end},
                      {_binary_wake_template_start,_binary_wake_template_end}};
    Scanner scanner;
    View view;
    bool active = true;
    bool refresh = true;
    int listPosition = -1;
    std::vector<Hit> hits;
    bool touching = false;
    int startX = 0, startY = 0;

    void home() {
        const bool language = view.ru;
        view = {};
        view.ru = language;
        auto runtime = queryRuntime();
        view.state = inspect(payload, runtime);
        view.detail = runtime.error;
        listPosition = -1;
    }

    void manual() {
        SwkbdConfig config{};
        Result rc = swkbdCreate(&config, 0);
        if (R_FAILED(rc)) {view.fail(Problem::Keyboard,rc); return;}
        swkbdConfigMakePresetDefault(&config);
        swkbdConfigSetType(&config,SwkbdType_QWERTY);
        swkbdConfigSetReturnButtonFlag(&config,false);
        swkbdConfigSetHeaderText(&config,view.t("Public BLE address","Публичный BLE-адрес"));
        swkbdConfigSetGuideText(&config,"A8:19:32:44:56:78");
        swkbdConfigSetStringLenMax(&config,17);
        swkbdConfigSetStringLenMin(&config,12);
        char answer[72]{};
        rc = swkbdShow(&config,answer,sizeof(answer));
        swkbdClose(&config);
        if (R_FAILED(rc)) return;
        view.picked = {};
        if (!parseAddress(answer,view.picked.address)) {view.fail(Problem::InvalidAddress); return;}
        listPosition = -1;
        view.action = Action::Install;
        view.go(Page::Review);
    }

    void confirm() {
        if (view.page != Page::Confirm && view.page != Page::Review) return;
        Result rc = appletLockExit();
        if (R_FAILED(rc)) {view.fail(Problem::Storage,rc); return;}
        auto result = apply(payload,queryRuntime(),view.state,view.action,view.picked.address);
        appletUnlockExit();
        view.backup = result.backup;
        view.changed = result.changed;
        if (result.issue != Problem::None) view.fail(result.issue);
        else view.go(Page::Done);
    }

    void back() {
        switch (view.page) {
        case Page::Home:
        case Page::Done: active = false; return;
        case Page::Failure:
            if (view.problem == Problem::Rollback || view.problem == Problem::ScanStop || view.problem == Problem::Power) {
                active = false;
                return;
            }
            break;
        case Page::Restart: view.go(Page::Done); return;
        case Page::Review:
            if (listPosition >= 0) {
                view.go(Page::List);
                view.selected = listPosition;
                return;
            }
            break;
        default: break;
        }
        home();
    }

    void choose(Choice choice) {
        refresh = true;
        if (choice == Choice::Language) {view.ru = !view.ru; return;}
        if (view.page == Page::Scan) {
            auto error = scanner.stop();
            if (error != Problem::None) {view.fail(error,scanner.detail); return;}
        }
        switch (choice) {
        case Choice::Change: view.go(Page::Prepare); break;
        case Choice::Search:
        case Choice::Begin: {
            view.nearby = {};
            listPosition = -1;
            auto runtime = queryRuntime();
            auto current = inspect(payload,runtime);
            if (current.issue != Problem::None || !current.matches(view.state)) {home(); break;}
            const auto issue = scanner.start(runtime.running);
            if (issue != Problem::None) view.fail(issue,scanner.detail);
            else {view.remaining = scanner.remaining; view.go(Page::Scan);}
            break;
        }
        case Choice::Finish: view.go(Page::List); break;
        case Choice::Select:
            listPosition = view.selected;
            view.picked = view.nearby.devices.at(listPosition);
            view.action = Action::Install;
            view.go(Page::Review);
            break;
        case Choice::Manual: manual(); break;
        case Choice::Enable:
        case Choice::Disable:
        case Choice::Remove:
            view.action = choice == Choice::Remove ? Action::Remove :
                          choice == Choice::Disable ? Action::Disable : Action::Enable;
            view.go(Page::Confirm);
            break;
        case Choice::Confirm: confirm(); break;
        case Choice::Back: back(); break;
        case Choice::Refresh:
        case Choice::Home: home(); break;
        case Choice::Restart: view.go(Page::Restart); break;
        case Choice::Reboot: {
            Result rc = bpcInitialize();
            if (R_SUCCEEDED(rc)) {
                rc = bpcRebootSystem();
                bpcExit();
            }
            if (R_FAILED(rc)) view.fail(Problem::Power,rc);
            else active = false;
            break;
        }
        case Choice::Exit: active = false; break;
        default: break;
        }
    }

    void touch() {
        HidTouchScreenState screen{};
        const bool down = hidGetTouchScreenStates(&screen,1) && screen.count;
        if (down) {
            lastX = screen.touches[0].x;
            lastY = screen.touches[0].y;
            if (!touching) {
                startX = lastX;
                startY = lastY;
                touchPage = view.page;
            }
        } else if (touching && view.page == touchPage) {
            if (view.page == Page::List && std::abs(lastY-startY) > 45) {
                const int count = int(view.rows().size());
                int step = (startY-lastY)/72;
                if (!step) step = startY>lastY ? 1 : -1;
                view.selected = std::clamp(view.selected+step,0,count-1);
                refresh = true;
            } else if (std::abs(lastY-startY) < 25 && std::abs(lastX-startX) < 25) {
                for (const auto& hit : hits) {
                    if (hit.contains(startX,startY) && hit.contains(lastX,lastY)) {
                        if (hit.index >= 0) view.selected = hit.index;
                        choose(hit.action);
                        break;
                    }
                }
            }
        }
        touching = down;
    }
    int lastX = 0, lastY = 0;
    Page touchPage = Page::Home;

public:
    void run(Framebuffer& fb, Canvas& canvas) {
        PadState pad{};
        padInitializeDefault(&pad);
        view.ru = russian();
        home();
        while (active && appletMainLoop()) {
            padUpdate(&pad);
            auto keys = padGetButtonsDown(&pad);
            if (keys) touching = false;
            if (keys & HidNpadButton_Plus) choose(Choice::Exit);
            else if (keys & HidNpadButton_B) choose(Choice::Back);
            else if (keys & HidNpadButton_X) choose(Choice::Language);
            else if (keys & HidNpadButton_A) choose(view.rows().at(view.selected).action);
            else if (keys & (HidNpadButton_AnyUp | HidNpadButton_AnyDown)) {
                view.move(keys & HidNpadButton_AnyUp ? -1 : 1);
                refresh = true;
            } else touch();
            if (!active) break;
            if (view.page == Page::Scan) {
                const auto count = view.nearby.devices.size();
                auto error = scanner.poll(view.nearby);
                if (error != Problem::None) view.fail(error,scanner.detail);
                else if (!scanner.remaining) view.go(Page::List);
                if (view.remaining != scanner.remaining || view.nearby.devices.size() != count)
                    refresh = true;
                view.remaining = scanner.remaining;
            }
            if (refresh && appletGetFocusState() != AppletFocusState_Background) {
                u32 stride = 0;
                auto* pixels = static_cast<uint32_t*>(framebufferBegin(&fb,&stride));
                hits = render(canvas,pixels,stride/4,view);
                framebufferEnd(&fb);
                refresh = false;
            }
            if (view.page != Page::Scan) svcSleepThread(16000000);
        }
        scanner.stop();
    }
};
} // namespace wake

int main() {
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    hidInitializeTouchScreen();
    if (R_FAILED(plInitialize(PlServiceType_User))) return 1;
    PlFontData font{};
    if (R_FAILED(plGetSharedFontByType(&font,PlSharedFontType_Standard))) {plExit(); return 1;}
    auto* canvas = wake::makeCanvas(font.address,font.size);
    if (!canvas) {plExit(); return 1;}
    Framebuffer fb{};
    Result rc = framebufferCreate(&fb,nwindowGetDefault(),wake::Width,wake::Height,PIXEL_FORMAT_RGBA_8888,2);
    if (R_SUCCEEDED(rc)) {
        rc = framebufferMakeLinear(&fb);
        if (R_SUCCEEDED(rc)) {
            wake::Wizard wizard;
            wizard.run(fb,*canvas);
        }
        framebufferClose(&fb);
    }
    wake::closeCanvas(canvas);
    plExit();
    return R_FAILED(rc) ? 1 : 0;
}
