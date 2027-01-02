// OfflineTool Moves tab, 2027-01: a replaced move with values of its own, moves on a button of your choice, whole movesets, what
// follows what, undo after saving, profiles and movesets as one file, and the list of every change (the Changes tab).
//
// A replaced move with values of its own is a private copy the game makes (src/moves/movecopy.c):
//   copy <copy id> <src move> [chain <move>] [react]      replace <move> <copy id>      move|ability <copy id> <field> <value>
//   copy id = c + 15 digits: the last 34 bits are the move it stands for, the 26 before are 0, or a recovery's last 26 bits
//   (the copy brings its own recoveries); its attack ability has the same id with an a in front.
//   chain: it goes on with that move's follow-ups instead of the other hero's; react: what only the other hero does when hit.
// A row of the list whose move is replaced like this shows (and changes) the copy's values.
//   add <move> <target> <button> [start end]    a button of your own in a move    (src/moves/movelink.c)
//   moveset <root set> <other root set>         a whole moveset                   replace <move> <other> for <root set>
//   voice <move> other|shout|off                what is heard with a move          (src/moves/movevoice.c)
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;
using System.Windows.Forms;

// every movesets file in one text: what undo, profiles and sharing keep. It is a movesets file itself ("# file X" are comments)
static class MoveSets
{
    public static string Dir { get { return Path.Combine(Paths.Root, "movesets"); } }
    public static string Sub(string n) { return Path.Combine(Dir, n); }
    const string First = "# For Honor Unchained moveset";
    static IEnumerable<string> Files()
    {
        if (!Directory.Exists(Dir)) return new string[0];
        return Directory.GetFiles(Dir, "*.txt").Where(p => !Path.GetFileName(p).Equals("movenames_extra.txt", StringComparison.OrdinalIgnoreCase)).OrderBy(x => x, StringComparer.OrdinalIgnoreCase);
    }
    static string Norm(string t) { return (t ?? "").Replace("\r\n", "\n").TrimEnd('\n'); }
    public static string State()
    {
        var sb = new StringBuilder(First + "\n");
        foreach (var p in Files()) { string t = Norm(Paths.ReadShared(p)).TrimStart('\uFEFF'); if (t.Length > 0) sb.Append("# file " + Path.GetFileName(p) + "\n" + t + "\n"); }
        return sb.ToString();
    }
    // the files of a text; a plain movesets file (nothing but lines) is one file with that name
    static Dictionary<string, string> Split(string text, string name)
    {
        var r = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        string cur = null; var sb = new StringBuilder();
        Action end = delegate { if (cur != null && sb.ToString().Trim().Length > 0) r[cur] = (r.ContainsKey(cur) ? r[cur] : "") + sb; sb.Clear(); };
        foreach (var l in Norm(text).TrimStart('\uFEFF').Split('\n'))
        {
            if (l.StartsWith("# file ", StringComparison.Ordinal))
            {
                end();
                cur = Path.GetFileName(l.Substring(7).Trim().Replace('/', '\\'));       // (only a name: a file from somebody else can't write anywhere else)
                foreach (var c in Path.GetInvalidFileNameChars()) cur = cur.Replace(c, '_');
                if (!cur.EndsWith(".txt", StringComparison.OrdinalIgnoreCase) || cur.Equals("movenames_extra.txt", StringComparison.OrdinalIgnoreCase)) cur = "shared.txt";
                continue;
            }
            if (cur == null) { if (l.StartsWith(First, StringComparison.Ordinal) || l.Trim().Length == 0) continue; cur = name; }
            sb.Append(l + "\n");
        }
        end();
        return r;
    }
    public static bool Put(string state)          // the movesets folder becomes exactly this
    {
        try
        {
            Directory.CreateDirectory(Dir);
            var want = Split(state, "shared.txt");
            foreach (var p in Files().ToList()) if (!want.ContainsKey(Path.GetFileName(p))) File.Delete(p);
            foreach (var kv in want)
            {
                string p = Path.Combine(Dir, kv.Key);
                if (File.Exists(p) && Norm(Paths.ReadShared(p)) == Norm(kv.Value)) continue;
                File.WriteAllText(p + ".tmp", Norm(kv.Value).Replace("\n", "\r\n") + "\r\n", new UTF8Encoding(false));
                if (File.Exists(p)) File.Delete(p);
                File.Move(p + ".tmp", p);
            }
            return true;
        }
        catch (Exception ex) { MessageBox.Show("Could not write the movesets: " + ex.Message, "Moves"); return false; }
    }
    // ---- history: movesets\history\<n>.txt = the state after the n-th change, at.txt = the one in effect. The game's own tool uses the same files
    const int Most = 200;
    static string H(int n) { return Path.Combine(Sub("history"), n.ToString("0000", CultureInfo.InvariantCulture) + ".txt"); }
    static int At { get { int n; string t = File.Exists(AtFile) ? Paths.ReadShared(AtFile) : null; return t != null && int.TryParse(t.Trim(), out n) ? n : 0; } set { File.WriteAllText(AtFile, value.ToString(CultureInfo.InvariantCulture)); } }
    static string AtFile { get { return Path.Combine(Sub("history"), "at.txt"); } }
    static void Push(string s)
    {
        int n = At + 1;
        Directory.CreateDirectory(Sub("history"));
        for (int i = n; File.Exists(H(i)); i++) File.Delete(H(i));
        File.WriteAllText(H(n), s, new UTF8Encoding(false));
        if (File.Exists(H(n - Most))) File.Delete(H(n - Most));
        At = n;
    }
    public static void Note()                      // before and after every change: the state now, if it isn't the last one
    {
        try { string s = State(); int n = At; if (n == 0 || !File.Exists(H(n)) || Norm(Paths.ReadShared(H(n))) != Norm(s)) Push(s); }
        catch (Exception ex) { MainForm.Instance.Log("Moves: this change can't be undone later: " + ex.Message); }
    }
    public static bool CanStep(int by) { int n = At + by; return n > 0 && File.Exists(H(n)); }
    public static bool Step(int by)                // -1 undo, 1 redo
    {
        if (by < 0) Note();
        int n = At + by;
        if (n < 1 || !File.Exists(H(n)) || !Put(Paths.ReadShared(H(n)))) return false;
        At = n;
        return true;
    }
}

