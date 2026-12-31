// A test: does PKHeX run on the Switch itself, and how fast? GPLv3, like PKHeX.
// It makes a real event Pokémon, checks it, spoils it, and checks it again. The same program runs on a computer, so the answers can be compared.
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using PKHeX.Core;

[DllImport("__Internal")] static extern void console_ensure_init();
[DllImport("__Internal")] static extern void console_update();
[DllImport("__Internal")] static extern unsafe void pk_save(byte* data, int size);
[DllImport("__Internal")] static extern void pk_wait();
[DllImport("__Internal")] static extern IntPtr pk_kind();
[DllImport("__Internal")] static extern void pk_mark(int step);

var onSwitch = OperatingSystem.IsOSPlatform("libnx");
if (onSwitch) { pk_mark(1); console_ensure_init(); pk_mark(2); }
var kind = onSwitch ? Marshal.PtrToStringUTF8(pk_kind()) : "computer";
var log = new StringBuilder(); var good = true;
void Say(string s)
{
    log.Append(s).Append('\n'); Console.WriteLine(s); if (!onSwitch) return;
    console_update(); var b = Encoding.UTF8.GetBytes(log.ToString()); unsafe { fixed (byte* p = b) pk_save(p, b.Length); }
}
void Step(string name, Func<string> f)
{
    var t = Stopwatch.StartNew(); string s; try { s = f(); } catch (Exception e) { good = false; s = "FAILED: " + e; }
    Say($"{name}: {s}  [{t.ElapsedMilliseconds} ms]");
}
Say("PKHeX on the Switch: test 3, " + kind); Say("");
PKM? pk = null; var me = new SimpleTrainerInfo(GameVersion.VL) { OT = "PKSM", TID16 = 12345, SID16 = 54321, Language = 2 };
Step("Names", () => GameInfo.GetStrings("en").Species[25]);
Step("Events", () => $"{EncounterEvent.MGDB_G9.Length} for Scarlet and Violet");
Step("Make one", () => { pk = EncounterEvent.MGDB_G9.First(g => g.Species != 0 && !g.IsEgg).ConvertToPKM(me); return $"{GameInfo.GetStrings("en").Species[pk.Species]}, level {pk.CurrentLevel}"; });
Step("First check", () => new LegalityAnalysis(pk!).Valid ? "legal" : "NOT legal");
Step("Second check", () => new LegalityAnalysis(pk!).Valid ? "legal" : "NOT legal");
Step("After changing its level to 1", () => { pk!.CurrentLevel = 1; pk.RefreshChecksum(); var la = new LegalityAnalysis(pk); return (la.Valid ? "legal" : "NOT legal") + "\n" + la.Report("en"); });
Step("30 checks, like a full box", () => { var n = 0; for (var i = 0; i < 30; i++) n += new LegalityAnalysis(pk!).Valid ? 1 : 0; return $"{n} legal"; });
Step("A wild Pokemon from scratch", () => { var w = new PK9 { Species = 25, Move1 = 33, OriginalTrainerName = "PKSM", CurrentLevel = 5 }; w.RefreshChecksum(); return new LegalityAnalysis(w).Valid ? "legal" : "NOT legal"; });
Say(""); Say($"Memory in use: {GC.GetTotalMemory(false) / 1048576} MB"); Say(good ? $"ALL DONE. Saved to /switch/pksm/pkhex-test-{kind}.txt" : $"SOMETHING FAILED. Send Claude /switch/pksm/pkhex-test-{kind}.txt");
if (onSwitch) { Say("Press + to close."); pk_wait(); }
return good ? 0 : 1;
