using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;

// DBI exposes the SD root via anonymous, passive IPv4 FTP. A session lives for one wizard action.
internal sealed class DbiFtp : IDisposable
{
    readonly IPAddress host;
    readonly TcpClient control;
    readonly StreamReader reader;
    readonly StreamWriter writer;
    readonly Dictionary<string, HashSet<string>> listings = new Dictionary<string, HashSet<string>>();

    static IPAddress ParseEndpoint(string endpoint, out int port)
    {
        string[] parts = endpoint.Split(':');
        IPAddress host;
        if (parts.Length != 2 || !IPAddress.TryParse(parts[0], out host) ||
            host.AddressFamily != AddressFamily.InterNetwork || host.ToString() != parts[0] ||
            !int.TryParse(parts[1], System.Globalization.NumberStyles.None, System.Globalization.CultureInfo.InvariantCulture, out port) || port < 1 || port > 65535)
            throw new ArgumentException("IPv4:port");
        var ip = host.GetAddressBytes();
        if (!(ip[0] == 10 || ip[0] == 127 || (ip[0] == 192 && ip[1] == 168) ||
            (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31) || (ip[0] == 169 && ip[1] == 254)))
            throw new ArgumentException("LAN IPv4");
        return host;
    }

    internal static string Normalize(string endpoint)
    {
        string value = endpoint.Trim();
        if (value.StartsWith("ftp://", StringComparison.OrdinalIgnoreCase)) value = value.Substring(6).TrimEnd('/');
        int port;
        var address = ParseEndpoint(value, out port);
        return new IPEndPoint(address, port).ToString();
    }

    internal DbiFtp(string endpoint)
    {
        int port;
        host = ParseEndpoint(endpoint, out port);
        control = Connect(port);
        try
        {
            reader = new StreamReader(control.GetStream(), Encoding.UTF8);
            writer = new StreamWriter(control.GetStream(), new UTF8Encoding(false)) { NewLine = "\r\n", AutoFlush = true };
            Reply(220);
            if (Command("USER anonymous", 230, 331).StartsWith("331")) Command("PASS anonymous@", 230);
            Command("TYPE I", 200);
        }
        catch { Dispose(); throw; }
    }

    TcpClient Connect(int port)
    {
        var socket = new TcpClient { ReceiveTimeout = 15000, SendTimeout = 15000, NoDelay = true };
        try
        {
            var pending = socket.BeginConnect(host, port, null, null);
            using (pending.AsyncWaitHandle)
                if (!pending.AsyncWaitHandle.WaitOne(6000)) throw new TimeoutException(host.ToString());
            socket.EndConnect(pending);
            return socket;
        }
        catch { socket.Close(); throw; }
    }

    string Reply(params int[] expected)
    {
        string line = reader.ReadLine();
        int code;
        if (line == null || line.Length < 3 || !int.TryParse(line.Substring(0, 3), out code))
            throw new IOException("FTP connection closed");
        if (line.Length > 3 && line[3] == '-')
        {
            string end = line.Substring(0, 3) + " ";
            for (int i = 0; ; i++)
            {
                line = reader.ReadLine();
                if (line == null || i == 100) throw new IOException("Invalid FTP reply");
                if (line.StartsWith(end, StringComparison.Ordinal)) break;
            }
        }
        if (!expected.Contains(code)) throw new IOException("FTP " + line);
        return line;
    }

    string Command(string command, params int[] expected)
    {
        if (command.IndexOfAny(new[] {'\r','\n','\0'}) >= 0) throw new InvalidDataException("FTP path");
        writer.WriteLine(command);
        return Reply(expected);
    }

    byte[] Transfer(string command, byte[] upload)
    {
        // Ignore the PASV address. Only the console the user selected can receive the data.
        var match = Regex.Match(Command("PASV", 227), @"(?:\d{1,3},){4}(\d{1,3}),(\d{1,3})");
        if (!match.Success) throw new IOException("Invalid PASV reply");
        int hi = byte.Parse(match.Groups[1].Value), lo = byte.Parse(match.Groups[2].Value);
        byte[] result = null;
        using (var data = Connect(hi * 256 + lo))
        {
            Command(command, 125, 150);
            var stream = data.GetStream();
            if (upload != null) stream.Write(upload, 0, upload.Length);
            else using (var memory = new MemoryStream())
            {
                byte[] buffer = new byte[32768];
                int n;
                while ((n = stream.Read(buffer, 0, buffer.Length)) > 0)
                {
                    if (memory.Length + n > 8 * 1024 * 1024) throw new InvalidDataException(command);
                    memory.Write(buffer, 0, n);
                }
                result = memory.ToArray();
            }
        }
        Reply(226, 250);
        return result;
    }

    static string Parent(string path) { return path.Substring(0, Math.Max(0, path.LastIndexOf('/'))); }
    static string Name(string path) { return path.Substring(path.LastIndexOf('/') + 1); }

    internal HashSet<string> List(string dir)
    {
        HashSet<string> entries;
        if (listings.TryGetValue(dir, out entries)) return entries;
        // DBI also returns a generic 200 for a successful CWD.
        Command("CWD /" + dir, 250, 200);
        Command("TYPE A", 200);
        // DBI exposes virtual volumes at "/" but lists the SD root at "./".
        var names = Encoding.UTF8.GetString(Transfer(dir == "" ? "NLST ./" : "NLST", null));
        Command("TYPE I", 200);
        entries = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var line in names.Split(new[] {'\r','\n'}, StringSplitOptions.RemoveEmptyEntries))
        {
            string name = Name(line.TrimEnd('/'));
            if (name != "" && name != "." && name != "..") entries.Add(name);
        }
        listings[dir] = entries;
        return entries;
    }

    internal void Refresh() { listings.Clear(); }

    internal bool Exists(string path)
    {
        string parent = Parent(path);
        return (parent == "" || Exists(parent)) && List(parent).Contains(Name(path));
    }

    internal byte[] Read(string path) { return Transfer("RETR /" + path, null); }
    internal byte[] Optional(string path) { return Exists(path) ? Read(path) : null; }

    void MakeDirectory(string dir)
    {
        if (dir == "" || Exists(dir)) return;
        MakeDirectory(Parent(dir));
        Command("MKD /" + dir, 257, 250);
        List(Parent(dir)).Add(Name(dir));
        listings[dir] = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    }

    internal void Create(string path, byte[] data)
    {
        MakeDirectory(Parent(path));
        if (Exists(path)) throw new IOException("Already exists: " + path);
        Transfer("STOR /" + path, data);
        List(Parent(path)).Add(Name(path));
        if (!Read(path).SequenceEqual(data)) throw new InvalidDataException(path);
    }

    internal void Rename(string path, string target)
    {
        if (Exists(target)) throw new IOException(target);
        Command("RNFR /" + path, 350);
        Command("RNTO /" + target, 250);
        List(Parent(path)).Remove(Name(path));
        List(Parent(target)).Add(Name(target));
    }

    internal void RemoveVerified(string path, byte[] expected)
    {
        if (!Read(path).SequenceEqual(expected)) throw new InvalidDataException(path);
        Command("DELE /" + path, 250);
        List(Parent(path)).Remove(Name(path));
    }

    public void Dispose() { control.Close(); }
}