partial class MovesPage
{
    // ------------------------------------------------------------ private copies
    static bool IsCopyId(string id) { return id != null && id.Length == 16 && (id[0] == 'c' || id[0] == 'a'); }
    static ulong Hex(string id) { ulong v; return ulong.TryParse(id, NumberStyles.HexNumber, Inv, out v) ? v : 0; }
    static string CopyId(string move) { return (0xC000000000000000UL | (Hex(move) & 0x3FFFFFFFFUL)).ToString("x"); }
    static string SubId(string copy, string rec) { return (Hex(copy) | ((Hex(rec) & 0x3FFFFFFUL) << 34)).ToString("x"); }
    static string BaseId(string id) { return IsCopyId(id) ? (Hex(id) & 0x3FFFFFFFFUL).ToString("x") : id; }      // the move a copy (or its recovery, or its ability) stands for
    static string CopyKey(string copyId) { return "copy|" + copyId + "|src"; }
    class CopyOf { public Mv Src; public string Chain = ""; public bool React; }
    CopyOf CopyDef(string copyId)
    {
        string v = Current(CopyKey(copyId)); Mv s;
        var p = (v ?? "").Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
        if (p.Length == 0 || !moves.TryGetValue(p[0], out s)) return null;
        int c = Array.IndexOf(p, "chain");
        return new CopyOf { Src = s, Chain = c > 0 && c + 1 < p.Length ? p[c + 1] : "", React = p.Contains("react") };
    }
    Dictionary<string, Mv> virt = new Dictionary<string, Mv>();
    Mv Virtual(string id, Mv src)
    {
        Mv r; string k = id + "|" + src.Id;
        if (virt.TryGetValue(k, out r)) return r;
        string ab = src.Ab.Length > 0 && (Hex(id) >> 34 & 0x3FFFFFF) == 0 ? "a" + id.Substring(1) : "";
        if (ab.Length > 0) abils[ab] = new Ab { Id = ab, Name = abils[src.Ab].Name, D = abils[src.Ab].D };
        return virt[k] = new Mv { Id = id, Name = src.Name, Group = src.Group, Ab = ab, D = src.D };
    }
    // A hero with another hero's whole moveset: the list shows that one's moves, and what is changed on them counts only for the hero
    // (a private copy, made with the first change: "copy", "replace .. for"). ctx = the move of the list a change belongs to
    Hero SetHero { get { var h = CurHero; string v = h == null ? null : Current("set|" + h.RootSet + "|src"); return v == null ? null : heroes.FirstOrDefault(x => x.RootSet == v && x != h); } }
    Mv ctx;
    string ForRow(string moveId) { return "rfor|" + moveId + "|" + CurHero.RootSet; }
    string ForKey(string key)
    {
        var p = key.Split('|');
        if (ctx == null || IsCopyId(p[1]) || !(p[0] == "move" || p[0] == "ability" || p[0] == "xlink" || p[0] == "add" || p[0] == "voice" || p[0] == "anim")) return key;
        var rec = p[1] == ctx.Id || p[1] == ctx.Ab ? null : Recoveries(ctx).FirstOrDefault(r => r.Id == p[1]);
        if (p[1] != ctx.Id && p[1] != ctx.Ab && rec == null) return key;
        string c = Current(ForRow(ctx.Id));
        if (!IsCopyId(c))
        {
            c = FreeCopyId();
            pending[CopyKey(c)] = new Pend { Val = ctx.Id, Hero = CurHero.Name }; pending[ForRow(ctx.Id)] = new Pend { Val = c, Hero = CurHero.Name };
        }
        p[1] = rec != null ? SubId(c, rec.Id) : p[0] == "ability" ? "a" + c.Substring(1) : c;
        return string.Join("|", p);
    }
    // what the row's move is now: itself, or the private copy that plays instead
    Mv Act(Mv m)
    {
        if (!IsCopyId(m.Id) && SetHero != null)
        {
            string w = Current(ForRow(m.Id)); var d = IsCopyId(w) ? CopyDef(w) : null;
            if (d != null) return Virtual(w, d.Src);
        }
        string v = Current(ReplKey(m.Id));
        var c = IsCopyId(v) ? CopyDef(v) : null;
        return c != null ? Virtual(v, c.Src) : m;
    }
    Dictionary<string, Dictionary<string, List<Mv>>> graphsBy = new Dictionary<string, Dictionary<string, List<Mv>>>();
    Hero HeroOf(string id) { return heroes.FirstOrDefault(x => x.Own.Contains(id)) ?? heroes.FirstOrDefault(x => x.Shared.Contains(id)); }
    List<Mv> RecsOf(Mv m)                          // of a copy: the copy's own
    {
        if (!IsCopyId(m.Id)) return Recoveries(m);
        var c = CopyDef(m.Id); if (c == null) return new List<Mv>();
        var h = HeroOf(c.Src.Id); Dictionary<string, List<Mv>> gr;
        if (h == null) return new List<Mv>();
        if (!graphsBy.TryGetValue(h.Name, out gr)) graphsBy[h.Name] = gr = GraphsOf(h);
        return Recoveries(c.Src, gr).Select(r => Virtual(SubId(m.Id, r.Id), r)).ToList();
    }
    Hero ForHero(string copyId)                    // the hero a copy is for, who has this move's whole moveset ("replace .. for")
    {
        string b = BaseId(copyId), k = eff.Keys.Concat(pending.Keys).FirstOrDefault(x => x.StartsWith("rfor|") && IsCopyId(Current(x)) && BaseId(Current(x)) == b);
        return k == null ? null : heroes.FirstOrDefault(x => x.RootSet == k.Split('|')[2]);
    }
    string NameOf(string id)                       // of any id in a line
    {
        Mv m;
        if (!IsCopyId(id)) return moves.TryGetValue(id, out m) ? m.Name : id;
        var c = CopyDef("c" + (Hex(id) & 0x3FFFFFFFFUL).ToString("x15"));
        string b = BaseId(id), n = c == null ? "a private copy" : MoveLabel(c.Src.Id);
        if (c != null && (Hex(id) >> 34 & 0x3FFFFFF) != 0) { var r = RecsOf(Virtual(CopyId(b), c.Src)).FirstOrDefault(x => x.Id == id); if (r != null) n = MoveLabel(HeroOf(c.Src.Id) != null ? c.Src.Id : "") .Split(' ')[0] + " " + r.Name; }
        return n + (moves.TryGetValue(b, out m) ? " (as " + m.Name + ")" : ForHero(id) != null ? " (only for " + ForHero(id).Name + ")" : " (on a button)");
    }

