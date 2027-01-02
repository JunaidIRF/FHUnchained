// OfflineTool "Moves" tab: change the values of any hero's moves (damage, stamina cost, range, hyper armor...).
// Reads FHUnchained\movesets\movedb.json (move names and the game's own values, made by
// analysis\re_tools\movedb_*.py) and writes FHUnchained\movesets\<hero>.txt, one edit per line:
//   ability <id hex> <field> <value>   (damage and the other attack values: per ability, moves can share one)
//   move <id hex> <field> <value>      (stamina cost, range, hyper armor: per move)
// The game (version.dll, fh_move) loads every *.txt in movesets at start and on "fh_move reload".
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;
using System.Windows.Forms;

class MoveField
{
    public string Key, Head, Tip;
    public bool Move;      // true: per move (move <id>), false: per ability (ability <id>)
    // what a hit leaves (src/moves/moveeffect.c): the value is the place in this list; fh_overlay has the same names
    public static readonly string[] Effects = { "Nothing", "Bleed (Nobushi)", "Bleed (Peacekeeper)", "Bleed (Shaman)", "Bleed (Valkyrie)", "Fire", "Bleed (Peacekeeper's stab)" };
    public char Type;      // 'e' one of Effects, 'f' number, 'i' whole number, 'b' yes/no, 'a' hyper armor, 'm' frames shown as ms, 'F' feint on/off
    public char Via;       // 0: the row's own move; 'w' / 'h' / 'b': its whiff / hit / blocked recovery move (their "length")
    public MoveField(string key, string head, bool move, char type, string tip, char via = '\0') { Key = key; Head = head; Move = move; Type = type; Tip = tip; Via = via; }
    public string FileKey { get { return Via != '\0' ? "length" : Key; } }      // the field name written in the files
}

partial class MovesPage : TabPage
{
    // the same names as the game's fh_move fields (src/moves/moves.c)
    static readonly MoveField[] F = {
        new MoveField("damage",          "Damage",          false, 'f', "Health damage"),
        new MoveField("stamina_damage",  "Stamina damage",  false, 'f', "Stamina the target loses when hit"),
        new MoveField("effect",          "A hit leaves",    false, 'e', "Bleed or fire on the one who is hit, as the game has it for these heroes"),
        new MoveField("unblockable",     "Unblockable",     false, 'b', "Cannot be blocked"),
        new MoveField("undodgeable",     "Undodgeable",     true,  'b', "A dodge doesn't help against it: the attack keeps following. With the game's blue glow"),
        new MoveField("interruptible",   "Interruptible",   false, 'b', "Can be interrupted by a hit"),
        new MoveField("stamina_cost",    "Stamina cost",    true,  'i', "Stamina the move costs"),
        new MoveField("range",           "Range",           true,  'f', "Attack range"),
        new MoveField("speed",           "Speed (%)",       true,  'f', "How fast the whole move plays: 100 = the game's speed, 150 = 1.5x faster, 75 = slower (25 to 400). Scales its length, windows, phases and the animation together, like the game's out-of-stamina moves"),
        new MoveField("~feint",          "Feint",           true,  'F', "Can be feinted (no = the link to its feint move is closed). An attack without a feint of its own: tick to give it the feint of the hero's heavy on the same side"),
        new MoveField("length",          "Length (ms)",     true,  'm', "How long the move lasts; for a recovery move = the recovery. 1 frame = 33 ms"),
        new MoveField("~whiff",          "Whiff recovery",  true,  'm', "Length of the move after this attack hits nothing (its _Miss move), ms", 'w'),
        new MoveField("~hit",            "Hit recovery",    true,  'm', "Length of the move after this attack hits (its _Hit move), ms", 'h'),
        new MoveField("~block",          "Block recovery",  true,  'm', "Length of the move after this attack is blocked (its _BadBlocked move, measured in training), ms", 'b'),
        new MoveField("hyper_armor",     "Hyper armor",     true,  'a', "Hyper armor (super armor) in all of the move's defense phases. \"partly\" = only in some phases (game value)"),
        new MoveField("knockback",       "Knockback",       false, 'f', "Knockback multiplier"),
        new MoveField("knockback_block", "Knockback block", false, 'f', "Knockback multiplier when blocked"),
        new MoveField("chip_damage",     "Chip damage",     false, 'b', "Deals chip damage when blocked"),
        new MoveField("can_unbalance",   "Can unbalance",   false, 'b', "Can unbalance the target"),
        new MoveField("can_kill",        "Can kill",        false, 'b', "Can kill"),
        new MoveField("can_bleed",       "Can bleed",       false, 'b', "Can cause bleed"),
        new MoveField("can_stun",        "Can stun",        false, 'b', "Can stun"),
        new MoveField("revenge_gain",    "Gives revenge",   false, 'b', "Gives the target revenge"),
    };
    const int C0 = 3;               // first value column (0 move, 1 group, 2 ability)
    const int MAX_EDITS = 2048;     // the game's limit (MV_MAX)
    const string Header = " moves, saved by OfflineTool";
    static readonly CultureInfo Inv = CultureInfo.InvariantCulture;
    static readonly Color SavedColor = Color.LightYellow, PendingColor = Color.FromArgb(255, 222, 173), NoneColor = Color.FromArgb(235, 235, 235);

    class Hero { public string Name, Key, RootSet = ""; public List<string> Own = new List<string>(), Shared = new List<string>();
        public bool Npc { get { return Key.StartsWith("Npc"); } } public bool Part { get { return Key == "NpcApollyon"; } } }      // no hero (the guardian ...); only some moves of her own, no whole moveset
    class Mv { public string Id, Name, Group, Ab; public Dictionary<string, object> D; }
    class Ab { public string Id, Name; public Dictionary<string, object> D; }
    class Line { public string Raw, Key, Val; }
    class EditFile { public string Path; public List<Line> Lines = new List<Line>(); public bool Changed, Tool; }
    class Pend { public string Val, Hero; }   // Val null = back to the game's value

    List<Hero> heroes = new List<Hero>();
    Dictionary<string, Mv> moves = new Dictionary<string, Mv>();
    Dictionary<string, Ab> abils = new Dictionary<string, Ab>();
    Dictionary<string, int> useCount = new Dictionary<string, int>();        // move id -> heroes that have it
    Dictionary<string, HashSet<string>> abHeroes = new Dictionary<string, HashSet<string>>();   // ability -> heroes
    List<EditFile> files = new List<EditFile>();
    Dictionary<string, string> eff = new Dictionary<string, string>();      // key -> value in the files (last file wins, like the game)
    Dictionary<string, EditFile> effFile = new Dictionary<string, EditFile>();
    Dictionary<string, Pend> pending = new Dictionary<string, Pend>();
    int badLines;

    bool loaded, filling;
    ComboBox cHero;
    TextBox tSearch, tFill;
    CheckBox chkAttacks, chkShared, chkEdited, chkOn, chkAll;
    ListView lastMoves; string lastText = ""; DateTime lastAsked;
    Label lblInfo, lblCount;
    DataGridView g;

    static string MovesetsDir { get { return Path.Combine(Paths.Root, "movesets"); } }
    static string DbPath { get { return Path.Combine(MovesetsDir, "movedb.json"); } }

