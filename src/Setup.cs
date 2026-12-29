using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Security.Cryptography;
using System.Text.RegularExpressions;

public static partial class WakePatch
{
    public const string Bluetooth23 = "064521C83399E09105D9A190688BF8B8C2C7F17C";
    public const string BundledHash = "f89c62b5a1998048e3b1df4ccc918e4a82670393b753f0bbad2796257bd3a570";
    const string CheckFile = "switch/SwitchWakeCheck.nro";
    const string Report = "switch/SwitchWake.build";
    const string CheckHash = "1acab467c40b4eb8eea0c9a9ada88b2a059d098b01e235e51845c905845c9f65";

    internal const string LastDevice = "config/MissionControl/ble_last_device.bin";

    internal static string[] SavedAddresses(Func<string, byte[]> read)
    {
        var addresses = new List<string>();
        foreach (var name in new[] { Peer, LastDevice })
        {
            var data = read(name);
            if (data == null || (name == Peer && data.Length != 6)) continue;
            try { addresses.AddRange(Remembered(data)); }
            catch (FormatException) { } // An invalid record must not hide the other source.
        }
        return addresses.Distinct().ToArray();
    }

    public static string[] CardAddresses(string root)
    {
        return SavedAddresses(name =>
        {
            var file = new FileInfo(Path.Combine(root, name));
            return file.Exists && file.Length <= 24 ? File.ReadAllBytes(file.FullName) : null;
        });
    }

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
        if (!Allowed(ReadBuild(root))) throw new InvalidDataException(Report);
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

    // With no optional checker report, the module validates the active build at boot.
    public static bool Allowed(string id) { return id == "" || Supported(id); }

    static readonly string[] Order = { Peer, Patch, Fingerprint, WakeModule, Boot };

    static Dictionary<string, byte[]> Payload(string address)
    {
        var peer = Parse(address);
        var patch = Encode(Resource("template", TemplateHash), peer);
        using (var hash = SHA256.Create())
            return new Dictionary<string, byte[]> {
                { Peer, peer }, { Patch, patch },
                { Fingerprint, hash.ComputeHash(patch.Concat(peer).ToArray()) },
                { WakeModule, Resource("module", ModuleHash) }, { Boot, new byte[0] }
            };
    }

    public static string LastStatus(byte[] bytes)
    {
        if (bytes == null || bytes.Length > 80) return "";
        string value = Encoding.ASCII.GetString(bytes).Trim();
        return Regex.IsMatch(value, @"\A[a-z-]+ 0x[0-9a-f]+\z") ? value : "";
    }

    public static string CardStatus(string root)
    {
        string path = Path.Combine(root, Status);
        return File.Exists(Path.Combine(root, WakeModule)) && File.Exists(path) && new FileInfo(path).Length <= 80
            ? LastStatus(File.ReadAllBytes(path)) : "";
    }

    static void CheckOwnership(Func<string, byte[]> read)
    {
        var stock = read(Module);
        if (stock == null || stock.Length == 0 || Digest(stock) == LegacyHash || read(LegacyPeer) != null)
            throw new InvalidDataException("Restore stock MissionControl first / Верни штатный MissionControl");
        var existing = read(WakeModule);
        if (existing != null)
        {
            string hash = Digest(existing);
            if (hash != ModuleHash && hash != WakeLoop4Hash && hash != HistoryModuleHash && hash != Module051Hash &&
                hash != Module049Hash && hash != Module048Hash && hash != Module047Hash &&
                hash != Module046Hash && hash != Module045Hash && hash != PreviousModuleHash)
                throw new InvalidDataException(WakeModule);
        }
        if (existing == null && read(Status) != null) throw new InvalidDataException(Status);
        var previous = read(Peer);
        if (previous == null)
        {
            foreach (string name in Order)
                if (read(name) != null) throw new InvalidDataException(name);
            return;
        }
        var expected = Payload(BitConverter.ToString(previous));
        // Only these known modules share the same peer and IPS format.
        if (existing != null) expected[WakeModule] = existing;
        foreach (string name in Order)
        {
            var bytes = read(name);
            if (bytes == null || !bytes.SequenceEqual(expected[name])) throw new InvalidDataException(name);
        }
    }

    static byte[] Manifest(Dictionary<string, byte[]> originals)
    {
        return Encoding.UTF8.GetBytes(string.Join("\n", Order.Select(n =>
            (originals[n] == null ? "new " : "saved ") + n)) + "\n");
    }

    public static string Install(string root, string address, bool installCompanion)
    {
        CheckInstallTarget(root);
        if (NeedsCompanion(root) || installCompanion) throw new InvalidDataException(Companion);
        Func<string, byte[]> read = n => File.Exists(Path.Combine(root, n)) ? File.ReadAllBytes(Path.Combine(root, n)) : null;
        CheckOwnership(read);
        var files = Payload(address);
        var originals = Order.ToDictionary(n => n, read);
        var changes = Order.Where(n => originals[n] == null || !originals[n].SequenceEqual(files[n])).ToArray();
        if (changes.Length == 0) return "";
        string backup = Path.Combine(root, "SwitchWake-backups", DateTime.Now.ToString("yyyyMMdd-HHmmss-fff"));
        ProcessFile(backup, "manifest.txt", Manifest(originals), false);
        foreach (var name in Order)
            if (originals[name] != null) ProcessFile(backup, name, originals[name], false);
        try
        {
            foreach (var name in changes)
            {
                string path = Path.Combine(root, name);
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                if (originals[name] == null) ProcessFile(root, name, files[name], false);
                else
                {
                    ProcessFile(root, name, originals[name], true);
                    File.WriteAllBytes(path, files[name]);
                    ProcessFile(root, name, files[name], true);
                }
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
        if (NeedsCompanion(root)) throw new InvalidDataException(Companion);
        CheckOwnership(n => File.Exists(Path.Combine(root, n)) ? File.ReadAllBytes(Path.Combine(root, n)) : null);
        foreach (var file in Payload(address)) ProcessFile(root, file.Key, file.Value, true);
    }
}