    // ------------------------------------------------------------ the new lines: keys and back
    static readonly string[] Buttons = { "light", "heavy", "guardbreak", "zone", "dodge", "feint", "light_l", "light_r", "light_t", "heavy_l", "heavy_r", "heavy_t", "block", "emote", "sprint", "none" };
    static readonly string[] ButtonNames = { "Light attack", "Heavy attack", "Guardbreak", "Zone attack", "Dodge", "Feint", "Light attack, left", "Light attack, right", "Light attack, top", "Heavy attack, left",
                                             "Heavy attack, right", "Heavy attack, top", "All-block stance (held)", "An emote", "Sprint", "No button (by itself)" };
    static string ButtonName(string b) { int i = Array.IndexOf(Buttons, b); return i < 0 ? b : ButtonNames[i]; }
    static bool IsNew(string key) { return key.StartsWith("copy|") || key.StartsWith("add|") || key.StartsWith("set|") || key.StartsWith("rfor|") || key.StartsWith("voice|"); }
    // true = one of them (ok when key is set)
    static bool ParseNew(string[] p, out string key, out string val)
    {
        key = val = null; ulong a, b;
        string k = p[0].ToLowerInvariant();
        bool one = k == "replace" && p.Length > 3 && p[3].ToLowerInvariant() == "for";
        if (k != "copy" && k != "add" && k != "moveset" && k != "voice" && !one) return false;
        if (p.Length < 3 || !HexId(p[1], out a)) return true;
        string id = a.ToString("x");
        if (k == "voice") { string w = p[2].ToLowerInvariant(); if (w == "other" || w == "shout" || w == "off") { key = "voice|" + id + "|say"; val = w; } return true; }
        if (!HexId(p[2], out b)) return true;
        string to = b.ToString("x");
        if (k == "copy") { if (id.Length == 16 && id[0] == 'c') { key = CopyKey(id); val = (to + " " + string.Join(" ", p.Skip(3)).ToLowerInvariant()).Trim(); } }
        else if (k == "moveset") { key = "set|" + id + "|src"; val = to; }
        else if (one) { if (p.Length > 4 && HexId(p[4], out a)) { key = "rfor|" + id + "|" + a.ToString("x"); val = to; } }
        else if (p.Length == 4 || p.Length == 6) { string w = p[3].ToLowerInvariant(); if (Buttons.Contains(w)) { key = "add|" + id + "|" + to + "." + w; val = to + " " + w + (p.Length == 6 ? " " + p[4] + " " + p[5] : ""); } }
        return true;
    }
    static string RawNew(string key, string val)
    {
        var p = key.Split('|');
        switch (p[0])
        {
            case "copy": return "copy " + p[1] + " " + val;
            case "add": return "add " + p[1] + " " + val;
            case "set": return "moveset " + p[1] + " " + val;
            case "rfor": return "replace " + p[1] + " " + val + " for " + p[2];
            default: return "voice " + p[1] + " " + val;
        }
    }
    string SetName(string id)
    {
        foreach (var h in heroes) if (h.RootSet == id) return h.Name;
        return id;
    }
    string AddedText(string val) { var p = val.Split(' '); return ButtonName(p.Length > 1 ? p[1] : "") + ": " + (p.Length > 0 ? (IsCopyId(p[0]) ? NameOf(p[0]) : MoveLabel(p[0])) : ""); }
    string CommentNew(string key)
    {
        var p = key.Split('|'); string v = Current(key) ?? "";
        switch (p[0])
        {
            case "copy": { var c = CopyDef(p[1]); return c == null ? "a private copy" : "a private copy of " + MoveLabel(c.Src.Id) + (c.Chain.Length > 0 ? ", goes on with the follow-ups of " + NameOf(c.Chain) : "") + (c.React ? ", with what that hero does when hit" : ""); }
            case "add": { var w = v.Split(' '); var c = IsCopyId(w[0]) ? CopyDef(w[0]) : null; return "in " + NameOf(p[1]) + ", " + ButtonName(w.Length > 1 ? w[1] : "") + ": " + MoveLabel(c != null ? c.Src.Id : w[0]); }
            case "set": return SetName(p[1]) + " has the whole moveset of " + SetName(v);
            case "rfor": return NameOf(p[1]) + " is " + (IsCopyId(v) ? NameOf(v) : MoveLabel(v)) + ", only for " + SetName(p[2]);
            default: return NameOf(p[1]) + (v == "off" ? " without a voice" : v == "other" ? " with a shout of the hero it belongs to" : " with a shout");
        }
    }
    // a key that belongs to one of these moves (or to the private copy that stands for it)
    bool KeyOfMoves(string key, HashSet<string> own)
    {
        var p = key.Split('|');
        if (p[0] == "set") return CurHero != null && p[1] == CurHero.RootSet;
        if (p[0] == "rfor") return CurHero != null && p[2] == CurHero.RootSet;
        if (CurHero != null && IsCopyId(p[1]) && eff.Concat(pending.Where(x => x.Value.Val != null).Select(x => new KeyValuePair<string, string>(x.Key, x.Value.Val))).Any(e => e.Key.StartsWith("rfor|") && e.Key.EndsWith("|" + CurHero.RootSet) && BaseId(e.Value) == BaseId(p[1]))) return true;
        return own.Contains(IsCopyId(p[1]) ? BaseId(p[1]) : p[1]);
    }
    // everything that belongs to the private copy of this move (its line, its values, buttons in it)
    List<string> CopyKeys(string moveId)
    {
        return eff.Keys.Concat(pending.Keys).Distinct().Where(k => { var p = k.Split('|'); return IsCopyId(p[1]) && BaseId(p[1]) == moveId; }).ToList();
    }
    void Drop(IEnumerable<string> keys)
    {
        foreach (var k in keys.ToList()) { if (eff.ContainsKey(k)) pending[k] = new Pend { Val = null, Hero = CurHero != null ? CurHero.Name : "" }; else pending.Remove(k); }
    }

    // ------------------------------------------------------------ undo, redo
    Stack<Dictionary<string, Pend>> undoP = new Stack<Dictionary<string, Pend>>(), redoP = new Stack<Dictionary<string, Pend>>();
    Dictionary<string, Pend> lastP = new Dictionary<string, Pend>();
    static bool SameP(Dictionary<string, Pend> a, Dictionary<string, Pend> b) { Pend v; return a.Count == b.Count && a.All(x => b.TryGetValue(x.Key, out v) && v.Val == x.Value.Val); }
    void TrackPending()                            // after every change on the page
    {
        if (SameP(pending, lastP)) return;
        undoP.Push(lastP); redoP.Clear();
        lastP = new Dictionary<string, Pend>(pending);
    }
    void ForgetPending() { undoP.Clear(); redoP.Clear(); lastP = new Dictionary<string, Pend>(pending); }
    internal void Step(int by)
    {
        if (!loaded) return;
        g.EndEdit();
        var from = by < 0 ? undoP : redoP; var to = by < 0 ? redoP : undoP;
        if (from.Count > 0)
        {
            to.Push(new Dictionary<string, Pend>(pending));
            pending = from.Pop(); lastP = new Dictionary<string, Pend>(pending);
            Fill();
            MainForm.Instance.Log(by < 0 ? "Moves: one step back (not saved yet)." : "Moves: one step forward (not saved yet).");
            return;
        }
        if (by > 0 && pending.Count > 0) { MainForm.Instance.Log("Moves: nothing to redo."); return; }
        if (!MoveSets.Step(by)) { MainForm.Instance.Log(by < 0 ? "Moves: nothing to undo." : "Moves: nothing to redo."); return; }
        AfterFiles(by < 0 ? "the last saved change is undone" : "the change is back");
    }
    void AfterFiles(string what)                   // the files are different ones now
    {
        pending.Clear(); ForgetPending(); LoadEdits(true); Fill();
        MainForm.Instance.Log("Moves: " + what + " (" + eff.Count + " change(s) now).");
        if (MainForm.Instance.Live) MainForm.Instance.Send("fh_move reload");
    }
    protected override bool ProcessCmdKey(ref Message msg, Keys k)
    {
        if (!(g.IsCurrentCellInEditMode || tg.IsCurrentCellInEditMode || tSearch.Focused || tFill.Focused))
        {
            if (k == (Keys.Control | Keys.Z)) { Step(-1); return true; }
            if (k == (Keys.Control | Keys.Y)) { Step(1); return true; }
        }
        return base.ProcessCmdKey(ref msg, k);
    }

