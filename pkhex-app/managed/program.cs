// A test: does the whole checker, the one that runs on a computer, work on the Switch itself? GPLv3, like PKHeX.
// Each line is written before its step starts, so the last one shows where it stopped. The same program runs on a computer, to compare the answers.
using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using PKHeX.Core;

// Nothing can write new code while it runs on the Switch, so .NET must not try. This has to come first.
AppContext.SetSwitch("System.Runtime.CompilerServices.RuntimeFeature.IsDynamicCodeSupported", false);

[DllImport("__Internal")] static extern void console_ensure_init();
[DllImport("__Internal")] static extern void console_update();
[DllImport("__Internal")] static extern unsafe void pk_save(byte* data, int size);
[DllImport("__Internal")] static extern void pk_wait();

var onSwitch = OperatingSystem.IsOSPlatform("libnx"); if (onSwitch) console_ensure_init();
var log = new StringBuilder(); var failed = 0;
void Say(string s, string end = "\n")
{
    log.Append(s).Append(end); Console.Write(s + end); if (!onSwitch) return;
    Console.Out.Flush(); console_update(); var b = Encoding.UTF8.GetBytes(log.ToString()); unsafe { fixed (byte* p = b) pk_save(p, b.Length); }
}
void Step(string name, Func<string> f, string expect = "")
{
    Say(name + ": ", ""); var t = Stopwatch.StartNew(); string s;
    try { s = f(); } catch (Exception e) { failed++; s = "FAILED: " + e; }
    if (!s.StartsWith("FAILED") && !s.StartsWith(expect)) { failed++; s = $"FAILED, expected \"{expect}\": {s}"; }
    Say($"{s} [{t.ElapsedMilliseconds} ms]");
}
var quiet = new StringWriter(); var screen = Console.Out;
byte[] Ask(byte[] request) { var s = new Both(request); Console.SetOut(quiet); try { Engine.Serve(s); } finally { Console.SetOut(screen); } return s.Answer.ToArray(); }
static uint N(byte[] d, int at) => BinaryPrimitives.ReadUInt32LittleEndian(d.AsSpan(at));
static byte[] Num(uint v) { var b = new byte[4]; BinaryPrimitives.WriteUInt32LittleEndian(b, v); return b; }
static byte[] One(PKM p) => [.. Encoding.ASCII.GetBytes(p.Extension.PadRight(4, '\0')), .. Num((uint)p.Data.Length), .. p.Data.ToArray()];
(int legal, string first) CheckAll(IReadOnlyList<PKM> all)
{
    var a = Ask([.. "PKLG"u8, .. Num((uint)all.Count), .. all.SelectMany(One)]); int at = 4, n = 0; var first = "";
    for (var i = 0; i < all.Count; i++) { if (N(a, at) == 0) n++; var size = (int)N(a, at + 4); if (i == 0) first = Encoding.UTF8.GetString(a, at + 8, size); at += 8 + size; }
    return (n, first);
}
string FixOne(PKM p) { var a = Ask([.. "PKFX"u8, .. One(p)]); return $"{N(a, 0) switch { 0 => "already legal", 1 => "done", _ => "couldn't" }}. {Encoding.UTF8.GetString(a, 8, (int)N(a, 4))}"; }

Say("PKHeX on the Switch: test 4" + (onSwitch ? "" : ", on a computer")); Say("");
var me = new SimpleTrainerInfo(GameVersion.VL) { OT = "PKSM", TID16 = 12345, SID16 = 54321, Language = 2 }; var box = new List<PKM>();
Step("Start", () => { Fixer.Setup(); return GameInfo.GetStrings("en").Species[25]; }, "Pikachu");
Step("Make 30 event Pokemon", () => { foreach (var g in EncounterEvent.MGDB_G9.Where(g => g.Species != 0 && !g.IsEgg).Take(30)) { var p = g.ConvertToPKM(me); p.ResetPartyStats(); p.RefreshChecksum(); box.Add(p); } return box.Count + " made"; });
Step("Rules only", () => box.Count(p => new LegalityAnalysis(p).Valid) + " legal", "30 legal");
Step("PKHeX's messages", () => new LegalityAnalysis(box[0]).Report("en"));
Step("A full box, first time", () => CheckAll(box).legal + " legal", "30 legal");
Step("A full box, second time", () => CheckAll(box).legal + " legal", "30 legal");
var bad = box[0].Clone(); bad.CurrentLevel = 1; bad.RefreshChecksum();
Step("One with a wrong level", () => { var (n, t) = CheckAll([bad]); return (n == 1 ? "legal. " : "NOT legal. ") + t; }, "NOT legal. Invalid");
Step("Make it legal", () => FixOne(bad), "done");
Step("Make a Pikachu from nothing legal", () => { var w = new PK9 { Species = 25, Move1 = 33, OriginalTrainerName = "PKSM", TID16 = 12345, SID16 = 54321, Version = GameVersion.VL, Language = 2, CurrentLevel = 50 }; w.RefreshChecksum(); return FixOne(w); }, "done");
foreach (var kind in new[] { "pk3", "pb7", "pk8", "pa8", "pk9", "pa9" })
    Step("Events for " + kind, () => { var a = Ask([.. "PKEV"u8, .. Encoding.ASCII.GetBytes(kind), 0, .. Num(uint.MaxValue), .. Num(0), .. Num(0), .. Num(2), .. Num(0), .. Num(0)]); return Encoding.UTF8.GetString(a, 8, (int)N(a, 4)).Split('\n', StringSplitOptions.RemoveEmptyEntries).Length.ToString(); });
Step("A Let's Go and a Sword Pokemon", () => { var l = new PB7 { Species = 25, CurrentLevel = 5 }; l.RefreshChecksum(); var s = new PK8 { Species = 25, CurrentLevel = 5 }; s.RefreshChecksum(); return CheckAll([l, s]).legal + " legal of 2"; });
Say(""); Say($"Memory in use: {GC.GetTotalMemory(false) / 1048576} MB"); Say(failed == 0 ? "ALL DONE." : failed + " FAILED.");
if (onSwitch) { Say("Take a photo, then press + to close."); pk_wait(); }
return failed;

sealed class Both(byte[] ask) : MemoryStream(ask) // reads the request, and keeps the answer apart
{
    public readonly MemoryStream Answer = new();
    public override void Write(byte[] b, int at, int n) => Answer.Write(b, at, n);
    public override void Write(ReadOnlySpan<byte> b) => Answer.Write(b);
}
