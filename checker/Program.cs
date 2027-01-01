// PKSM's legality checker. Runs on a computer and answers PKSM on the same Wi-Fi, using PKHeX's own rules. GPLv3, like PKHeX.
// Finding it: PKSM broadcasts "PKSM-CHECK?" by UDP and gets "PKSM-CHECK1" back.
// Checking (TCP): "PKLG", how many, then for each: format name (4 letters), size, data.
// Making legal (TCP): "PKFX", then one Pokémon the same way. Reply: 0 already legal / 1 changed / 2 couldn't, size, text, size, data.
// Events (TCP): "PKEV", format name, which (or FFFFFFFF for the list), trainer id, gender, language, version, name size, name. Reply as for making legal; the list is only text.
// Reply to a check: how many, then for each: 0 legal / 1 not legal / 2 couldn't check, size, text. Numbers are 32-bit, low byte first.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Buffers.Binary;
using System.Net;
using System.Net.Sockets;
using System.Text;
using PKHeX.Core;

const int Port = 34587;
Fixer.Setup();
if (args is ["fix", ..]) // for testing: fix <file>...
{
    foreach (var f in args.Skip(1)) { var (s, t, d) = Engine.Fix(Path.GetExtension(f).TrimStart('.').ToLowerInvariant(), File.ReadAllBytes(f)); Console.WriteLine($"{f}: {s} {t}"); if (d.Length > 0) File.WriteAllBytes(f + ".fixed", d); }
    return;
}
if (args.Length > 0) // check files given on the command line, for testing
{
    foreach (var f in args) { var (s, t) = Engine.Check(Path.GetExtension(f).TrimStart('.').ToLowerInvariant(), File.ReadAllBytes(f)); Console.WriteLine($"{f}: {Engine.Word(s)}\n{t}\n"); }
    return;
}

var addresses = System.Net.NetworkInformation.NetworkInterface.GetAllNetworkInterfaces().SelectMany(n => n.GetIPProperties().UnicastAddresses).Select(a => a.Address)
    .Where(a => a.AddressFamily == AddressFamily.InterNetwork && Near(a) && !IPAddress.IsLoopback(a)).Distinct().ToList();
TcpListener tcp; UdpClient udp;
try { tcp = new TcpListener(IPAddress.Any, Port); tcp.Start(); udp = new UdpClient(new IPEndPoint(IPAddress.Any, Port)); }
catch (SocketException) { Console.WriteLine("The checker is already running in another window. Use that one, or close it first."); return; }
Engine.Check("pk9", new PK9().Data.ToArray()); // loads PKHeX's tables, so the first real check is quick
Console.WriteLine("PKSM's legality checker is ready. Leave this window open while you use it.");
Console.WriteLine("PKSM should find it by itself. If it doesn't, type this into PKSM's Settings: " + (addresses.Count > 0 ? string.Join(" or ", addresses) : "(no Wi-Fi address found)"));
Console.WriteLine();

_ = Task.Run(async () =>
{
    while (true)
    {
        try
        {
            var m = await udp.ReceiveAsync();
            if (Near(m.RemoteEndPoint.Address) && Encoding.ASCII.GetString(m.Buffer) == "PKSM-CHECK?") await udp.SendAsync(Encoding.ASCII.GetBytes("PKSM-CHECK1"), m.RemoteEndPoint);
        }
        catch (SocketException) { await Task.Delay(200); }
    }
});
while (true)
{
    using var c = await tcp.AcceptTcpClientAsync(); // one at a time: PKHeX's settings are shared
    try
    {
        if (c.Client.RemoteEndPoint is not IPEndPoint from || !Near(from.Address)) continue;
        c.ReceiveTimeout = c.SendTimeout = 5000;
        Engine.Serve(c.GetStream());
    }
    catch (Exception e) when (e is IOException or SocketException or InvalidDataException) { Console.WriteLine($"{DateTime.Now:HH:mm:ss}  A request was dropped: {e.Message}"); }
}

// Only this computer and the home network.
static bool Near(IPAddress a)
{
    var b = a.MapToIPv4().GetAddressBytes();
    return b[0] is 10 or 127 || (b[0] == 192 && b[1] == 168) || (b[0] == 172 && b[1] is >= 16 and < 32) || (b[0] == 169 && b[1] == 254);
}
