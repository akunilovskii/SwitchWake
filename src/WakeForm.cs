using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Windows.Forms;
using System.Threading;
using System.Threading.Tasks;

public sealed class WakeForm : Form
{
    static readonly Color Ink = Color.FromArgb(16, 31, 52);
    static readonly Color Teal = Color.FromArgb(0, 111, 87);
    static readonly Color Mint = Color.FromArgb(77, 236, 189);
    static readonly Color Muted = Color.FromArgb(75, 92, 113);
    static readonly Color Wash = Color.FromArgb(240, 248, 246);
    readonly Panel rail = new Canvas();
    readonly Panel card = new Canvas();
    readonly Label stepLabel = new Label(), title = new Label(), body = new Label();
    readonly Label caption = new Label(), detail = new Label(), status = new Label();
    readonly Button back = new RoundedButton(), next = new RoundedButton(), action = new RoundedButton(), language = new RoundedButton();
    readonly Button diagnostics = new RoundedButton();
    static readonly string AddressFile = Path.Combine(Path.GetDirectoryName(typeof(WakeForm).Assembly.Location) ?? AppDomain.CurrentDomain.BaseDirectory, "SwitchWake.ftp.txt");
    readonly ComboBox endpoint = new ComboBox();
    readonly Button find = new RoundedButton();
    CancellationTokenSource search;
    WakePatch.FtpInfo remote;
    bool busy;
    readonly Button addressHelp = new RoundedButton(), importFile = new RoundedButton();
    bool imported;
    readonly ComboBox address = new ComboBox();
    readonly CheckBox confirm = new CheckBox();
    readonly Bitmap logo = Artwork.Logo(96);
    bool russian = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "ru";
    int step;
    string root = "", build = "", backup = "", lastBoot = "";
    bool companion23, installCompanion;
    bool checkedCard, installed;

    sealed class Canvas : Panel
    {
        public Canvas() { DoubleBuffered = true; }
    }

    sealed class RoundedButton : Button
    {
        bool hover, pressed;

        protected override void OnMouseEnter(EventArgs e) { hover = true; base.OnMouseEnter(e); Invalidate(); }
        protected override void OnMouseLeave(EventArgs e) { hover = false; base.OnMouseLeave(e); Invalidate(); }
        protected override void OnMouseDown(MouseEventArgs e) { pressed = e.Button == MouseButtons.Left; base.OnMouseDown(e); Invalidate(); }
        protected override void OnMouseUp(MouseEventArgs e) { pressed = false; base.OnMouseUp(e); Invalidate(); }
        protected override void OnKeyDown(KeyEventArgs e) { if (e.KeyCode == Keys.Space) pressed = true; base.OnKeyDown(e); Invalidate(); }
        protected override void OnKeyUp(KeyEventArgs e) { pressed = false; base.OnKeyUp(e); Invalidate(); }
        protected override void OnLostFocus(EventArgs e) { pressed = false; base.OnLostFocus(e); Invalidate(); }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.Clear(Parent.BackColor);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            float scale = g.DpiX / 96f;
            float stroke = Math.Max(1f, scale);
            // Draw the stroke inside the control, following the same curve as the fill.
            float inset = stroke / 2f;
            var bounds = new RectangleF(inset, inset, Width - stroke - 1, Height - stroke - 1);
            Color fill = BackColor;
            if (Enabled && (hover || pressed))
                fill = BackColor == Color.White ? (pressed ? Color.FromArgb(216, 238, 231) : Wash)
                    : (pressed ? ControlPaint.Dark(BackColor) : ControlPaint.Light(BackColor, .12f));
            using (var shape = Artwork.Rounded(bounds, 9 * scale))
            using (var brush = new SolidBrush(fill))
            using (var pen = new Pen(FlatAppearance.BorderSize == 0 ? fill : FlatAppearance.BorderColor, stroke))
            {
                g.FillPath(brush, shape);
                g.DrawPath(pen, shape);
            }
            TextRenderer.DrawText(g, Text, Font, ClientRectangle, Enabled ? ForeColor : Muted,
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
            if (Focused && ShowFocusCues)
                ControlPaint.DrawFocusRectangle(g, Rectangle.Inflate(ClientRectangle, -6, -6), ForeColor, fill);
        }
    }

    string T(string en, string ru) { return russian ? ru : en; }

    void Place(Control parent, Control control, int x, int y, int w, int h)
    {
        parent.Controls.Add(control);
        control.SetBounds(x, y, w, h);
    }

    void TextBlock(Control parent, Label label, int x, int y, int w, int h, float size, Color color, bool bold)
    {
        Place(parent, label, x, y, w, h);
        label.UseMnemonic = false;
        label.Font = new Font("Segoe UI", size, bold ? FontStyle.Bold : FontStyle.Regular);
        label.ForeColor = color;
        label.BackColor = Color.Transparent;
    }

