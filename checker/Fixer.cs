// Makes a Pokémon legal: small repairs first, and only if those aren't enough, a rebuild by Auto Legality Mod
// (https://github.com/santacrab2/PKHeX-Plugins, MIT). A result counts only if PKHeX calls it legal and it is still the same species.
using System;
using System.Linq;
using PKHeX.Core;
using PKHeX.Core.AutoMod;

static class Fixer
{
    public static void Setup()
    {
        // The word filter also flags harmless names, as it looks inside words. A name that is already in someone's game
        // isn't a reason to call a Pokémon illegal, or to rebuild it. Engine.Check mentions it instead.
        ParseSettings.Settings.WordFilter.CheckWordFilter = false;
        Legalizer.EnableEasterEggs = false; // otherwise it answers a failure with a joke Pokémon
        APILegality.EnableDevMode = true;   // both are built from matching source here, so there is no version to compare
        APILegality.SetAllLegalRibbons = false; APILegality.UseMarkings = false; APILegality.SetMatchingBalls = false; APILegality.ForceLevel100for50 = false;
        APILegality.AllowBatchCommands = false; APILegality.Timeout = 15;
    }
    static bool Legal(PKM pk) => new LegalityAnalysis(pk).Valid;
    static int Problems(PKM pk)
    {
        var la = new LegalityAnalysis(pk); if (la.Valid) return 0;
        return 1 + la.Results.Count(r => !r.Valid) + la.Info.Moves.Count(m => !m.Valid) + la.Info.Relearn.Count(m => !m.Valid);
    }
    static PKM Tidy(PKM pk) { pk.ResetPartyStats(); if (pk is PB7 b) b.ResetCP(); pk.RefreshChecksum(); return pk; }

    static readonly Action<PKM>[] Small =
    [
        p => { if (p.CurrentLevel < p.MetLevel) p.CurrentLevel = p.MetLevel; },
        p => { if (p.IsNicknamed) return; p.SetDefaultNickname(); },
        p => p.HealPP(),
        p => { p.Move1_PPUps = p.Move2_PPUps = p.Move3_PPUps = p.Move4_PPUps = 0; p.HealPP(); },
        p => { p.SetRelearnMoves(new LegalityAnalysis(p)); },
        p => { if (p is IRibbonSetAffixed a) a.AffixedRibbon = AffixedRibbon.None; },
        p => { p.HeldItem = 0; },
        p => { p.EV_HP = p.EV_ATK = p.EV_DEF = p.EV_SPA = p.EV_SPD = p.EV_SPE = 0; },
        p => { if (p is IHyperTrain h) h.HyperTrainFlags = 0; },
        p => { p.RefreshAbility(0); }, p => { p.RefreshAbility(1); }, p => { p.RefreshAbility(2); },
        p => { p.Ball = 4; },
        p => { p.Gender = p.GetSaneGender(); },
        // one wrong move at a time, taking the ones it could really know at its level
        p => Moves(p, false, MoveSourceType.LevelUp), p => Moves(p, true, MoveSourceType.LevelUp), p => Moves(p, false, MoveSourceType.All), p => Moves(p, true, MoveSourceType.All),
        p => { p.OriginalTrainerFriendship = p.PersonalInfo.BaseFriendship; },
    ];
    static void Moves(PKM p, bool all, MoveSourceType from)
    {
        var la = new LegalityAnalysis(p); if (la.Info.Moves.All(m => m.Valid)) return;
        Span<ushort> can = stackalloc ushort[4]; la.GetSuggestedCurrentMoves(can, from); var now = p.Moves;
        var keep = all ? [] : now.Where((m, i) => m != 0 && la.Info.Moves[i].Valid).ToList();
        foreach (var m in can) if (keep.Count < 4 && m != 0 && !keep.Contains(m)) keep.Add(m);
        while (keep.Count < 4) keep.Add(0);
        p.SetMoves(keep.ToArray()); p.HealPP();
    }

    static PKM Repair(PKM pk, out int left)
    {
        var best = Tidy(pk.Clone()); left = Problems(best);
        for (var round = 0; round < 2 && left > 0; round++)
            foreach (var step in Small)
            {
                var t = best.Clone(); try { step(t); } catch (ArgumentException) { continue; }
                Tidy(t); var n = Problems(t); if (n < left) { best = t; left = n; } // keep a repair only if it really helped
                if (left == 0) return best;
            }
        return best;
    }