    // ------------------------------------------------------------ profiles, one file to share
    void ProfilesDialog()
    {
        if (!AskDiscard()) return;
        pending.Clear(); ForgetPending(); Fill();
        string dir = MoveSets.Sub("profiles"); Directory.CreateDirectory(dir);
        var f = new Form { Text = "Moveset profiles", Width = 560, Height = 420, StartPosition = FormStartPosition.CenterParent, MinimizeBox = false, MaximizeBox = false, ShowIcon = false, Font = Font };
        var l = new ListBox { Dock = DockStyle.Fill, IntegralHeight = false };
        var right = new FlowLayoutPanel { Dock = DockStyle.Right, Width = 190, FlowDirection = FlowDirection.TopDown, Padding = new Padding(6) };
        Action fill = delegate { object s = l.SelectedItem; l.Items.Clear(); foreach (var p in Directory.GetFiles(dir, "*.txt").OrderBy(x => x, StringComparer.OrdinalIgnoreCase)) l.Items.Add(Path.GetFileNameWithoutExtension(p)); if (s != null && l.Items.Contains(s)) l.SelectedItem = s; };
        Func<string> sel = () => l.SelectedItem == null ? null : Path.Combine(dir, (string)l.SelectedItem + ".txt");
        Action<string> use = path => {
            string t = Paths.ReadShared(path);
            if (t == null) return;
            MoveSets.Note();
            if (!MoveSets.Put(t)) return;
            MoveSets.Note(); AfterFiles("\"" + Path.GetFileNameWithoutExtension(path) + "\" is on"); f.Close();
        };
        Func<string, Button> add = t => { var b = new Button { Text = t, Width = 172, Height = 28 }; right.Controls.Add(b); return b; };
        add("Use this one").Click += delegate { if (sel() != null) use(sel()); };
        add("Save the changes now as...").Click += delegate {
            string n = SafeName(Microsoft.VisualBasic.Interaction.InputBox("Name of the profile:", "Moveset profiles", l.SelectedItem as string ?? "My moveset"));
            if (n.Length == 0) return;
            string p = Path.Combine(dir, n + ".txt");
            if (File.Exists(p) && MessageBox.Show("\"" + n + "\" is there already. Write the changes of now into it?", "Moves", MessageBoxButtons.YesNo) != DialogResult.Yes) return;
            File.WriteAllText(p, MoveSets.State().Replace("\n", "\r\n"), new UTF8Encoding(false)); fill(); l.SelectedItem = n;
        };
        add("Delete").Click += delegate { if (sel() != null && MessageBox.Show("Delete the profile \"" + l.SelectedItem + "\"?", "Moves", MessageBoxButtons.YesNo) == DialogResult.Yes) { File.Delete(sel()); fill(); } };
        add("Share: save as a file...").Click += delegate {
            using (var d = new SaveFileDialog { Filter = "Moveset (*.txt)|*.txt", FileName = (l.SelectedItem as string ?? "My moveset") + ".txt" })
                if (d.ShowDialog(f) == DialogResult.OK) File.WriteAllText(d.FileName, sel() != null ? Paths.ReadShared(sel()) : MoveSets.State().Replace("\n", "\r\n"), new UTF8Encoding(false));
        };
        add("Add a file you got...").Click += delegate {
            using (var d = new OpenFileDialog { Filter = "Moveset (*.txt)|*.txt" })
            {
                if (d.ShowDialog(f) != DialogResult.OK) return;
                string t = Paths.ReadShared(d.FileName); int ok = 0, no = 0;
                foreach (var x in (t ?? "").Replace("\r\n", "\n").Split('\n')) { string k, v; bool bad; if (ParseLine(x, out k, out v, out bad)) ok++; else if (bad) no++; }
                if (ok == 0) { MessageBox.Show("There are no move changes in that file.", "Moves"); return; }
                string n = SafeName(Path.GetFileNameWithoutExtension(d.FileName)), p = Path.Combine(dir, n + ".txt");
                for (int i = 2; File.Exists(p); i++) p = Path.Combine(dir, n + " " + i + ".txt");
                File.WriteAllText(p, t, new UTF8Encoding(false)); fill(); l.SelectedItem = Path.GetFileNameWithoutExtension(p);
                MainForm.Instance.Log("Moves: " + ok + " change(s) in it" + (no > 0 ? ", " + no + " line(s) not understood" : "") + ". \"Use this one\" switches to it.");
            }
        };
        f.Controls.Add(l); f.Controls.Add(right);
        f.Controls.Add(new Label { Dock = DockStyle.Bottom, Height = 52, Padding = new Padding(4), ForeColor = Color.DimGray, Text =
            "A profile is all your move changes under a name. Using one replaces the changes you have now: save them as a profile first if you want them back (Undo works too)." });
        l.DoubleClick += delegate { if (sel() != null) use(sel()); };
        fill();
        f.ShowDialog(this);
    }