    void Command(Control parent, Button button, int x, int y, int w, int h, bool primary)
    {
        Place(parent, button, x, y, w, h);
        button.FlatStyle = FlatStyle.Flat;
        button.FlatAppearance.BorderSize = primary ? 0 : 1;
        button.FlatAppearance.BorderColor = Color.FromArgb(190, 211, 207);
        button.Font = new Font("Segoe UI", 10.5f, FontStyle.Bold);
        button.ForeColor = primary ? Color.White : Teal;
        button.BackColor = primary ? Teal : Color.White;
        button.Cursor = Cursors.Hand;
    }

    static void Round(Control c, int radius)
    {
        using (var shape = Artwork.Rounded(new RectangleF(0, 0, c.Width, c.Height), radius))
            c.Region = new Region(shape);
    }

    public WakeForm()
    {
        Text = "SwitchWake 0.4.10";
        Font = new Font("Segoe UI", 11);
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        BackColor = Color.White;
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        AutoScaleMode = AutoScaleMode.Dpi;
        AutoScaleDimensions = new SizeF(96, 96);
        ClientSize = new Size(916, 584);
        Place(this, rail, 0, 0, 244, 584);
        rail.BackColor = Ink;
        rail.Paint += DrawRail;
        Command(rail, language, 28, 509, 112, 36, false);
        language.BackColor = Ink;
        language.ForeColor = Color.White;
        language.FlatAppearance.BorderColor = Color.FromArgb(69, 90, 115);
        language.Click += delegate { russian = !russian; RenderStep(); };
        TextBlock(this, stepLabel, 288, 39, 580, 23, 10, Teal, true);
        TextBlock(this, title, 286, 70, 610, 53, 23, Ink, true);
        TextBlock(this, body, 289, 130, 575, 82, 11.5f, Muted, false);
        Place(this, card, 290, 217, 580, 174);
        card.BackColor = Wash;
        card.Paint += DrawSymbol;
        Round(card, 15);
        TextBlock(card, caption, 24, 18, 420, 26, 11, Ink, true);
        TextBlock(card, detail, 24, 49, 437, 53, 10.5f, Muted, false);
        detail.AutoEllipsis = true;
        Place(card, endpoint, 25, 56, 254, 34);
        endpoint.MaxDropDownItems = 6;
        Command(card, find, 291, 51, 162, 42, false);
        find.Click += delegate { FindSwitch(); };
        endpoint.Text = ReadEndpoint();
        endpoint.Font = new Font("Consolas", 15);
        FormClosing += delegate(object sender, FormClosingEventArgs e)
        {
            if (search != null) search.Cancel();
            if (busy) e.Cancel = true;
        };
        Place(card, address, 25, 57, 376, 34);
        address.Font = new Font("Consolas", 15);
        address.TextChanged += delegate { if (step == 1) CheckAddress(); };
        Command(card, action, 25, 110, 286, 42, false);
        Command(card, addressHelp, 25, 110, 233, 42, false);
        Command(card, importFile, 270, 110, 183, 42, false);
        addressHelp.Click += delegate { using (var dialog = AddressGuide()) dialog.ShowDialog(this); };
        importFile.Click += delegate { TryAction(Secondary); };
        Command(rail, diagnostics, 28, 452, 186, 38, false);
        diagnostics.BackColor = language.BackColor;
        diagnostics.ForeColor = language.ForeColor;
        diagnostics.FlatAppearance.BorderColor = language.FlatAppearance.BorderColor;
        diagnostics.Click += delegate { ShowDiagnostics(); };
        action.Click += delegate { TryAction(Secondary); };
        Place(card, confirm, 25, 108, 448, 48);
        confirm.ForeColor = Ink;
        confirm.CheckedChanged += delegate { if (step == 2) EnableNext(confirm.Checked && !installCompanion); };
        TextBlock(this, status, 290, 407, 580, 77, 10, Muted, false);
        status.AccessibleRole = AccessibleRole.StatusBar;
        status.AutoEllipsis = true;
        Place(this, new Panel { BackColor = Color.FromArgb(227, 234, 238) }, 244, 490, 672, 1);
        Command(this, back, 290, 514, 136, 46, false);
        Command(this, next, 616, 514, 254, 46, true);
        back.Click += delegate { if (step > 0) { step--; RenderStep(); } };
        next.Click += delegate { TryAction(Advance); };
        AcceptButton = next;
        RenderStep();
    }

