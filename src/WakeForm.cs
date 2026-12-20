using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Windows.Forms;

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
    readonly Button back = new Button(), next = new Button(), action = new Button(), language = new Button();
    readonly ComboBox address = new ComboBox();
    readonly CheckBox confirm = new CheckBox();
    readonly Bitmap logo = Artwork.Logo(96);
    bool russian = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "ru";
    int step;
    string root = "", build = "", backup = "";
    bool companion23;
    bool checkedCard, exported, installed;

    sealed class Canvas : Panel
    {
        public Canvas() { DoubleBuffered = true; }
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
        button.Resize += delegate { Round(button, 9); };
        Round(button, 9);
    }

    static void Round(Control c, int radius)
    {
        using (var shape = Artwork.Rounded(new RectangleF(0, 0, c.Width, c.Height), radius))
            c.Region = new Region(shape);
    }

    public WakeForm()
    {
        Text = "SwitchWake";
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
        Place(card, address, 25, 57, 376, 34);
        address.Font = new Font("Consolas", 15);
        address.TextChanged += delegate { if (step == 1) CheckAddress(); };
        Command(card, action, 25, 110, 286, 42, false);
        action.Click += delegate { TryAction(Secondary); };
        Place(card, confirm, 25, 108, 448, 48);
        confirm.ForeColor = Ink;
        confirm.CheckedChanged += delegate { if (step == 2) EnableNext(confirm.Checked); };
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
        string[] names = { T("SD card", "Карта памяти"), T("Controller", "Геймпад"),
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
            Message(T("Check the address type in a BLE scanner. A stable address alone is not proof of a public address.",
                "В BLE-сканере проверь тип адреса. Нужен Public. По самим цифрам определить тип нельзя."), false);
            EnableNext(true);
        }
        catch (FormatException)
        {
            Message(T("Example   A8:19:32:44:56:78", "Пример   A8:19:32:44:56:78"), address.Text.Length > 0);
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
        action.Visible = step != 2;
        address.Visible = step == 1;
        detail.Visible = step != 1;
        confirm.Visible = step == 2;
        stepLabel.Text = T("STEP " + (step+1) + " OF 4", "ШАГ " + (step+1) + " ИЗ 4");
        next.Text = T("Continue", "Продолжить");
        EnableNext(true);
        Message("", false);
        if (step == 0)
        {
            title.Text = T("Connect your SD card", "Подключи карту памяти");
            body.Text = T("Back up your Switch SD card on your PC. Select the top folder containing atmosphere and config. MissionControl must already be installed.",
                "Сохрани копию карты Switch на ПК. Выбери корень карты, где находятся папки atmosphere и config. На карте уже должен быть установлен MissionControl.");
            caption.Text = checkedCard ? T("SD card selected", "Карта выбрана") : T("Switch SD card", "Карта памяти Switch");
            detail.Text = checkedCard ? root : T("Select the drive itself, for example E:\\", "Выбери сам диск, например E:\\");
            action.Text = checkedCard ? T("Choose another card", "Выбрать другую карту") : T("Select SD card", "Выбрать карту");
            if (!checkedCard)
            {
                Message(T("Start with MissionControl 0.16.2. No files will change when you select the card.",
                    "Нужен MissionControl 0.16.2. При выборе карты программа только проверит файлы."), false);
                EnableNext(false);
            }
            else if (build.Length == 0)
            {
                next.Text = exported ? T("Read result", "Прочитать результат") : T("Save checker to SD", "Записать проверку на SD");
                Message(exported ? T("Safely eject the card. Run SwitchWake Check from Homebrew Menu. Turn off the Switch, reconnect the card here and read the result.",
                    "Извлеки карту безопасно. На Switch открой Homebrew Menu и запусти SwitchWake Check. Выключи консоль, верни карту в ПК и нажми «Прочитать результат».")
                    : T("First, save SwitchWake Check to your card. It reads the active Bluetooth build on the Switch. MissionControl stays unchanged.",
                    "Сначала запиши на карту SwitchWake Check. Он определит сборку Bluetooth на консоли. Файлы MissionControl останутся без изменений."), false);
            }
            else if (WakePatch.IsBluetooth23(build))
            {
                caption.Text = T("Bluetooth detected", "Сборка Bluetooth определена");
                detail.Text = "Horizon 23.x  /  " + (companion23
                    ? T("Stock patch verified", "Штатный патч проверен")
                    : T("Stock patch not verified", "Штатный патч не подтверждён"));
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
            body.Text = T("Select a saved controller or enter its public Bluetooth LE address. A USB receiver alone cannot wake the Switch.",
                "Выбери сохранённый геймпад из списка или введи его публичный BLE-адрес. USB-приёмник сам по себе консоль не разбудит.");
            caption.Text = address.AccessibleName = T("Public BLE address", "Публичный BLE-адрес");
            action.Text = T("Import from another file", "Загрузить из другого файла");
            CheckAddress();
        }
        else if (step == 2)
        {
            title.Text = T("Install SwitchWake", "Установи SwitchWake");
            body.Text = T("The app will back up the affected files, replace the MissionControl module, add a wake patch and update BLE settings. Automatic BLE reconnection for play will be disabled.",
                "Программа сохранит копии файлов, заменит модуль MissionControl, добавит патч и настроит BLE. Автоподключение по BLE для игры отключится.");
            caption.Text = BitConverter.ToString(WakePatch.Parse(address.Text)).Replace('-', ':');
            detail.Text = T("Destination  ", "Карта  ") + root + "\n" + T("Backup  ", "Копии  ") + "SwitchWake-backups";
            confirm.Text = T("I backed up my SD card and can restore it.", "Я сохранил копию SD и смогу её восстановить.");
            next.Text = T("Install on SD", "Установить на SD");
            Message(T("Keep the card connected until verification finishes.", "Не извлекай карту до завершения проверки."), false);
            EnableNext(confirm.Checked);
        }
        else
        {
            title.Text = T("Files verified", "Файлы проверены");
            body.Text = T("Safely eject the card and start Atmosphère. Wait one minute. Turn off the controller and close the pairing screen before putting the Switch to sleep.",
                "Безопасно извлеки карту и запусти Atmosphère. Подожди минуту. Выключи геймпад, закрой экран сопряжения и переведи Switch в сон.");
            caption.Text = T("Wake the console", "Разбуди консоль");
            detail.Text = T("Wait until the dock light goes out. Turn on the controller in BLE mode with HOME.",
                "Дождись, когда погаснет индикатор дока. Включи геймпад в режиме BLE кнопкой HOME.");
            action.Text = T("Verify card again", "Проверить SD ещё раз");
            next.Text = T("Finish", "Готово");
            Message(T("Backup folder  ", "Резервная копия  ") + backup, false);
        }
    }

    void ReadCard(string path)
    {
        checkedCard = false;
        build = "";
        WakePatch.CheckCard(path);
        root = path;
        build = WakePatch.ReadBuild(path);
        companion23 = WakePatch.IsBluetooth23(build) && WakePatch.HasCompanion23(path);
        if (WakePatch.Supported(build)) WakePatch.CheckInstallTarget(path);
        checkedCard = true;
        RenderStep();
    }

    void Import(string path)
    {
        if (new FileInfo(path).Length > 24) throw new FormatException();
        var peers = WakePatch.Remembered(File.ReadAllBytes(path));
        address.Items.Clear();
        address.Items.AddRange(peers);
        address.Text = peers.Length == 1 ? peers[0] : "";
        address.Focus();
        address.DroppedDown = peers.Length > 1;
    }

    void Secondary()
    {
        if (step == 0)
        {
            using (var dialog = new FolderBrowserDialog { ShowNewFolderButton = false, Description = action.Text })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                exported = false;
                address.Items.Clear();
                address.Text = "";
                ReadCard(dialog.SelectedPath);
            }
        }
        else if (step == 1)
        {
            using (var dialog = new OpenFileDialog { Filter = "MissionControl|ble_last_device.bin|BIN|*.bin" })
                if (dialog.ShowDialog(this) == DialogResult.OK) Import(dialog.FileName);
        }
        else
        {
            WakePatch.Verify(root, address.Text);
            RenderStep();
        }
    }

    void Advance()
    {
        if (step == 0)
        {
            if (!checkedCard) return;
            if (build.Length == 0)
            {
                if (!exported) { WakePatch.ExportCheck(root); exported = true; }
                ReadCard(root);
                return;
            }
            if (!WakePatch.Supported(build)) return;
            step = 1;
            RenderStep();
            string saved = Path.Combine(root, "config/MissionControl/ble_last_device.bin");
            if (address.Text == "" && File.Exists(saved)) Import(saved);
        }
        else if (step == 1)
        {
            WakePatch.Parse(address.Text);
            confirm.Checked = false;
            step = 2;
            RenderStep();
        }
        else if (step == 2 && confirm.Checked)
        {
            backup = WakePatch.Install(root, address.Text);
            installed = true;
            step = 3;
            RenderStep();
        }
        else if (step == 3) Close();
    }

    void TryAction(Action operation)
    {
        try { operation(); }
        catch (Exception ex)
        {
            if (step == 0) { checkedCard = false; RenderStep(); }
            if (step == 2) confirm.Checked = false;
            Message(step == 1 ? T("Check the address or enter it manually.", "Проверь адрес или введи его вручную.")
                : T("Check the card and file. ", "Проверь карту и файл. ") + ex.Message, true);
            if (step == 3)
            {
                title.Text = T("Check failed", "Проверка не пройдена");
                body.Text = T("Reconnect the card and verify it again before booting. If the issue persists, restore the backup.",
                    "Подключи карту и повтори проверку перед запуском консоли. Если ошибка повторится, восстанови копию.");
                caption.Text = T("Backup", "Резервная копия");
                detail.Text = backup;
                EnableNext(true);
            }
            if (step == 2) MessageBox.Show(this, ex.Message, T("Do not reboot. Restore your backup.", "Не перезагружай консоль. Восстанови копию."), MessageBoxButtons.OK, MessageBoxIcon.Error);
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
