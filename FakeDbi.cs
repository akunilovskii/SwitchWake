using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;

public sealed class FakeDbi : IDisposable
{
    public Dictionary<string, byte[]> Files = new Dictionary<string, byte[]>();
    public string DropAfter;
    public string Endpoint;
    readonly TcpListener server = new TcpListener(IPAddress.Loopback, 0);
    readonly HashSet<string> dirs = new HashSet<string>();
    public FakeDbi()
    {
        server.Start();
        Endpoint = server.LocalEndpoint.ToString();
        new Thread(Serve) { IsBackground = true }.Start();
    }
    public void Dispose() { server.Stop(); }
    void Serve()
    {
        try
        {
            while (true)
                using (var client = server.AcceptTcpClient())
                {
                    client.NoDelay = true;
                    Session(client.GetStream());
                }
        }
        catch (SocketException) { }
        catch (ObjectDisposedException) { }
    }

    void Session(Stream stream)
    {
        var input = new StreamReader(stream);
        var output = new StreamWriter(stream, new UTF8Encoding(false)) { AutoFlush = true };
        var passive = new TcpListener(IPAddress.Loopback, 0);
        string cwd = "", from = "", line;
        output.WriteLine("220 ready");
        while ((line = input.ReadLine()) != null)
        {
            var parts = line.Split(new[]{' '}, 2);
            string path = parts.Length == 2 ? parts[1].TrimStart('/') : "";
            switch (parts[0])
            {
                case "USER": output.WriteLine("331 password"); break;
                case "PASS": output.WriteLine("230 ok"); break;
                case "TYPE": output.WriteLine("200 ok"); break;
                case "CWD": cwd = path == "" ? "" : path + "/"; output.WriteLine(path == "" ? "200 Command okay." : "250 ok"); break;
                case "MKD": dirs.Add(path); output.WriteLine("257 ok"); break;
                case "PASV":
                    passive.Start();
                    int port = ((IPEndPoint)passive.LocalEndpoint).Port;
                    output.WriteLine("227 Passive (0,0,0,0," + port/256 + "," + port%256 + ")");
                    break;
                case "RNFR": from = path; output.WriteLine("350 ok"); break;
                case "RNTO":
                    Files.Add(path, Files[from]);
                    Files.Remove(from);
                    if (path == DropAfter) { DropAfter = null; return; }
                    output.WriteLine("250 ok"); break;
                case "DELE": Files.Remove(path); output.WriteLine("250 ok"); break;
                case "NLST": case "RETR": case "STOR":
                    if (parts[0] == "RETR" && !Files.ContainsKey(path)) { output.WriteLine("550 missing"); passive.Stop(); break; }
                    output.WriteLine("150 data");
                    using (var data = passive.AcceptTcpClient())
                    {
                        if (parts[0] == "STOR")
                        {
                            var mem = new MemoryStream();
                            data.GetStream().CopyTo(mem);
                            Files.Add(path, mem.ToArray());
                        }
                        else
                        {
                            var names = dirs.Concat(Files.Keys).Where(n => n.StartsWith(cwd))
                                .Select(n => n.Substring(cwd.Length).Split('/')[0]).Distinct();
                            if (cwd == "" && path != "./") names = new[] { "sdmc:", "install:" };
                            var bytes = parts[0] == "NLST" ? Encoding.UTF8.GetBytes(string.Join("\r\n", names)) : Files[path];
                            data.GetStream().Write(bytes, 0, bytes.Length);
                        }
                    }
                    passive.Stop();
                    output.WriteLine("226 ok"); break;
                default: output.WriteLine("500 unsupported"); break;
            }
        }
    }
}