    void DrawRail(object sender, PaintEventArgs e)
    {
        var g = e.Graphics;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.ScaleTransform(rail.Width / 244f, rail.Height / 584f);
        g.DrawImage(logo, 26, 35, 42, 42);
        using (var brand = new Font("Segoe UI", 21, FontStyle.Bold, GraphicsUnit.Pixel))
            g.DrawString("SwitchWake", brand, Brushes.White, 77, 40);
        string[] names = { T("Connection", "Подключение"), T("Controller", "Геймпад"),
            T("Install", "Установка"), T("Verify", "Проверка") };
        using (var mint = new SolidBrush(Mint))
        using (var faded = new SolidBrush(Color.FromArgb(179, 197, 217)))
        using (var badge = new SolidBrush(Color.FromArgb(31, 58, 77)))
        using (var line = new Pen(Color.FromArgb(63, 84, 106), 1.5f))
        using (var font = new Font("Segoe UI", 16, FontStyle.Bold, GraphicsUnit.Pixel))
        using (var centered = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center })
        {
            for (int i = 0; i < 4; ++i)
            {
                int y = 133 + i * 76;
                if (i == step)
                    using (var active = Artwork.Rounded(new RectangleF(14, y-13, 216, 58), 11))
                        g.FillPath(badge, active);
                if (i < 3) g.DrawLine(line, 47, y+35, 47, y+73);
                var circle = new RectangleF(31, y, 32, 32);
                if (i <= step) g.FillEllipse(mint, circle);
                else g.DrawEllipse(line, circle);
                g.DrawString(i < step ? "✓" : (i+1).ToString(), font, i <= step ? Brushes.Black : faded, circle, centered);
                g.DrawString(names[i], font, i == step ? Brushes.White : faded, 76, y+5);
            }
        }
    }

    void DrawSymbol(object sender, PaintEventArgs e)
    {
        var g = e.Graphics;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.ScaleTransform(card.Width / 580f, card.Height / 174f);
        using (var bg = new SolidBrush(Color.FromArgb(217, 241, 234)))
        using (var pen = new Pen(Teal, 3.5f) { LineJoin = LineJoin.Round, StartCap = LineCap.Round, EndCap = LineCap.Round })
        {
            g.FillEllipse(bg, 469, 38, 94, 94);
            if (step == 0)
            {
                g.DrawPolygon(pen, new[] {new Point(496, 71), new Point(509, 57), new Point(535, 57),
                    new Point(535, 112), new Point(496, 112)});
                for (int x = 512; x < 532; x += 8) g.DrawLine(pen, x, 65, x, 75);
                g.DrawLine(pen, 504, 102, 527, 102);
            }
            else if (step == 1)
            {
                using (var outline = Artwork.Rounded(new RectangleF(487, 69, 58, 33), 14)) g.DrawPath(pen, outline);
                g.DrawLine(pen, 496, 85, 508, 85);
                g.DrawLine(pen, 502, 79, 502, 91);
                g.DrawEllipse(pen, 526, 87, 2, 2);
                g.DrawEllipse(pen, 533, 80, 2, 2);
            }
            else if (step == 2)
            {
                g.DrawLine(pen, 516, 62, 516, 93);
                g.DrawLines(pen, new[] {new Point(504, 82), new Point(516, 94), new Point(528, 82)});
                g.DrawLines(pen, new[] {new Point(496, 96), new Point(496, 105), new Point(536, 105), new Point(536, 96)});
            }
            else g.DrawLines(pen, new[] {new Point(496, 86), new Point(510, 99), new Point(536, 71)});
        }
    }

    void EnableNext(bool enabled)
    {
        next.Enabled = enabled;
        next.BackColor = enabled ? Teal : Color.FromArgb(222, 231, 230);
    }

    void Message(string text, bool error)
    {
        status.Text = text;
        status.ForeColor = error ? Color.FromArgb(166, 47, 42) : Muted;
        if (error) EnableNext(false);
    }

    void CheckAddress()
    {
        try
        {
            WakePatch.Parse(address.Text);
            Message(T("Use the controller’s Public BLE address. A USB receiver alone cannot wake the Switch.",
                "Нужен адрес геймпада с пометкой Public. Один USB-приёмник консоль не разбудит."), false);
            EnableNext(true);
        }
        catch (FormatException)
        {
            Message(address.Text.Length == 0
                ? T("Example   A8:19:32:44:56:78\nSwitchWake saves peer.bin after setup. Use Import file only if you have a backup.",
                    "Пример   A8:19:32:44:56:78\nSwitchWake сохранит адрес в peer.bin при установке. Если есть копия на ПК, выбери «Из файла на ПК».")
                : T("Enter six pairs of digits or letters A–F, e.g. A8:19:32:44:56:78.",
                    "Введи шесть пар цифр или букв A–F, например A8:19:32:44:56:78."), address.Text.Length > 0);
            EnableNext(false);
        }
    }

    void RenderStep()
    {
        rail.Invalidate();
        card.Invalidate();
        language.Text = T("Русский", "English");
        back.Text = T("Back", "Назад");
        back.Visible = step > 0 && !installed;
        action.Visible = step == 0 || step == 3;
        addressHelp.Visible = importFile.Visible = step == 1;
        diagnostics.Visible = step == 0 && remote != null;
        diagnostics.Text = T("Diagnostics", "Диагностика");
        address.Visible = step == 1;
        find.Visible = endpoint.Visible = step == 0 && !checkedCard;
        find.Text = T("Find Switch", "Найти Switch");
        detail.Visible = step != 1 && (step != 0 || checkedCard);
        confirm.Visible = step == 2 && !installCompanion;
        stepLabel.Text = T("STEP " + (step+1) + " OF 4", "ШАГ " + (step+1) + " ИЗ 4");
        next.Text = T("Continue", "Продолжить");
        EnableNext(true);
        Message("", false);
        if (step == 0)
        {
            title.Text = T("Connect your Switch", "Подключи Switch");
            body.Text = T("Start the FTP server in DBI. On your home network, click Find Switch or enter the address shown in DBI.",
                "Подключи ПК и Switch к одной домашней сети. Запусти FTP в DBI. Нажми «Найти Switch» или введи адрес с экрана консоли.");
            caption.Text = endpoint.AccessibleName = T("DBI address, e.g. 192.168.1.20:5000", "Адрес из DBI, например 192.168.1.20:5000");
            detail.Text = root + (lastBoot.Length == 0 ? "" : T("\nLast module status  ", "\nСтатус модуля  ") + lastBoot);
            action.Text = T("Select SD card instead", "Выбрать SD-карту");
            if (checkedCard)
            {
                caption.Text = remote == null ? T("SD card selected", "Карта выбрана") : T("Connected via FTP", "Подключено по FTP");
                action.Text = T("Change connection", "Сменить подключение");
            }
            if (!checkedCard)
            {
                next.Text = T("Connect via FTP", "Подключиться по FTP");
                Message(T("Use a trusted network. FTP is unencrypted. Connecting checks MissionControl without writing files.",
                    "Используй домашнюю сеть. FTP передаёт данные без шифрования. При подключении мастер только проверит MissionControl и файлы на карте."), false);
            }
            else if (build.Length == 0)
                Message(T("Click Continue to choose a controller. SwitchWake checks Bluetooth at boot. Only the 20.1.0 Bluetooth build is supported.",
                    "Нажми «Продолжить», чтобы выбрать геймпад. SwitchWake проверит Bluetooth при загрузке. Поддерживается только сборка Bluetooth от 20.1.0."), false);
            else if (WakePatch.IsBluetooth23(build))
            {
                caption.Text = T("Bluetooth detected", "Сборка Bluetooth определена");
                detail.Text = "Horizon 23.x  /  " + (companion23
                    ? T("Stock patch found", "Штатный патч найден")
                    : T("Check the stock patch", "Проверь штатный патч"));
                Message(T("No wake profile for this build yet. MissionControl was left unchanged. Bluetooth ID ",
                    "Для этой сборки пока нет патча пробуждения. MissionControl оставлен без изменений. Bluetooth ID ") + build.Substring(0, 40), true);
            }
            else if (!WakePatch.Supported(build))
                Message(T("No compatible wake patch. Installation stopped. Bluetooth build ", "Для этой сборки пока нет патча. Установка остановлена. Bluetooth ID ") + build.Substring(0,40), true);
            else Message(T("Bluetooth build supported. Run SwitchWake Check again after any system update.",
                "Сборка Bluetooth подходит. После обновления системы запусти SwitchWake Check заново."), false);
        }
        else if (step == 1)
        {
            title.Text = T("Choose a controller", "Выбери геймпад");
            if (address.Items.Count == 0)
                body.Text = T("No saved address found. Install nRF Connect on Android to find nearby Bluetooth devices. Tap Scan, turn on the controller in Bluetooth mode and enter the address under its name.",
                    "Адрес на карте не найден. Установи на Android приложение nRF Connect для поиска Bluetooth-устройств. Нажми Scan, включи геймпад в режиме Bluetooth и введи адрес под его названием.");
            else
                body.Text = imported
                    ? T("Check the address imported from your file. You can select another entry or type an address.",
                        "Проверь адрес из выбранного файла. Можно выбрать другой адрес из списка или ввести его вручную.")
                    : T("These addresses come from SwitchWake or MissionControl files on the SD card. Choose your controller or enter its address manually.",
                        "Мастер нашёл адреса в файлах SwitchWake или MissionControl на SD-карте. Выбери геймпад из списка или введи адрес вручную.");
            caption.Text = address.AccessibleName = T("Public BLE address", "Публичный BLE-адрес");
            addressHelp.Text = T("How to find the address", "Как найти адрес?");
            importFile.Text = T("Import file", "Из файла на ПК");
            CheckAddress();
        }
        else if (step == 2)
        {
            title.Text = T("Install SwitchWake", "Установи SwitchWake");
            body.Text = T("Experimental. Installs a separate SwitchWake module and a Bluetooth wake patch. MissionControl and its settings stay intact.",
                "Экспериментальная версия. Мастер добавит отдельный модуль SwitchWake и патч Bluetooth. MissionControl и его настройки не изменятся.");
            caption.Text = BitConverter.ToString(WakePatch.Parse(address.Text)).Replace('-', ':');
            detail.Text = T("Destination  ", "Карта  ") + root + "\n" + T("Backup  ", "Копии  ") + "SwitchWake-backups";
            confirm.Text = T("I backed up my SD card and can restore it.", "Я сохранил копию SD и смогу её восстановить.");
            next.Text = remote != null ? T("Install via FTP", "Установить по FTP") : T("Install on SD", "Установить на SD");
            Message(installCompanion
                ? T("Stock Bluetooth patch missing or conflicting. Installation blocked. Check MissionControl.",
                    "Штатный патч Bluetooth отсутствует или конфликтует со SwitchWake. Установка заблокирована. Проверь MissionControl.")
                : remote != null ? T("Leave DBI open until verification finishes.", "Оставь FTP-сервер DBI включённым до конца проверки.")
                : T("Keep the card connected until verification finishes.", "Не извлекай карту до завершения проверки."), false);
            EnableNext(confirm.Checked && !installCompanion);
        }
        else
        {
            title.Text = T("Files verified", "Файлы проверены");
            body.Text = T("Safely eject the card and start Atmosphère. Wait three minutes. Turn off the controller and close the pairing screen before putting the Switch to sleep.",
                "Безопасно извлеки карту и запусти Atmosphère. Подожди три минуты. Выключи геймпад, закрой экран сопряжения и переведи Switch в сон.");
            caption.Text = T("Wake the console", "Разбуди консоль");
            detail.Text = T("Wait until the dock light goes out. Turn on the controller in BLE mode with HOME.",
                "Дождись, когда погаснет индикатор дока. Включи геймпад в режиме BLE кнопкой HOME.");
            action.Text = T("Verify card again", "Проверить SD ещё раз");
            if (remote != null)
            {
                body.Text = T("Stop FTP, close DBI and reboot into Atmosphère. Wait three minutes. Turn off the controller, close the pairing screen and put the Switch to sleep.",
                    "Останови FTP, закрой DBI и перезагрузи Switch в Atmosphère. Подожди три минуты. Выключи геймпад, закрой экран сопряжения и переведи консоль в сон.");
                action.Text = T("Verify via FTP again", "Ещё раз проверить по FTP");
            }
            next.Text = T("Finish", "Готово");
            Message(backup == "" ? T("Files already match. Nothing changed.", "Все файлы уже совпадают. Ничего не изменилось.")
                : T("Backup folder  ", "Резервная копия  ") + backup, false);
        }
    }

    void ReadCard(string path)
    {
        checkedCard = false;
        build = "";
        WakePatch.CheckCard(path);
        lastBoot = WakePatch.CardStatus(path);
        root = path;
        build = WakePatch.ReadBuild(path);
        companion23 = WakePatch.IsBluetooth23(build) && WakePatch.HasCompanion23(path);
        if (WakePatch.Allowed(build)) WakePatch.CheckInstallTarget(path);
        checkedCard = true;
        RenderStep();
    }

    Form AddressGuide()
    {
        var window = new Form {
            Text = addressHelp.Text, FormBorderStyle = FormBorderStyle.FixedDialog,
            StartPosition = FormStartPosition.CenterParent, BackColor = Color.White,
            MinimizeBox = false, MaximizeBox = false, ShowInTaskbar = false,
            AutoScaleMode = AutoScaleMode.Dpi, AutoScaleDimensions = new SizeF(96, 96),
            ClientSize = new Size(640, 590)
        };
        var titleLabel = new Label();
        TextBlock(window, titleLabel, 26, 18, 590, 34, 15, Ink, true);
        titleLabel.Text = T("First setup with an Android phone", "Первая настройка с телефоном Android");
        var instructions = new Label();
        TextBlock(window, instructions, 27, 61, 582, 211, 10.5f, Ink, false);
        instructions.Text = T(
            "1. Install nRF Connect for Mobile by Nordic Semiconductor. This BLE scanner lists nearby Bluetooth Low Energy devices.\n\n" +
            "2. Enable Bluetooth, allow nearby device access and tap Scan. Turn on the controller in Bluetooth mode near your phone.\n\n" +
            "3. Look for the new device. Turn the controller off and on to confirm its address stays the same. Enter the six pairs shown, e.g. A8:19:32:44:56:78. No pairing with the phone is needed.",
            "1. Установи nRF Connect for Mobile от Nordic Semiconductor. Это BLE-сканер, приложение для поиска устройств Bluetooth Low Energy рядом с телефоном.\n\n" +
            "2. Включи Bluetooth, разреши поиск устройств и нажми Scan. Включи геймпад в режиме Bluetooth рядом с телефоном.\n\n" +
            "3. Найди новое устройство. Выключи и включи геймпад ещё раз, чтобы сверить адрес. Введи шесть пар символов, например A8:19:32:44:56:78. Подключать геймпад к телефону не нужно.");
        var note = new Label();
        TextBlock(window, note, 27, 274, 582, 50, 10, Teal, true);
        note.Text = T("Only Public addresses work. Skip Random addresses. A stable address alone does not confirm the type.",
            "Нужен тип Public. Адрес типа Random не подходит. Если тип не виден, по совпадению цифр его определить нельзя.");
        var files = new Label();
        TextBlock(window, files, 26, 330, 590, 34, 14, Ink, true);
        files.Text = T("What the wizard reads from the Switch SD card", "Какие файлы мастер ищет на SD-карте Switch");
        var sources = new Label();
        TextBlock(window, sources, 27, 371, 585, 150, 10.5f, Ink, false);
        sources.Text = "sdmc:/" + WakePatch.Peer + "\n" +
            T("SwitchWake saves your chosen address here during installation.",
              "SwitchWake записывает выбранный адрес при установке.") +
            "\n\nsdmc:/" + WakePatch.LastDevice + "\n" +
            T("Some MissionControl BLE forks save this after a successful BLE connection with auto-connect enabled. Stock MissionControl 0.16.2 and USB receivers do not create it.",
              "Некоторые BLE-сборки MissionControl сохраняют адрес после подключения по BLE при включённом автоподключении. Штатный MissionControl 0.16.2 и USB-приёмник этот файл не создают.");
        var close = new RoundedButton();
        Command(window, close, 27, 530, 585, 42, true);
        close.Text = T("Back to controller", "Вернуться к выбору геймпада");
        close.DialogResult = DialogResult.Cancel;
        window.CancelButton = close;
        return window;
    }

    void Import(string path)
    {
        if (new FileInfo(path).Length > 24) throw new FormatException();
        var peers = WakePatch.Remembered(File.ReadAllBytes(path));
        address.Items.Clear();
        imported = true;
        address.Items.AddRange(peers);
        address.Text = peers.Length == 1 ? peers[0] : "";
        RenderStep();
        address.Focus();
        address.DroppedDown = peers.Length > 1;
    }

    static string ReadEndpoint()
    {
        try
        {
            var file = new FileInfo(AddressFile);
            if (file.Exists && file.Length <= 128) return DbiFtp.Normalize(File.ReadAllText(AddressFile));
        }
        catch (ArgumentException) { }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
        return "";
    }

    static bool RememberEndpoint(string host)
    {
        try
        {
            if (ReadEndpoint() != host) File.WriteAllText(AddressFile, host);
            return true;
        }
        catch (IOException) { return false; }
        catch (UnauthorizedAccessException) { return false; }
    }

    async void FindSwitch()
    {
        if (search != null) { search.Cancel(); return; }
        if (busy || checkedCard || step != 0) return;
        var previous = endpoint.Text;
        using (var pending = new CancellationTokenSource())
        {
            search = pending;
            endpoint.Enabled = action.Enabled = language.Enabled = false;
            EnableNext(false);
            find.Text = T("Stop", "Остановить");
            Message(T("Looking for FTP servers on port 5000. No login or file access.",
                "Ищу FTP-серверы на порту 5000. Файлы на консоли не открываю."), false);
            string[] results = null;
            try
            {
                results = await Task.Run(() => DbiDiscovery.Find(pending.Token));
            }
            catch (OperationCanceledException) { }
            catch (Exception)
            {
                if (!IsDisposed) Message(T("Search failed. Enter the address shown in DBI.",
                    "Поиск не удался. Введи адрес с экрана DBI."), false);
            }
            finally { search = null; }
            if (IsDisposed || Disposing) return;
            endpoint.Enabled = action.Enabled = language.Enabled = true;
            EnableNext(true);
            find.Text = T("Find Switch", "Найти Switch");
            if (pending.IsCancellationRequested)
            {
                Message(T("Search stopped.", "Поиск остановлен."), false);
                return;
            }
            if (results == null) return;
            endpoint.Items.Clear();
            endpoint.Items.AddRange(results);
            if (results.Length == 0)
            {
                endpoint.Text = previous;
                Message(T("No FTP server found. Keep DBI open and enter its address and port manually.",
                    "FTP-сервер не найден. Оставь DBI открытым и введи адрес и порт вручную."), false);
                return;
            }
            Message(T("Check the address against DBI before connecting. Other FTP servers can appear here.",
                "Сверь адрес с экраном DBI перед подключением. В списке могут быть и другие FTP-серверы."), false);
            if (results.Length == 1) endpoint.SelectedIndex = 0;
            else
            {
                endpoint.Text = "";
                endpoint.Focus();
                endpoint.DroppedDown = true;
            }
        }
    }

    async Task ConnectFtp()
    {
        string host = DbiFtp.Normalize(endpoint.Text);
        remote = await Task.Run(() => WakePatch.InspectFtp(host));
        endpoint.Text = host;
        bool saved = RememberEndpoint(host);
        root = "FTP " + host;
        lastBoot = remote.LastBoot;
        build = remote.Build;
        companion23 = remote.Companion23;
        checkedCard = true;
        RenderStep();
        if (!saved) status.Text += T(" Could not save the address beside the app.", " Не удалось сохранить адрес рядом с программой.");
    }

    async Task Secondary()
    {
        if (step == 0)
        {
            if (checkedCard)
            {
                checkedCard = imported = false;
                remote = null;
                address.Items.Clear();
                address.Text = "";
                RenderStep();
                return;
            }
            using (var dialog = new FolderBrowserDialog { ShowNewFolderButton = false, Description = action.Text })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                address.Items.Clear();
                address.Text = "";
                ReadCard(dialog.SelectedPath);
            }
        }
        else if (step == 1)
        {
            using (var dialog = new OpenFileDialog { Filter = "SwitchWake / MissionControl|peer.bin;ble_last_device.bin|BIN|*.bin" })
                if (dialog.ShowDialog(this) == DialogResult.OK) Import(dialog.FileName);
        }
        else
        {
            string peer = address.Text;
            if (remote != null) await Task.Run(() => WakePatch.VerifyFtp(remote.Endpoint, peer));
            else WakePatch.Verify(root, peer);
            RenderStep();
        }
    }

    void ShowDiagnostics()
    {
        if (busy || remote == null) return;
        using (var window = new Form())
        {
            window.Text = diagnostics.Text;
            window.FormBorderStyle = FormBorderStyle.FixedDialog;
            window.StartPosition = FormStartPosition.CenterParent;
            window.MinimizeBox = window.MaximizeBox = window.ShowInTaskbar = false;
            window.BackColor = Color.White;
            window.AutoScaleMode = AutoScaleMode.Dpi;
            window.AutoScaleDimensions = new SizeF(96, 96);
            window.ClientSize = new Size(540, 305);
            var heading = new Label();
            var instructions = new Label();
            TextBlock(window, heading, 24, 20, 490, 38, 16, Ink, true);
            TextBlock(window, instructions, 25, 68, 490, 102, 11, Muted, false);
            heading.Text = T("Bluetooth diagnostics", "Диагностика Bluetooth");
            instructions.Text = T("Optional. Send SwitchWake Check to the console or read a saved result. You can return to setup without running the check.",
                "Проверка необязательна. Можно отправить SwitchWake Check на консоль или прочитать сохранённый результат. Для продолжения установки достаточно закрыть это окно.");
            var send = new RoundedButton();
            var read = new RoundedButton();
            var close = new RoundedButton();
            Command(window, send, 25, 177, 235, 42, false);
            Command(window, read, 275, 177, 240, 42, false);
            Command(window, close, 25, 236, 490, 44, true);
            send.Text = T("Send checker", "Отправить утилиту");
            read.Text = T("Read result", "Прочитать результат");
            close.Text = T("Return to setup", "Вернуться к установке");
            close.DialogResult = DialogResult.Cancel;
            window.CancelButton = close;
            window.FormClosing += delegate(object sender, FormClosingEventArgs e) { e.Cancel = window.UseWaitCursor; };
            EventHandler transfer = async delegate(object sender, EventArgs args)
            {
                window.UseWaitCursor = true;
                send.Enabled = read.Enabled = close.Enabled = false;
                instructions.Text = T("Keep FTP running in DBI.", "Не выключай FTP в DBI.");
                try
                {
                    if (sender == send)
                    {
                        await Task.Run(() => WakePatch.ExportCheckFtp(remote));
                        instructions.Text = T("Sent. To run the check, close DBI, open SwitchWake Check in Homebrew Menu, then restart FTP and click Read result. You can also return to setup now.",
                            "Утилита отправлена. Для проверки закрой DBI, запусти SwitchWake Check в Homebrew Menu, снова включи FTP и прочитай результат. Можно сразу вернуться к установке.");
                    }
                    else
                    {
                        await ConnectFtp();
                        instructions.Text = build.Length == 0
                            ? T("No result yet. You can return to setup.", "Результата пока нет. Можно вернуться к установке.")
                            : (WakePatch.Supported(build) ? T("Supported", "Сборка поддерживается") : T("Unsupported", "Сборка не поддерживается")) + "\n" + build.Substring(0, 40);
                    }
                }
                catch (Exception ex) { instructions.Text = T("Check FTP in DBI. ", "Проверь FTP в DBI. ") + ex.Message; }
                finally
                {
                    window.UseWaitCursor = false;
                    send.Enabled = read.Enabled = close.Enabled = true;
                }
            };
            send.Click += transfer;
            read.Click += transfer;
            window.ShowDialog(this);
        }
    }

    async Task Advance()
    {
        if (step == 0)
        {
            if (!checkedCard) { await ConnectFtp(); return; }
            if (!WakePatch.Allowed(build)) return;
            if (!imported)
            {
                var saved = remote == null ? WakePatch.CardAddresses(root) : remote.Addresses;
                string current = address.Text;
                address.Items.Clear();
                address.Items.AddRange(saved);
                address.Text = current == "" && saved.Length == 1 ? saved[0] : current;
            }
            step = 1;
            RenderStep();
            address.Focus();
        }
        else if (step == 1)
        {
            WakePatch.Parse(address.Text);
            confirm.Checked = false;
            if (remote != null) installCompanion = remote.InstallCompanion;
            else
            {
                WakePatch.CheckInstallTarget(root);
                installCompanion = WakePatch.NeedsCompanion(root);
            }
            step = 2;
            RenderStep();
        }
        else if (step == 2 && confirm.Checked)
        {
            string peer = address.Text;
            backup = remote == null ? WakePatch.Install(root, peer, installCompanion)
                : await Task.Run(() => WakePatch.InstallFtp(remote, peer));
            installed = true;
            step = 3;
            RenderStep();
        }
        else if (step == 3) BeginInvoke(new Action(Close));
    }

    async void TryAction(Func<Task> operation)
    {
        if (busy || search != null) return;
        bool network = (remote != null && (step == 2 || step == 3)) || (step == 0 && operation == Advance);
        busy = true;
        card.Enabled = back.Enabled = diagnostics.Enabled = language.Enabled = false;
        if (network)
        {
            UseWaitCursor = true;
            EnableNext(false);
            Message(T("Transferring data. Leave the DBI FTP server running.", "Идёт обмен данными. Не выключай FTP-сервер DBI."), false);
        }
        try { await operation(); }
        catch (Exception ex)
        {
            if (step == 0) { checkedCard = false; remote = null; RenderStep(); }
            if (step == 2) confirm.Checked = false;
            Message(step == 1 && ex is FormatException ? T("Check the address or enter it manually.", "Проверь адрес или введи его вручную.")
                : network ? T("Check the DBI address and FTP server. ", "Проверь адрес и FTP-сервер в DBI. ") + ex.Message
                : T("Check the card and file. ", "Проверь карту и файл. ") + ex.Message, true);
            if (step == 0) EnableNext(true);
            if (step == 3)
            {
                title.Text = T("Check failed", "Проверка не пройдена");
                body.Text = network ? T("Restart FTP in DBI and verify before rebooting.", "Запусти FTP в DBI и повтори проверку до перезагрузки.") : T("Reconnect the card and verify it again before booting. If the issue persists, restore the backup.",
                    "Подключи карту и повтори проверку перед запуском консоли. Если ошибка повторится, восстанови копию.");
                caption.Text = T("Backup", "Резервная копия");
                detail.Text = backup;
                EnableNext(true);
            }
            if (step == 2) MessageBox.Show(this, ex.Message, T("Do not reboot. Restore your backup.", "Не перезагружай консоль. Восстанови копию."), MessageBoxButtons.OK, MessageBoxIcon.Error);
        }
        finally
        {
            busy = UseWaitCursor = false;
            card.Enabled = back.Enabled = diagnostics.Enabled = language.Enabled = true;
        }
    }

    [STAThread]
    public static void Main()
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new WakeForm());
    }
}
