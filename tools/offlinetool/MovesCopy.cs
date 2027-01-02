// OfflineTool Moves tab: "Copy from another hero". Four ways (the "What to copy" list):
//   The whole move (the default, 2026-12-16): "replace <B move> <A move>". The game runs A's own move wherever B's
//     would start: movement, hit, what happens to the target, armor, windows, recoveries, follow-ups
//     (src/moves/movereplace.c). Nothing to list as "not copied".
//   Numbers and timing, with or without the animation, or only the animation (steps 4A / 4B, 2026-12-10): below.
// Hero B's selected move gets hero A's move as ordinary changes (the same keys the Moves tab writes):
//   values        damage, stamina damage, bleed, unblockable, flags, knockback (the ability), stamina cost, range,
//                 hyper armor (the move)
//   timing        B's move gets a speed so it lasts as long as A's (B's own animation stays in sync, like the
//                 game's out-of-stamina moves); its recovery moves (whiff / hit / blocked) the same way
//   windows       feint, recovery, miss and chain windows wherever both moves have a link to the same target
//                 (name); feint off when A's move has none
// What cannot be copied yet is listed (a link A has and B does not: adding links needs a graph edit, not done yet).
// Animation (step 4B): B keeps its own animation, unless "use the other hero's animation" is checked: then the move
// and its recoveries get "anim <B move> <A move>" lines (the game plays A's animation group for B's move; if A's hero
// is not in the match, the mod loads his moves and animations at the start of the match, see src/moves/moveapi.c).
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Windows.Forms;

partial class MovesPage
{
    class CopyStep { public string Text; public Action Apply; }

    static int Len(Mv m) { object o; return m.D.TryGetValue("len", out o) ? Convert.ToInt32(o, Inv) : 0; }
    static MoveField FieldOf(string key) { return F.First(f => f.Key == key); }

    // the out-of-stamina twin of a move in the same graph (OOS_<name>), or null
    Mv OosTwin(Mv m, IEnumerable<string> ids)
    {
        if (m.Name.StartsWith("OOS_")) return null;
        foreach (var id in ids) { Mv t; if (moves.TryGetValue(id, out t) && t.Name == "OOS_" + m.Name && t.Group == m.Group) return t; }
        return null;
    }