    // ------------------------------------------------------------ what follows what (movechains.json: made by research/live_memory/chaindump.py)
    Dictionary<string, List<string[]>> chains;      // link id -> { move id, buttons }
    List<string[]> Follow(string linkId)
    {
        if (chains == null)
        {
            chains = new Dictionary<string, List<string[]>>();
            string t = Paths.ReadShared(Path.Combine(MovesetsDir, "movechains.json"));
            try
            {
                if (t != null)
                {
                    var j = (Dictionary<string, object>)new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.DeserializeObject(t);
                    var sets = ((System.Collections.IList)j["sets"]).Cast<System.Collections.IList>().Select(s => s.Cast<System.Collections.IList>().Select(x => new[] { (string)x[0], (string)x[1] }).ToList()).ToList();
                    foreach (var kv in (Dictionary<string, object>)j["links"]) chains[kv.Key] = sets[Convert.ToInt32(kv.Value, Inv)];
                }
            }
            catch (Exception ex) { MainForm.Instance.Log("Moves: movechains.json is not valid: " + ex.Message); }
        }
        List<string[]> r;
        return chains.TryGetValue(linkId, out r) ? r : new List<string[]>();
    }
    // what a recovery is for, from its name (movecopy.c mvc_role): feint, miss, good block, bad block, parried, hit
    static int Role(string n, out string rest)
    {
        string[] w = { "Feint", "Miss", "GoodBlock", "BadBlock", "Parried", "Hit" };
        for (int i = 0; i < w.Length; i++) { int p = n.IndexOf(w[i], StringComparison.Ordinal); if (p >= 0) { rest = n.Substring(p + w[i].Length); return i + 1; } }
        rest = ""; return 0;
    }
    // the move whose links a recovery of a copy has: with "chain" the own hero's with the same outcome
    Mv LinksOf(Mv m)
    {
        if (!IsCopyId(m.Id) || (Hex(m.Id) >> 34 & 0x3FFFFFF) == 0) return m;
        var c = CopyDef(CopyId(BaseId(m.Id))); Mv d; string a, b;
        if (c == null || c.Chain.Length == 0 || !moves.TryGetValue(c.Chain, out d)) return m;
        var h = HeroOf(d.Id); int role = Role(m.Name, out a); Mv best = null;
        if (h == null || role == 0) return m;
        foreach (var x in Recoveries(d, GraphsOf(h)).Concat(Links(d).Where(l => moves.ContainsKey(l.Target)).Select(l => moves[l.Target])))
        {
            if (Role(x.Name, out b) != role) continue;
            if (a == b) return x;
            if (best == null || b.Length == 0) best = x;
        }
        return best ?? m;
    }
    static bool Rare(string n) { return System.Text.RegularExpressions.Regex.IsMatch(n, "FinishKill|Execution|SuperBlocked|EnvironmentBlocked"); }      // the end of somebody, a wall
    class Next { public string To, Button, Key; public int Start, End; public Mv Move; public bool Recovery; }      // Key: an added one
    List<Next> Nexts(Mv m)                          // everything that can follow this move; changed windows and added buttons counted
    {
        var r = new List<Next>();
        var recs = RecsOf(m); bool copy = IsCopyId(m.Id);
        foreach (var k in XLinkKeys(m).Where(k => k.StartsWith("add|")))
        {
            string v = Current(k); if (v == null) continue;
            var p = v.Split(' '); Mv t = null;
            if (IsCopyId(p[0])) { var c = CopyDef(p[0]); if (c != null) t = Virtual(p[0], c.Src); } else moves.TryGetValue(p[0], out t);
            r.Add(new Next { To = IsCopyId(p[0]) ? NameOf(p[0]) : MoveLabel(p[0]), Button = ButtonName(p[1]), Key = k, Move = t, Start = p.Length > 3 ? int.Parse(p[2], Inv) : 0, End = p.Length > 3 ? int.Parse(p[3], Inv) : Len(m) });
        }
        var of = LinksOf(m);
        foreach (var l in Links(of))
        {
            bool pd, ch;
            int st = CurFrames(Key(true, m.Id, "link" + l.Index + "_start"), l.Start, out pd, out ch), en = CurFrames(Key(true, m.Id, "link" + l.Index + "_end"), l.End, out pd, out ch);
            if (l.Type == 0 || st >= LinkOff) continue;
            Mv t;
            var to = moves.TryGetValue(l.Target, out t) ? new List<string[]> { new[] { l.Target, t.Name.EndsWith("_Feint") ? "feint" : "" } } : Follow(l.Target);
            if (to.Any(x => x[1].Length > 0)) to = to.Where(x => x[1].Length > 0).ToList();      // (the rest of such a graph is what comes after those)
            if (to.Count == 0) { r.Add(new Next { To = BaseTarget(TargetName(l.Target)), Button = "", Start = st, End = en }); continue; }
            foreach (var x in to)
            {
                if (!moves.TryGetValue(x[0], out t) || t.Name.Contains("Slave")) continue;
                bool rec = t.Ab.Length == 0 && (t.Group.IndexOf("ecover", StringComparison.Ordinal) >= 0 || t.Group == m.Group);
                var own = copy ? recs.FirstOrDefault(z => z.Id == SubId(CopyId(BaseId(m.Id)), x[0])) : null;
                r.Add(new Next { To = t.Name, Button = x[1].Length == 0 ? "" : string.Join(" + ", x[1].Split('+').Select(ButtonName)), Start = st, End = en, Move = own ?? t, Recovery = rec });
            }
        }
        return r;
    }
    void ChainsDialog()
    {
        var m0 = g.CurrentRow != null ? g.CurrentRow.Tag as Mv : null;
        if (!loaded || m0 == null) { MainForm.Instance.Log("Moves: select a move first."); return; }
        var f = new Form { Text = "What follows " + m0.Name + " (" + CurHero.Name + ")", Width = 860, Height = 620, StartPosition = FormStartPosition.CenterParent, ShowIcon = false, Font = Font };
        var tv = new TreeView { Dock = DockStyle.Fill, HideSelection = false };
        Func<Next, string> text = n => (n.Button.Length > 0 ? n.Button + ":  " : n.Recovery ? "" : "") + n.To + "   " + (n.Start < 0 ? "" : MsText(n.Start) + "-" + MsText(n.End) + " ms") + (n.Key != null ? "   (added)" : "");
        Action<TreeNode, Mv, int> grow = null;
        grow = (t, m, deep) => {
            foreach (var n in Nexts(m).OrderBy(x => x.Key == null).ThenBy(x => Rare(x.To)).ThenBy(x => x.Button.Length == 0))
            {
                var c = t.Nodes.Add(text(n)); c.Tag = n;
                if (n.Key != null) c.ForeColor = Color.DarkOrange; else if (n.Button.Length == 0 && !n.Recovery) c.ForeColor = Color.DimGray;
                if (n.Move != null && deep > 0) grow(c, n.Move, deep - 1); else if (n.Move != null && Links(n.Move).Count > 0) c.Nodes.Add("...");
            }
        };
        Action fill = delegate { tv.BeginUpdate(); tv.Nodes.Clear(); var a = Act(m0); var r = tv.Nodes.Add(a == m0 ? m0.Name : NameOf(a.Id)); r.Tag = new Next { Move = a, To = a.Name, Button = "" }; grow(r, a, 1); r.Expand(); foreach (TreeNode c in r.Nodes) if (!Rare(c.Text)) c.Expand(); tv.EndUpdate(); };
        tv.BeforeExpand += (s, e) => { if (e.Node.Nodes.Count == 1 && e.Node.Nodes[0].Tag == null) { e.Node.Nodes.Clear(); grow(e.Node, ((Next)e.Node.Tag).Move, 0); } };
        Func<Next> sel = () => tv.SelectedNode != null ? tv.SelectedNode.Tag as Next : null;
        var bar = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, Padding = new Padding(4) };
        bar.Controls.AddRange(new Control[] {
            UI.B("Add a follow-up to the selected move...", delegate { var n = sel(); if (n == null || n.Move == null) { MainForm.Instance.Log("Select a move in the picture first."); return; } if (ButtonDialog(n.Move)) fill(); }),
            UI.B("Take the added one away", delegate { var n = sel(); if (n == null || n.Key == null) { MainForm.Instance.Log("Only added follow-ups (orange) can be taken away here."); return; } SetKey(n.Key, "", ""); ShowCount(); fill(); }),
            UI.B("Show it in the list", delegate { var n = sel(); if (n != null && n.Move != null) { ShowMove(BaseId(n.Move.Id)); f.Close(); } }) });
        f.Controls.Add(tv); f.Controls.Add(bar);
        f.Controls.Add(new Label { Dock = DockStyle.Top, Height = 40, Padding = new Padding(4), ForeColor = Color.DimGray, Text =
            "Open a move to see what can follow it: the button, the move and when it can be pressed. Orange = added by you. Lines without a button happen by themselves (a hit, a block, the end)." });
        fill();
        f.ShowDialog(this);
        Fill();
    }

    // ------------------------------------------------------------ a move on a button
    static bool InGroup(Mv m, string g) { return m.Group.Equals(g, StringComparison.OrdinalIgnoreCase); }
    List<Mv> OwnMoves(Hero h) { var r = new List<Mv>(); foreach (var id in h.Own) { Mv m; if (moves.TryGetValue(id, out m)) r.Add(m); } return r; }
    internal static readonly string[] Whens = { "Standing in guard", "In a dodge, any direction", "In a dodge to the front", "In a dodge to the right", "In a dodge to the left", "In a dodge to the back" };
    List<Mv> WhenMoves(Hero h, int when)
    {
        var own = OwnMoves(h);
        if (when == 0) return own.Where(m => h.Npc ? InGroup(m, "Nav_Combat") && !m.Name.Contains("OutOfStamina") : InGroup(m, "Idles_Combat")).ToList();      // (the guardian and the others stand in another group)
        var d = own.Where(m => InGroup(m, "Dodge_Duel")).ToList();
        if (d.Count == 0) d = own.Where(m => m.Ab.Length == 0 && m.Name.StartsWith("Dodge_") && !System.Text.RegularExpressions.Regex.IsMatch(m.Name, "Roll|OOL|Attack|Block_Success")).ToList();
        if (when == 1) return d;
        char c = "FRLB"[when - 2];
        return d.Where(m => m.Name.StartsWith("Dodge_" + c, StringComparison.OrdinalIgnoreCase)).ToList();
    }
    static void DefaultWindow(Mv m, int when, out int st, out int en)      // dodges: like the game's dodge attacks; a recovery: like its chains; standing: always
    {
        int len = Len(m);
        st = 0; en = LinkOff;
        if (when >= 1 && when <= 5) { st = Math.Min(9, Math.Max(0, len - 1)); en = Math.Min(18, len > 0 ? len : 18); }
        else if (when < 0 && len > 0) { st = Math.Min(3, len - 1); en = len; }
    }
    // the buttons the move already has a follow-up on
    List<string> UsedButtons(Mv m, string button)
    {
        string like = button.Split('_')[0];
        var r = new List<string>();
        foreach (var l in Links(m)) foreach (var x in moves.ContainsKey(l.Target) ? new List<string[]>() : Follow(l.Target))
            if (x[1].Split('+').Any(b => b == button || (b.Split('_')[0] == like && (b == like || button == like)))) { string n = NameOf(x[0]); if (!r.Contains(n)) r.Add(n); }
        return r;
    }
    string FreeCopyId()                             // a private copy that stands for no move: 3f0000001 and on
    {
        for (ulong n = 0x3F0000001UL; ; n++) { string id = CopyId(n.ToString("x")); if (Current(CopyKey(id)) == null && !pending.ContainsKey(CopyKey(id))) return id; }
    }
    // mFrom: only in this move (a recovery, say); null = the dialog asks when
    bool ButtonDialog(Mv mFrom)
    {
        var me = CurHero;
        if (!loaded || me == null) return false;
        var f = new Form { Text = "A move on a button (" + me.Name + ")", Width = 820, Height = 600, StartPosition = FormStartPosition.CenterParent, MinimizeBox = false, ShowIcon = false, Font = Font };
        var top = new TableLayoutPanel { Dock = DockStyle.Top, AutoSize = true, ColumnCount = 2, Padding = new Padding(6) };
        var cWhen = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 420, MaxDropDownItems = 20 };
        var whenMoves = new List<KeyValuePair<int, Mv>>();
        Action<string, int, Mv> when = (t, w, m) => { cWhen.Items.Add(t); whenMoves.Add(new KeyValuePair<int, Mv>(w, m)); };
        var cur = mFrom ?? (g.CurrentRow != null ? Act((Mv)g.CurrentRow.Tag) : null);
        if (mFrom == null) for (int i = 0; i < Whens.Length; i++) if (WhenMoves(me, i).Count > 0) when(Whens[i], i, null);
        if (cur != null)
        {
            string cn = IsCopyId(cur.Id) ? NameOf(cur.Id) : cur.Name;
            when((mFrom != null ? "In " : "In the selected move, ") + cn, -1, cur);
            foreach (var r in RecsOf(cur)) if (!r.Name.Contains("Slave")) when("After it: " + r.Name, -1, r);
        }
        cWhen.SelectedIndex = 0;
        var cButton = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, MaxDropDownItems = 20 }; cButton.Items.AddRange(ButtonNames); cButton.SelectedIndex = 2;
        var cHeroSrc = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, MaxDropDownItems = 30 }; foreach (var h in heroes) cHeroSrc.Items.Add(h.Name);
        var tS = new TextBox { Width = 200 };
        var chkOwn = new CheckBox { Text = "With values of its own (the other hero's move stays as it is when you change it)", AutoSize = true, Checked = true };
        var t1 = new TextBox { Width = 60 }; var t2 = new TextBox { Width = 60 };
        Func<string, Control, int> row = (l, c) => { top.Controls.Add(UI.L(l)); top.Controls.Add(c); return 0; };
        row("When:", cWhen); row("Button:", cButton); row("The move of:", cHeroSrc); row("Search:", tS);
        var win = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0) }; win.Controls.AddRange(new Control[] { t1, UI.L("to"), t2, UI.L("ms into it (empty = the usual time)") });
        row("Can be pressed from:", win); row("", chkOwn);
        var lst = new ListBox { Dock = DockStyle.Fill, IntegralHeight = false };
        var note = new Label { Dock = DockStyle.Bottom, Height = 56, Padding = new Padding(6), ForeColor = Color.DarkOrange };
        var bar = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, Padding = new Padding(4) };
        var ok = new Button { Text = "Add (then Save to keep it)", AutoSize = true }; var cancel = UI.B("Cancel", delegate { f.Close(); });
        bar.Controls.AddRange(new Control[] { ok, cancel });
        f.Controls.Add(lst); f.Controls.Add(top); f.Controls.Add(note); f.Controls.Add(bar);
        var list = new List<Mv>();
        Action fill = delegate {
            lst.Items.Clear(); list.Clear();
            var h = heroes.FirstOrDefault(x => x.Name == (string)cHeroSrc.SelectedItem); string q = tS.Text.Trim();
            if (h == null) return;
            foreach (var m in OwnMoves(h)) if (q.Length == 0 ? m.Ab.Length > 0 : q.Split(' ').All(w => (m.Name + " " + m.Group).IndexOf(w, StringComparison.OrdinalIgnoreCase) >= 0)) list.Add(m);
            list.Sort((a, b) => string.Compare(a.Name, b.Name, StringComparison.OrdinalIgnoreCase));
            foreach (var m in list) lst.Items.Add(m.Name + "   (" + m.Group + ")");
        };
        Func<List<Mv>> ins = () => { var w = whenMoves[cWhen.SelectedIndex]; return w.Value != null ? new List<Mv> { w.Value } : WhenMoves(me, w.Key); };
        Action warn = delegate {
            string b = Buttons[cButton.SelectedIndex]; var used = ins().SelectMany(m => UsedButtons(m, b)).Distinct().ToList(); var t = new List<string>();
            if (b == "none") t.Add("No button: the move starts by itself as soon as its time begins.");
            if (used.Count > 0) t.Add("This button already does something there (" + string.Join(", ", used.Take(3)) + (used.Count > 3 ? " ..." : "") + "): your move takes its place.");
            if (whenMoves[cWhen.SelectedIndex].Key == 0 && used.Count == 0 && b != "feint" && b != "emote" && b != "none") t.Add("Standing, this button normally starts one of " + me.Name + "'s own moves: yours takes its place.");
            note.Text = string.Join("\r\n", t);
        };
        cHeroSrc.SelectedIndexChanged += delegate { fill(); }; tS.TextChanged += delegate { fill(); };
        cWhen.SelectedIndexChanged += delegate { warn(); }; cButton.SelectedIndexChanged += delegate { warn(); };
        cHeroSrc.SelectedItem = me.Name; warn();
        bool done = false;
        ok.Click += delegate {
            if (lst.SelectedIndex < 0) { MainForm.Instance.Log("Pick the move first."); return; }
            double a = -1, b = -1;
            if (t1.Text.Trim().Length + t2.Text.Trim().Length > 0 && !(double.TryParse(t1.Text.Trim(), NumberStyles.Float, CultureInfo.CurrentCulture, out a) && double.TryParse(t2.Text.Trim(), NumberStyles.Float, CultureInfo.CurrentCulture, out b) && a >= 0 && b >= a && b < 300000))
            { MessageBox.Show("Two numbers of ms, the second one bigger, or both empty.", "Moves"); return; }
            string err = AddButton(ins(), whenMoves[cWhen.SelectedIndex].Key, list[lst.SelectedIndex], Buttons[cButton.SelectedIndex], chkOwn.Checked, a < 0 ? -1 : MsToFrames(a), b < 0 ? -1 : MsToFrames(b));
            if (err != null) { MessageBox.Show(err, "Moves"); return; }
            done = true; f.Close();
        };
        lst.DoubleClick += delegate { ok.PerformClick(); };
        f.ShowDialog(this);
        if (done) { ShowCount(); ShowTimings(timingsMove); foreach (DataGridViewRow r in g.Rows) ShowRow(r); }
        return done;
    }
    // null = done. when: index of Whens, -1 = the moves themselves; st, en in frames, -1 = the usual ones
    string AddButton(List<Mv> ins, int when, Mv target, string button, bool own, int st, int en)
    {
        if (ins.Count == 0) return "This hero has no such move.";
        var full = ins.FirstOrDefault(m => XLinkKeys(m).Count(k => Current(k) != null) >= MAX_XPER);
        if (full != null) return full.Name + " has " + MAX_XPER + " added links already.";
        string id = target.Id;
        if (own)
        {
            id = FreeCopyId();
            SetKey(CopyKey(id), "", target.Id, true);
        }
        foreach (var m in ins)
        {
            int a, b; DefaultWindow(m, when, out a, out b);
            if (st >= 0) { a = st; b = en; }
            foreach (var k in XLinkKeys(m)) if (k.EndsWith("." + button) && k.StartsWith("add|")) SetKey(k, "", "");      // the same button twice: the new one
            SetKey("add|" + m.Id + "|" + id + "." + button, "", id + " " + button + " " + a.ToString(Inv) + " " + b.ToString(Inv), true);
        }
        MainForm.Instance.Log("Moves: " + ButtonName(button) + " now does " + MoveLabel(target.Id) + " in " + (ins.Count == 1 ? ins[0].Name : ins.Count + " moves") + ". Save to keep it.");
        return null;
    }

    // ------------------------------------------------------------ a whole moveset
    void MovesetDialog()
    {
        var me = CurHero;
        if (!loaded || me == null) return;
        var f = new Form { Text = "Another hero's whole moveset for " + me.Name, Width = 560, Height = 300, StartPosition = FormStartPosition.CenterParent, MinimizeBox = false, MaximizeBox = false, ShowIcon = false, Font = Font };
        var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, Padding = new Padding(10), WrapContents = false };
        var c = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 240, MaxDropDownItems = 30 };
        c.Items.Add("(" + me.Name + "'s own moveset)"); foreach (var h in heroes) if (h != me && !h.Part) c.Items.Add(h.Name);
        string now = Current("set|" + me.RootSet + "|src");
        c.SelectedItem = now != null ? SetName(now) : c.Items[0]; if (c.SelectedIndex < 0) c.SelectedIndex = 0;
        p.Controls.Add(UI.L(me.Name + " fights with the moveset of:")); p.Controls.Add(c);
        p.Controls.Add(new Label { AutoSize = true, MaximumSize = new Size(510, 0), Margin = new Padding(3, 10, 3, 10), ForeColor = Color.DimGray, Text =
            "Every attack, dodge, stance and chain. Look, weapon and voice stay " + me.Name + "'s, so some animations may look odd with another kind of weapon. It counts for everybody who plays " + me.Name + ", bots too.\r\n\r\n" +
            "The list shows that hero's moves then: what you change there counts only for " + me.Name + "." });
        var ok = new Button { Text = "OK (then Save to keep it)", AutoSize = true };
        ok.Click += delegate {
            var h = heroes.FirstOrDefault(x => x.Name == (string)c.SelectedItem);
            SetKey("set|" + me.RootSet + "|src", "", h != null ? h.RootSet : "");
            Fill(); f.Close();
            MainForm.Instance.Log("Moves: " + me.Name + (h != null ? " gets the whole moveset of " + h.Name : " has the own moveset again") + ". Save to keep it.");
        };
        p.Controls.Add(ok); f.Controls.Add(p);
        f.ShowDialog(this);
    }

    // ------------------------------------------------------------ every change (the Changes tab)
    internal class Change { public string Key, Hero, What, Part, Old, New, File; public bool Unsaved; }
    internal bool Ready() { if (!loaded) LoadAll(); return heroes.Count > 0; }
    string GameValue(string[] p)                    // the game's own value of a move / ability line
    {
        string id = p[1], f = p[2]; Dictionary<string, object> d = null; Mv m; Ab a;
        if (p[0] == "ability") { if (IsCopyId(id)) { var c = CopyDef("c" + id.Substring(1)); if (c != null && c.Src.Ab.Length > 0) d = abils[c.Src.Ab].D; } else if (abils.TryGetValue(id, out a)) d = a.D; }
        else if (IsCopyId(id))
        {
            string main = "c" + (Hex(id) & 0x3FFFFFFFFUL).ToString("x15"); var c = CopyDef(main);
            if (c != null) { m = main == id ? c.Src : RecsOf(Virtual(main, c.Src)).FirstOrDefault(x => x.Id == id); if (m != null) d = m.D; }
        }
        else if (moves.TryGetValue(id, out m)) d = m.D;
        if (d == null) return "";
        if (f == "speed") return "100";
        if (f.StartsWith("link"))
        {
            int k; var l = Links(new Mv { D = d });
            return int.TryParse(f.Substring(4, f.IndexOf('_') - 4), out k) && k < l.Count ? MsText(f.EndsWith("start") ? l[k].Start : l[k].End) + " ms" : "";
        }
        object v; var fl = F.FirstOrDefault(x => x.Key == f);
        if (!d.TryGetValue(f == "length" ? "len" : f, out v) || v == null || fl == null) return "";
        if (fl.Type == 'a') return Convert.ToString(v, Inv);
        try { return Show(fl, Canon(fl, v is bool ? ((bool)v ? 1 : 0) : Convert.ToDouble(v, Inv))); } catch { return ""; }
    }
    internal List<Change> Changes()
    {
        LoadEdits();
        var r = new List<Change>();
        var used = new HashSet<string>(eff.Keys.Concat(pending.Keys).Distinct().Select(k => Current(k)).Where(v => v != null).Select(v => v.Split(' ')[0]).Where(IsCopyId));
        Func<string, string> with = id => { var d = IsCopyId(id) ? CopyDef(id) : null; return d == null ? "" : (d.Chain.Length > 0 ? ", then the own follow-ups" : "") + (d.React ? ", reacts like that hero when hit" : ""); };
        foreach (var key in eff.Keys.Concat(pending.Keys).Distinct())
        {
            bool pd; string v = Current(key, out pd); EditFile ef;
            if (key.StartsWith("copy|") && used.Contains(key.Split('|')[1])) continue;      // it belongs to the line that uses it
            var p = key.Split('|'); var c = new Change { Key = key, Unsaved = pd, File = effFile.TryGetValue(key, out ef) ? Path.GetFileName(ef.Path) : "" };
            string b = BaseId(p[1]); Hero h = null;
            if (p[0] == "set") h = heroes.FirstOrDefault(x => x.RootSet == p[1]);
            else if (p[0] == "rfor") h = heroes.FirstOrDefault(x => x.RootSet == p[2]);
            else if (p[0] == "ability" && !IsCopyId(p[1])) { HashSet<string> hs; if (abHeroes.TryGetValue(p[1], out hs)) h = heroes.FirstOrDefault(x => hs.Contains(x.Name)); }
            else h = HeroOf(b);
            if (h == null && IsCopyId(p[1])) h = ForHero(p[1]);
            if (h == null && IsCopyId(p[1])) { var a = eff.Keys.Concat(pending.Keys).FirstOrDefault(k => k.StartsWith("add|") && k.Contains("|" + "c" + (Hex(p[1]) & 0x3FFFFFFFFUL).ToString("x15") + ".")); if (a != null) h = HeroOf(BaseId(a.Split('|')[1])); }
            c.Hero = h != null ? h.Name : "";
            c.New = v ?? "the game's own"; c.Old = "";
            switch (p[0])
            {
                case "move": case "ability":
                    c.What = p[0] == "ability" && !IsCopyId(p[1]) ? (abils.ContainsKey(p[1]) ? abils[p[1]].Name : p[1]) : NameOf(p[0] == "ability" ? "c" + p[1].Substring(1) : p[1]);
                    var fl = F.FirstOrDefault(x => x.Key == p[2]); c.Part = fl != null ? fl.Head : p[2];
                    if (fl == null && p[2].StartsWith("link")) { int k; Mv m; c.Part = (p[2].EndsWith("start") ? "Opens: " : "Closes: ") + "link " + p[2].Substring(4, p[2].IndexOf('_') - 4); if (moves.TryGetValue(p[1], out m) && int.TryParse(p[2].Substring(4, p[2].IndexOf('_') - 4), out k) && k < Links(m).Count) c.Part += " to " + BaseTarget(TargetName(Links(m)[k].Target)); }
                    c.Old = GameValue(p); if (v != null) { int fr; c.New = fl != null ? Show(fl, v) : int.TryParse(v, out fr) ? MsText(fr) + " ms" : v; }
                    break;
                case "anim": c.What = NameOf(p[1]); c.Part = "Animation"; c.Old = "its own"; if (v != null) c.New = MoveLabel(v); break;
                case "repl": c.What = NameOf(p[1]); c.Part = "Whole move"; c.Old = "its own"; if (v != null) c.New = IsCopyId(v) ? (CopyDef(v) != null ? MoveLabel(CopyDef(v).Src.Id) : NameOf(v)) + with(v) : MoveLabel(v) + " (shared: that hero's changes count here)"; break;
                case "xlink": c.What = NameOf(p[1]); c.Part = v != null && IsFeintXLink(v) ? "Feint" : "Added link"; c.Old = "none"; if (v != null) { int k; var t = XLinkTemplate(v, out k); c.New = t != null && k < Links(t).Count ? BaseTarget(TargetName(Links(t)[k].Target)) + " (from " + t.Name + ")" : v; } break;
                case "copy": { c.What = NameOf(p[1]); c.Part = "Private copy"; var d = v != null ? CopyDef(p[1]) : null; if (d != null) c.New = (d.Chain.Length > 0 ? "then own follow-ups" : "then the other hero's follow-ups") + (d.React ? ", reacts like that hero when hit" : ""); break; }
                case "add": c.What = NameOf(p[1]); c.Part = "Button"; c.Old = ""; if (v != null) c.New = AddedText(v); break;
                case "set": c.What = "The whole moveset"; c.Part = "Moveset"; c.Old = "its own"; if (v != null) c.New = SetName(v); break;
                case "rfor": c.What = NameOf(p[1]); c.Part = "Only for this hero"; c.Old = "as " + (HeroOf(p[1]) != null ? HeroOf(p[1]).Name : "the other hero") + " does it"; if (v != null) c.New = (IsCopyId(v) && CopyDef(v) != null ? MoveLabel(CopyDef(v).Src.Id) : MoveLabel(v)) + with(v); break;
                case "voice": c.What = NameOf(p[1]); c.Part = "Voice"; c.Old = "the game's"; if (v != null) c.New = v == "off" ? "silent" : v == "other" ? "a shout of the other hero" : "a shout"; break;
            }
            r.Add(c);
        }
        return r.OrderBy(x => x.Hero, StringComparer.OrdinalIgnoreCase).ThenBy(x => x.What, StringComparer.OrdinalIgnoreCase).ThenBy(x => x.Part, StringComparer.Ordinal).ToList();
    }
    internal void ResetKeys(List<string> keys)      // from the Changes tab: at once, saved (Undo brings them back)
    {
        var all = new HashSet<string>(keys);
        foreach (var k in keys)                     // a replaced move takes its private copy along; a button its own copy, if no other button uses it
        {
            string v = Current(k); var p = k.Split('|');
            if ((p[0] == "repl" || p[0] == "rfor") && IsCopyId(v)) foreach (var x in CopyKeys(BaseId(v))) all.Add(x);
            if (p[0] == "add" && v != null && IsCopyId(v.Split(' ')[0]) && !eff.Any(e => e.Key.StartsWith("add|") && !all.Contains(e.Key) && e.Value.StartsWith(v.Split(' ')[0]))) foreach (var x in CopyKeys(BaseId(v.Split(' ')[0]))) all.Add(x);
        }
        foreach (var k in all) { if (eff.ContainsKey(k)) pending[k] = new Pend { Val = null, Hero = "" }; else pending.Remove(k); }
        Save();
    }
    internal void Go(string key) { var p = key.Split('|'); if (p[0] == "ability" && !IsCopyId(p[1])) { var m = moves.Values.FirstOrDefault(x => x.Ab == p[1]); if (m != null) ShowMove(m.Id); } else if (p[0] != "set") ShowMove(BaseId(p[1])); }

    // ------------------------------------------------------------ what is probably not meant (after saving, and in the Changes tab)
    internal List<string> Warnings()
    {
        var r = new List<string>();
        foreach (var kv in eff)
        {
            var p = kv.Key.Split('|');
            if (p[0] == "repl" && !IsCopyId(kv.Value) && eff.Keys.Any(k => k.StartsWith("move|" + kv.Value + "|") || (moves.ContainsKey(kv.Value) && moves[kv.Value].Ab.Length > 0 && k.StartsWith("ability|" + moves[kv.Value].Ab + "|"))))
                r.Add(NameOf(p[1]) + " plays " + MoveLabel(kv.Value) + " itself: the changes you made to it count for that hero too. \"Copy from another hero\" again with \"values of its own\" keeps them apart.");
            if (p[0] == "repl" && IsCopyId(kv.Value) && !eff.ContainsKey(CopyKey(kv.Value))) r.Add(NameOf(p[1]) + " stands for a private copy that isn't there: it stays the hero's own move.");
            if (p[0] == "copy" && !eff.Any(e => (e.Key.StartsWith("repl|") || e.Key.StartsWith("rfor|")) && e.Value == p[1]) && !eff.Any(e => e.Key.StartsWith("add|") && e.Value.StartsWith(p[1] + " ")))
                r.Add(NameOf(p[1]) + " can't be reached: no move and no button leads to it.");
            if (p[0] == "add")
            {
                var v = kv.Value.Split(' '); Mv m; int st;
                if (moves.TryGetValue(p[1], out m) && !IsCopyId(p[1]) && v.Length > 2 && int.TryParse(v[2], out st) && Len(m) > 0 && st > Len(m) && st < LinkOff && !InGroup(m, "Idles_Combat")) r.Add(ButtonName(v[1]) + " in " + m.Name + " opens after the move's end: it can't be pressed.");
                string rp; if (moves.ContainsKey(p[1]) && eff.TryGetValue(ReplKey(p[1]), out rp)) r.Add(ButtonName(v[1]) + " in " + NameOf(p[1]) + " can't be reached: that move is replaced by another one.");
            }
            if (p[0] == "set") { string b; if (eff.TryGetValue("set|" + kv.Value + "|src", out b) && b == p[1] && string.CompareOrdinal(p[1], kv.Value) < 0) r.Add(SetName(p[1]) + " and " + SetName(kv.Value) + " have swapped their movesets."); }
        }
        return r.Distinct().ToList();
    }
}

