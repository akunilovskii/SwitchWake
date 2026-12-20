using System.Collections.Generic;
using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.Text.RegularExpressions;

public static partial class WakePatch
{
    public const string BuildId = "532B667232B3992A0A3D007AA85E4944C4138D15";
    public const string TemplateHash = "11da1891ec74c021895d26d3845e7f7f2402dd0c355a0305d682859cabc342f6";
    public const string ModuleHash = "dfed0414ec5483b7eeb05587e67ba76784f3ba7c7c07bb6245e518d94bd35671";
    const string Patches = "atmosphere/exefs_patches/";
    const string Companion = Patches + "bluetooth_patches/" + BuildId + ".ips";
    const string Patch = Patches + "bluetooth_wake/" + BuildId + ".ips";
    const string Module = "atmosphere/contents/010000000000bd00/exefs.nsp";
    const string Peer = "config/MissionControl/ble_wake_peer.bin";

    public static string Digest(byte[] data)
    {
        using (var hash = SHA256.Create())
            return BitConverter.ToString(hash.ComputeHash(data)).Replace("-", "").ToLowerInvariant();
    }

    public static byte[] Parse(string input)
    {
        string value = input.Trim();
        if (!Regex.IsMatch(value, @"\A(?:[a-fA-F0-9]{12}|[a-fA-F0-9]{2}([:-])(?:[a-fA-F0-9]{2}\1){4}[a-fA-F0-9]{2})\z"))
            throw new FormatException();
        value = value.Replace(":", "").Replace("-", "");
        byte[] peer = Enumerable.Range(0, 6).Select(i => Convert.ToByte(value.Substring(i * 2, 2), 16)).ToArray();
        if (peer.All(b => b == 0) || peer.All(b => b == 255))
            throw new FormatException();
        return peer;
    }

    static byte[] Resource(string name, string digest)
    {
        using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
        using (var reader = new BinaryReader(stream))
        {
            byte[] data = reader.ReadBytes((int)stream.Length);
            if (Digest(data) != digest) throw new InvalidDataException(name);
            return data;
        }
    }

    public static string[] Remembered(byte[] data)
    {
        if (data.Length == 0 || data.Length > 24 || data.Length % 6 != 0)
            throw new FormatException();
        return Enumerable.Range(0, data.Length / 6)
            .Select(i => BitConverter.ToString(Parse(BitConverter.ToString(data, i * 6, 6))).Replace('-', ':'))
            .Distinct().ToArray();
    }

    static void CheckConfig(string folder)
    {
        string path = Path.Combine(folder, "config/MissionControl/missioncontrol.ini");
        string flag = Path.Combine(folder, Path.GetDirectoryName(Module), "flags/boot2.flag");
        if (!File.Exists(flag)) throw new FileNotFoundException(flag);
        CheckOptions(File.ReadLines(path), path);
    }

    static void CheckOptions(IEnumerable<string> lines, string path)
    {
        bool ble = false, enabled = false, wake = false;
        foreach (string raw in lines)
        {
            string line = raw.Split(';', '#')[0].Trim().ToLowerInvariant();
            if (line.StartsWith("[")) ble = line == "[ble]";
            if (!ble) continue;
            string[] item = line.Split('=');
            if (item.Length != 2) continue;
            if (item[0].Trim() == "enable") enabled = item[1].Trim() == "true";
            if (item[0].Trim() == "sleep_connect_wake") wake = item[1].Trim() == "true";
        }
        if (!enabled || !wake) throw new InvalidDataException(path + "  [ble] enable=true, sleep_connect_wake=true");
    }

    static void Immediate(byte[] patch, int offset, int value)
    {
        // AArch64 MOVZ/MOVK store imm16 at bits 5..20. Preserve the register and shift.
        int word = BitConverter.ToInt32(patch, offset);
        BitConverter.GetBytes((word & ~(65535 << 5)) | (value << 5)).CopyTo(patch, offset);
    }

    public static byte[] Encode(byte[] template, byte[] peer)
    {
        // File offsets apply only to the hash-pinned IPS32 layout, including record headers.
        byte[] patch = (byte[])template.Clone();
        int[][] groups = {
            new[] {425, 429, 443}, new[] {1913, 1917, 1931},
            new[] {2453, 2457, 2493}, new[] {2705, 2709, 2723}
        };
        foreach (var offsets in groups)
            for (int i = 0; i < 3; i++)
                Immediate(patch, offsets[i], BitConverter.ToUInt16(peer, i * 2));

        // Direct cancellation also checks the vendor prefix of the active request.
        Immediate(patch, 1509, BitConverter.ToUInt16(peer, 0));
        Immediate(patch, 1523, peer[2]);

        // BCM4356A3 reads the reversed HCI address. Thumb MOVW splits imm16
        // into imm4, i, imm3 and imm8. The low 32 bits live in a literal pool.
        int high = (peer[0] << 8) | peer[1];
        ushort first = (ushort)(0xf240 | (high >> 12) | ((high & 0x800) >> 1));
        ushort second = (ushort)(0x0300 | ((high & 0x700) << 4) | (high & 0xff));
        BitConverter.GetBytes(first).CopyTo(patch, 2885);
        BitConverter.GetBytes(second).CopyTo(patch, 2887);
        for (int i = 0; i < 4; i++) patch[2953 + i] = peer[5 - i];
        return patch;
    }

    static void ProcessFile(string root, string name, byte[] data, bool verify)
    {
        string path = Path.Combine(root, name);
        if (!verify)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            using (var file = new FileStream(path, FileMode.CreateNew, FileAccess.Write))
                file.Write(data, 0, data.Length);
        }
        if (!File.ReadAllBytes(path).SequenceEqual(data)) throw new InvalidDataException(path);
    }
}