    string nA = "the other hero", nB = "this hero";   // hero names in the notes (set by PlanCopy)
    // every change that turns dst (current hero) into src (hero srcHero); notes = what cannot be copied
    List<CopyStep> PlanCopy(Mv dst, Mv src, Hero srcHero, List<string> notes, bool anim, bool animOnly = false)
    {
        var steps = new List<CopyStep>();
        var srcGraphs = GraphsOf(srcHero);
        string hero = CurHero.Name;
        nA = srcHero.Name; nB = hero;                 // names for the notes (A = copied from, B = this hero)
        var dstRec = Recoveries(dst); var srcRec = Recoveries(src, srcGraphs);
        if (animOnly)
        {
            // only the animation: the move and its matching recoveries play A's animation; every value stays B's
            var aids = new HashSet<string> { dst.Id };
            foreach (var r in dstRec) aids.Add(r.Id);
            var oldA = eff.Keys.Concat(pending.Keys).Where(k => IsAnim(k) && aids.Contains(k.Split('|')[1])).Distinct().ToList();
            if (oldA.Count > 0)
                steps.Add(new CopyStep { Text = "earlier animation copies of these moves are replaced (" + oldA.Count + ")", Apply = delegate {
                    foreach (var k in oldA) { if (eff.ContainsKey(k)) pending[k] = new Pend { Val = null, Hero = hero }; else pending.Remove(k); } } });
            AddAnim(steps, dst, src, srcHero, "the move");
            foreach (var suffix in new[] { "_Miss", "_Hit", "_BadBlocked", "_GoodBlocked" })
            {
                var dr = dstRec.FirstOrDefault(x => x.Name.EndsWith(suffix)); var sr = srcRec.FirstOrDefault(x => x.Name.EndsWith(suffix));
                if (dr != null && sr != null) AddAnim(steps, dr, sr, srcHero, dr.Name);
            }
            int dl = Len(dst), sl = Len(src);
            if (dl > 0 && sl > 0 && dl != sl)
                notes.Add("The moves have different lengths (" + nB + " " + FramesToMs(dl) + " ms, " + nA + " " + FramesToMs(sl) + " ms): " + nA + "'s animation is fitted to " + nB + "'s timing.");
            return steps;
        }

        // 0. earlier changes of the moves involved go first (the copy replaces them)
        var ids = new HashSet<string> { dst.Id };
        foreach (var r in dstRec) ids.Add(r.Id);
        var old = eff.Keys.Concat(pending.Keys).Where(k => { var p = k.Split('|'); return p[0] == "ability" ? (src.Ab.Length > 0 && p[1] == dst.Ab) : ids.Contains(p[1]); }).Distinct().ToList();
        if (old.Count > 0)
            steps.Add(new CopyStep { Text = "earlier changes of these moves are replaced (" + old.Count + ")", Apply = delegate {
                foreach (var k in old) { if (eff.ContainsKey(k)) pending[k] = new Pend { Val = null, Hero = hero }; else pending.Remove(k); } } });

        // 1. values of the ability and the move
        if (src.Ab.Length > 0 && dst.Ab.Length > 0)
        {
            HashSet<string> hs;
            int users = abHeroes.TryGetValue(dst.Ab, out hs) ? hs.Count : 1;
            if (users > 1) notes.Add(nB + "'s ability " + abils[dst.Ab].Name + " is also used by " + (users - 1) + " other hero(es): they change too.");
        }
        else if (src.Ab.Length > 0) notes.Add(nB + "'s move has no attack ability: damage and the other attack values are not copied.");
        foreach (var f in F)
        {
            if (f.Type == 'F' || f.Type == 'm' || f.Key == "speed") continue;
            string sv = Default(src, f), dv = Default(dst, f);
            if (sv == null || dv == null) continue;
            if (f.Type == 'a' && sv == "partly" && dv != "partly") { notes.Add("hyper armor: " + nA + "'s move has it only in some phases, " + nB + "'s move keeps its own."); continue; }
            var ff = f; string v = sv;
            steps.Add(new CopyStep { Text = sv == dv ? null : f.Head + ": " + Show(f, dv) + " -> " + Show(f, sv), Apply = delegate { SetValue(dst, ff, v, false); } });
        }

        // 2. timing: speed so B's move lasts as long as A's; recovery moves the same way (animation too, if wanted)
        if (anim) AddAnim(steps, dst, src, srcHero, "the move");
        AddSpeed(steps, notes, dst, src, "the move");
        foreach (var suffix in new[] { "_Miss", "_Hit", "_BadBlocked", "_GoodBlocked" })
        {
            var dr = dstRec.FirstOrDefault(x => x.Name.EndsWith(suffix)); var sr = srcRec.FirstOrDefault(x => x.Name.EndsWith(suffix));
            if (dr != null && sr != null) { if (anim) AddAnim(steps, dr, sr, srcHero, dr.Name); AddSpeed(steps, notes, dr, sr, dr.Name); AddLinks(steps, notes, dr, sr, dr.Name); }
            else if (sr != null && dr == null) notes.Add(nA + " has a recovery " + sr.Name + " that " + nB + "'s move does not have.");
        }

        // 3. feint and the other windows
        var sf = FeintLink(src); var df = FeintLink(dst);
        if (df != null && sf == null)
            steps.Add(new CopyStep { Text = "Feint: off (" + nA + "'s move cannot be feinted)", Apply = delegate { SetValue(dst, FieldOf("~feint"), "0", false); } });
        else if (sf != null && df == null)
        {
            var ft = FeintTemplate(dst);
            if (ft != null && CanAddFeint(dst))
                steps.Add(new CopyStep { Text = "Feint: added (the feint of " + ft.Name + ", as " + nA + "'s move can be feinted)",
                                         Apply = delegate { SetValue(dst, FieldOf("~feint"), "1", false); } });
            else notes.Add(nA + "'s move can be feinted, " + nB + " has no feint move and no heavy to borrow one from: not added.");
        }
        AddLinks(steps, notes, dst, src, "the move");
        return steps;
    }

