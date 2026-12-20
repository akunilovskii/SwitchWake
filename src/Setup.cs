using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

public static partial class WakePatch
{
    public const string Bluetooth23 = "064521C83399E09105D9A190688BF8B8C2C7F17C";
    public const string BundledHash = "f89c62b5a1998048e3b1df4ccc918e4a82670393b753f0bbad2796257bd3a570";
    const string Settings = "config/MissionControl/missioncontrol.ini";
    const string CheckFile = "switch/SwitchWakeCheck.nro";
    const string Report = "switch/SwitchWake.build";
    const string CheckHash = "1acab467c40b4eb8eea0c9a9ada88b2a059d098b01e235e51845c905845c9f65";

    public static string ReadBuild(string root)
    {
        string path = Path.Combine(root, Report);
        if (!File.Exists(path)) return "";
        if (new FileInfo(path).Length != 64) throw new InvalidDataException(path);
        string id = File.ReadAllText(path).ToUpperInvariant();
        if (!Regex.IsMatch(id, @"\A[0-9A-F]{64}\z")) throw new InvalidDataException(path);
        return id;
    }

    public static bool Supported(string id)
    {
        return id == BuildId.PadRight(64, '0');
    }

    public static void CheckCard(string root)
    {
        if (!File.Exists(Path.Combine(root, Module))) throw new FileNotFoundException(Path.Combine(root, Module));
        string flag = Path.Combine(root, Path.GetDirectoryName(Module), "flags/boot2.flag");
        if (!File.Exists(flag)) throw new FileNotFoundException(flag);
    }

    public static bool IsBluetooth23(string id)
    {
        return id == Bluetooth23.PadRight(64, '0');
    }

    public static bool HasCompanion23(string root)
    {
        string path = Path.Combine(root, Patches, "bluetooth_patches", Bluetooth23 + ".ips");
        if (!File.Exists(path)) return false;
        try { ReadRanges(File.ReadAllBytes(path)); return true; }
        catch (InvalidDataException) { return false; }
    }

    // Compare IPS32 records in file coordinates, including the NSO header.
    static List<Tuple<long, long>> ReadRanges(byte[] data)
    {
        int end = data.Length - 4;
        if (end <= 5 || Encoding.ASCII.GetString(data, 0, 5) != "IPS32" ||
            Encoding.ASCII.GetString(data, end, 4) != "EEOF") throw new InvalidDataException("IPS32");
        var ranges = new List<Tuple<long, long>>();
        int i = 5;
        while (i < end)
        {
            if (end - i < 6) throw new InvalidDataException("IPS32");
            long start = ((long)data[i] << 24) | ((long)data[i+1] << 16) | ((long)data[i+2] << 8) | data[i+3];
            int size = (data[i+4] << 8) | data[i+5];
            i += 6;
            if (size == 0)
            {
                if (end - i < 3) throw new InvalidDataException("IPS32");
                size = (data[i] << 8) | data[i+1];
                i += 3;
            }
            else
            {
                if (size > end - i) throw new InvalidDataException("IPS32");
                i += size;
            }
            if (size == 0 || start < 0x100 || start + size > 0x100000000L)
                throw new InvalidDataException("IPS32");
            ranges.Add(Tuple.Create(start, start + size));
        }
        return ranges;
    }

    public static bool NeedsCompanion(string root)
    {
        string path = Path.Combine(root, Companion);
        if (!File.Exists(path)) return true;
        return Overlaps(File.ReadAllBytes(path), path);
    }

    static bool Overlaps(byte[] bytes, string path)
    {
        var wake = ReadRanges(Resource("template", TemplateHash));
        try
        {
            return ReadRanges(bytes).Any(a =>
                wake.Any(b => a.Item1 < b.Item2 && b.Item1 < a.Item2));
        }
        catch (InvalidDataException) { throw new InvalidDataException(path); }
    }

