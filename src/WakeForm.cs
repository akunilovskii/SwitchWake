using System;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Windows.Forms;

public sealed class WakeForm : Form
{
    readonly ComboBox address = new ComboBox();
    readonly Button create = new Button();
    readonly Button verify = new Button();
    readonly Label status = new Label();
    readonly TableLayoutPanel grid = new TableLayoutPanel();

    static string T(string en, string ru)
    {
        return CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "ru" ? ru : en;
    }

    void Add(Control control, int top)
    {
        control.Margin = new Padding(0, top, 0, 0);
        control.AutoSize = true;
        control.Anchor = AnchorStyles.Left | AnchorStyles.Right;
        grid.Controls.Add(control, 0, grid.RowCount++);
    }

    Label Note(string text, int top)
    {
        var label = new Label { Text = text, ForeColor = Color.FromArgb(61, 76, 89), UseMnemonic = false };
        Add(label, top);
        return label;
    }

    public WakeForm()
    {
        Text = "SwitchWake";
        Font = new Font("Segoe UI", 10);
        AutoScaleMode = AutoScaleMode.Dpi;
        AutoScaleDimensions = new SizeF(96, 96);
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = Color.White;
        ClientSize = new Size(560, 440);
        MinimumSize = new Size(430, 365);
        AutoScroll = true;
        grid.ColumnCount = 1;
        grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        grid.Padding = new Padding(26, 20, 26, 24);
        grid.AutoSize = true;
        grid.AutoSizeMode = AutoSizeMode.GrowAndShrink;
        grid.Dock = DockStyle.Top;
        Controls.Add(grid);

        Color accent = Color.FromArgb(0, 98, 91);
        Note("SWITCH 1   /   HORIZON 20.1.0   /   MISSIONCONTROL", 0).ForeColor = accent;
        Note(T("Wake controller", "Геймпад для пробуждения"), 8).Font = new Font(Font.FontFamily, 17, FontStyle.Bold);
        Note(T("Use the stable public BLE address. Random addresses, Bluetooth Classic and USB receivers are unsupported.",
               "Нужен постоянный публичный BLE-адрес. Случайные адреса, Bluetooth Classic и USB-приёмники не поддерживаются."), 6);
        address.AccessibleName = T("Public BLE address", "Публичный BLE-адрес");
        Note(address.AccessibleName, 18);
        address.Font = new Font("Consolas", 14);
        Add(address, 5);
        var sources = new FlowLayoutPanel { AutoSizeMode = AutoSizeMode.GrowAndShrink };
        sources.Controls.Add(new Label { AutoSize = true, Text = "A8:19:32:44:56:78", ForeColor = Color.DimGray });
        var import = new LinkLabel { AutoSize = true, LinkColor = accent,
            Text = T("Load from MissionControl", "Загрузить из MissionControl") };
        import.LinkClicked += delegate { LoadAddresses(); };
        sources.Controls.Add(import);
        Add(sources, 6);

        var actions = new FlowLayoutPanel { AutoSizeMode = AutoSizeMode.GrowAndShrink };
        create.Text = T("Create files", "Создать файлы");
        verify.Text = T("Check SD card", "Проверить SD");
        foreach (var button in new[] { create, verify })
        {
            button.AutoSize = true;
            button.Padding = new Padding(12, 6, 12, 6);
            button.Margin = new Padding(0, 0, 10, 6);
            button.FlatStyle = FlatStyle.Flat;
            actions.Controls.Add(button);
        }
        create.BackColor = accent;
        create.ForeColor = Color.White;
        verify.ForeColor = accent;
        Add(actions, 18);
        Add(status, 8);
        status.UseMnemonic = false;
        status.AccessibleRole = AccessibleRole.StatusBar;
        address.TextChanged += delegate { ValidateInput(); };
        create.Click += delegate { Run(false); };
        verify.Click += delegate { Run(true); };
        AcceptButton = create;
        ValidateInput();
    }

    void LoadAddresses()
    {
        using (var dialog = new OpenFileDialog { Filter = "MissionControl|ble_last_device.bin|BIN|*.bin" })
        {
            if (dialog.ShowDialog(this) != DialogResult.OK) return;
            try
            {
                if (new FileInfo(dialog.FileName).Length > 24) throw new FormatException();
                string[] values = WakePatch.Remembered(File.ReadAllBytes(dialog.FileName));
                address.Items.Clear();
                address.Items.AddRange(values);
                address.Text = values.Length == 1 ? values[0] : "";
                address.Focus();
                address.DroppedDown = values.Length > 1;
            }
            catch (Exception)
            {
                address.Items.Clear();
                address.Text = "";
                status.ForeColor = Color.Maroon;
                status.Text = T("Choose a readable ble_last_device.bin with 1 to 4 addresses.",
                    "Выберите доступный файл ble_last_device.bin с 1-4 адресами.");
            }
        }
    }

    void ValidateInput()
    {
        bool valid = false;
        try { WakePatch.Parse(address.Text); valid = true; }
        catch (FormatException) { }
        create.Enabled = verify.Enabled = valid;
        bool invalid = !valid && address.Text.Length > 0;
        status.ForeColor = invalid ? Color.Maroon : Color.DimGray;
        status.Text = invalid ? T("Enter all six pairs of hexadecimal digits.", "Введите шесть пар шестнадцатеричных цифр.")
            : T("Create a new folder on your PC. Back up your SD card and follow the guide before copying. The SD check is read-only.",
                "Создайте папку на ПК. Перед копированием сохраните резервную копию SD и прочитайте инструкцию. Проверка SD только читает файлы.");
    }

    void Run(bool check)
    {
        using (var dialog = new FolderBrowserDialog())
        {
            dialog.Description = check ? T("Select the SD card root", "Выберите корень SD")
                : T("Select a folder on your PC", "Выберите папку на ПК");
            dialog.ShowNewFolderButton = !check;
            if (dialog.ShowDialog(this) != DialogResult.OK) return;
            try
            {
                string result = WakePatch.Process(dialog.SelectedPath, address.Text, check);
                status.ForeColor = Color.DarkGreen;
                status.Text = check ? T("Files and required BLE options match. Confirm Horizon 20.1.0 on the console.",
                    "Файлы и настройки BLE совпадают. Проверьте версию Horizon 20.1.0 на консоли.")
                    : T("Files ready in ", "Файлы готовы в ") + result;
            }
            catch (Exception error)
            {
                status.ForeColor = Color.Maroon;
                status.Text = T("Check the file or folder. ", "Проверьте файл или папку. ") + error.Message;
            }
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