    // the whole move: one line for the move (and one for its out-of-stamina twin, see CopyDialog); the earlier changes
    // of the move go, they would do nothing while it is replaced
    class WholeOpt { public bool Own = true, OwnChains, React; public string Voice = ""; public Hero Only; }     // Own: a private copy; Only: another hero who has this one's whole moveset
    WholeOpt whole = new WholeOpt();
    List<CopyStep> PlanReplace(Mv dst, Mv src, Hero srcHero, List<string> notes)
    {
        var o = whole;
        var steps = new List<CopyStep>();
        string hero = CurHero.Name;
        if (dst.Id == src.Id) return steps;
        var ids = new HashSet<string> { dst.Id };
        foreach (var r in Recoveries(dst)) ids.Add(r.Id);
        HashSet<string> hs;
        bool ownAb = dst.Ab.Length > 0 && (!abHeroes.TryGetValue(dst.Ab, out hs) || hs.Count <= 1) && CurHero.Own.Count(i => moves.ContainsKey(i) && moves[i].Ab == dst.Ab) <= 1;
        var old = eff.Keys.Concat(pending.Keys).Where(k => { var p = k.Split('|'); if (IsCopyId(p[1])) return BaseId(p[1]) == (o.Only == null ? dst.Id : BaseId(Current("rfor|" + dst.Id + "|" + o.Only.RootSet) ?? "0")); if (o.Only != null) return p[0] == "rfor" && p[1] == dst.Id && p[2] == o.Only.RootSet; if (p[0] == "rfor") return false; return p[0] == "ability" ? ownAb && p[1] == dst.Ab : ids.Contains(p[1]); }).Distinct().ToList();
        if (old.Count > 0)
            steps.Add(new CopyStep { Text = "earlier changes of this move and its recoveries are removed (" + old.Count + ")", Apply = delegate {
                foreach (var k in old) { if (eff.ContainsKey(k)) pending[k] = new Pend { Val = null, Hero = hero }; else pending.Remove(k); } } });
        string id = src.Id;
        steps.Add(new CopyStep { Text = dst.Name + " is now " + srcHero.Name + "'s " + src.Name + ": its movement, hit, what it does to the target, armor, timing and recoveries" + (o.Only != null ? ", only for " + o.Only.Name : ""),
                                 Apply = delegate {
                                     string was = o.Only != null ? Current("rfor|" + dst.Id + "|" + o.Only.RootSet) : null, cid = o.Only == null ? CopyId(dst.Id) : IsCopyId(was) ? was : FreeCopyId();
                                     if (o.Own) SetKey(CopyKey(cid), "", id + (o.OwnChains ? " chain " + dst.Id : "") + (o.React ? " react" : ""), true);
                                     if (o.Only != null) SetKey("rfor|" + dst.Id + "|" + o.Only.RootSet, "", o.Own ? cid : id, true); else SetKey(ReplKey(dst.Id), null, o.Own ? cid : id);
                                     if (o.Voice.Length > 0) SetKey("voice|" + (o.Own ? cid : id) + "|say", "", o.Voice, true);
                                 } });
        if (o.Own) steps.Add(new CopyStep { Text = o.OwnChains ? "after it: " + hero + "'s own follow-ups, as after " + dst.Name : "after it: " + srcHero.Name + "'s follow-ups, until the fighter is back in stance", Apply = delegate { } });
        if (o.Own && o.React) steps.Add(new CopyStep { Text = "hit during it: also what only " + srcHero.Name + " does then (a counter, say)", Apply = delegate { } });
        if (o.Voice.Length > 0) steps.Add(new CopyStep { Text = "voice: " + (o.Voice == "off" ? "silent" : o.Voice == "other" ? "a shout of " + srcHero.Name : "a shout of " + hero), Apply = delegate { } });
        notes.Add("The button and the conditions to start it stay " + hero + "'s.");
        if (dst.Ab.Length > 0 && !ownAb && eff.Keys.Concat(pending.Keys).Any(k => k.StartsWith("ability|" + dst.Ab + "|") && Current(k) != null))
            notes.Add("The attack values you changed earlier on " + dst.Name + " (damage...) also belong to other moves, e.g. its version without lock-on: they stay. Set them back in the list if you don't want them.");
        if (!o.Own && srcHero.Name != hero) notes.Add("Combos after it go on with " + srcHero.Name + "'s attacks, until the fighter is back in stance.");
        notes.Add(o.Own ? "It has values of its own: change them in this row of the list. " + srcHero.Name + "'s move stays as it is." : "It is the same move as " + srcHero.Name + "'s: changes made to " + src.Name + " count for both.");
        return steps;
    }

