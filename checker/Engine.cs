// What the checker does with a request, wherever it runs: on a computer (Program.cs) or inside the console. GPLv3, like PKHeX.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Buffers.Binary;
using System.Text;
using PKHeX.Core;

static class Engine
{
const int MaxCount = 30, MaxSize = 0x178;
public static string Word(int s) => s == 0 ? "legal" : s == 1 ? "NOT LEGAL" : "couldn't check";
public static void Serve(Stream s)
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
public static (int, string) Check(string kind, byte[] d)
{
    try
    {
        if (Read(kind, d) is not { } pk) return (2, "The checker doesn't know this kind of Pokémon.");
        var la = new LegalityAnalysis(pk);
        var name = GameInfo.GetStrings("en").Species[pk.Species];
        if (d.Length > 0 && pk.Species != 0) Console.WriteLine($"{DateTime.Now:HH:mm:ss}  {name}, level {pk.CurrentLevel}: {Word(la.Valid ? 0 : 1)}");
        var text = la.Report("en").ReplaceLineEndings("\n");
        bool Flagged(string n) => WordFilter.IsFiltered(n, pk.Context, out _, out _);
        if (Flagged(pk.OriginalTrainerName)) text += "\nNote: a word filter flags the trainer's name. That doesn't count here, but online play may be stricter.";
        if (pk.IsNicknamed && Flagged(pk.Nickname)) text += "\nNote: a word filter flags the nickname. That doesn't count here, but online play may be stricter.";
        return (la.Valid ? 0 : 1, text);
    }
    catch (Exception e) { return (2, "The checker couldn't read this Pokémon. " + e.Message); }
}
public static PKM? Read(string kind, byte[] d)
{
    PKM? pk = kind switch { "pk3" => new PK3(d), "pb7" => new PB7(d), "pk8" => new PK8(d), "pb8" => new PB8(d), "pa8" => new PA8(d), "pk9" => new PK9(d), "pa9" => new PA9(d), _ => null };
    // PKSM's FireRed and LeafGreen saves are the 2026 Switch releases, which have their own rules.
    if (pk is not null) { ParseSettings.AllowEraSwitchGBA = pk.Format is 3 or >= 8; ParseSettings.AllowEraCartGBA = pk.Format != 3; }
    return pk;
}
public static (int, string, byte[]) Fix(string kind, byte[] d)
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
public static void Events(Stream s)
{
    var four = new byte[4]; uint Number() { s.ReadExactly(four); return BinaryPrimitives.ReadUInt32LittleEndian(four); }
    s.ReadExactly(four); var kind = Encoding.ASCII.GetString(four).TrimEnd('\0'); var which = Number(); var id = Number(); var gender = (byte)Number(); var language = (int)Number(); var version = (GameVersion)Number();
    var size = Number(); if (size > 64) throw new InvalidDataException("wrong name"); var nb = new byte[size]; s.ReadExactly(nb); var name = Encoding.UTF8.GetString(nb);
    MysteryGift[] all = kind switch { "pk4" => EncounterEvent.MGDB_G4, "pk5" => EncounterEvent.MGDB_G5, "pk6" => EncounterEvent.MGDB_G6, "pk7" => EncounterEvent.MGDB_G7, "pb7" => EncounterEvent.MGDB_G7GG, "pk8" => EncounterEvent.MGDB_G8, "pa8" => EncounterEvent.MGDB_G8A, "pb8" => EncounterEvent.MGDB_G8B, "pk9" => EncounterEvent.MGDB_G9, "pa9" => EncounterEvent.MGDB_G9A, _ => [] };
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
}
