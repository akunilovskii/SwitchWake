using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

public static partial class WakePatch
{
    public sealed class FtpInfo
    {
        public string Endpoint, Build, ModuleDigest, LastBoot;
        public bool Companion23, InstallCompanion;
        public string[] Addresses = new string[0];
    }

    static FtpInfo Inspect(DbiFtp ftp, string endpoint)
    {
        const string flag = "atmosphere/contents/010000000000bd00/flags/boot2.flag";
        if (!ftp.Exists(Module) || !ftp.Exists(flag)) throw new IOException("MissionControl / boot2.flag");
        var info = new FtpInfo { Endpoint = endpoint, ModuleDigest = Digest(ftp.Read(Module)) };
        info.LastBoot = ftp.Exists(WakeModule) ? LastStatus(ftp.Optional(Status)) : "";
        var report = ftp.Optional(Report);
        info.Build = report == null ? "" : Encoding.ASCII.GetString(report).ToUpperInvariant();
        if (report != null && !Regex.IsMatch(info.Build, @"\A[0-9A-F]{64}\z")) throw new InvalidDataException(Report);
        if (IsBluetooth23(info.Build))
        {
            var stock = ftp.Optional(Patches + "bluetooth_patches/" + Bluetooth23 + ".ips");
            if (stock != null)
                try { ReadRanges(stock); info.Companion23 = true; }
                catch (InvalidDataException) { }
        }
        if (!Allowed(info.Build)) return info;
        string dir = Patches.TrimEnd('/');
        if (ftp.Exists(dir))
            foreach (string folder in ftp.List(dir))
            {
                string candidate = Patches + folder + "/" + BuildId + ".ips";
                if (candidate.Equals(Companion, StringComparison.OrdinalIgnoreCase) ||
                    candidate.Equals(Patch, StringComparison.OrdinalIgnoreCase)) continue;
                if (folder.Contains("\\") || folder.Contains(":") || ftp.Exists(candidate))
                    throw new InvalidDataException(candidate);
            }
        var companion = ftp.Optional(Companion);
        info.InstallCompanion = companion == null || Overlaps(companion, Companion);
        foreach (var name in new[] { "config/MissionControl/ble_last_device.bin", Peer })
        {
            var data = ftp.Optional(name);
            if (data == null) continue;
            try { info.Addresses = info.Addresses.Concat(Remembered(data)).Distinct().ToArray(); }
            catch (FormatException) { } // The user can still enter a public address manually.
        }
        return info;
    }

    public static FtpInfo InspectFtp(string endpoint)
    {
        using (var ftp = new DbiFtp(endpoint)) return Inspect(ftp, endpoint);
    }

    static void Recheck(DbiFtp ftp, FtpInfo expected)
    {
        var current = Inspect(ftp, expected.Endpoint);
        if (current.Build != expected.Build || current.ModuleDigest != expected.ModuleDigest ||
            current.InstallCompanion != expected.InstallCompanion) throw new IOException("MissionControl / Bluetooth ID changed");
    }

    static void Stage(DbiFtp ftp, string name, byte[] bytes)
    {
        var pending = ftp.Optional(name);
        if (pending == null) ftp.Create(name, bytes);
        else if (!pending.SequenceEqual(bytes)) throw new IOException(name);
    }

    public static void ExportCheckFtp(FtpInfo expected)
    {
        using (var ftp = new DbiFtp(expected.Endpoint))
        {
            Recheck(ftp, expected);
            var check = Resource("check", CheckHash);
            if (ftp.Exists(CheckFile))
            {
                if (!ftp.Read(CheckFile).SequenceEqual(check)) throw new IOException(CheckFile);
                return;
            }
            Stage(ftp, CheckFile + ".sw-new", check);
            ftp.Rename(CheckFile + ".sw-new", CheckFile);
            if (!ftp.Read(CheckFile).SequenceEqual(check)) throw new IOException(CheckFile);
        }
    }

    public static void VerifyFtp(string endpoint, string address)
    {
        using (var ftp = new DbiFtp(endpoint))
        {
            var info = Inspect(ftp, endpoint);
            if (!Allowed(info.Build) || info.InstallCompanion)
                throw new InvalidDataException("MissionControl / Bluetooth");
            CheckOwnership(ftp.Optional);
            foreach (var file in Payload(address))
                if (!Same(ftp.Read(file.Key), file.Value)) throw new InvalidDataException(file.Key);
        }
    }

    static bool Same(byte[] a, byte[] b)
    {
        return a == b || (a != null && b != null && a.SequenceEqual(b));
    }
    public static string InstallFtp(FtpInfo expected, string address)
    {
        if (!Allowed(expected.Build)) throw new InvalidDataException(Report);
        if (expected.InstallCompanion) throw new InvalidDataException(Companion);
        var files = Payload(address);
        var originals = new Dictionary<string, byte[]>();
        var started = new Stack<string>();
        string backup = "SwitchWake-backups/" + DateTime.Now.ToString("yyyyMMdd-HHmmss-fff");
        try
        {
            using (var ftp = new DbiFtp(expected.Endpoint))
            {
                Recheck(ftp, expected);
                CheckOwnership(ftp.Optional);
                foreach (string name in Order)
                {
                    if (ftp.Exists(name + ".sw-old")) throw new IOException(name + ".sw-old");
                    originals[name] = ftp.Optional(name);
                }
                var changes = Order.Where(n => !Same(originals[n], files[n])).ToArray();
                if (changes.Length == 0) return "";
                if (ftp.Exists(backup)) throw new IOException(backup);
                ftp.Create(backup + "/manifest.txt", Manifest(originals));
                foreach (string name in Order)
                    if (originals[name] != null) ftp.Create(backup + "/" + name, originals[name]);
                foreach (string name in changes) Stage(ftp, name + ".sw-new", files[name]);

                ftp.Refresh();
                Recheck(ftp, expected);
                CheckOwnership(ftp.Optional);
                foreach (string name in changes)
                {
                    if (!Same(originals[name], ftp.Optional(name))) throw new IOException(name);
                    started.Push(name);
                    if (originals[name] != null) ftp.Rename(name, name + ".sw-old");
                    ftp.Rename(name + ".sw-new", name);
                    if (!Same(files[name], ftp.Read(name))) throw new IOException(name);
                }
            }
            VerifyFtp(expected.Endpoint, address);
        }
        catch (Exception failure)
        {
            if (started.Count == 0) throw;
            try
            {
                // Reconnect even if the server dropped the reply after a successful rename.
                using (var ftp = new DbiFtp(expected.Endpoint))
                    foreach (string name in started)
                    {
                        var old = originals[name];
                        var current = ftp.Optional(name);
                        if (Same(current, old)) continue;
                        if (old != null && !Same(old, ftp.Optional(name + ".sw-old"))) throw new IOException(name);
                        if (current != null) ftp.RemoveVerified(name, files[name]);
                        if (old != null) ftp.Rename(name + ".sw-old", name);
                        if (!Same(old, ftp.Optional(name))) throw new IOException(name);
                    }
            }
            catch (Exception recovery)
            {
                throw new IOException(backup + " / " + recovery.Message, failure);
            }
            throw new IOException(backup + " / " + failure.Message, failure);
        }
        using (var ftp = new DbiFtp(expected.Endpoint))
            foreach (string name in started)
                if (originals[name] != null) ftp.RemoveVerified(name + ".sw-old", originals[name]);
        return backup;
    }
}