    void AddAnim(List<CopyStep> steps, Mv dst, Mv src, Hero srcHero, string what)
    {
        if (dst.Id == src.Id) return;
        string id = src.Id;
        steps.Add(new CopyStep { Text = what + ": animation of " + srcHero.Name + " " + src.Name, Apply = delegate { SetKey(AnimKey(dst.Id), null, id); } });
    }

    void AddSpeed(List<CopyStep> steps, List<string> notes, Mv dst, Mv src, string what)
    {
        int dl = Len(dst), sl = Len(src);
        if (dl <= 0 || sl <= 0) return;
        double pct = Math.Round(dl * 100.0 / sl, 1);
        if (pct < 25 || pct > 400) { notes.Add(what + ": lengths too different (" + FramesToMs(dl) + " ms vs " + FramesToMs(sl) + " ms), speed not changed."); return; }
        var f = FieldOf("speed"); string v = Canon(f, pct);
        steps.Add(new CopyStep { Text = dl == sl ? null : what + ": speed " + pct.ToString("0.#", Inv) + " % (" + FramesToMs(dl) + " ms -> " + FramesToMs(sl) + " ms)",
                                 Apply = delegate { SetValue(dst, f, v, false); } });
    }

    // windows of links to the same target (name), feint included (A's frames: explicit edits win over speed)
    void AddLinks(List<CopyStep> steps, List<string> notes, Mv dst, Mv src, string what)
    {
        var used = new HashSet<int>();
        var sl = Links(src).Where(l => l.Type != 0).ToList();
        bool force = Len(dst) != Len(src);          // B gets a speed: its windows must be written as A's frames
        var dfe = FeintLink(dst); var sfe = FeintLink(src);
        foreach (var d in Links(dst).Where(l => l.Type != 0))
        {
            string tn = BaseTarget(TargetName(d.Target));
            Link s = null;
            if (dfe != null && sfe != null && d.Index == dfe.Index && !used.Contains(sfe.Index)) s = sfe;   // feint to feint
            if (s == null) s = sl.FirstOrDefault(x => !used.Contains(x.Index) && BaseTarget(TargetName(x.Target)) == tn);
            if (s == null) continue;
            if (dfe != null && sfe == null && d.Index == dfe.Index) continue;         // B's feint goes off (see PlanCopy)
            used.Add(s.Index);
            var dd = d; var ss = s; string hero = CurHero.Name;
            if (s.Start == d.Start && s.End == d.End && !force) continue;            // the same already
            steps.Add(new CopyStep {
                Text = (s.Start == d.Start && s.End == d.End) ? what + ": link to " + tn + " kept at " + MsText(s.Start) + "-" + MsText(s.End) + " ms (not scaled by the speed)"
                                                              : what + ": link to " + tn + " " + MsText(d.Start) + "-" + MsText(d.End) + " -> " + MsText(s.Start) + "-" + MsText(s.End) + " ms",
                Apply = delegate {
                    SetKey(Key(true, dst.Id, "link" + dd.Index + "_start"), dd.Start.ToString(Inv), ss.Start.ToString(Inv), force);
                    SetKey(Key(true, dst.Id, "link" + dd.Index + "_end"), dd.End.ToString(Inv), ss.End.ToString(Inv), force);
                } });
        }
        foreach (var s in sl.Where(x => !used.Contains(x.Index)))
        {
            Mv t;
            if (moves.TryGetValue(s.Target, out t) && t.Name.EndsWith("_Feint")) continue;      // reported with the feint
            notes.Add(what + ": " + nA + "'s move links to " + TargetName(s.Target) + " (" + MsText(s.Start) + "-" + MsText(s.End) + " ms), " + nB + "'s has no such link: not copied.");
        }
    }