    // A companion file identifies the installed patch set, never the active Bluetooth module.
    public static void CheckInstallTarget(string root)
    {
        CheckCard(root);
        if (!Supported(ReadBuild(root))) throw new InvalidDataException(Report);
        string companion = Path.GetFullPath(Path.Combine(root, Companion));
        if (!Directory.Exists(Path.Combine(root, Patches))) return;
        foreach (string directory in Directory.GetDirectories(Path.GetFullPath(Path.Combine(root, Patches))))
        {
            string candidate = Path.Combine(directory, BuildId + ".ips");
            if (File.Exists(candidate) && !candidate.Equals(companion, StringComparison.OrdinalIgnoreCase)
                && !candidate.Equals(Path.GetFullPath(Path.Combine(root, Patch)), StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException(candidate);
        }
    }

    public static void ExportCheck(string root)
    {
        CheckCard(root);
        var data = Resource("check", CheckHash);
        ProcessFile(root, CheckFile, data, File.Exists(Path.Combine(root, CheckFile)));
    }

    public static byte[] Configure(byte[] original)
    {
        // Refuse ambiguous files and non-UTF8 input rather than corrupt unrelated options.
        string text = new UTF8Encoding(false, true).GetString(original);
        string bom = text.StartsWith("\uFEFF", StringComparison.Ordinal) ? "\uFEFF" : "";
        string nl = text.Contains("\r\n") ? "\r\n" : "\n";
        var lines = text.Substring(bom.Length).TrimEnd('\r', '\n').Replace("\r\n", "\n").Split('\n').ToList();
        int start = -1, end = lines.Count;
        for (int i = 0; i < lines.Count; i++)
        {
            string line = lines[i].Split(';', '#')[0].Trim();
            if (line.Equals("[ble]", StringComparison.OrdinalIgnoreCase))
            {
                if (start >= 0) throw new InvalidDataException("Duplicate [ble]");
                start = i;
            }
            else if (start >= 0 && line.StartsWith("[") && end == lines.Count) end = i;
        }
        if (start < 0)
        {
            lines.Add("[ble]");
            end = lines.Count;
        }
        else
        {
            for (int i = end - 1; i > start; --i)
                if (Regex.IsMatch(lines[i], @"^\s*(enable|sleep_connect_wake|auto_connect)\s*=", RegexOptions.IgnoreCase))
                {
                    lines.RemoveAt(i);
                    end--;
                }
        }
        lines.InsertRange(end, new[] {"enable=true", "sleep_connect_wake=true", "auto_connect=false"});
        return Encoding.UTF8.GetBytes(bom + string.Join(nl, lines).TrimEnd('\r', '\n') + nl);
    }

    public static string Install(string root, string address, bool installCompanion)
    {
        CheckInstallTarget(root);
        var peer = Parse(address);
        var files = new Dictionary<string, byte[]> {
            { Peer, peer }, { Patch, Encode(Resource("template", TemplateHash), peer) },
            { Settings, null }, { Module, Resource("module", ModuleHash) }
        };
        if (NeedsCompanion(root) != installCompanion) throw new IOException(Path.Combine(root, Companion));
        if (installCompanion) files.Add(Companion, Resource("companion", BundledHash));
        string backup = Path.Combine(root, "SwitchWake-backups", DateTime.Now.ToString("yyyyMMdd-HHmmss-fff"));
        var originals = new Dictionary<string, byte[]>();
        foreach (var name in files.Keys)
        {
            string path = Path.Combine(root, name);
            if (!File.Exists(path)) continue;
            byte[] bytes = File.ReadAllBytes(path);
            originals.Add(name, bytes);
        }
        files[Settings] = Configure(originals.ContainsKey(Settings) ? originals[Settings] : new byte[0]);
        foreach (var item in originals) ProcessFile(backup, item.Key, item.Value, false);
        try
        {
            // Activate the new module last. Keep non-conflicting companion files intact.
            foreach (var name in new[] { Companion, Peer, Patch, Settings, Module })
            {
                if (!files.ContainsKey(name)) continue;
                string path = Path.Combine(root, name);
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                File.WriteAllBytes(path, files[name]);
                ProcessFile(root, name, files[name], true);
            }
            Verify(root, address);
        }
        catch (IOException ex) { throw new IOException(ex.Message + Environment.NewLine + backup, ex); }
        catch (UnauthorizedAccessException ex) { throw new IOException(ex.Message + Environment.NewLine + backup, ex); }
        return backup;
    }

    public static void Verify(string root, string address)
    {
        CheckInstallTarget(root);
        if (NeedsCompanion(root)) throw new InvalidDataException(Path.Combine(root, Companion));
        CheckConfig(root);
        var peer = Parse(address);
        ProcessFile(root, Peer, peer, true);
        ProcessFile(root, Patch, Encode(Resource("template", TemplateHash), peer), true);
        ProcessFile(root, Module, Resource("module", ModuleHash), true);
    }
}