    public MovesPage()
    {
        Text = "Moves";
        var top = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Padding = new Padding(4, 4, 4, 0) };
        cHero = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 170, MaxDropDownItems = 30 };
        cHero.SelectedIndexChanged += delegate { if (!filling) Fill(); };
        tSearch = new TextBox { Width = 170 };
        var searchTimer = new Timer { Interval = 350 };
        searchTimer.Tick += delegate { searchTimer.Stop(); if (tSearch.Text.Trim() != shownSearch) Fill(); };
        tSearch.TextChanged += delegate { searchTimer.Stop(); searchTimer.Start(); };
        chkAttacks = new CheckBox { Text = "Attacks only", AutoSize = true, Checked = true, Margin = new Padding(12, 5, 3, 0) };
        chkShared = new CheckBox { Text = "Also moves shared with other heroes", AutoSize = true, Margin = new Padding(8, 5, 3, 0) };
        chkEdited = new CheckBox { Text = "Changed only", AutoSize = true, Margin = new Padding(8, 5, 3, 0) };
        foreach (var c in new[] { chkAttacks, chkShared, chkEdited }) c.CheckedChanged += delegate { Fill(); };
        lblCount = new Label { AutoSize = true, Margin = new Padding(14, 7, 3, 0), ForeColor = Color.DimGray };
        chkOn = new CheckBox { Text = "Edited moves on", AutoSize = true, Margin = new Padding(3, 5, 16, 0) };
        chkOn.CheckedChanged += delegate { if (!filling) SwitchEdits(); };
        top.Controls.AddRange(new Control[] { chkOn, UI.L("Hero:"), cHero, UI.L("Search:"), tSearch, chkAttacks, chkShared, chkEdited, lblCount });

        g = new DataGridView { Dock = DockStyle.Fill, AllowUserToAddRows = false, AllowUserToDeleteRows = false, AllowUserToResizeRows = false,
                               RowHeadersWidth = 24, SelectionMode = DataGridViewSelectionMode.CellSelect, EditMode = DataGridViewEditMode.EditOnKeystrokeOrF2,
                               AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.None, ShowCellToolTips = true,
                               ColumnHeadersHeightSizeMode = DataGridViewColumnHeadersHeightSizeMode.AutoSize };      // (long names: two lines)
        typeof(DataGridView).GetProperty("DoubleBuffered", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic).SetValue(g, true, null);
        g.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Move", ReadOnly = true, Width = 230, Frozen = true });
        g.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Group", ReadOnly = true, Width = 190 });
        g.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Ability", ReadOnly = true, Width = 230 });
        foreach (var f in F)
        {
            DataGridViewColumn col;
            if (f.Type == 'b' || f.Type == 'F') col = new DataGridViewCheckBoxColumn { Width = 84 };
            else if (f.Type == 'm') col = new DataGridViewTextBoxColumn { Width = 84, ValueType = typeof(int) };
            else if (f.Type == 'a')
            {
                var cc = new DataGridViewComboBoxColumn { Width = 78, FlatStyle = FlatStyle.Flat, DisplayStyle = DataGridViewComboBoxDisplayStyle.Nothing };
                cc.Items.AddRange("yes", "no", "partly");
                col = cc;
            }
            else if (f.Type == 'e')
            {
                var cc = new DataGridViewComboBoxColumn { Width = 150, FlatStyle = FlatStyle.Flat, DisplayStyle = DataGridViewComboBoxDisplayStyle.Nothing };
                cc.Items.AddRange(MoveField.Effects);
                col = cc;
            }
            else col = new DataGridViewTextBoxColumn { Width = 78, ValueType = f.Type == 'i' ? typeof(int) : typeof(double) };
            col.HeaderText = f.Head;
            col.ToolTipText = f.Tip + (f.Via != '\0' ? "" : f.Move ? " (per move)" : " (per ability: every move with this ability changes)");
            if (f.Type == 'f') col.DefaultCellStyle.Format = "0.###";
            col.SortMode = DataGridViewColumnSortMode.Automatic;
            g.Columns.Add(col);
        }
        g.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Heroes", ReadOnly = true, Width = 58, ValueType = typeof(int),
                                                      ToolTipText = "How many heroes have this move (more than 1 = shared: a change applies to all of them)" });
        g.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Move id", ReadOnly = true, Width = 90 });
        g.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Ability id", ReadOnly = true, Width = 90 });
        g.CellParsing += Parse;
        g.DataError += (s, e) => { e.ThrowException = false; e.Cancel = true; MainForm.Instance.Log("Not a valid value."); };
        g.CurrentCellDirtyStateChanged += delegate { if (g.IsCurrentCellDirty && !(g.CurrentCell is DataGridViewTextBoxCell)) g.CommitEdit(DataGridViewDataErrorContexts.Commit); };
        g.CellValueChanged += (s, e) => { if (!filling && e.RowIndex >= 0 && e.ColumnIndex >= C0 && e.ColumnIndex < C0 + F.Length) CellChanged(g.Rows[e.RowIndex], e.ColumnIndex - C0); };
        g.CellToolTipTextNeeded += Tip;
        g.KeyDown += (s, e) => { if (e.KeyCode == Keys.Delete && !g.IsCurrentCellInEditMode) { ResetCells(SelectedValueCells()); e.Handled = true; } };

        var bottom = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true };
        tFill = new TextBox { Width = 60 };
        bottom.Controls.AddRange(new Control[] {
            UI.B("Save", delegate { Save(); }), UI.B("Undo", delegate { Step(-1); }), UI.B("Redo", delegate { Step(1); }),
            UI.B("Undo unsaved", delegate { pending.Clear(); Fill(); MainForm.Instance.Log("Moves: unsaved changes dropped."); }),
            new Label { Width = 20 },
            UI.L("Set selected cells to:"), tFill, UI.B("Set", delegate { FillSelected(); }),
            UI.B("Game value for selected", delegate { ResetCells(SelectedValueCells()); }),
            UI.B("Game values for this hero", delegate { ResetHero(); }),
            UI.B("Reset all moves...", delegate { ResetAll(); }),
            UI.B("Copy from another hero...", delegate { CopyDialog(); }), UI.B("A move on a button...", delegate { ButtonDialog(null); }), UI.B("Whole moveset...", delegate { MovesetDialog(); }), UI.B("Profiles...", delegate { ProfilesDialog(); }),
            new Label { Width = 20 },
            UI.B("Reload files", delegate { if (AskDiscard()) { pending.Clear(); LoadEdits(true); Fill(); } }),
            UI.B("Game status", delegate { if (MainForm.Instance.Live) MainForm.Instance.Send("fh_move"); else MainForm.Instance.Log("The game is not running."); }) });
        lblInfo = new Label { Dock = DockStyle.Bottom, Height = 80, ForeColor = Color.DimGray, Text =
            "Values are the game's own unless changed: light yellow = saved change, orange = not saved yet, grey = no such value for this move. " +
            "Damage and the other attack values belong to the attack's ability, and moves that use the same ability change together. " +
            "Stamina cost, range, hyper armor, feint and lengths belong to the move. Whiff / hit / block recovery = the length of the attack's _Miss / _Hit / _BadBlocked move (a parry uses a shared move). " +
            "Timings (below): the selected move's links to other moves (chains, feint, cancels) with when they open and close, and all its recovery moves. " +
            "\"Heroes\" above 1 = a shared move: a change applies to every hero that has it.\r\n" +
            "Save writes FHUnchained\\movesets\\<hero>.txt. Live: the game loads the change right away. Next start: when the game starts. " +
            "In a LAN match everyone uses the host's moves, and changes wait until the match ends. Delete key = game value." };
        BuildTimings();
        Controls.Add(g);
        Controls.Add(new Splitter { Dock = DockStyle.Right });
        Controls.Add(BuildLast());
        Controls.Add(top);
        Controls.Add(new Splitter { Dock = DockStyle.Bottom });
        Controls.Add(timings);
        Controls.Add(lblInfo);
        Controls.Add(bottom);
        g.CurrentCellChanged += delegate { if (!filling && g.CurrentRow != null) ShowTimings(g.CurrentRow.Tag as Mv); };
        VisibleChanged += delegate { if (Visible && !loaded) LoadAll(); if (Visible) { filling = true; chkOn.Checked = !File.Exists(Paths.OfflineIni) || Ini.Get(Paths.OfflineIni, "moves", "edits") != "0"; filling = false; } };
    }

    // ------------------------------------------------------------ data
    static string S(Dictionary<string, object> m, string k) { object v; return m != null && m.TryGetValue(k, out v) && v != null ? Convert.ToString(v, Inv) : ""; }
    static List<string> L(object o) { var r = new List<string>(); var l = o as System.Collections.IList; if (l != null) foreach (var x in l) r.Add(Convert.ToString(x, Inv)); return r; }

    void LoadAll()
    {
        loaded = true;
        string text = Paths.ReadShared(DbPath);
        if (text == null) { lblCount.Text = "movesets\\movedb.json not found (it comes with the mod)."; return; }
        Dictionary<string, object> j;
        try { j = (Dictionary<string, object>)new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.DeserializeObject(text); }
        catch (Exception ex) { lblCount.Text = "movedb.json is not valid: " + ex.Message; return; }
        foreach (var kv in (Dictionary<string, object>)j["abilities"])
        {
            var d = (Dictionary<string, object>)kv.Value;
            abils[kv.Key] = new Ab { Id = kv.Key, Name = S(d, "n"), D = d };
        }
        foreach (var kv in (Dictionary<string, object>)j["moves"])
        {
            var d = (Dictionary<string, object>)kv.Value;
            string a = S(d, "a");
            moves[kv.Key] = new Mv { Id = kv.Key, Name = S(d, "n"), Group = S(d, "g"), Ab = abils.ContainsKey(a) ? a : "", D = d };
        }
        object tn;
        if (j.TryGetValue("targets", out tn) && tn is Dictionary<string, object>)
            foreach (var kv in (Dictionary<string, object>)tn) targetNames[kv.Key] = Convert.ToString(kv.Value, Inv);
        foreach (Dictionary<string, object> h in (System.Collections.IList)j["heroes"])
        {
            var hero = new Hero { Name = S(h, "name"), Key = S(h, "key"), RootSet = S(h, "rootset"), Own = L(h["own"]), Shared = L(h["shared"]) };
            heroes.Add(hero);
            foreach (var id in hero.Own.Concat(hero.Shared))
            {
                int n; useCount.TryGetValue(id, out n); useCount[id] = n + 1;
                Mv m;
                if (moves.TryGetValue(id, out m) && m.Ab.Length > 0)
                {
                    HashSet<string> hs;
                    if (!abHeroes.TryGetValue(m.Ab, out hs)) abHeroes[m.Ab] = hs = new HashSet<string>();
                    hs.Add(hero.Name);
                }
            }
        }
        heroes = heroes.Where(h => !h.Npc).OrderBy(h => h.Name, StringComparer.OrdinalIgnoreCase).Concat(heroes.Where(h => h.Npc)).ToList();      // the others at the end, as in the file
        LoadEdits(true);
        filling = true;
        foreach (var h in heroes) cHero.Items.Add(h.Name);
        if (cHero.Items.Count > 0) cHero.SelectedIndex = 0;
        filling = false;
        Fill();
    }

    static string Key(bool move, string id, string field) { return (move ? "move" : "ability") + "|" + id + "|" + field; }
    // animation copy (step 4B): "anim <dst> <src>" in the files = key anim|<dst>|src, value = src move id
    static string AnimKey(string dstId) { return "anim|" + dstId + "|src"; }
    static bool IsAnim(string key) { return key.StartsWith("anim|"); }
    // added link (src/moves/movelink.c): "link <dst> <template> <k> [force|keep] [start end]" = key xlink|<dst>|<template>.<k>
    // (the game's identity of a line: one move can have several), value = the rest after dst ("<template> <k> ...")
    static string XLinkKey(string dstId, string tmplId, int k) { return "xlink|" + dstId + "|" + tmplId + "." + k.ToString(Inv); }
    static bool IsXLink(string key) { return key.StartsWith("xlink|"); }
    // whole-move copy (src/moves/movereplace.c): "replace <dst> <src>" = key repl|<dst>|src, value = src move id
    static string ReplKey(string dstId) { return "repl|" + dstId + "|src"; }
    static bool IsRepl(string key) { return key.StartsWith("repl|"); }
    const int MAX_REPLS = 128;       // the game's limit (MV_REPLS)
    const int MAX_ANIMS = 48;       // the game's limit (MV_ANIMS)

    // "link<N>_start" / "link<N>_end" (N 0..31, the game's MV_LINKS) -> the name, else null
    static string LinkField(string s)
    {
        var m = System.Text.RegularExpressions.Regex.Match(s, "^link([0-9]{1,2})_(start|end)$");
        int k;
        return m.Success && int.TryParse(m.Groups[1].Value, out k) && k < 32 ? "link" + k + "_" + m.Groups[2].Value : null;
    }
    const int LinkOff = 9999;      // a link window moved past any move's end = the link is off (e.g. no feint)

    // one line of a movesets file, the same rules as the game (src/moves/moves.c mv_parse)
    static bool ParseLine(string raw, out string key, out string val, out bool bad)
    {
        key = val = null; bad = false;
        string s = raw;
        if (s.Length > 0 && s[0] == '﻿') s = s.Substring(1);
        int c = s.IndexOfAny(new[] { '#', ';' });
        if (c > 0) s = s.Substring(0, c);
        s = s.Trim();
        if (s.Length == 0 || s[0] == '#' || s[0] == ';') return false;
        var p = s.Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
        bad = true;
        string kind = p[0].ToLowerInvariant();
        ulong id;
        if (ParseNew(p, out key, out val)) { bad = key == null; return key != null; }
        if (kind == "link")
        {
            ulong tm; int lk;
            if (p.Length < 4 || !HexId(p[1], out id) || !HexId(p[2], out tm) || !int.TryParse(p[3], NumberStyles.Integer, Inv, out lk) || lk < 0 || lk > 63) return false;
            bad = false;
            key = XLinkKey(id.ToString("x"), tm.ToString("x"), lk); val = tm.ToString("x") + " " + string.Join(" ", p.Skip(3));
            return true;
        }
        if (kind == "anim" || kind == "replace")
        {
            ulong src;
            if (p.Length < 3 || !HexId(p[1], out id) || !HexId(p[2], out src) || src == id) return false;
            bad = false;
            key = kind == "anim" ? AnimKey(id.ToString("x")) : ReplKey(id.ToString("x")); val = src.ToString("x");
            return true;
        }
        if (p.Length < 4) return false;
        bool move = kind == "move" || kind == "node";
        if (!move && kind != "ability") return false;
        var f = F.FirstOrDefault(x => x.Via == '\0' && x.Type != 'F' && string.Equals(x.Key, p[2], StringComparison.OrdinalIgnoreCase));
        string fname = f != null ? f.Key : LinkField(p[2]);
        if (fname == null || (f != null ? f.Move : true) != move) return false;
        if (!HexId(p[1], out id)) return false;
        double v;
        if (!double.TryParse(p[3], NumberStyles.Float, Inv, out v)) return false;
        bad = false;
        key = Key(move, id.ToString("x"), fname);
        val = f != null ? Canon(f, v) : ((long)Math.Truncate(v)).ToString(Inv);
        return true;
    }

    static bool HexId(string t, out ulong id)
    {
        return ulong.TryParse(t.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? t.Substring(2) : t, NumberStyles.HexNumber, Inv, out id) && id != 0;
    }

    void LoadEdits(bool report = false)
    {
        files.Clear(); eff.Clear(); effFile.Clear(); badLines = 0;
        try
        {
            if (Directory.Exists(MovesetsDir))
                foreach (var p in Directory.GetFiles(MovesetsDir, "*.txt").OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
                {
                    string text = Paths.ReadShared(p);
                    if (text == null) continue;
                    var ef = new EditFile { Path = p };
                    var lines = text.Replace("\r\n", "\n").Split('\n').ToList();
                    if (lines.Count > 0 && lines[lines.Count - 1].Length == 0) lines.RemoveAt(lines.Count - 1);
                    ef.Tool = lines.Count > 0 && lines[0].TrimStart('﻿').StartsWith("# ") && lines[0].Contains(Header);
                    foreach (var raw in lines)
                    {
                        string k, v; bool bad;
                        var ln = new Line { Raw = raw };
                        if (ParseLine(raw, out k, out v, out bad)) { ln.Key = k; ln.Val = v; eff[k] = v; effFile[k] = ef; }
                        else if (bad) badLines++;
                        ef.Lines.Add(ln);
                    }
                    files.Add(ef);
                }
        }
        catch (Exception ex) { MainForm.Instance.Log("Moves: could not read the movesets folder: " + ex.Message); }
        if (report && badLines > 0) MainForm.Instance.Log("Moves: " + badLines + " line(s) in the movesets files are not understood (the game skips them).");
    }

    // value text as written in the files (and compared): numbers the way the game stores them
    static string Canon(MoveField f, double v)
    {
        if (f.Type == 'b' || f.Type == 'a' || f.Type == 'F') return v != 0 ? "1" : "0";
        if (f.Type == 'i' || f.Type == 'm' || f.Type == 'e') return ((long)Math.Truncate(v)).ToString(Inv);
        return ((float)v).ToString("R", Inv);
    }

    // ---- timings (movedb version 2: "len" = frames, "l" = links [target, type, start, end] in the game's order)
    class Link { public int Index, Type, Start, End; public string Target; }
    static List<Link> Links(Mv m)
    {
        var r = new List<Link>();
        object o;
        if (!m.D.TryGetValue("l", out o) || !(o is System.Collections.IList)) return r;
        int k = 0;
        foreach (var x in (System.Collections.IList)o)
        {
            var l = x as System.Collections.IList;
            if (l != null && l.Count >= 4)
                r.Add(new Link { Index = k, Target = Convert.ToString(l[0], Inv), Type = Convert.ToInt32(l[1], Inv),
                                 Start = l[2] == null ? 0 : Convert.ToInt32(l[2], Inv), End = l[3] == null ? 0 : Convert.ToInt32(l[3], Inv) });
            k++;
        }
        return r;
    }
    Dictionary<string, string> targetNames = new Dictionary<string, string>();   // "Link To <graph>" nodes
    string TargetName(string id)
    {
        Mv t; string n;
        if (string.IsNullOrEmpty(id)) return "(none)";
        if (moves.TryGetValue(id, out t)) return t.Name;
        return targetNames.TryGetValue(id, out n) ? n : "(" + id + ")";
    }
    // moves of the current hero by graph name (recovery moves are found through "Link To <graph>")
    Dictionary<string, List<Mv>> heroGraphs = new Dictionary<string, List<Mv>>();
    void BuildHeroGraphs(Hero h) { heroGraphs = GraphsOf(h); }
    Dictionary<string, List<Mv>> GraphsOf(Hero h)
    {
        var r = new Dictionary<string, List<Mv>>();
        foreach (var id in h.Own.Concat(h.Shared))
        {
            Mv m; List<Mv> l;
            if (!moves.TryGetValue(id, out m)) continue;
            if (!r.TryGetValue(m.Group, out l)) r[m.Group] = l = new List<Mv>();
            if (!l.Contains(m)) l.Add(m);
        }
        return r;
    }
    // the recovery moves of an attack: its direct link to a *_Miss move, and the moves of the graphs its
    // "Link To ..._Recoveries" links go to (Hit, BadBlocked, GoodBlocked...)
    List<Mv> Recoveries(Mv m) { return Recoveries(m, heroGraphs); }
    List<Mv> Recoveries(Mv m, Dictionary<string, List<Mv>> graphs)
    {
        var r = new List<Mv>();
        foreach (var l in Links(m))
        {
            Mv t = TargetMove(l.Target, graphs);           // a move, or "Link To <move> (<graph>)"
            if (t != null) { if (t.Name.EndsWith("_Miss") && !r.Contains(t)) r.Add(t); continue; }
            string g = BaseTarget(TargetName(l.Target));    // "Link To <graph>"
            List<Mv> gm;
            if (g.EndsWith("Recoveries") && graphs.TryGetValue(g, out gm)) foreach (var x in gm) if (!r.Contains(x)) r.Add(x);
        }
        return r;
    }
    // a link's target as a move: the move itself, or the move a "Link To <move> (<graph>)" node goes to
    Mv TargetMove(string id, Dictionary<string, List<Mv>> graphs)
    {
        Mv t; string n;
        if (moves.TryGetValue(id, out t)) return t;
        if (!targetNames.TryGetValue(id, out n)) return null;
        var mm = System.Text.RegularExpressions.Regex.Match(n, @"^Link To (.+) \((.+)\)$");
        List<Mv> gm;
        return mm.Success && graphs.TryGetValue(mm.Groups[2].Value, out gm) ? gm.FirstOrDefault(x => x.Name == mm.Groups[1].Value) : null;
    }
    // "Link To X (G)" / "Link To X" / X -> X (for matching the links of two heroes' moves)
    static string BaseTarget(string n)
    {
        if (n.StartsWith("Link To ")) n = n.Substring(8);
        int p = n.IndexOf(" (");
        return p > 0 ? n.Substring(0, p) : n;
    }
    Dictionary<Mv, Link> feintLinks = new Dictionary<Mv, Link>();     // movedb is fixed: cached
    Link FeintLink(Mv m)
    {
        Link r;
        if (feintLinks.TryGetValue(m, out r)) return r;
        foreach (var l in Links(m))
        {
            Mv t;
            if (l.Type != 0 && moves.TryGetValue(l.Target, out t) && t.Name.EndsWith("_Feint")) { r = l; break; }
        }
        feintLinks[m] = r;
        return r;
    }

    // ---- an added feint (src/moves/movelink.c "link <move> <template> <k>"): an attack of the current hero that has no feint
    // gets a copy of the feint link of the same hero's heavy on the same side (left light -> left heavy, right ->
    // right, others -> top). The game copies the link's button check too, tied to this move, and uses the heavy's
    // window (cut at this move's end). The heavy is in every match the hero is in, so the link is always there.
    const int MAX_XLINKS = 256;     // the game's limit (MV_XLINKS)
    // Any attack (attack ability, a length, no feint; not a guardbreak or throw) of the current hero. Template, by side
    // (_LH_ / _LL_ -> L, else T): Attack_<side>H_Strike, else the hero's move on that side with a feint (openers and
    // base moves before chains, finishers, dodge and zone attacks; then the shortest name), then the same for the top,
    // then any move with a feint. Covers every hero's attacks (movedb 2026-12-11: 1716 of 1716).
    static readonly System.Text.RegularExpressions.Regex SideRx = new System.Text.RegularExpressions.Regex("_([LRT])[LH]_"),
        LateRx = new System.Text.RegularExpressions.Regex("chain|finisher|dodge|zone", System.Text.RegularExpressions.RegexOptions.IgnoreCase),
        NoFeintRx = new System.Text.RegularExpressions.Regex("guardbreak|throw|grab", System.Text.RegularExpressions.RegexOptions.IgnoreCase);
    Dictionary<string, Mv> feintTemplates = new Dictionary<string, Mv>();   // hero|move -> template (fixed data: cached)
    Mv FeintTemplate(Mv m)
    {
        var h = SetHero ?? CurHero;
        if (h == null) return null;
        Mv cached; string ck = h.Name + "|" + m.Id;
        if (feintTemplates.TryGetValue(ck, out cached)) return cached;
        return feintTemplates[ck] = FeintTemplateOf(h, m);
    }
    Mv FeintTemplateOf(Hero h, Mv m)
    {
        if (m.Ab.Length == 0 || !m.D.ContainsKey("len") || FeintLink(m) != null || m.Name.EndsWith("_Feint")
            || NoFeintRx.IsMatch(m.Name) || (!h.Own.Contains(m.Id) && !(SetHero != null && SetHero.Own.Contains(m.Id)) && !IsCopyId(m.Id))) return null;
        var withFeint = new List<Mv>();
        foreach (var id in h.Own)
        {
            Mv t;
            if (moves.TryGetValue(id, out t) && t != m && !withFeint.Contains(t) && FeintLink(t) != null) withFeint.Add(t);
        }
        Func<Mv, int> rank = t => (LateRx.IsMatch(t.Name) ? 1000 : 0) + t.Name.Length;
        var mm = SideRx.Match(m.Name);
        foreach (var side in new[] { mm.Success ? mm.Groups[1].Value : "T", "T" })
        {
            var exact = withFeint.FirstOrDefault(t => t.Name == "Attack_" + side + "H_Strike");
            if (exact != null) return exact;
            var best = withFeint.Where(t => t.Name.Contains("_" + side + "H_")).OrderBy(rank).ThenBy(t => t.Name, StringComparer.Ordinal).FirstOrDefault();
            if (best != null) return best;
        }
        return withFeint.OrderBy(rank).ThenBy(t => t.Name, StringComparer.Ordinal).FirstOrDefault();
    }
    // the template and link index of an added link line value ("<template> <k> ..."), or null
    Mv XLinkTemplate(string val, out int k)
    {
        k = -1;
        if (val == null) return null;
        var p = val.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
        ulong id; Mv t;
        if (p.Length < 2 || !HexId(p[0], out id) || !int.TryParse(p[1], NumberStyles.Integer, Inv, out k) || !moves.TryGetValue(id.ToString("x"), out t)) return null;
        return t;
    }
    // the window of an added link on m in frames, like the game (src/moves/movelink.c): the line's own "start end", else
    // with force the whole move, else the template link's window cut at m's end (-1 = "at the end" link); true = own
    bool XLinkWindow(Mv m, string val, out int st, out int en)
    {
        st = en = -1;
        int k; var t = XLinkTemplate(val, out k);
        var p = val.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
        int i = 2; bool force = false;
        if (p.Length > i && (p[i].Equals("force", StringComparison.OrdinalIgnoreCase) || p[i].Equals("keep", StringComparison.OrdinalIgnoreCase))) { force = p[i].Equals("force", StringComparison.OrdinalIgnoreCase); i++; }
        int len = m.D.ContainsKey("len") ? Convert.ToInt32(m.D["len"], Inv) : 0;
        if (p.Length >= i + 2 && int.TryParse(p[i], NumberStyles.Integer, Inv, out st) && int.TryParse(p[i + 1], NumberStyles.Integer, Inv, out en))
        { if (len > 0 && en > len && st < LinkOff) en = len; return true; }
        st = en = -1;
        if (force) { st = 0; en = len > 0 ? len : 1; return false; }
        var lk = t != null ? Links(t) : null;
        if (lk == null || k < 0 || k >= lk.Count || lk[k].Type != 2) return false;
        st = lk[k].Start; en = len > 0 && lk[k].End > len && st < LinkOff ? len : lk[k].End;
        // like the DLL (movelink.c mvl_clone_one): a copied window ends where the move's own hit / recovery window
        // opens (its "Link To ..._Recoveries" link; the DLL uses its unconditioned timed links), so the top light's
        // copied top heavy feint (1-15) is 1-12 like the left / right ones
        var own = Links(m);
        if (own != null && st < LinkOff)
            foreach (var l in own)
            {
                if (l.Type != 2 || l.Start <= st || l.Start >= en) continue;
                var tn = TargetName(l.Target);
                if (tn != null && tn.StartsWith("Link To ", StringComparison.Ordinal) && tn.EndsWith("_Recoveries", StringComparison.Ordinal)) en = l.Start;
            }
        return false;
    }
    // the value with its own window (frames)
    static string XLinkWithWindow(string val, int st, int en)
    {
        var p = val.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries).ToList();
        int i = 2;
        if (p.Count > i && (p[i].Equals("force", StringComparison.OrdinalIgnoreCase) || p[i].Equals("keep", StringComparison.OrdinalIgnoreCase))) i++;
        return string.Join(" ", p.Take(i)) + " " + st.ToString(Inv) + " " + en.ToString(Inv);
    }
    // true if an added link line value is a feint (its template link goes to a *_Feint move)
    bool IsFeintXLink(string val)
    {
        int k; var t = XLinkTemplate(val, out k);
        if (t == null) return false;
        var l = Links(t);
        return k >= 0 && k < l.Count && TargetName(l[k].Target).EndsWith("_Feint");
    }
    // an added feint is possible for m (no feint of its own and a heavy to borrow it from)
    bool CanAddFeint(Mv m) { return FeintTemplate(m) != null; }
    // the key of m's added feint line (CanAddFeint(m) must be true)
    string FeintKey(Mv m) { var t = FeintTemplate(m); return XLinkKey(m.Id, t.Id, FeintLink(t).Index); }
    // the added link keys of a move in the files or not saved yet (value null = removed, not saved yet)
    List<string> XLinkKeys(Mv m)
    {
        string pre = "xlink|" + m.Id + "|", pre2 = "add|" + m.Id + "|";      // (and the buttons of your own)
        return eff.Keys.Concat(pending.Keys).Where(k => k.StartsWith(pre) || k.StartsWith(pre2)).Distinct().OrderBy(k => k, StringComparer.Ordinal).ToList();
    }
    const int MAX_XPER = 12;         // added links on one move (the game's MV_XPER)
    // the move whose value a column shows for a row: the row's move, or one of its recovery moves
    Mv Resolve(Mv m, MoveField f)
    {
        if (f.Via == '\0') return m;
        string suffix = f.Via == 'w' ? "_Miss" : f.Via == 'b' ? "_BadBlocked" : "_Hit";
        return RecsOf(m).FirstOrDefault(x => x.Name.EndsWith(suffix));
    }

    // the game's own value of a field for a move, or null when the move has none
    string Default(Mv m, MoveField f)
    {
        m = Act(m);
        if (f.Type == 'F') return FeintLink(m) != null ? "1" : CanAddFeint(m) ? "0" : null;
        if (f.Key == "speed") return m.D.ContainsKey("len") ? "100" : null;
        var t = Resolve(m, f);
        if (t == null) return null;
        Dictionary<string, object> d;
        string key = f.FileKey == "length" ? "len" : f.Key;
        if (f.Move) d = t.D;
        else { if (t.Ab.Length == 0) return null; d = abils[t.Ab].D; }
        object v;
        if (!d.TryGetValue(key, out v) || v == null) return null;
        if (f.Type == 'a') { string s = Convert.ToString(v, Inv); return s == "yes" ? "1" : s == "no" ? "0" : s == "partly" ? "partly" : null; }
        if (v is bool) return (bool)v ? "1" : "0";
        try { return Canon(f, Convert.ToDouble(v, Inv)); } catch { return null; }
    }

    string KeyOf(Mv m, MoveField f)
    {
        m = Act(m);
        if (f.Type == 'F') { var l = FeintLink(m); return l != null ? Key(true, m.Id, "link" + l.Index + "_start") : CanAddFeint(m) ? FeintKey(m) : null; }
        var t = Resolve(m, f);
        if (t == null) return null;
        return f.Move ? Key(true, t.Id, f.FileKey) : t.Ab.Length > 0 ? Key(false, t.Ab, f.Key) : null;
    }

    // the value in effect for a cell (null = the game's own); feint: "0" when its link is off
    string CurrentOf(Mv m, MoveField f, out bool isPending)
    {
        isPending = false;
        string key = KeyOf(m, f);
        if (key == null) return null;
        string cur = Current(key, out isPending);
        if (f.Type != 'F') return cur;
        if (IsXLink(key)) return cur == null ? null : "1";          // an added feint: the line is there or not
        bool p2;
        string end = Current(key.Replace("_start", "_end"), out p2);
        isPending |= p2;
        if (cur == null && end == null) return null;
        return cur == LinkOff.ToString(Inv) ? "0" : "1";
    }

    string Current(string key) { bool pd; return Current(key, out pd); }

    // "Hero move" of a move id (the first hero that has it as its own move)
    string MoveLabel(string id)
    {
        Mv m;
        if (id == null || !moves.TryGetValue(id, out m)) return id ?? "";
        var h = heroes.FirstOrDefault(x => x.Own.Contains(id)) ?? heroes.FirstOrDefault(x => x.Shared.Contains(id));
        return (h != null ? h.Name + " " : "") + m.Name;
    }

    // value in effect after saving (null = the game's own)
    string Current(string key, out bool isPending)
    {
        Pend p;
        isPending = pending.TryGetValue(key, out p);
        if (isPending) return p.Val;
        string v;
        return eff.TryGetValue(key, out v) ? v : null;
    }

    // ------------------------------------------------------------ grid
    Hero CurHero { get { return cHero.SelectedIndex < 0 ? null : heroes.FirstOrDefault(h => h.Name == (string)cHero.SelectedItem); } }

    void Fill()
    {
        if (!loaded) return;
        var h = CurHero;
        if (h == null) return;
        string q = shownSearch = tSearch.Text.Trim();
        var keep = g.CurrentRow != null ? g.CurrentRow.Tag as Mv : null; int keepCol = g.CurrentCell != null ? g.CurrentCell.ColumnIndex : 0;      // the selected move stays selected
        var sh = SetHero ?? h;                            // (another hero's whole moveset: his moves)
        BuildHeroGraphs(sh);
        var ids = sh.Own.Select(x => new { Id = x, Shared = false });
        if (chkShared.Checked) ids = ids.Concat(sh.Shared.Select(x => new { Id = x, Shared = true }));
        var rows = new List<Mv>();
        foreach (var x in ids)
        {
            Mv m;
            if (!moves.TryGetValue(x.Id, out m)) continue;
            if (chkAttacks.Checked && m.Ab.Length == 0) continue;
            string an = m.Ab.Length > 0 ? abils[m.Ab].Name : "";
            if (q.Length > 0 && m.Name.IndexOf(q, StringComparison.OrdinalIgnoreCase) < 0 && m.Group.IndexOf(q, StringComparison.OrdinalIgnoreCase) < 0
                && an.IndexOf(q, StringComparison.OrdinalIgnoreCase) < 0 && !m.Id.Equals(q, StringComparison.OrdinalIgnoreCase) && !m.Ab.Equals(q, StringComparison.OrdinalIgnoreCase)) continue;
            if (chkEdited.Checked && !F.Any(f => { bool pd; return CurrentOf(m, f, out pd) != null || pd; }) && !pending.ContainsKey(AnimKey(m.Id)) && Current(AnimKey(m.Id)) == null && !pending.ContainsKey(ReplKey(m.Id)) && Current(ReplKey(m.Id)) == null && !XLinkKeys(m).Any()) continue;
            rows.Add(m);
        }
        rows.Sort((a, b) => { int c = string.Compare(a.Group, b.Group, StringComparison.OrdinalIgnoreCase); return c != 0 ? c : string.Compare(a.Name, b.Name, StringComparison.OrdinalIgnoreCase); });

        filling = true;
        g.SuspendLayout();
        g.Rows.Clear();
        foreach (var m in rows)
        {
            int i = g.Rows.Add();
            var r = g.Rows[i];
            r.Tag = m;
            r.Cells[0].Value = m.Name;
            r.Cells[1].Value = m.Group;
            r.Cells[2].Value = m.Ab.Length > 0 ? abils[m.Ab].Name : "";
            r.Cells[C0 + F.Length].Value = useCount.ContainsKey(m.Id) ? useCount[m.Id] : 1;
            r.Cells[C0 + F.Length + 1].Value = m.Id;
            r.Cells[C0 + F.Length + 2].Value = m.Ab;
            ShowRow(r);
        }
        g.ResumeLayout();
        filling = false;
        shown = rows.Count;
        ShowCount();
        foreach (DataGridViewRow x in g.Rows) if (keep != null && x.Tag == keep) { g.CurrentCell = x.Cells[keepCol]; if (g.DisplayedRowCount(false) > 0 && !x.Displayed) g.FirstDisplayedScrollingRowIndex = Math.Max(0, x.Index - 4); break; }
        ShowTimings(g.CurrentRow != null ? g.CurrentRow.Tag as Mv : null);
    }

    int shown; string shownSearch = "";
    void ShowCount()
    {
        TrackPending();
        lblCount.Text = (SetHero != null ? "These are " + SetHero.Name + "'s moves: changes count only for " + CurHero.Name + ".   " : "") + shown + " move(s)   " + eff.Count + " change(s) saved in " + files.Count(f => f.Lines.Any(l => l.Key != null)) + " file(s)" +
                        (pending.Count > 0 ? ", " + pending.Count + " not saved yet" : "");
    }

    // writes the values of one row (no events)
    void ShowRow(DataGridViewRow r)
    {
        var m = (Mv)r.Tag;
        bool was = filling;
        filling = true;
        bool apd; string anim = Current(AnimKey(m.Id), out apd);
        bool rpd; string repl = Current(ReplKey(m.Id), out rpd);
        if (!rpd && repl == null) foreach (var k in XLinkKeys(m)) { bool ap; if (k.StartsWith("add|") && (Current(k, out ap) != null || ap)) { rpd |= ap; repl = "a button"; } }
        r.Cells[0].Style.BackColor = apd || rpd ? PendingColor : anim != null || repl != null ? SavedColor : Color.Empty;
        for (int i = 0; i < F.Length; i++)
        {
            var f = F[i];
            var cell = r.Cells[C0 + i];
            string def = Default(m, f), key = KeyOf(m, f);
            if (def == null || key == null)
            {
                cell.Value = null;
                cell.ReadOnly = true;
                cell.Style.BackColor = NoneColor;
                continue;
            }
            bool pend;
            string cur = CurrentOf(m, f, out pend);
            string v = cur ?? def;
            cell.ReadOnly = OwnUndodgeable(f, def);
            cell.Style.BackColor = cell.ReadOnly ? NoneColor : pend ? PendingColor : cur != null && cur != def ? SavedColor : Color.Empty;
            if (f.Type == 'b' || f.Type == 'F') cell.Value = v == "1";
            else if (f.Type == 'm') cell.Value = FramesToMs(int.Parse(v, Inv));
            else if (f.Type == 'a') cell.Value = v == "1" ? "yes" : v == "0" ? "no" : "partly";
            else if (f.Type == 'e') cell.Value = EffectName(v);
            else if (f.Type == 'i') cell.Value = int.Parse(v, Inv);
            else cell.Value = double.Parse(v, Inv);
        }
        filling = was;
    }

    static int FramesToMs(int frames) { return (int)Math.Round(frames * 1000.0 / 30.0); }
    static int MsToFrames(double ms) { return (int)Math.Round(ms * 30.0 / 1000.0); }

    void Parse(object s, DataGridViewCellParsingEventArgs e)
    {
        if (e.ColumnIndex < C0 || e.ColumnIndex >= C0 + F.Length) return;
        var f = F[e.ColumnIndex - C0];
        if (f.Type != 'f' && f.Type != 'i' && f.Type != 'm') return;
        double v;
        string t = Convert.ToString(e.Value, Inv).Trim();
        if (!double.TryParse(t, NumberStyles.Float, Inv, out v) && !double.TryParse(t, NumberStyles.Float, CultureInfo.CurrentCulture, out v)) return;  // DataError
        if (v < 0 || double.IsNaN(v) || double.IsInfinity(v) || v > 1000000)
        {
            MainForm.Instance.Log("Use a number from 0 to 1000000.");
            e.Value = g[e.ColumnIndex, e.RowIndex].Value;      // keep the old value
            e.ParsingApplied = true;
            return;
        }
        e.Value = f.Type == 'i' || f.Type == 'm' ? (object)(int)Math.Round(v) : v;
        e.ParsingApplied = true;
    }

    string CellCanon(MoveField f, object val)
    {
        if (val == null) return null;
        if (f.Type == 'b' || f.Type == 'F') return val is bool && (bool)val ? "1" : "0";
        if (f.Type == 'm') return MsToFrames(Convert.ToDouble(val, Inv)).ToString(Inv);
        if (f.Type == 'a') { string s = val.ToString(); return s == "yes" ? "1" : s == "no" ? "0" : "partly"; }
        if (f.Type == 'e') return Math.Max(0, Array.IndexOf(MoveField.Effects, val.ToString())).ToString(Inv);
        return Canon(f, Convert.ToDouble(val, Inv));
    }
    static string EffectName(string v) { int k; return int.TryParse(v, out k) && k >= 0 && k < MoveField.Effects.Length ? MoveField.Effects[k] : MoveField.Effects[0]; }

    // the user changed one value
    void CellChanged(DataGridViewRow r, int fi)
    {
        var m = (Mv)r.Tag;
        var f = F[fi];
        string v = CellCanon(f, r.Cells[C0 + fi].Value);
        if (v == null) return;
        SetValue(m, f, v, true);
        ShowChange(m, f);
    }

    // records a change for a move's field; v = canonical value; returns false if not possible
    // records the value wanted for one edit key (null or the game's value = no edit)
    void SetKey(string key, string def, string v, bool force = false)    // force: keep it even when it is the game's value
    {
        string want = v == def && !force ? null : v;
        if (want != null && SetHero != null) key = ForKey(key);
        string saved;
        eff.TryGetValue(key, out saved);
        if (want == saved) pending.Remove(key);
        else pending[key] = new Pend { Val = want, Hero = CurHero.Name };
    }

    // the game's own undodgeable attacks have no dodge window the edit could give back
    static bool OwnUndodgeable(MoveField f, string def) { return f.Key == "undodgeable" && def == "1"; }

    bool SetValue(Mv m, MoveField f, string v, bool explain)
    {
        if (!IsCopyId(m.Id)) ctx = m;
        m = Act(m);
        string key = KeyOf(m, f), def = Default(m, f);
        if (key == null || def == null) return false;
        if (OwnUndodgeable(f, def)) { if (explain) MainForm.Instance.Log("This attack is undodgeable in the game itself; that can't be taken away."); return false; }
        if (v == "partly" && def != "partly") { if (explain) MainForm.Instance.Log("\"partly\" is only the game's own value of some moves: pick yes or no."); return false; }
        if (f.Type == 'F' && IsXLink(key))
        {
            var t = FeintTemplate(m);
            SetKey(key, "", v == "1" ? t.Id + " " + FeintLink(t).Index.ToString(Inv) : "");
            if (explain && v == "1")
                MainForm.Instance.Log("Moves: " + m.Name + " gets the feint of " + t.Name + " (the feint button works until " +
                                      FramesToMs(Math.Min(FeintLink(t).End, Convert.ToInt32(m.D["len"], Inv))) + " ms into the move). Save to keep it.");
            return true;
        }
        if (f.Type == 'F')
        {
            var l = FeintLink(m);
            string off = LinkOff.ToString(Inv);
            SetKey(key, l.Start.ToString(Inv), v == "1" ? null : off);
            SetKey(key.Replace("_start", "_end"), l.End.ToString(Inv), v == "1" ? null : off);
            return true;
        }
        if (f.Type == 'm' && int.Parse(v, Inv) < 1) { if (explain) MainForm.Instance.Log("A length has to be at least 1 frame (33 ms)."); return false; }
        if (f.Key == "speed")
        {
            double sp = double.Parse(v, Inv);
            if (sp < 25 || sp > 400) { if (explain) MainForm.Instance.Log("Speed: 25 to 400 (%)."); return false; }
        }
        SetKey(key, def, v);
        if (explain && f.Via != '\0')
        {
            var t = Resolve(m, f);
            int n = g.Rows.Cast<DataGridViewRow>().Count(x => Resolve((Mv)x.Tag, f) == t);
            MainForm.Instance.Log("Changes the length of " + t.Name + (n > 1 ? " (used by " + n + " moves in this list)" : "") + ".");
        }
        if (explain && !f.Move)
        {
            int n = IsCopyId(m.Id) ? 1 : g.Rows.Cast<DataGridViewRow>().Count(x => ((Mv)x.Tag).Ab == m.Ab);
            HashSet<string> hs;
            var others = !IsCopyId(m.Id) && abHeroes.TryGetValue(m.Ab, out hs) ? hs.Where(x => x != CurHero.Name).ToList() : new List<string>();
            if (n > 1 || others.Count > 0)
                MainForm.Instance.Log("Ability " + abils[m.Ab].Name + ": " + (n > 1 ? n + " moves in this list use it" : "") +
                                      (others.Count > 0 ? (n > 1 ? "; " : "") + "also used by " + string.Join(", ", others.Take(6)) + (others.Count > 6 ? " and " + (others.Count - 6) + " more" : "") : "") +
                                      ": they all change.");
        }
        return true;
    }

    // shows a change on every row it affects (ability values: all rows with that ability)
    void ShowChange(Mv m, MoveField f)
    {
        bool copy = Act(m) != m;
        foreach (DataGridViewRow x in g.Rows)
        {
            var o = (Mv)x.Tag;
            if (o == m || f.Type == 'm' || (!copy && !f.Move && m.Ab.Length > 0 && o.Ab == m.Ab)) ShowRow(x);   // lengths: recovery moves can be shared
        }
        ShowCount();
    }

    List<DataGridViewCell> SelectedValueCells()
    {
        return g.SelectedCells.Cast<DataGridViewCell>().Where(c => c.ColumnIndex >= C0 && c.ColumnIndex < C0 + F.Length && !c.ReadOnly).ToList();
    }

    void ResetCells(List<DataGridViewCell> cells)
    {
        if (cells.Count == 0) { MainForm.Instance.Log("Select value cells first (click, Shift+click or Ctrl+click)."); return; }
        foreach (var c in cells)
        {
            var m = (Mv)g.Rows[c.RowIndex].Tag;
            var f = F[c.ColumnIndex - C0];
            string def = Default(m, f);
            if (def != null) SetValue(m, f, def, false);
        }
        foreach (DataGridViewRow r in g.Rows) ShowRow(r);
        ShowChange((Mv)g.Rows[cells[0].RowIndex].Tag, F[cells[0].ColumnIndex - C0]);
    }

    void FillSelected()
    {
        var cells = SelectedValueCells();
        if (cells.Count == 0) { MainForm.Instance.Log("Select value cells first (click, Shift+click or Ctrl+click), then Set."); return; }
        string t = tFill.Text.Trim().ToLowerInvariant();
        int done = 0, skipped = 0;
        foreach (var c in cells)
        {
            var m = (Mv)g.Rows[c.RowIndex].Tag;
            var f = F[c.ColumnIndex - C0];
            string v = null;
            double d;
            if (f.Type == 'b' || f.Type == 'a' || f.Type == 'F')
                v = t == "1" || t == "yes" || t == "y" || t == "on" || t == "true" ? "1" : t == "0" || t == "no" || t == "n" || t == "off" || t == "false" ? "0" : null;
            else if (double.TryParse(t, NumberStyles.Float, Inv, out d) || double.TryParse(t, NumberStyles.Float, CultureInfo.CurrentCulture, out d))
                v = d >= 0 && d <= 1000000 ? (f.Type == 'm' ? MsToFrames(d).ToString(Inv) : Canon(f, d)) : null;
            if (v != null && SetValue(m, f, v, false)) done++; else skipped++;
        }
        foreach (DataGridViewRow r in g.Rows) ShowRow(r);
        ShowChange((Mv)g.Rows[cells[0].RowIndex].Tag, F[cells[0].ColumnIndex - C0]);
        MainForm.Instance.Log("Moves: set " + done + " value(s)" + (skipped > 0 ? ", " + skipped + " skipped (\"" + tFill.Text + "\" does not fit those columns: numbers, or yes/no)" : "") + ". Save to keep them.");
    }

    // ------------------------------------------------------------ on / off, everything back
    void SwitchEdits()
    {
        Ini.Set(Paths.OfflineIni, "moves", "edits", chkOn.Checked ? "1" : "0");
        if (MainForm.Instance.Live) MainForm.Instance.Send("fh_move " + (chkOn.Checked ? "1" : "0"));
        else MainForm.Instance.Log("Edited moves " + (chkOn.Checked ? "on" : "off (your changes are kept)") + " at the next start.");
    }
    void ResetAll()
    {
        if (!loaded) return;
        LoadEdits();
        if (eff.Count == 0 && pending.Count == 0) { MainForm.Instance.Log("Moves: there are no changes."); return; }
        if (MessageBox.Show("Set ALL moves of ALL heroes back to the game's own (" + eff.Count + " saved change(s)" + (pending.Count > 0 ? ", " + pending.Count + " not saved yet" : "") + ")?\r\n" +
                            "The files are kept as they are now in movesets\\before_reset.", "Moves", MessageBoxButtons.YesNo) != DialogResult.Yes) return;
        DropAll();
    }
    void DropAll()
    {
        try
        {
            string dir = Path.Combine(MovesetsDir, "before_reset");
            Directory.CreateDirectory(dir);
            foreach (var ef in files) if (File.Exists(ef.Path) && ef.Lines.Any(l => l.Key != null)) File.Copy(ef.Path, Path.Combine(dir, Path.GetFileName(ef.Path)), true);
        }
        catch (Exception ex) { MessageBox.Show("Could not keep a copy: " + ex.Message + "\r\nNothing is changed.", "Moves"); return; }
        pending.Clear();
        foreach (var k in eff.Keys) pending[k] = new Pend { Val = null, Hero = "" };
        if (pending.Count > 0) Save(); else Fill();
    }

    // ------------------------------------------------------------ the last moves in the running game (the game writes save\last_moves.txt while asked: fh_movelog watch)
    Control BuildLast()
    {
        lastMoves = new ListView { Dock = DockStyle.Fill, View = View.Details, FullRowSelect = true, MultiSelect = false, HideSelection = false, HeaderStyle = ColumnHeaderStyle.Nonclickable };
        lastMoves.Columns.Add("Move", 200); lastMoves.Columns.Add("Who", 80);
        lastMoves.ItemActivate += delegate { if (lastMoves.SelectedItems.Count > 0) ShowMove((string)lastMoves.SelectedItems[0].Tag); };
        lastMoves.MouseClick += delegate { if (lastMoves.SelectedItems.Count > 0) ShowMove((string)lastMoves.SelectedItems[0].Tag); };
        chkAll = new CheckBox { Text = "Everyone's, not only yours", AutoSize = true, Dock = DockStyle.Top, Padding = new Padding(4, 0, 0, 2) };
        chkAll.CheckedChanged += delegate { FillLast(lastText); };
        var p = new Panel { Dock = DockStyle.Right, Width = 300 };
        p.Controls.Add(lastMoves); p.Controls.Add(chkAll);
        p.Controls.Add(new Label { Text = "Last moves in the game (click = show it here)", Dock = DockStyle.Top, Height = 20, Padding = new Padding(4, 4, 0, 0) });
        var t = new Timer { Interval = 400 };
        t.Tick += delegate {
            var tab = Parent as TabControl;
            if (!IsHandleCreated || tab == null || tab.SelectedTab != this || !GameLink.Running()) return;
            if ((DateTime.Now - lastAsked).TotalSeconds > 40) { lastAsked = DateTime.Now; GameLink.Send("fh_movelog watch 60"); }
            string f = Path.Combine(Paths.Root, "save", "last_moves.txt"), s = File.Exists(f) ? Paths.ReadShared(f) : null;
            if (s != null && s != lastText && s.TrimEnd().EndsWith("end")) FillLast(s);
        };
        t.Start();
        return p;
    }
    void FillLast(string text)                                       // one line a move: id|1 = yours|who|name
    {
        lastText = text;
        lastMoves.BeginUpdate(); lastMoves.Items.Clear();
        foreach (var f in text.Split('\n').Select(l => l.Trim().Split('|')).Where(x => x.Length >= 4 && (chkAll.Checked || x[1] == "1")))
            lastMoves.Items.Add(new ListViewItem(new[] { f[3], f[2] }) { Tag = BaseId(f[0]), ForeColor = moves.ContainsKey(BaseId(f[0])) ? lastMoves.ForeColor : Color.Gray });
        lastMoves.EndUpdate();
    }
    void ShowMove(string id)                                         // the list goes to that move
    {
        id = BaseId(id);
        Mv m;
        if (!moves.TryGetValue(id, out m)) { MainForm.Instance.Log("This move can't be changed here (an emote, execution or the like)."); return; }
        var h = CurHero != null && CurHero.Own.Contains(id) ? CurHero : heroes.FirstOrDefault(x => x.Own.Contains(id))
             ?? (CurHero != null && CurHero.Shared.Contains(id) ? CurHero : heroes.FirstOrDefault(x => x.Shared.Contains(id)));
        if (h == null) return;
        filling = true;
        tSearch.Text = ""; chkEdited.Checked = false;
        if (m.Ab.Length == 0) chkAttacks.Checked = false;
        if (!h.Own.Contains(id)) chkShared.Checked = true;
        cHero.SelectedItem = h.Name;
        filling = false;
        Fill();
        foreach (DataGridViewRow r in g.Rows) if (((Mv)r.Tag).Id == id) { g.CurrentCell = r.Cells[0]; if (g.DisplayedRowCount(false) > 0) g.FirstDisplayedScrollingRowIndex = Math.Max(0, r.Index - 4); ShowTimings(m); break; }
    }

    void ResetHero()
    {
        var h = CurHero;
        if (h == null) return;
        // every change (saved or not) of this hero's own moves (any field: values, lengths, link windows), of their
        // recovery moves, and of the abilities only this hero uses; shared moves and shared abilities are left alone
        var own = new HashSet<string>(h.Own);
        var ownAb = new HashSet<string>();
        foreach (var id in h.Own)
        {
            Mv m; HashSet<string> hs;
            if (moves.TryGetValue(id, out m) && m.Ab.Length > 0 && (!abHeroes.TryGetValue(m.Ab, out hs) || hs.Count <= 1)) ownAb.Add(m.Ab);
        }
        foreach (var r in Recoveries2(h)) own.Add(r);
        var keys = new HashSet<string>();
        foreach (var k in eff.Keys.Concat(pending.Keys))
        {
            var p = k.Split('|');
            if (p[0] == "ability" && !IsCopyId(p[1]) ? ownAb.Contains(p[1]) : KeyOfMoves(k, own)) keys.Add(k);
        }
        if (keys.Count == 0) { MainForm.Instance.Log("Moves: " + h.Name + " has no changes (shared moves not counted)."); return; }
        if (MessageBox.Show("Set " + keys.Count + " changed value(s) of " + h.Name + "'s own moves (values, lengths, link windows, whole-move and animation copies, added feints and links) back to the game's values?\r\n(Save afterwards to keep it.)",
                            "Moves", MessageBoxButtons.YesNo) != DialogResult.Yes) return;
        foreach (var k in keys)
        {
            if (eff.ContainsKey(k)) pending[k] = new Pend { Val = null, Hero = h.Name };
            else pending.Remove(k);
        }
        Fill();
    }

    // recovery moves reached from the hero's own attacks (their lengths are edited from the attack's row)
    IEnumerable<string> Recoveries2(Hero h)
    {
        BuildHeroGraphs(h);
        var r = new HashSet<string>();
        foreach (var id in h.Own) { Mv m; if (moves.TryGetValue(id, out m)) foreach (var x in Recoveries(m)) r.Add(x.Id); }
        return r;
    }

    bool AskDiscard()
    {
        if (pending.Count == 0) return true;
        return MessageBox.Show("Drop the " + pending.Count + " change(s) not saved yet?", "Moves", MessageBoxButtons.YesNo) == DialogResult.Yes;
    }

    // ------------------------------------------------------------ timings panel (the selected move)
    class TRow { public Mv Move; public string LenKey, StartKey, EndKey; public int Len, Start, End; }
    Panel timings;
    Label lblTimings;
    DataGridView tg;
    Mv timingsMove;
    void BuildTimings()
    {
        timings = new Panel { Dock = DockStyle.Bottom, Height = 235 };
        lblTimings = new Label { Dock = DockStyle.Top, Height = 20, Text = "Timings: select a move", Padding = new Padding(2, 3, 0, 0) };
        tg = new DataGridView { Dock = DockStyle.Fill, AllowUserToAddRows = false, AllowUserToDeleteRows = false, AllowUserToResizeRows = false,
                                RowHeadersVisible = false, SelectionMode = DataGridViewSelectionMode.CellSelect, EditMode = DataGridViewEditMode.EditOnKeystrokeOrF2,
                                ShowCellToolTips = true };
        tg.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Part", ReadOnly = true, Width = 110 });
        tg.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Move / goes to", ReadOnly = true, Width = 300 });
        tg.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Opens (ms)", Width = 90, ToolTipText = "When the link can be taken, from the move's start (ms; 1 frame = 33 ms). off = never" });
        tg.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Closes (ms)", Width = 90, ToolTipText = "When it can no longer be taken (ms)" });
        tg.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Length (ms)", Width = 90, ToolTipText = "How long the move lasts (ms); a recovery move's length = that recovery" });
        tg.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Game value", ReadOnly = true, Width = 200 });
        tg.CellValueChanged += (s, e) => { if (!filling && e.RowIndex >= 0) TimingChanged(e.RowIndex, e.ColumnIndex); };
        tg.DataError += (s, e) => { e.ThrowException = false; e.Cancel = true; };
        tg.KeyDown += (s, e) => {
            if (e.KeyCode != Keys.Delete || tg.IsCurrentCellInEditMode || tg.CurrentRow == null) return;
            var xk = tg.CurrentRow.Tag as string;
            if (xk != null) { RemoveXLink(xk); e.Handled = true; }
        };
        var tbar = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true };
        tbar.Controls.Add(UI.B("Add a link...", delegate { AddLinkDialog(); })); tbar.Controls.Add(UI.B("Add a move on a button...", delegate { if (timingsMove != null) ButtonDialog(timingsMove); })); tbar.Controls.Add(UI.B("What follows...", delegate { ChainsDialog(); }));
        tbar.Controls.Add(new Label { AutoSize = true, Margin = new Padding(8, 7, 0, 0), ForeColor = Color.DimGray,
            Text = "A link = a follow-up copied from one of the hero's moves. Select an added one + Delete key to remove it." });
        timings.Controls.Add(tg);
        timings.Controls.Add(lblTimings);
        timings.Controls.Add(tbar);
    }

    static string MsText(int frames) { return frames >= LinkOff ? "off" : FramesToMs(frames).ToString(Inv); }
    int CurFrames(string key, int def, out bool pend, out bool changed)
    {
        string cur = Current(key, out pend);
        changed = cur != null;
        int v;
        return cur != null && int.TryParse(cur, NumberStyles.Integer, Inv, out v) ? v : def;
    }

    void ShowTimings(Mv m)
    {
        if (m != null) { if (!IsCopyId(m.Id)) ctx = m; m = Act(m); }
        timingsMove = m;
        bool was = filling;
        filling = true;
        tg.Rows.Clear();
        if (m == null) { lblTimings.Text = "Timings: select a move"; filling = was; return; }
        lblTimings.Text = "Timings of " + (IsCopyId(m.Id) ? NameOf(m.Id) : m.Name) + " (ms from the start of each move; 1 frame = 33 ms). Edit Opens / Closes / Length; off = never.";
        bool sp; string spv = Current(Key(true, m.Id, "speed"), out sp);
        if (spv != null) lblTimings.Text += "   Speed " + spv + " %: the game scales this move's values (shown before scaling; your own edits here stay as typed).";
        var rows = new List<TRow>();
        object lo;
        if (m.D.TryGetValue("len", out lo)) rows.Add(new TRow { Move = m, LenKey = Key(true, m.Id, "length"), Len = Convert.ToInt32(lo, Inv) });
        foreach (var l in Links(m))
            if (l.Type != 0) rows.Add(new TRow { Move = m, StartKey = Key(true, m.Id, "link" + l.Index + "_start"), EndKey = Key(true, m.Id, "link" + l.Index + "_end"), Start = l.Start, End = l.End, Len = l.Index, LenKey = null });
        foreach (var r in RecsOf(m))
        {
            object rl;
            if (r.D.TryGetValue("len", out rl)) rows.Add(new TRow { Move = r, LenKey = Key(true, r.Id, "length"), Len = Convert.ToInt32(rl, Inv) });
        }
        foreach (var t in rows)
        {
            int i = tg.Rows.Add(); var row = tg.Rows[i]; row.Tag = t;
            bool p1, c1, p2, c2;
            if (t.StartKey != null)
            {
                var l = Links(m)[t.Len];
                row.Cells[0].Value = "Link " + t.Len + (l.Type == 1 ? " (at the end)" : "");
                row.Cells[1].Value = TargetName(l.Target);
                int st = CurFrames(t.StartKey, t.Start, out p1, out c1), en = CurFrames(t.EndKey, t.End, out p2, out c2);
                row.Cells[2].Value = MsText(st); row.Cells[3].Value = MsText(en);
                row.Cells[2].Style.BackColor = p1 ? PendingColor : c1 ? SavedColor : Color.Empty;
                row.Cells[3].Style.BackColor = p2 ? PendingColor : c2 ? SavedColor : Color.Empty;
                row.Cells[4].ReadOnly = true; row.Cells[4].Style.BackColor = NoneColor;
                row.Cells[5].Value = MsText(t.Start) + " - " + MsText(t.End) + " ms (frames " + t.Start + "-" + t.End + ")";
            }
            else
            {
                row.Cells[0].Value = t.Move == m ? "This move" : "Recovery";
                row.Cells[1].Value = t.Move.Name;
                int ln = CurFrames(t.LenKey, t.Len, out p1, out c1);
                row.Cells[4].Value = MsText(ln);
                row.Cells[4].Style.BackColor = p1 ? PendingColor : c1 ? SavedColor : Color.Empty;
                row.Cells[2].ReadOnly = row.Cells[3].ReadOnly = true;
                row.Cells[2].Style.BackColor = row.Cells[3].Style.BackColor = NoneColor;
                row.Cells[5].Value = MsText(t.Len) + " ms (" + t.Len + " frames)";
            }
        }
        foreach (var xk in XLinkKeys(m))
        {
            bool xp; string xv = Current(xk, out xp);
            if (xv == null) continue;                               // removed, not saved yet
            if (xk.StartsWith("add|"))
            {
                int a = tg.Rows.Add(); var ar = tg.Rows[a]; ar.Tag = xk; var ap = xv.Split(' ');
                ar.Cells[0].Value = "On a button"; ar.Cells[1].Value = AddedText(xv);
                ar.Cells[2].Value = ap.Length > 3 ? MsText(int.Parse(ap[2], Inv)) : "0"; ar.Cells[3].Value = ap.Length > 3 && int.Parse(ap[3], Inv) < LinkOff ? MsText(int.Parse(ap[3], Inv)) : "always";
                for (int c = 0; c < 6; c++) { ar.Cells[c].ReadOnly = c != 2 && c != 3; ar.Cells[c].Style.BackColor = c == 4 ? NoneColor : xp ? PendingColor : SavedColor; }
                ar.Cells[5].Value = "added (Delete key = remove)";
                continue;
            }
            int k; var xt = XLinkTemplate(xv, out k);
            var lk = xt != null ? Links(xt) : new List<Link>();
            int st, en; bool own = XLinkWindow(m, xv, out st, out en);
            int i = tg.Rows.Add(); var row = tg.Rows[i]; row.Tag = xk;
            row.Cells[0].Value = IsFeintXLink(xv) ? "Added feint" : "Added link";
            row.Cells[1].Value = k >= 0 && k < lk.Count ? TargetName(lk[k].Target) + " (copied from " + xt.Name + ", link " + k + ")" : xv;
            row.Cells[2].Value = st < 0 ? "" : MsText(st); row.Cells[3].Value = en < 0 ? "" : MsText(en);
            for (int c = 0; c < 6; c++) { row.Cells[c].ReadOnly = c != 2 && c != 3; row.Cells[c].Style.BackColor = c == 4 ? NoneColor : xp ? PendingColor : SavedColor; }
            row.Cells[5].Value = (own ? "own window; " : "") + "added (Delete key = remove" + (IsFeintXLink(xv) && FeintLink(m) == null ? ", or untick Feint" : "") + ")";
        }
        filling = was;
    }

    void TimingChanged(int ri, int ci)
    {
        var xk = tg.Rows[ri].Tag as string;
        if (xk != null) { XLinkWindowChanged(xk, ri, ci); return; }
        var t = tg.Rows[ri].Tag as TRow;
        if (t == null || ci < 2 || ci > 4) return;
        string txt = Convert.ToString(tg.Rows[ri].Cells[ci].Value, Inv).Trim().ToLowerInvariant();
        int frames;
        double ms;
        if (txt == "off" || txt == "never") frames = LinkOff;
        else if (double.TryParse(txt, NumberStyles.Float, Inv, out ms) || double.TryParse(txt, NumberStyles.Float, CultureInfo.CurrentCulture, out ms))
        {
            if (ms < 0 || ms > 300000) { MainForm.Instance.Log("Use 0 to 300000 ms, or off."); ShowTimings(timingsMove); return; }
            frames = MsToFrames(ms);
        }
        else { MainForm.Instance.Log("Not a number of ms (or off)."); ShowTimings(timingsMove); return; }
        if (ci == 4)
        {
            if (frames < 1 || frames >= LinkOff) { MainForm.Instance.Log("A length has to be at least 1 frame (33 ms)."); ShowTimings(timingsMove); return; }
            SetKey(t.LenKey, t.Len.ToString(Inv), frames.ToString(Inv));
            MainForm.Instance.Log("Moves: " + t.Move.Name + " length " + FramesToMs(frames) + " ms (" + frames + " frames). Save to keep it.");
        }
        else
        {
            SetKey(ci == 2 ? t.StartKey : t.EndKey, (ci == 2 ? t.Start : t.End).ToString(Inv), frames.ToString(Inv));
            MainForm.Instance.Log("Moves: " + t.Move.Name + " link " + t.Len + " " + (ci == 2 ? "opens" : "closes") + " at " + MsText(frames) + (frames < LinkOff ? " ms" : "") + ". Save to keep it.");
        }
        ShowTimings(timingsMove);
        foreach (DataGridViewRow r in g.Rows) ShowRow(r);
        ShowCount();
    }

    // an added link's Opens / Closes edited: the line gets its own window ("off" = remove the link)
    void XLinkWindowChanged(string xk, int ri, int ci)
    {
        if (ci != 2 && ci != 3 || timingsMove == null) return;
        string val = Current(xk);
        if (val == null) return;
        string txt = Convert.ToString(tg.Rows[ri].Cells[ci].Value, Inv).Trim().ToLowerInvariant();
        double ms;
        if (txt == "off" || txt == "never") { RemoveXLink(xk); return; }
        if (xk.StartsWith("add|") && txt == "always" && ci == 3) txt = FramesToMs(LinkOff).ToString(Inv);
        if (!(double.TryParse(txt, NumberStyles.Float, Inv, out ms) || double.TryParse(txt, NumberStyles.Float, CultureInfo.CurrentCulture, out ms)) || ms < 0 || ms > 300000)
        { MainForm.Instance.Log("Use 0 to 300000 ms, or off (removes the added link)."); ShowTimings(timingsMove); return; }
        int st, en;
        if (xk.StartsWith("add|")) { var ap = val.Split(' '); st = ap.Length > 3 ? int.Parse(ap[2], Inv) : 0; en = ap.Length > 3 ? int.Parse(ap[3], Inv) : LinkOff; }
        else XLinkWindow(timingsMove, val, out st, out en);
        if (st < 0) { st = 0; en = Len(timingsMove) > 0 ? Len(timingsMove) : 1; }
        if (ci == 2) st = MsToFrames(ms); else en = MsToFrames(ms);
        if (en < st) { MainForm.Instance.Log("Closes has to be after Opens."); ShowTimings(timingsMove); return; }
        SetKey(xk, "", xk.StartsWith("add|") ? string.Join(" ", val.Split(' ').Take(2)) + " " + st.ToString(Inv) + " " + en.ToString(Inv) : XLinkWithWindow(val, st, en), true);
        MainForm.Instance.Log("Moves: " + timingsMove.Name + " added link " + (ci == 2 ? "opens" : "closes") + " at " + FramesToMs(MsToFrames(ms)) + " ms. Save to keep it.");
        ShowTimings(timingsMove);
        foreach (DataGridViewRow r in g.Rows) ShowRow(r);
        ShowCount();
    }
    void RemoveXLink(string xk)
    {
        SetKey(xk, "", "");
        MainForm.Instance.Log("Moves: added link removed. Save to keep it.");
        if (timingsMove != null) ShowTimings(timingsMove);
        foreach (DataGridViewRow r in g.Rows) ShowRow(r);
        ShowCount();
    }

    // "Add a link...": copy one link of any of the current hero's moves onto the selected move (the game copies
    // its button check too, tied to this move). Lists every move's links with where they go and when.
    void AddLinkDialog()
    {
        var m = timingsMove; var h = CurHero;
        if (m == null || h == null) { MainForm.Instance.Log("Select a move first."); return; }
        if (!m.D.ContainsKey("len")) { MainForm.Instance.Log(m.Name + " has no length: links can't be added to it."); return; }
        if (XLinkKeys(m).Count(k => Current(k) != null) >= MAX_XPER) { MainForm.Instance.Log("A move can have up to " + MAX_XPER + " added links."); return; }
        var f = new Form { Text = "Add a link to " + m.Name, Width = 900, Height = 560, StartPosition = FormStartPosition.CenterParent, MinimizeBox = false, ShowIcon = false };
        var top = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Padding = new Padding(4) };
        var search = new TextBox { Width = 200 };
        top.Controls.AddRange(new Control[] { UI.L("Search:"), search, new Label { AutoSize = true, Margin = new Padding(10, 6, 0, 0), ForeColor = Color.DimGray,
            Text = "Pick a link of one of " + h.Name + "'s moves: " + m.Name + " gets a copy (same target and button, the window you pick below)." } });
        var lv = new ListView { Dock = DockStyle.Fill, View = View.Details, FullRowSelect = true, HideSelection = false, MultiSelect = false };
        lv.Columns.Add("Move", 260); lv.Columns.Add("Link", 50); lv.Columns.Add("Goes to", 330); lv.Columns.Add("Window (ms)", 130);
        var bottom = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, Padding = new Padding(4) };
        var cWin = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 330 };
        cWin.Items.AddRange(new object[] { "Window: the same as the copied link (cut at this move's end)", "Window: the whole move" });
        cWin.SelectedIndex = 0;
        var ok = new Button { Text = "Add", DialogResult = DialogResult.OK, AutoSize = true };
        var cancel = new Button { Text = "Cancel", DialogResult = DialogResult.Cancel, AutoSize = true };
        bottom.Controls.AddRange(new Control[] { cWin, ok, cancel });
        f.Controls.Add(lv); f.Controls.Add(top); f.Controls.Add(bottom);
        f.AcceptButton = ok; f.CancelButton = cancel;
        Action fill = delegate {
            lv.BeginUpdate(); lv.Items.Clear();
            string q = search.Text.Trim();
            foreach (var id in h.Own)
            {
                Mv s;
                if (!moves.TryGetValue(id, out s)) continue;
                foreach (var l in Links(s))
                {
                    if (l.Type == 0) continue;
                    string tn = TargetName(l.Target);
                    if (q.Length > 0 && s.Name.IndexOf(q, StringComparison.OrdinalIgnoreCase) < 0 && tn.IndexOf(q, StringComparison.OrdinalIgnoreCase) < 0) continue;
                    var it = new ListViewItem(new[] { s.Name, l.Index.ToString(Inv), tn, l.Type == 1 ? "at the end" : MsText(l.Start) + " - " + MsText(l.End) });
                    it.Tag = new KeyValuePair<Mv, Link>(s, l);
                    lv.Items.Add(it);
                }
            }
            lv.EndUpdate();
        };
        search.TextChanged += delegate { fill(); };
        lv.DoubleClick += delegate { if (lv.SelectedItems.Count > 0) { f.DialogResult = DialogResult.OK; f.Close(); } };
        fill();
        if (f.ShowDialog(this) != DialogResult.OK || lv.SelectedItems.Count == 0) return;
        var pick = (KeyValuePair<Mv, Link>)lv.SelectedItems[0].Tag;
        AddLink(m, pick.Key, pick.Value.Index, cWin.SelectedIndex == 1);
    }
    // records an added link: m gets a copy of link k of move t; whole = the whole move as its window
    void AddLink(Mv m, Mv t, int k, bool whole)
    {
        string key = XLinkKey(m.Id, t.Id, k);
        string val = t.Id + " " + k.ToString(Inv) + (whole ? " keep 0 " + (Len(m) > 0 ? Len(m) : 1).ToString(Inv) : "");
        SetKey(key, "", val, true);
        var l = Links(t)[k];
        MainForm.Instance.Log("Moves: " + m.Name + " gets a link to " + TargetName(l.Target) + " (copied from " + t.Name + "). Save to keep it.");
        ShowTimings(m);
        foreach (DataGridViewRow r in g.Rows) ShowRow(r);
        ShowCount();
    }

    // ------------------------------------------------------------ save
    static string SafeName(string n)
    {
        var bad = Path.GetInvalidFileNameChars();
        var sb = new StringBuilder();
        foreach (var c in n) sb.Append(bad.Contains(c) ? '_' : c);
        return sb.ToString().Trim();
    }

    string Comment(string key, string hero)
    {
        var p = key.Split('|');
        string name = "";
        if (IsNew(key)) name = CommentNew(key);
        else if (IsCopyId(p[1])) name = NameOf(p[0] == "ability" ? "c" + p[1].Substring(1) : p[1]);
        else if (p[0] == "move") { Mv m; if (moves.TryGetValue(p[1], out m)) name = m.Name + " (" + m.Group + ")";
            if (m != null && p[2].StartsWith("link")) {
                int k; var lk = Links(m);
                if (int.TryParse(p[2].Substring(4, p[2].IndexOf('_') - 4), out k) && k < lk.Count) name += ", link to " + TargetName(lk[k].Target);
            } }
        else if (p[0] == "anim") { Mv m; string v = Current(key); name = (moves.TryGetValue(p[1], out m) ? m.Name : p[1]) + " with the animation of " + MoveLabel(v); }
        else if (p[0] == "repl") { Mv m; string v = Current(key); name = (moves.TryGetValue(p[1], out m) ? m.Name : p[1]) + " is the whole move " + (IsCopyId(v) && CopyDef(v) != null ? MoveLabel(CopyDef(v).Src.Id) + ", a private copy" : MoveLabel(v)); }
        else if (p[0] == "xlink")
        {
            Mv m; string v = Current(key); int k; var t = XLinkTemplate(v, out k);
            var lk = t != null ? Links(t) : new List<Link>();
            string dn = moves.TryGetValue(p[1], out m) ? m.Name : p[1];
            if (IsFeintXLink(v)) name = dn + " can be feinted (the feint of " + t.Name + ")";
            else name = dn + " gets a link to " + (k >= 0 && k < lk.Count ? TargetName(lk[k].Target) : "?") + " (copied from " + (t != null ? t.Name : "?") + " link " + k + ")";
        }
        else { Ab a; if (abils.TryGetValue(p[1], out a)) name = a.Name; }
        return (hero + ": " + name).Replace("#", "").Replace(";", "");
    }

    void Save()
    {
        g.EndEdit();
        if (!loaded) return;
        if (pending.Count == 0) { MainForm.Instance.Log("Moves: nothing to save."); return; }
        LoadEdits();     // the files as they are now (edited by hand meanwhile?)
        MoveSets.Note();
        Func<bool, int> after = anim => eff.Keys.Count(k => IsAnim(k) == anim && !IsXLink(k) && !IsRepl(k) && !IsNew(k))
            + pending.Count(p => IsAnim(p.Key) == anim && !IsXLink(p.Key) && !IsRepl(p.Key) && !IsNew(p.Key) && p.Value.Val != null && !eff.ContainsKey(p.Key))
            - pending.Count(p => IsAnim(p.Key) == anim && !IsXLink(p.Key) && !IsRepl(p.Key) && !IsNew(p.Key) && p.Value.Val == null && eff.ContainsKey(p.Key));
        int repls = eff.Keys.Concat(pending.Keys).Where(k => IsRepl(k) && Current(k) != null).Distinct().Count();
        if (repls > MAX_REPLS) { MessageBox.Show("That would be " + repls + " whole-move copies; the game takes up to " + MAX_REPLS + ".", "Moves"); return; }
        int total = after(false), anims = after(true);
        int xlinks = eff.Keys.Count(k => IsXLink(k)) + pending.Count(p => IsXLink(p.Key) && p.Value.Val != null && !eff.ContainsKey(p.Key))
                   - pending.Count(p => IsXLink(p.Key) && p.Value.Val == null && eff.ContainsKey(p.Key));
        if (total > MAX_EDITS) { MessageBox.Show("That would be " + total + " changes; the game takes up to " + MAX_EDITS + ".", "Moves"); return; }
        if (anims > MAX_ANIMS) { MessageBox.Show("That would be " + anims + " animation copies; the game takes up to " + MAX_ANIMS + ".", "Moves"); return; }
        if (xlinks > MAX_XLINKS) { MessageBox.Show("That would be " + xlinks + " added links (feints included); the game takes up to " + MAX_XLINKS + ".", "Moves"); return; }
        var perMove = eff.Keys.Concat(pending.Keys).Where(k => IsXLink(k) && Current(k) != null).Distinct().GroupBy(k => k.Split('|')[1]).FirstOrDefault(gr => gr.Count() > MAX_XPER);
        if (perMove != null) { Mv pm; MessageBox.Show((moves.TryGetValue(perMove.Key, out pm) ? pm.Name : perMove.Key) + " would have " + perMove.Count() + " added links; the game takes up to " + MAX_XPER + " per move.", "Moves"); return; }
        var byHero = new Dictionary<string, EditFile>();
        foreach (var kv in pending)
        {
            // one place per change: out of every file first
            foreach (var ef in files)
                if (ef.Lines.RemoveAll(l => l.Key == kv.Key) > 0) ef.Changed = true;
            if (kv.Value.Val == null) continue;
            EditFile hf;
            if (!byHero.TryGetValue(kv.Value.Hero, out hf))
            {
                string path = Path.Combine(MovesetsDir, SafeName(kv.Value.Hero) + ".txt");
                hf = files.FirstOrDefault(x => string.Equals(x.Path, path, StringComparison.OrdinalIgnoreCase));
                if (hf == null)
                {
                    hf = new EditFile { Path = path, Tool = true };
                    hf.Lines.Add(new Line { Raw = "# " + kv.Value.Hero + Header + ". One change per line: ability|move <id> <field> <value>  (names after ;)" });
                    files.Add(hf);
                }
                byHero[kv.Value.Hero] = hf;
            }
            var p = kv.Key.Split('|');
            string raw = IsNew(kv.Key) ? RawNew(kv.Key, kv.Value.Val) : IsAnim(kv.Key) ? "anim " + p[1] + " " + kv.Value.Val : IsRepl(kv.Key) ? "replace " + p[1] + " " + kv.Value.Val : IsXLink(kv.Key) ? "link " + p[1] + " " + kv.Value.Val
                       : p[0] + " " + p[1] + " " + p[2] + " " + kv.Value.Val;
            hf.Lines.Add(new Line { Raw = raw + " ; " + Comment(kv.Key, kv.Value.Hero), Key = kv.Key, Val = kv.Value.Val });
            hf.Changed = true;
        }
        int written = 0, removed = 0;
        try
        {
            Directory.CreateDirectory(MovesetsDir);
            foreach (var ef in files.Where(x => x.Changed))
            {
                if (ef.Tool && !ef.Lines.Any(l => l.Key != null))
                {
                    if (File.Exists(ef.Path)) { File.Delete(ef.Path); removed++; }
                    continue;
                }
                File.WriteAllText(ef.Path + ".tmp", string.Join("\r\n", ef.Lines.Select(l => l.Raw)) + "\r\n", new UTF8Encoding(false));
                if (File.Exists(ef.Path)) File.Delete(ef.Path);
                File.Move(ef.Path + ".tmp", ef.Path);
                written++;
            }
        }
        catch (Exception ex) { MessageBox.Show("Could not save: " + ex.Message, "Moves"); LoadEdits(); Fill(); return; }
        int n = pending.Count;
        pending.Clear(); ForgetPending();
        MoveSets.Note();
        LoadEdits();
        Fill();
        MainForm.Instance.Log("Moves: saved " + n + " change(s) (" + written + " file(s) written" + (removed > 0 ? ", " + removed + " empty file(s) removed" : "") + "); " + eff.Count + " change(s) in total.");
        if (MainForm.Instance.Live) MainForm.Instance.Send("fh_move reload");
        else MainForm.Instance.Log("Moves: the game uses them from its next start.");
        foreach (var w in Warnings()) MainForm.Instance.Log("Moves: " + w);
    }

    // ------------------------------------------------------------ tooltips
    void Tip(object s, DataGridViewCellToolTipTextNeededEventArgs e)
    {
        if (e.RowIndex == -1 || e.RowIndex >= g.Rows.Count) return;
        if (e.ColumnIndex == 0)
        {
            var mv = g.Rows[e.RowIndex].Tag as Mv;
            if (mv == null) return;
            bool apd; string anim = Current(AnimKey(mv.Id), out apd);
            bool rpd; string repl = Current(ReplKey(mv.Id), out rpd);
            EditFile af;
            if (rpd || repl != null)
            {
                e.ToolTipText = repl == null ? "Not saved yet: its own move again" : (rpd ? "Not saved yet: " : "") + "Plays the whole move " + (IsCopyId(repl) ? NameOf(repl) : MoveLabel(repl)) + ".\r\n" +
                    (IsCopyId(repl) ? "The values in this row are the copy's own: changing them changes nobody else." : "The values in this row are not used while it does: change that move to tune it.") +
                    (!rpd && effFile.TryGetValue(ReplKey(mv.Id), out af) ? "\r\nin movesets\\" + Path.GetFileName(af.Path) : "");
                return;
            }
            if (apd) e.ToolTipText = anim == null ? "Not saved yet: back to its own animation" : "Not saved yet: plays the animation of " + MoveLabel(anim);
            else if (anim != null) e.ToolTipText = "Plays the animation of " + MoveLabel(anim) + " (if that hero is not in the match, his animations are loaded for it)" +
                                                   (effFile.TryGetValue(AnimKey(mv.Id), out af) ? "\r\nin movesets\\" + Path.GetFileName(af.Path) : "");
            return;
        }
        if (e.RowIndex < 0 || e.ColumnIndex < C0 || e.ColumnIndex >= C0 + F.Length) return;
        var m = g.Rows[e.RowIndex].Tag as Mv;
        if (m == null) return;
        var f = F[e.ColumnIndex - C0];
        string def = Default(m, f), key = KeyOf(m, f);
        m = Act(m);
        if (def == null || key == null) { e.ToolTipText = f.Move ? "This move has no " + f.Head.ToLowerInvariant() + " value." : "No attack ability on this move."; return; }
        string t = "Game value: " + Show(f, def) + (OwnUndodgeable(f, def) ? " (the game's own, can't be changed)" : "");
        bool pd;
        string cur = CurrentOf(m, f, out pd);
        EditFile ef;
        if (pd) t += "\r\nNot saved yet: " + (cur == null ? "back to the game value" : Show(f, cur));
        else if (cur != null && effFile.TryGetValue(key, out ef)) t += "\r\nChanged to " + Show(f, cur) + " in movesets\\" + Path.GetFileName(ef.Path);
        if (!f.Move) t += "\r\n(" + f.Key + " of ability " + abils[m.Ab].Name + ")";
        if (f.Via != '\0') t += "\r\n(the length of " + Resolve(m, f).Name + ")";
        if (f.Type == 'F' && FeintLink(m) != null) t += "\r\n(the link to " + TargetName(FeintLink(m).Target) + ")";
        else if (f.Type == 'F')
        {
            var ft = FeintTemplate(m);
            t = "This move has no feint of its own. Tick to add one: the feint of " + ft.Name + " (its feint button check and window, until " +
                FramesToMs(Math.Min(FeintLink(ft).End, Convert.ToInt32(m.D["len"], Inv))) + " ms into this move)." +
                (pd ? "\r\nNot saved yet: " + (cur == null ? "no added feint" : "added feint") :
                 cur != null && effFile.TryGetValue(key, out ef) ? "\r\nAdded in movesets\\" + Path.GetFileName(ef.Path) : "");
        }
        e.ToolTipText = t;
    }

    static string Show(MoveField f, string v)
    {
        if (f.Type == 'b' || f.Type == 'F') return v == "1" ? "yes" : "no";
        if (f.Type == 'a') return v == "1" ? "yes" : v == "0" ? "no" : "partly";
        if (f.Type == 'e') return EffectName(v);
        if (f.Type == 'm') { int fr; return int.TryParse(v, NumberStyles.Integer, Inv, out fr) ? FramesToMs(fr) + " ms (" + fr + " frames)" : v; }
        return v;
    }
}