    public static (int, string, PKM?) Run(PKM pk)
    {
        if (Legal(pk)) return (0, "This Pokémon is already legal, so there's nothing to change.", null);
        if (pk.Species == 0 || pk.IsEgg) return (2, "Eggs can't be made legal automatically.", null);

        var best = Repair(pk, out var left); if (left == 0) return (1, "Small repairs were enough.", best);

        // Rebuild from a real encounter, as the same trainer.
        var tr = new SimpleTrainerInfo(pk.Version) { OT = pk.OriginalTrainerName, TID16 = pk.TID16, SID16 = pk.SID16, Gender = pk.OriginalTrainerGender, Language = pk.Language, Context = pk.Context, Generation = pk.Format };
        // Its encounters can be from the paired game too, so register the same trainer for every version of these games.
        TrainerSettings.Clear(); TrainerSettings.DefaultOT = tr.OT; TrainerSettings.DefaultTID16 = tr.TID16; TrainerSettings.DefaultSID16 = tr.SID16;
        foreach (var v in Enum.GetValues<GameVersion>().Where(v => v.IsValidSavedVersion() && v.Context == pk.Context).Prepend(pk.Version).Distinct()) TrainerSettings.Register(new SimpleTrainerInfo(v) { OT = tr.OT, TID16 = tr.TID16, SID16 = tr.SID16, Gender = tr.Gender, Language = tr.Language, Context = pk.Context, Generation = pk.Format });
        PKM? theirs = null; // an event gift with its own trainer, used only if nothing can belong to the right one
        bool Mine(PKM? m) { if (m is null) return false; if (m.OriginalTrainerName == pk.OriginalTrainerName && m.TID16 == pk.TID16 && m.SID16 == pk.SID16) return true; theirs ??= m; return false; }
        if (Rebuild(tr, pk, pk) is { } a && Mine(a)) return (1, "It was rebuilt from a real encounter, keeping what could be kept.", a);
        if (Rebuild(tr, best, pk) is { } b && Mine(b)) return (1, "It was rebuilt from a real encounter, keeping what could be kept.", b);
        if (LastResort(pk) is { } c) return (1, "This couldn't exist as it was, so more had to change. Look through the list carefully.", c);
        if (pk.IsShiny) // no shiny one can exist, so start over from how it was, only without that
        {
            const string why = "No legal shiny version was found, so it isn't shiny any more. ";
            var plain = pk.Clone(); plain.SetUnshiny(); var tidy = Repair(plain, out left); if (left == 0) return (1, why + "Everything else could stay, or needed only small repairs.", tidy);
            if (Rebuild(tr, plain, pk) is { } d && Mine(d)) return (1, why + "It was rebuilt from a real encounter, keeping what could be kept.", d);
            if (LastResort(plain) is { } e) return (1, why + "More had to change too. Look through the list carefully.", e);
        }
        if (theirs is not null) return (1, "This only fits as an event gift, so it gets the event's own trainer.", theirs);
        return (2, "No legal version was found. This species may not be obtainable in this game, or only as a gift.", null);

        // Give up what can't be right, one thing more each time, until something works.
        PKM? LastResort(PKM from)
        {
            var less = from.Clone(); var given = 0;
            foreach (var give in new Action<PKM>[]
            {
                p => { p.SetMoves([0, 0, 0, 0]); }, p => { p.Ball = 4; p.HeldItem = 0; }, p => { p.RefreshAbility(0); p.Gender = p.GetSaneGender(); }, p => { p.SetDefaultNickname(); },
                Up(50), Up(60), Up(75), p => { p.IVs = [20, 20, 20, 20, 20, 20]; }, Up(100), p => { p.IVs = [31, 31, 31, 31, 31, 31]; },
            })
            {
                give(less); Tidy(less);
                if (Rebuild(tr, less, pk) is { } c && Mine(c)) return c;
                if (++given != 4) continue; // before raising the level: gifts often come with some perfect IVs
                var perfect = less.Clone(); perfect.IVs = [31, 31, 31, 31, 31, 31]; Tidy(perfect);
                if (Rebuild(tr, perfect, pk) is { } d && Mine(d)) return d;
            }
            return null;
        }
    }
    static Action<PKM> Up(byte level) => p => { p.CurrentLevel = Math.Max(p.CurrentLevel, level); }; // some are only found at higher levels
    static PKM? Rebuild(ITrainerInfo tr, PKM from, PKM wanted)
    {
        PKM made; try { made = tr.Legalize(from.Clone()); } catch (Exception e) when (e is ArgumentException or InvalidOperationException or IndexOutOfRangeException or NullReferenceException) { return null; }
        if (made.Species != wanted.Species || made.GetType() != wanted.GetType()) return null;
        foreach (var extra in new Action<PKM>[] { p => { p.CurrentFriendship = wanted.CurrentFriendship; }, p => { p.HeldItem = wanted.HeldItem; }, p => { p.Ball = wanted.Ball; }, p => { p.SetMarkingsFrom(wanted); } })
        {
            var t = made.Clone(); extra(t); Tidy(t); if (Legal(t)) made = t; // small things it doesn't carry over
        }
        return Legal(Tidy(made)) ? made : null;
    }
    static void SetMarkingsFrom(this PKM to, PKM from)
    {
        if (to is IAppliedMarkings<bool> a && from is IAppliedMarkings<bool> b) for (var i = 0; i < a.MarkingCount; i++) a.SetMarking(i, b.GetMarking(i));
        if (to is IAppliedMarkings<MarkingColor> c && from is IAppliedMarkings<MarkingColor> d) for (var i = 0; i < c.MarkingCount; i++) c.SetMarking(i, d.GetMarking(i));
    }
}
