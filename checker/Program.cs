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

const int Port = 34587, MaxCount = 30, MaxSize = 0x178;
Fixer.Setup();
if (args is ["fix", ..]) // for testing: fix <file>...
{
    foreach (var f in args.Skip(1)) { var (s, t, d) = Fix(Path.GetExtension(f).TrimStart('.').ToLowerInvariant(), File.ReadAllBytes(f)); Console.WriteLine($"{f}: {s} {t}"); if (d.Length > 0) File.WriteAllBytes(f + ".fixed", d); }
    return;
}
if (args.Length > 0) // check files given on the command line, for testing
{
    foreach (var f in args) { var (s, t) = Check(Path.GetExtension(f).TrimStart('.').ToLowerInvariant(), File.ReadAllBytes(f)); Console.WriteLine($"{f}: {Word(s)}\n{t}\n"); }
    return;
}

var addresses = System.Net.NetworkInformation.NetworkInterface.GetAllNetworkInterfaces().SelectMany(n => n.GetIPProperties().UnicastAddresses).Select(a => a.Address)
    .Where(a => a.AddressFamily == AddressFamily.InterNetwork && Near(a) && !IPAddress.IsLoopback(a)).Distinct().ToList();
TcpListener tcp; UdpClient udp;
try { tcp = new TcpListener(IPAddress.Any, Port); tcp.Start(); udp = new UdpClient(new IPEndPoint(IPAddress.Any, Port)); }
catch (SocketException) { Console.WriteLine("The checker is already running in another window. Use that one, or close it first."); return; }
Check("pk9", new PK9().Data.ToArray()); // loads PKHeX's tables, so the first real check is quick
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
        Serve(c.GetStream());
    }
    catch (Exception e) when (e is IOException or SocketException or InvalidDataException) { Console.WriteLine($"{DateTime.Now:HH:mm:ss}  A request was dropped: {e.Message}"); }
}