    // how well A's move (src) fits B's (dst) for a copy, as the copy itself matches them: A's recovery moves that B
    // also has, and A's windows (links) whose target B's move also links to (the others are listed as not copied)
    string Fit(Mv src, Dictionary<string, List<Mv>> srcGraphs, List<Mv> dstRec, HashSet<string> dstTargets)
    {
        var srcRec = Recoveries(src, srcGraphs);
        int rb = 0, rs = 0;
        foreach (var suf in new[] { "_Miss", "_Hit", "_BadBlocked", "_GoodBlocked" })
        {
            if (!srcRec.Any(x => x.Name.EndsWith(suf))) continue;
            rs++;
            if (dstRec.Any(x => x.Name.EndsWith(suf))) rb++;
        }
        var sl = Links(src).Where(l => l.Type != 0).Select(l => BaseTarget(TargetName(l.Target))).ToList();
        return "recoveries " + rb + "/" + rs + ", windows " + sl.Count(t => dstTargets.Contains(t)) + "/" + sl.Count;
    }

    // ------------------------------------------------------------ dialog
    void CopyDialog()
    {
        var dst = g.CurrentRow != null ? g.CurrentRow.Tag as Mv : null;
        if (!loaded || dst == null) { MainForm.Instance.Log("Moves: select the move (row) that should get the copy first."); return; }
        var me = CurHero;
        var dlg = new Form { Text = "Copy a move onto " + dst.Name + " (" + me.Name + ")", Width = 1000, Height = 640, StartPosition = FormStartPosition.CenterParent, Font = Font };
        var top = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Padding = new Padding(6) };
        var cHeroSrc = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 170, MaxDropDownItems = 30 };
        foreach (var h in heroes) cHeroSrc.Items.Add(h.Name);
        var tS = new TextBox { Width = 160 };
        var chkOos = new CheckBox { Text = "Also the out-of-stamina versions", AutoSize = true, Checked = true, Margin = new Padding(12, 5, 3, 0) };
        var cWhat = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 230 };
        cWhat.Items.AddRange(new object[] { "The whole move", "Numbers and timing", "Numbers, timing and animation", "Animation only" });
        cWhat.SelectedIndex = 0;
        var chkAtt = new CheckBox { Text = "Attacks only", AutoSize = true, Margin = new Padding(12, 5, 3, 0) };      // (a whole move can be any move: stances, dodges, blocks, counters ..)
        top.Controls.AddRange(new Control[] { UI.L("Copy from hero:"), cHeroSrc, UI.L("Search:"), tS, UI.L("What to copy:"), cWhat, chkOos, chkAtt });
        whole = new WholeOpt();
        var only = SetHero != null ? new List<Hero> { me } : new List<Hero>();      // (the list is another hero's then)
        var opt = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Padding = new Padding(6, 0, 6, 6) };
        var oOwn = new CheckBox { Text = "Values of its own", AutoSize = true, Checked = true, Margin = new Padding(3, 5, 12, 0) };
        var oAfter = UI.Combo(false, "the other hero's follow-ups", me.Name + "'s own follow-ups"); oAfter.Width = 190; oAfter.SelectedIndex = 0;
        var oHit = UI.Combo(false, me.Name + "'s reactions", "also the other hero's (counters)"); oHit.Width = 200; oHit.SelectedIndex = 0;
        var oVoice = UI.Combo(false, "as the game has it", "the other hero shouts", me.Name + " shouts", "silent"); oVoice.Width = 150; oVoice.SelectedIndex = 0;
        opt.Controls.AddRange(new Control[] { oOwn, UI.L("After it:"), oAfter, UI.L("When hit in it:"), oHit, UI.L("Voice:"), oVoice });
        var oOnly = new CheckBox { Text = only.Count > 0 ? "Only for " + only[0].Name : "", AutoSize = true, Checked = only.Count > 0, Visible = only.Count > 0, Enabled = false, Margin = new Padding(12, 5, 3, 0) };
        opt.Controls.Add(oOnly);
        var lst = new ListBox { Dock = DockStyle.Left, Width = 500, IntegralHeight = false };
        var prev = new TextBox { Dock = DockStyle.Fill, Multiline = true, ReadOnly = true, TabStop = false, ScrollBars = ScrollBars.Vertical, Font = new Font("Consolas", 9f) };
        var bottom = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, Padding = new Padding(6) };
        var bCopy = UI.B("Copy (then Save to keep it)", null); var bCancel = UI.B("Cancel", delegate { dlg.Close(); });
        bottom.Controls.AddRange(new Control[] { bCopy, bCancel });
        var info = new Label { Dock = DockStyle.Bottom, Height = 52, ForeColor = Color.DimGray, Text =
            "The whole move: your hero does the other hero's real move. The other choices keep your move and only give it the other one's " +
            "numbers, timing or animation; for those the list shows how many of the other move's recoveries and windows your move can take. " +
            "The changes show in orange in the list; Save writes them like any other change." };
        dlg.Controls.Add(prev); dlg.Controls.Add(lst); dlg.Controls.Add(opt); dlg.Controls.Add(top); dlg.Controls.Add(info); dlg.Controls.Add(bottom);

        List<Mv> srcMoves = new List<Mv>();
        Action fillList = delegate {
            lst.Items.Clear(); srcMoves.Clear();
            var h = heroes.FirstOrDefault(x => x.Name == (string)cHeroSrc.SelectedItem);
            if (h == null) return;
            string q = tS.Text.Trim();
            foreach (var id in h.Own)
            {
                Mv m;
                if (!moves.TryGetValue(id, out m) || (m.Ab.Length == 0 && (chkAtt.Checked || cWhat.SelectedIndex != 0))) continue;
                if (q.Length > 0 && m.Name.IndexOf(q, StringComparison.OrdinalIgnoreCase) < 0 && m.Group.IndexOf(q, StringComparison.OrdinalIgnoreCase) < 0) continue;
                srcMoves.Add(m);
            }
            srcMoves.Sort((a, b) => string.Compare(a.Name, b.Name, StringComparison.OrdinalIgnoreCase));
            var sg = GraphsOf(h); var dRec = Recoveries(dst);
            var dTargets = new HashSet<string>(Links(dst).Where(l => l.Type != 0).Select(l => BaseTarget(TargetName(l.Target))));
            foreach (var m in srcMoves) lst.Items.Add(m.Name + "   (" + m.Group + ")" + (cWhat.SelectedIndex == 0 ? "" : "   " + Fit(m, sg, dRec, dTargets)));
            int same = srcMoves.FindIndex(m => m.Name == dst.Name);
            if (same >= 0) lst.SelectedIndex = same;
        };
        List<CopyStep> plan = null;
        Action preview = delegate {
            plan = null; prev.Clear();
            var h = heroes.FirstOrDefault(x => x.Name == (string)cHeroSrc.SelectedItem);
            if (h == null || lst.SelectedIndex < 0) return;
            var src = srcMoves[lst.SelectedIndex];
            var notes = new List<string>();
            int what = cWhat.SelectedIndex;
            Func<Mv, Mv, List<CopyStep>> mk = (d, s) => what == 0 ? PlanReplace(d, s, h, notes) : PlanCopy(d, s, h, notes, what >= 2, what == 3);
            if (dst.Id == src.Id) { prev.Text = "That is the same move."; return; }
            plan = mk(dst, src);
            var lines = new List<string> { me.Name + " " + dst.Name + "  <-  " + h.Name + " " + src.Name, "" };
            lines.AddRange(plan.Where(s => s.Text != null).Select(s => "  " + s.Text));
            if (chkOos.Checked)
            {
                var d2 = OosTwin(dst, me.Own.Concat(me.Shared)); var s2 = OosTwin(src, h.Own.Concat(h.Shared));
                if (d2 != null && s2 != null)
                {
                    lines.Add(""); lines.Add("Out of stamina: " + d2.Name + "  <-  " + s2.Name);
                    var p2 = mk(d2, s2);
                    lines.AddRange(p2.Where(s => s.Text != null).Select(s => "  " + s.Text));
                    plan.AddRange(p2);
                }
                else if (d2 != null || s2 != null) notes.Add("Only one of the two moves has an out-of-stamina version: that one is not copied.");
            }
            if (plan.All(s => s.Text == null)) lines.Add("  (the values are already the same)");
            if (what != 1) notes.Add("If " + h.Name + " is not in the match, " + h.Name + "'s moves and animations are loaded for it a moment after the match starts.");
            if (notes.Count > 0) { lines.Add(""); lines.Add(what == 0 ? "Good to know:" : "Not copied / note:"); lines.AddRange(notes.Distinct().Select(n => "  - " + n)); }
            prev.Text = string.Join("\r\n", lines);
        };
        cHeroSrc.SelectedIndexChanged += delegate { fillList(); preview(); };
        tS.TextChanged += delegate { fillList(); preview(); };
        lst.SelectedIndexChanged += delegate { preview(); };
        chkOos.CheckedChanged += delegate { preview(); };
        EventHandler opts = delegate {
            whole.Own = oOwn.Checked; oAfter.Enabled = oHit.Enabled = oOwn.Checked; whole.OwnChains = oAfter.SelectedIndex == 1; whole.React = oHit.SelectedIndex == 1;
            whole.Voice = new[] { "", "other", "shout", "off" }[oVoice.SelectedIndex]; whole.Only = oOnly.Checked && only.Count > 0 ? only[0] : null; preview();
        };
        oOwn.CheckedChanged += opts; oAfter.SelectedIndexChanged += opts; oHit.SelectedIndexChanged += opts; oVoice.SelectedIndexChanged += opts; oOnly.CheckedChanged += opts;
        whole.Only = only.FirstOrDefault();
        if (Current(ReplKey(dst.Id)) != null || only.Count > 0 && Current("rfor|" + dst.Id + "|" + only[0].RootSet) != null)
            bottom.Controls.Add(UI.B("Its own move again", delegate {
                var d2 = OosTwin(dst, me.Own.Concat(me.Shared));
                foreach (var d in new[] { dst, d2 }) if (d != null) { string w = only.Count > 0 ? Current("rfor|" + d.Id + "|" + only[0].RootSet) : null; Drop(CopyKeys(w != null ? BaseId(w) : d.Id)); Drop(new[] { ReplKey(d.Id) }.Concat(only.Select(h => "rfor|" + d.Id + "|" + h.RootSet)).Where(k => Current(k) != null)); }
                MainForm.Instance.Log("Moves: " + dst.Name + " is the hero's own move again. Save to keep it."); dlg.Close(); Fill();
            }));
        EventHandler again = delegate {
            Mv keep = lst.SelectedIndex >= 0 ? srcMoves[lst.SelectedIndex] : null;
            chkAtt.Enabled = cWhat.SelectedIndex == 0; opt.Visible = cWhat.SelectedIndex == 0; fillList();
            int at = srcMoves.IndexOf(keep); if (at >= 0) lst.SelectedIndex = at;
            preview();
        };
        cWhat.SelectedIndexChanged += again; chkAtt.CheckedChanged += again;
        bCopy.Click += delegate {
            if (plan == null) return;
            foreach (var s in plan) s.Apply();
            MainForm.Instance.Log("Moves: copied onto " + dst.Name + " (" + plan.Count(s => s.Text != null) + " change(s)); Save to keep it.");
            dlg.Close();
            Fill();
        };
        if (cHeroSrc.Items.Count > 0) cHeroSrc.SelectedIndex = 0;
        dlg.ShowDialog(this);
    }
}