// every change of every hero in one list: old and new value, a reset for each
class MoveChangesPage : TabPage
{
    readonly MovesPage page; readonly ListView lv; readonly Label info; readonly TextBox warn; List<MovesPage.Change> all = new List<MovesPage.Change>(); readonly TextBox find;
    public MoveChangesPage(MovesPage p)
    {
        page = p; Text = "Move changes";
        lv = new ListView { Dock = DockStyle.Fill, View = View.Details, FullRowSelect = true, HideSelection = false, MultiSelect = true };
        foreach (var c in new[] { Tuple.Create("Hero", 110), Tuple.Create("Move", 330), Tuple.Create("What", 150), Tuple.Create("The game's", 130), Tuple.Create("Now", 330), Tuple.Create("File", 120) }) lv.Columns.Add(c.Item1, c.Item2);
        var top = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Padding = new Padding(4) };
        find = new TextBox { Width = 200 }; find.TextChanged += delegate { Show(); };
        info = new Label { AutoSize = true, Margin = new Padding(14, 7, 3, 0), ForeColor = Color.DimGray };
        top.Controls.AddRange(new Control[] { UI.L("Search:"), find, info });
        var bar = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true };
        bar.Controls.AddRange(new Control[] {
            UI.B("Back to the game's own (selected)", delegate { var k = lv.SelectedItems.Cast<ListViewItem>().Select(i => ((MovesPage.Change)i.Tag).Key).ToList(); if (k.Count > 0) { page.ResetKeys(k); Fill(); } }),
            UI.B("Show it in Moves", delegate { Open(); }), new Label { Width = 20 },
            UI.B("Undo", delegate { page.Step(-1); Fill(); }), UI.B("Redo", delegate { page.Step(1); Fill(); }) });
        warn = new TextBox { Dock = DockStyle.Bottom, Multiline = true, ReadOnly = true, Height = 70, ScrollBars = ScrollBars.Vertical, ForeColor = Color.DarkOrange, BackColor = SystemColors.Control, Visible = false };
        lv.DoubleClick += delegate { Open(); };
        Controls.Add(lv); Controls.Add(top); Controls.Add(warn); Controls.Add(bar);
        VisibleChanged += delegate { if (Visible) Fill(); };
    }
    void Open() { if (lv.SelectedItems.Count == 0) return; var c = (MovesPage.Change)lv.SelectedItems[0].Tag; var t = Parent as TabControl; if (t != null) t.SelectedTab = page; page.Go(c.Key); }
    public void Fill()
    {
        if (!page.Ready()) return;
        all = page.Changes(); var w = page.Warnings();
        warn.Text = string.Join("\r\n", w); warn.Visible = w.Count > 0;
        Show();
    }
    new void Show()
    {
        string q = find.Text.Trim();
        lv.BeginUpdate(); lv.Items.Clear();
        foreach (var c in all)
        {
            if (q.Length > 0 && (c.Hero + " " + c.What + " " + c.Part + " " + c.New).IndexOf(q, StringComparison.OrdinalIgnoreCase) < 0) continue;
            lv.Items.Add(new ListViewItem(new[] { c.Hero, c.What, c.Part, c.Old, c.New + (c.Unsaved ? "   (not saved yet)" : ""), c.File }) { Tag = c });
        }
        lv.EndUpdate();
        info.Text = all.Count + " change(s)";
    }
}