// Only this computer and the home network.
static bool Near(IPAddress a)
{
    var b = a.MapToIPv4().GetAddressBytes();
    return b[0] is 10 or 127 || (b[0] == 192 && b[1] == 168) || (b[0] == 172 && b[1] is >= 16 and < 32) || (b[0] == 169 && b[1] == 254);
}
static string Word(int s) => s == 0 ? "legal" : s == 1 ? "NOT LEGAL" : "couldn't check";
static void Serve(NetworkStream s)
{
    var four = new byte[4];
    uint Number() { s.ReadExactly(four); return BinaryPrimitives.ReadUInt32LittleEndian(four); }
    s.ReadExactly(four); if (four.AsSpan().SequenceEqual("PKEV"u8)) { Events(s); return; }
    var fix = four.AsSpan().SequenceEqual("PKFX"u8); if (!fix && !four.AsSpan().SequenceEqual("PKLG"u8)) throw new InvalidDataException("not from PKSM");
    var n = fix ? 1 : Number(); if (n is 0 or > MaxCount) throw new InvalidDataException("wrong count");
    var o = new MemoryStream(); void Put(uint v) { var b = new byte[4]; BinaryPrimitives.WriteUInt32LittleEndian(b, v); o.Write(b); }
    var asked = new List<(string, byte[])>();
    for (var i = 0; i < n; i++)
    {
        s.ReadExactly(four); var kind = Encoding.ASCII.GetString(four).TrimEnd('\0');
        var size = Number(); if (size is 0 or > MaxSize) throw new InvalidDataException("wrong size");
        var d = new byte[size]; s.ReadExactly(d); asked.Add((kind, d));
    }
    if (fix)
    {
        var (status, text, data) = Fix(asked[0].Item1, asked[0].Item2); var t = Encoding.UTF8.GetBytes(text);
        Put((uint)status); Put((uint)t.Length); o.Write(t); Put((uint)data.Length); o.Write(data); s.Write(o.ToArray()); return;
    }
    Put(n);
    foreach (var (kind, d) in asked)
    {
        var (status, text) = Check(kind, d);
        var t = Encoding.UTF8.GetBytes(text.Length > 4000 ? text[..4000] : text);
        Put((uint)status); Put((uint)t.Length); o.Write(t);
    }
    s.Write(o.ToArray());
}
static (int, string) Check(string kind, byte[] d)
{
    try
    {
        if (Read(kind, d) is not { } pk) return (2, "The checker doesn't know this kind of Pokémon.");
        var la = new LegalityAnalysis(pk);
        var name = GameInfo.GetStrings("en").Species[pk.Species];
        if (d.Length > 0 && pk.Species != 0) Console.WriteLine($"{DateTime.Now:HH:mm:ss}  {name}, level {pk.CurrentLevel}: {Word(la.Valid ? 0 : 1)}");
        return (la.Valid ? 0 : 1, la.Report("en").ReplaceLineEndings("\n"));
    }
    catch (Exception e) { return (2, "The checker couldn't read this Pokémon. " + e.Message); }
}
static PKM? Read(string kind, byte[] d)
{
    PKM? pk = kind switch { "pk3" => new PK3(d), "pb7" => new PB7(d), "pk8" => new PK8(d), "pb8" => new PB8(d), "pa8" => new PA8(d), "pk9" => new PK9(d), "pa9" => new PA9(d), _ => null };
    // PKSM's FireRed and LeafGreen saves are the 2026 Switch releases, which have their own rules.
    if (pk is not null) { ParseSettings.AllowEraSwitchGBA = pk.Format is 3 or >= 8; ParseSettings.AllowEraCartGBA = pk.Format != 3; }
    return pk;
}
static (int, string, byte[]) Fix(string kind, byte[] d)
{
    try
    {
        if (Read(kind, d) is not { } pk) return (2, "The checker doesn't know this kind of Pokémon.", []);
        var name = GameInfo.GetStrings("en").Species[pk.Species];
        var (status, text, made) = Fixer.Run(pk);
        Console.WriteLine($"{DateTime.Now:HH:mm:ss}  {name}, level {pk.CurrentLevel}, making legal: {(status == 0 ? "already legal" : status == 1 ? "done" : "couldn't")}");
        if (made is null) return (status, text, []);
        var o = made.Data.ToArray(); return o.Length == d.Length ? (status, text, o) : o.Length > d.Length ? (status, text, o[..d.Length]) : (2, "The result came out the wrong size.", []);
    }
    catch (Exception e) { return (2, "The checker couldn't work on this Pokémon. " + e.Message, []); }
}
static void Events(NetworkStream s)
{
    var four = new byte[4]; uint Number() { s.ReadExactly(four); return BinaryPrimitives.ReadUInt32LittleEndian(four); }
    s.ReadExactly(four); var kind = Encoding.ASCII.GetString(four).TrimEnd('\0'); var which = Number(); var id = Number(); var gender = (byte)Number(); var language = (int)Number(); var version = (GameVersion)Number();
    var size = Number(); if (size > 64) throw new InvalidDataException("wrong name"); var nb = new byte[size]; s.ReadExactly(nb); var name = Encoding.UTF8.GetString(nb);
    MysteryGift[] all = kind switch { "pk4" => EncounterEvent.MGDB_G4, "pk5" => EncounterEvent.MGDB_G5, "pk6" => EncounterEvent.MGDB_G6, "pk7" => EncounterEvent.MGDB_G7, "pb7" => EncounterEvent.MGDB_G7GG, "pk8" => EncounterEvent.MGDB_G8, "pa8" => EncounterEvent.MGDB_G8A, "pk9" => EncounterEvent.MGDB_G9, "pa9" => EncounterEvent.MGDB_G9A, _ => [] };
    var o = new MemoryStream(); void Put(uint v) { var b = new byte[4]; BinaryPrimitives.WriteUInt32LittleEndian(b, v); o.Write(b); } void Text(string t) { var b = Encoding.UTF8.GetBytes(t); Put((uint)b.Length); o.Write(b); }
    var names = GameInfo.GetStrings("en").Species;
    if (which == uint.MaxValue)
    {
        var list = all.Select((g, i) => (g, i)).Where(x => x.g.IsEntity && x.g.Species != 0).OrderBy(x => names[x.g.Species]).ThenByDescending(x => x.i).Select(x => $"{x.i}\t{names[x.g.Species]} Lv. {x.g.Level}{(x.g.IsEgg ? ", egg" : "")}{(x.g.Shiny is Shiny.Always or Shiny.AlwaysStar or Shiny.AlwaysSquare ? ", shiny" : "")}, {x.g.CardTitle.Replace('\u3000', ' ').Replace('\n', ' ').Replace('\t', ' ').Trim()}");
        Put(0); Text(string.Join('\n', list)); s.Write(o.ToArray()); return;
    }
    try
    {
        if (which >= all.Length) throw new InvalidDataException("no such event");
        var gift = all[which]; var tr = new SimpleTrainerInfo(version) { OT = name, ID32 = id, Gender = gender, Language = language };
        PKM? pk = null; var legal = false;
        for (var i = 0; i < 40 && !legal; i++) { pk = gift.ConvertToPKM(tr); pk.ResetPartyStats(); if (pk is PB7 b) b.ResetCP(); pk.RefreshChecksum(); Read(pk.Extension, pk.Data.ToArray()); legal = new LegalityAnalysis(pk).Valid; }
        Console.WriteLine($"{DateTime.Now:HH:mm:ss}  {names[gift.Species]}, event: {(legal ? "legal" : "made, but PKHeX doesn't call it legal")}");
        var d = pk!.Extension == kind ? pk.Data.ToArray() : []; Put(d.Length > 0 ? 1u : 2u); Text(d.Length == 0 ? "This event is for a different game." : legal ? "It passes PKHeX's rules." : "PKHeX doesn't call it legal as it is. That's usual for eggs and Pokémon HOME gifts."); Put((uint)d.Length); o.Write(d);
    }
    catch (Exception e) when (e is not IOException) { Console.WriteLine("  " + e.Message); o = new MemoryStream(); Put(2); Text("That event couldn't be made."); Put(0); }
    s.Write(o.ToArray());
}
