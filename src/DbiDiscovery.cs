using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Threading;
using System.Threading.Tasks;

internal static class DbiDiscovery
{
    const int Port = 5000;

    // Keep discovery on the local private IPv4 segment, even for a large LAN.
    internal static IEnumerable<IPAddress> LocalPeers(IPAddress local, IPAddress mask)
    {
        if (local.AddressFamily != AddressFamily.InterNetwork || mask == null ||
            mask.AddressFamily != AddressFamily.InterNetwork) yield break;
        byte[] ip = local.GetAddressBytes();
        if (!(ip[0] == 10 || (ip[0] == 192 && ip[1] == 168) ||
            (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31))) yield break;
        int hostBits = 255 - mask.GetAddressBytes()[3];
        if (hostBits < 3 || (hostBits & (hostBits + 1)) != 0) yield break;
        int first = ip[3] & ~hostBits;
        for (int n = first + 1; n < first + hostBits; ++n)
            if (n != ip[3]) yield return new IPAddress(new byte[] { ip[0], ip[1], ip[2], (byte)n });
    }

    static IPAddress[] Candidates()
    {
        var result = new HashSet<IPAddress>();
        var own = new HashSet<IPAddress>();
        foreach (var adapter in NetworkInterface.GetAllNetworkInterfaces())
        {
            if (adapter.OperationalStatus != OperationalStatus.Up ||
                (adapter.NetworkInterfaceType != NetworkInterfaceType.Ethernet &&
                 adapter.NetworkInterfaceType != NetworkInterfaceType.Wireless80211)) continue;
            var properties = adapter.GetIPProperties();
            foreach (var a in properties.UnicastAddresses) own.Add(a.Address);
            if (!properties.GatewayAddresses.Any(g => g.Address.AddressFamily == AddressFamily.InterNetwork &&
                !g.Address.Equals(IPAddress.Any))) continue;
            foreach (var a in properties.UnicastAddresses)
                if (a.Address.AddressFamily == AddressFamily.InterNetwork)
                    result.UnionWith(LocalPeers(a.Address, a.IPv4Mask));
        }
        result.ExceptWith(own);
        return result.ToArray();
    }

    // Read only the FTP greeting. Login and SD inspection require user confirmation.
    internal static async Task<bool> HasGreeting(IPEndPoint target, CancellationToken stop)
    {
        using (var client = new TcpClient(AddressFamily.InterNetwork))
        using (var timeout = CancellationTokenSource.CreateLinkedTokenSource(stop))
        using (timeout.Token.Register(client.Close))
        {
            timeout.CancelAfter(800);
            try
            {
                await client.ConnectAsync(target.Address, target.Port).ConfigureAwait(false);
                var stream = client.GetStream();
                var prefix = new byte[4];
                int offset = 0;
                while (offset < prefix.Length)
                {
                    int read = await stream.ReadAsync(prefix, offset, prefix.Length - offset).ConfigureAwait(false);
                    if (read == 0) return false;
                    offset += read;
                }
                return prefix[0] == '2' && prefix[1] == '2' && prefix[2] == '0' &&
                    (prefix[3] == ' ' || prefix[3] == '-');
            }
            catch (SocketException) { return false; }
            catch (IOException) { return false; }
            catch (InvalidOperationException) { return false; }
        }
    }

    internal static async Task<string[]> Find(CancellationToken stop)
    {
        var peers = Candidates();
        var found = new List<string>();
        const int batchSize = 24;
        for (int start = 0; start < peers.Length; start += batchSize)
        {
            stop.ThrowIfCancellationRequested();
            var batch = peers.Skip(start).Take(batchSize).Select(ip => new IPEndPoint(ip, Port)).ToArray();
            var replies = await Task.WhenAll(batch.Select(p => HasGreeting(p, stop))).ConfigureAwait(false);
            for (int i = 0; i < batch.Length; ++i)
                if (replies[i]) found.Add(batch[i].ToString());
        }
        stop.ThrowIfCancellationRequested();
        return found.ToArray();
    }
}
