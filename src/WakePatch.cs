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
    public const string ModuleHash = "0bdc5cd52f99cea3a2e6788e6249e5d024c8e7356185e4b534ba2b921306fb9f";
    const string WakeLoop4Hash = "732b2c75835332fbb716c665159d9c07a54c25d75afb29e73a9cd678f0c970f6";
    const string HistoryModuleHash = "d77fcd12d5ea4c3e9365c7ac5308f571b8436ec47198657cad14eb0d8a605243";
    const string Module051Hash = "cc05b4b2e43741b184e60cf3e6476fe6ac601a6045cd5689659c73d8f61f3949";
    const string Module049Hash = "e4051a491069bc2778463fb059628307b4ffb834ec93aeb1de369a73a05cf711";
    const string Module048Hash = "0191649a7a29fcd1a6b1e74c184ab4d972ecd142f0c04693bf8d622ea56e970c";
    const string Module047Hash = "65603fddedcbea3f55a6ef52ca9edb02c00fdf5a9bbc9dac5eade12c7c362a11";
    const string Module046Hash = "6faa7c8792186979fae62c0154086ba6c3212a114df9468b125029254b762ee3";
    const string Module045Hash = "eadea1f2563bba0e8131b9e35aefccf80c329495e3b610daf539005781a0d900";
    const string PreviousModuleHash = "5d0d9117aa7cfb35d735c17af2b78bc635d99ebcfb894e1abd96d12344b5d43c";
    const string LegacyHash = "dfed0414ec5483b7eeb05587e67ba76784f3ba7c7c07bb6245e518d94bd35671";
    const string Patches = "atmosphere/exefs_patches/";
    const string Companion = Patches + "bluetooth_patches/" + BuildId + ".ips";
    const string Patch = Patches + "bluetooth_wake/" + BuildId + ".ips";
    const string Module = "atmosphere/contents/010000000000bd00/exefs.nsp";
    const string LegacyPeer = "config/MissionControl/ble_wake_peer.bin";
    internal const string Peer = "config/SwitchWake/peer.bin";
    const string Fingerprint = "config/SwitchWake/patch.sha256";
    const string WakeFolder = "atmosphere/contents/4200000000005357/";
    const string WakeModule = WakeFolder + "exefs.nsp";
    const string Boot = WakeFolder + "flags/boot2.flag";
    const string Status = "config/SwitchWake/status.txt";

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
