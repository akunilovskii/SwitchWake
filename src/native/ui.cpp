#include "ui.hpp"
#include <algorithm>

namespace wake {
std::string View::help(Problem problem) const {
    switch (problem) {
    case Problem::Unsupported:
        return t("This Bluetooth build is not supported. Only the build from Horizon 20.1.0 has a wake profile.",
                 "Эта сборка Bluetooth пока не поддерживается. Есть профиль для сборки из Horizon 20.1.0.");
    case Problem::CheckFailed:
        return t("Could not identify the Bluetooth driver. Launch from a game while holding R, then try again.",
                 "Не удалось проверить драйвер Bluetooth. Открой игру, удерживая R, и запусти мастер ещё раз.");
    case Problem::MissionControl:
        return t("Install stock MissionControl from the Homebrew App Store, then restart the console.",
                 "Установи штатный MissionControl через Homebrew App Store и перезагрузи консоль.");
    case Problem::Companion:
        return t("The MissionControl Bluetooth patch is missing or incompatible. Check the stock installation.",
                 "Нет совместимого патча Bluetooth от MissionControl. Проверь установку штатной версии.");
    case Problem::ConflictingPatch:
        return t("Another patch targets this Bluetooth build. Review your patches before installing.",
                 "Найден ещё один патч для этой сборки Bluetooth. Проверь установленные патчи.");
    case Problem::ForeignFiles:
        return t("The existing files are incomplete or unfamiliar. No changes made. Check the SD backup.",
                 "Файлы неполные или изменены. На карте ничего не менялось. Проверь резервную копию.");
    case Problem::Payload:
        return t("The app failed its integrity check. Download SwitchWake again.",
                 "Проверка приложения не прошла. Скачай SwitchWake ещё раз.");
    case Problem::Storage:
        return t("Could not read or write the SD card. Check free space and card access before trying again.",
                 "Ошибка доступа к SD. Проверь свободное место и доступность карты, затем повтори попытку.");
    case Problem::Rollback:
        return t("Recovery incomplete. Do not reboot yet. Check the backup and restore using the guide.",
                 "Откат не завершён. Не перезагружай Switch. Восстанови копию по инструкции.");
    case Problem::Changed:
        return t("The files changed during setup. Check the current setup and try again.",
                 "Во время настройки файлы изменились. Проверь текущее состояние и повтори попытку.");
    case Problem::Bluetooth:
        return t("Enable Bluetooth, close the pairing screen and try again once the console is ready.",
                 "Включи Bluetooth и закрой экран сопряжения. Дождись загрузки консоли и повтори поиск.");
    case Problem::RadioQuery:
        return t("Could not read Bluetooth power. Try again from full application mode or enter the address.",
                 "Не удалось проверить состояние Bluetooth. Запусти мастер через игру с зажатой R или введи адрес.");
    case Problem::LinkQuery:
        return t("Could not check active BLE connections. Retry or enter the address manually.",
                 "Не удалось проверить активные BLE-соединения. Повтори поиск или введи адрес вручную.");
    case Problem::Busy:
        return t("A BLE device is already connected. Disconnect it before scanning.",
                 "Есть активное BLE-соединение. Отключи устройство перед поиском.");
    case Problem::Scan:
        return t("Bluetooth could not start or finish the scan. Try again or enter a public BLE address.",
                 "Не удалось выполнить поиск. Повтори попытку или введи публичный BLE-адрес вручную.");
    case Problem::ScanStop:
        return t("Bluetooth did not confirm that scanning stopped. Restart the console before trying again.",
                 "Bluetooth не подтвердил остановку поиска. Перезагрузи консоль перед новой попыткой.");
    case Problem::Keyboard:
    case Problem::InvalidAddress:
        return t("Enter 12 hexadecimal digits from the public BLE address, for example A81932445678.",
                 "Введи 12 знаков публичного BLE-адреса. Используй цифры и буквы A-F. Пример A81932445678.");
    case Problem::Power:
        return t("Close the app and restart from the POWER menu. Save your game first.",
                 "Закрой приложение и перезагрузи консоль через меню POWER. Сначала сохрани игру.");
    default: return "";
    }
}

std::vector<Row> View::rows() const {
    std::vector<Row> out;
    auto add = [&](Choice item, const std::string& label, const std::string& note = "", bool danger = false) {
        out.push_back({item, label, note, danger});
    };
    auto manual = [&]{add(Choice::Manual,t("Enter BLE address","Ввести BLE-адрес вручную"));};
    auto back = [&]{add(Choice::Back,t("Back","Назад"));};
    switch (page) {
    case Page::Home:
        if (state.issue != Problem::None) {
            add(Choice::Refresh,t("Check again","Проверить ещё раз"));
            if (!managed()) add(Choice::Exit,t("Exit","Выйти"));
        } else if (!managed()) {
            add(Choice::Begin,t("Find controller","Найти геймпад"),t("Search nearby with Bluetooth LE","Поиск поблизости по Bluetooth LE"));
            manual();
        } else {
            if (state.mode == Mode::Disabled) add(Choice::Enable,t("Enable wake","Включить пробуждение"));
            add(Choice::Change,t("Change controller","Сменить геймпад"));
        }
        if (state.mode == Mode::Enabled) add(Choice::Disable,t("Disable wake","Отключить пробуждение"));
        if (managed()) add(Choice::Remove,t("Remove SwitchWake","Удалить SwitchWake"),"",true);
        break;
    case Page::Prepare:
        add(Choice::Begin,t("Start search","Начать поиск"));
        manual();
        back();
        break;
    case Page::Scan:
        add(Choice::Finish,t("Show results","Показать результаты"));
        back();
        break;
    case Page::List:
        for (size_t i = 0; i < nearby.devices.size(); ++i) {
            const auto& d = nearby.devices[i];
            const auto name = d.name.empty() ? t("Unnamed BLE device","BLE-устройство без имени") : d.name;
            auto note = display(d.address);
            if (d.rssi >= -127 && d.rssi < 0) note += "   /   " + std::to_string(d.rssi) + " dBm";
            out.push_back({Choice::Select, name, note, false, int(i)});
        }
        add(Choice::Search,t("Search again","Повторить поиск"));
        manual();
        back();
        break;
    case Page::Review:
        add(Choice::Confirm,t("Set up wake","Настроить пробуждение"));
        back();
        break;
    case Page::Confirm:
        if (action == Action::Remove) {
            add(Choice::Back,t("Keep SwitchWake","Оставить SwitchWake"));
            add(Choice::Confirm,t("Remove module and patch","Удалить модуль и патч"),"",true);
        } else {
            add(Choice::Confirm,action == Action::Enable ? t("Enable wake","Включить пробуждение") :
                                                        t("Disable wake","Отключить пробуждение"));
            back();
        }
        break;
    case Page::Done:
        add(Choice::Exit,t("Exit","Выйти"));
        if (changed) add(Choice::Restart,t("Restart options","Перезагрузка"));
        break;
    case Page::Restart:
        add(Choice::Back,t("Go back","Вернуться"));
        add(Choice::Reboot,t("Restart now","Перезагрузить сейчас"),"",true);
        break;
    case Page::Failure:
        if (problem == Problem::Scan || problem == Problem::RadioQuery || problem == Problem::LinkQuery) {
            add(Choice::Search,t("Try again","Повторить поиск"));
            manual();
        } else if (problem == Problem::InvalidAddress) manual();
        if (problem != Problem::Rollback && problem != Problem::ScanStop && problem != Problem::Power)
            add(Choice::Home,t("Back to setup","К настройке"));
        else add(Choice::Exit,t("Exit","Выйти"));
        break;
    }
    return out;
}

void View::move(int direction) {
    const int count = int(rows().size());
    if (count) selected = (selected + direction + count) % count;
}

std::string View::heading() const {
    switch (page) {
    case Page::Home:
        if (state.issue != Problem::None) return t("Compatibility","Совместимость");
        if (managed()) return t("My controller","Мой геймпад");
        [[fallthrough]];
    case Page::Prepare: return t("Bluetooth controller","Bluetooth-геймпад");
    case Page::Scan:
    case Page::List: return t("Bluetooth LE","Bluetooth LE");
    case Page::Review: return t("Confirm controller","Проверка геймпада");
    case Page::Failure: return t("Check required","Нужна проверка");
    case Page::Done: return t("Files verified","Файлы проверены");
    default: return t("Confirmation","Подтверждение");
    }
}

std::string View::title() const {
    switch (page) {
    case Page::Home:
        if (state.issue != Problem::None)
            return managed() ? t("Setup unavailable","Настройка недоступна") : t("Check your system","Проверь систему");
        if (managed())
            return state.mode == Mode::Enabled ? t("Wake enabled","Пробуждение включено") : t("Wake disabled","Пробуждение отключено");
        [[fallthrough]];
    case Page::Prepare: return t("Set up your controller","Настрой геймпад");
    case Page::Scan: return t("Turn on your controller","Включи геймпад");
    case Page::List:
        return nearby.devices.empty() ? t("No controller found","Геймпад не найден") : t("Choose your controller","Выбери свой геймпад");
    case Page::Review: return t("Use this controller?","Выбрать этот геймпад?");
    case Page::Confirm:
        if (action == Action::Remove) return t("Remove SwitchWake?","Удалить SwitchWake?");
        return action == Action::Enable ? t("Enable wake?","Включить пробуждение?") : t("Disable wake?","Отключить пробуждение?");
    case Page::Done:
        if (!changed) return t("Already configured","Уже настроено");
        return action == Action::Remove ? t("SwitchWake removed","SwitchWake удалён") : t("Settings saved","Настройки сохранены");
    case Page::Failure: return t("Action incomplete","Действие не завершено");
    case Page::Restart: return t("Restart the console?","Перезагрузить консоль?");
    }
    return "";
}

std::string View::status() const {
    if (state.mode == Mode::Disabled) return t("Address saved","Адрес сохранён");
    if (!state.running) return t("Module inactive. Restart the console.","Модуль не запущен. Перезагрузи консоль.");
    if (state.status == "ready 0x0" || state.status == "awake 0x0")
        return t("Module running","Модуль запущен");
    if (state.status.empty()) return t("Starting up","Запускается");
    return t("Last status: ","Последний статус: ") + state.status;
}

std::string View::instructions() const {
    switch (page) {
    case Page::Home:
        if (state.issue != Problem::None) return help(state.issue);
        if (managed()) return status() + "\n" + display(state.peer);
        [[fallthrough]];
    case Page::Prepare:
        return t("Turn the controller off and close the pairing screen. Start the search, then switch it on in Bluetooth mode.",
                 "Выключи геймпад и закрой экран сопряжения. Запусти поиск, затем включи геймпад в режиме Bluetooth.");
    case Page::Scan:
        return t("Place it near the console. On an 8BitDo Ultimate 2 Wireless, press HOME in Bluetooth mode.",
                 "Поднеси геймпад к консоли. На 8BitDo Ultimate 2 Wireless выбери Bluetooth и нажми HOME.");
    case Page::List:
        if (!nearby.devices.empty())
            return t("Only public BLE addresses are shown. Check the name and address before choosing.",
                     "Показаны устройства с публичным BLE-адресом. Сверь имя и адрес перед выбором.");
        if (nearby.randomController)
            return t("A nearby controller uses an unsupported address type. Wake needs a public BLE address.",
                     "Геймпад рядом использует неподдерживаемый тип адреса. Для пробуждения нужен публичный BLE-адрес.");
        return t("Turn it off, disconnect it from other devices and try again. A USB receiver alone cannot wake the console.",
                 "Выключи геймпад, отключи его от других устройств и повтори поиск. Одного USB-приёмника недостаточно.");
    case Page::Review:
        return t("SwitchWake will save a backup, install the module and create a Bluetooth patch for this address.",
                 "Мастер сохранит резервную копию, установит модуль и создаст патч Bluetooth для этого адреса.");
    case Page::Confirm:
        if (action == Action::Remove)
            return t("The wake files will move to a backup. MissionControl stays intact. Remove the app separately in the store.",
                     "Файлы пробуждения перейдут в резервную копию. MissionControl останется. Сам мастер можно удалить в магазине.");
        if (action == Action::Disable)
            return t("After restart the module and patch will be inactive. You can enable them again without scanning.",
                     "После перезагрузки модуль и патч перестанут работать. Включить их снова можно без поиска.");
        return t("After restart, this controller will be able to wake your Switch.","После перезагрузки этот геймпад сможет будить консоль.");
    case Page::Done:
        if (!changed) return t("The files already match this controller. Nothing changed.","Файлы уже настроены для этого геймпада. Изменений нет.");
        if (action == Action::Remove || action == Action::Disable)
            return t("Restart the console to finish. MissionControl is unchanged.","Для завершения перезагрузи консоль. MissionControl остался без изменений.");
        return t("Restart with the controller off. Wait three minutes, put the Switch to sleep, then turn on the controller in BLE mode.",
                 "Перезагрузи Switch с выключенным геймпадом. Подожди три минуты, усыпи консоль и включи геймпад в режиме BLE.");
    case Page::Restart:
        return t("Any unsaved progress will be lost. If a game is open, exit and save first.",
                 "Несохранённые данные будут потеряны. Если игра открыта, сначала выйди и сохрани прогресс.");
    case Page::Failure: return help(problem);
    }
    return "";
}
} // namespace wake
