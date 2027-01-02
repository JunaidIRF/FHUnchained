// OfflineTool: settings, gear, arcade quests, modifiers and moves for the For Honor offline mod.
// Build: tools\offlinetool\build.bat (uses the C# compiler that comes with Windows).
// Plain WinForms, C# 5 (the built-in csc.exe), no extra libraries.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Web.Script.Serialization;
using System.Windows.Forms;

static class Paths
{
    public static string Root;      // <game>\FHUnchained (or the older localOfflineREA)
    public static string Game;      // <game>
    public static string Save { get { return Path.Combine(Root, "save"); } }
    public static string GearIni { get { return Path.Combine(Save, "gear.ini"); } }
    public static string OfflineIni { get { return Path.Combine(Root, "offline.ini"); } }
    public static string Arcade { get { return Path.Combine(Root, "custom_arcade"); } }
    public static string ArcadeData { get { return Path.Combine(Root, "tools", "arcade_builder_data.js"); } }
    public static string Presets { get { return Path.Combine(Root, "mod_presets"); } }

    public static void Init()
    {
        string d = Path.GetDirectoryName(Application.ExecutablePath);
        if (Path.GetFileName(d).Equals("tools", StringComparison.OrdinalIgnoreCase)) d = Path.GetDirectoryName(d);
        Root = d;
        Game = Path.GetDirectoryName(d);
    }

    public static string ReadShared(string path)
    {
        try
        {
            using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            using (var sr = new StreamReader(fs, Encoding.UTF8)) return sr.ReadToEnd();
        }
        catch { return null; }
    }
}

static class Ini
{
    [DllImport("kernel32", CharSet = CharSet.Unicode)]
    static extern int GetPrivateProfileString(string sec, string key, string def, StringBuilder ret, int size, string file);
    [DllImport("kernel32", CharSet = CharSet.Unicode)]
    static extern bool WritePrivateProfileString(string sec, string key, string val, string file);
    [DllImport("kernel32", CharSet = CharSet.Unicode)]
    static extern int GetPrivateProfileSectionNames(char[] buf, int size, string file);

    public static string Get(string file, string sec, string key)
    {
        var sb = new StringBuilder(1024);
        GetPrivateProfileString(sec, key, "", sb, sb.Capacity, file);
        return sb.ToString().Trim();
    }
    public static void Set(string file, string sec, string key, string val)
    {
        WritePrivateProfileString(sec, key, string.IsNullOrEmpty(val) ? null : val, file);
    }
    public static void DeleteSection(string file, string sec) { WritePrivateProfileString(sec, null, null, file); }
    public static string[] Sections(string file)
    {
        var buf = new char[65536];
        int n = GetPrivateProfileSectionNames(buf, buf.Length, file);
        return new string(buf, 0, n).Split(new[] { '\0' }, StringSplitOptions.RemoveEmptyEntries);
    }
}

static class GameLink
{
    public static bool Running()
    {
        try { return Process.GetProcessesByName("scimitar_memtagfinal_x64").Length > 0; } catch { return false; }
    }

    // Same as tools\fh.ps1: the mod's control channel takes <game>\fh_cmd.txt.
    public static bool Send(params string[] cmds)
    {
        string file = Path.Combine(Paths.Game, "fh_cmd.txt");
        for (int i = 0; i < 50 && File.Exists(file); i++) System.Threading.Thread.Sleep(100);
        try
        {
            File.WriteAllLines(file + ".tmp", cmds);
            if (File.Exists(file)) File.Delete(file);
            File.Move(file + ".tmp", file);
            return true;
        }
        catch { return false; }
    }

    static long logPos = -1;
    static DateTime logCreated;
    // New console output lines since the last call ("| text" = what the game console printed).
    public static List<string> NewOutput()
    {
        var res = new List<string>();
        string path = Path.Combine(Paths.Game, "fh_console.log");
        try
        {
            DateTime created = File.GetCreationTimeUtc(path);
            if (created != logCreated) { logCreated = created; logPos = -1; }   // new log (game restarted)
            using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            {
                if (logPos < 0 || logPos > fs.Length) logPos = fs.Length;
                fs.Seek(logPos, SeekOrigin.Begin);
                var sr = new StreamReader(fs, Encoding.UTF8);
                string text = sr.ReadToEnd();
                logPos = fs.Length;
                foreach (var raw in text.Split('\n'))
                {
                    string l = raw.TrimEnd('\r');
                    int b = l.IndexOf("] ");
                    if (b < 0) continue;
                    string body = l.Substring(b + 2);
                    if (body.StartsWith("| ")) res.Add(body.Substring(2));
                }
            }
        }
        catch { }
        return res;
    }
}

// ---------------------------------------------------------------- main window
class MainForm : Form
{
    public static MainForm Instance;
    RadioButton rbLive, rbNext;
    Label lblGame;
    TextBox output;
    Timer timer;
    bool wantLive = true, wasRunning, autoSwitch;
    public bool Live { get { return rbLive.Checked && rbLive.Enabled; } }

    public MainForm()
    {
        Instance = this;
        Text = "For Honor: Unchained - Offline Tool";
        Font = new Font("Segoe UI", 9f);
        Width = 1100; Height = 900;
        StartPosition = FormStartPosition.CenterScreen;

        var top = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 34, Padding = new Padding(6, 6, 6, 0) };
        lblGame = new Label { AutoSize = true, Margin = new Padding(0, 4, 20, 0) };
        rbLive = new RadioButton { Text = "Live (running game)", AutoSize = true, Checked = true };
        rbNext = new RadioButton { Text = "Next start (files only)", AutoSize = true };
        rbLive.CheckedChanged += delegate { if (!autoSwitch) wantLive = rbLive.Checked; };
        top.Controls.AddRange(new Control[] { lblGame, new Label { Text = "Apply changes to:", AutoSize = true, Margin = new Padding(0, 4, 4, 0) }, rbLive, rbNext });

        output = new TextBox { Dock = DockStyle.Bottom, Height = 130, Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, Font = new Font("Consolas", 9f) };
        var tabs = new TabControl { Dock = DockStyle.Fill };
        tabs.TabPages.Add(new GearPage());
        tabs.TabPages.Add(new LooksPage());
        tabs.TabPages.Add(new ArcadePage());
        tabs.TabPages.Add(new ModsPage());
        var movesPage = new MovesPage(); tabs.TabPages.Add(movesPage); tabs.TabPages.Add(new MoveChangesPage(movesPage));
        tabs.TabPages.Add(new MapPage());
        tabs.TabPages.Add(new SettingsPage());

        Controls.Add(tabs);
        Controls.Add(new Splitter { Dock = DockStyle.Bottom });
        Controls.Add(output);
        Controls.Add(top);

        timer = new Timer { Interval = 700 };
        timer.Tick += delegate { Tick(); };
        timer.Start();
        Tick();
        Log("Game folder: " + Paths.Game);
    }

    void Tick()
    {
        bool run = GameLink.Running();
        lblGame.Text = run ? "Game: running" : "Game: not running";
        lblGame.ForeColor = run ? Color.DarkGreen : Color.DimGray;
        rbLive.Enabled = run;
        if (run != wasRunning)
        {
            wasRunning = run;
            autoSwitch = true;
            if (!run) rbNext.Checked = true;
            else if (wantLive) rbLive.Checked = true;
            autoSwitch = false;
            Log(run ? "Game started" + (wantLive ? ": changes go Live again." : ".") : "Game closed: changes go to the files (next start).");
        }
        foreach (var l in GameLink.NewOutput()) Log("game> " + l);
    }

    public void Log(string s)
    {
        output.AppendText(s + Environment.NewLine);
    }

    // Live: sends console commands; returns false (and says so) when the game isn't running.
    public bool Send(params string[] cmds)
    {
        if (!GameLink.Running()) { Log("The game is not running."); return false; }
        foreach (var c in cmds) Log("> " + c);
        if (!GameLink.Send(cmds)) { Log("Could not write the command file."); return false; }
        return true;
    }

    static void Crash(Exception ex)
    {
        string path = Path.Combine(Paths.Root ?? ".", "OfflineTool_error.txt");
        try { File.AppendAllText(path, DateTime.Now + "\r\n" + ex + "\r\n\r\n"); } catch { }
        MessageBox.Show("Something went wrong (details saved to " + path + "):\r\n\r\n" + (ex == null ? "?" : ex.Message), "OfflineTool");
    }

    [STAThread]
    static int Main(string[] args)
    {
        // OfflineTool.exe --gen-gear [--adopt|--unequip <hero>] [--report <file>]:
        // rebuild the gear files without a window (launch_offline.bat, version.dll).
        if (args.Length > 0 && args[0] == "--gen-gear")
        {
            Paths.Init();
            return GearGen.Run(Paths.Root, args);
        }
        Application.EnableVisualStyles();
        Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
        Application.ThreadException += (s, e) => Crash(e.Exception);
        AppDomain.CurrentDomain.UnhandledException += (s, e) => Crash(e.ExceptionObject as Exception);
        Paths.Init();
        if (!Directory.Exists(Paths.Save)) Directory.CreateDirectory(Paths.Save);
        Application.Run(new MainForm());
        return 0;
    }
}

static class UI
{
    public static Label L(string text) { return new Label { Text = text, AutoSize = true, Margin = new Padding(3, 7, 3, 0) }; }
    public static ComboBox Combo(bool editable, params string[] items)
    {
        var c = new ComboBox { DropDownStyle = editable ? ComboBoxStyle.DropDown : ComboBoxStyle.DropDownList, Width = 110 };
        c.Items.AddRange(items);
        return c;
    }
    public static Button B(string text, EventHandler click) { var b = new Button { Text = text, AutoSize = true }; b.Click += click; return b; }
    public static void SetCombo(ComboBox c, string v)
    {
        if (c.DropDownStyle == ComboBoxStyle.DropDown) { c.Text = v; return; }
        int i = c.Items.IndexOf(v);
        if (i < 0) { for (int k = 0; k < c.Items.Count; k++) if (string.Equals(c.Items[k].ToString(), v, StringComparison.OrdinalIgnoreCase)) i = k; }
        c.SelectedIndex = i < 0 ? 0 : i;
    }
}

// ---------------------------------------------------------------- Gear
class GearHero
{
    public int Idx; public string Internal, Name; public bool On;
    public string Title { get { return Name.Length > 0 ? Name : Internal; } }
}

class GearPage : TabPage
{
    const int W = 720;               // width of the boxes on the right
    const string DEF = "default";    // combo text for "not set" (the [all] value is used)
    ListBox lst;
    List<GearHero> heroes = new List<GearHero>();
    Label lblHero, lblStatus, lblSummary;
    CheckBox chkOn, chkAuto;
    ComboBox cRarity, cLevel, cOvercraft, cPieces;
    List<string> rowKeys = new List<string>();       // the piece of each row of the grid: helm, helm.2 ...
    GroupBox gridBox, reportBox;
    TextBox tGearLevel, tGearScore, tRep, tHeroLevel, tCurrency;
    CheckBox[] perkOn = new CheckBox[7];
    TextBox[] perkVal = new TextBox[7];
    DataGridView grid, reportGrid;
    CheckBox chkDevGear;
    Font bold, small;
    static readonly string[] Pieces = { "helm", "chest", "arms", "weapon1", "weapon2", "weapon3" };
    static readonly string[] PieceNames = { "Helm", "Chest", "Arms", "Weapon part 1", "Weapon part 2", "Weapon part 3" };
    static readonly string[] Rarities = { "Legendary", "Epic", "Heroic", "Advanced", "Basic" };
    GearHero cur;
    string curSection;
    string lastCurrentFile = "";

    static GroupBox Box(string title, params Control[] rows)
    {
        var f = new FlowLayoutPanel { AutoSize = true, FlowDirection = FlowDirection.TopDown, WrapContents = false, Location = new Point(10, 22), Margin = new Padding(0) };
        f.Controls.AddRange(rows);
        var g = new GroupBox { Text = title, Width = W, Margin = new Padding(3, 4, 3, 10) };
        g.Controls.Add(f);
        g.Height = f.GetPreferredSize(Size.Empty).Height + 38;
        return g;
    }
    static Label Hint(string text)
    {
        return new Label { Text = text, AutoSize = true, ForeColor = Color.DimGray, MaximumSize = new Size(W - 30, 0), Margin = new Padding(3, 4, 3, 2) };
    }
    static TableLayoutPanel Grid2(params object[] cells)   // label, control, label, control, ... ; null = next row
    {
        var t = new TableLayoutPanel { AutoSize = true, ColumnCount = 6, Margin = new Padding(0) };
        int r = 0, c = 0;
        foreach (var o in cells)
        {
            if (o == null) { r++; c = 0; continue; }
            var ctl = o as Control ?? UI.L((string)o);
            if (o is string) ctl.Margin = new Padding(c == 0 ? 3 : 24, 7, 6, 0);
            t.Controls.Add(ctl, c++, r);
        }
        return t;
    }
    const int MAX_PIECES = 30;
    static int Count(string v)
    {
        int n;
        return v.Trim().Equals("max", StringComparison.OrdinalIgnoreCase) ? MAX_PIECES : int.TryParse(v.Trim(), out n) ? Math.Max(1, Math.Min(MAX_PIECES, n)) : 1;
    }
    static string PieceName(string key)       // helm.2 -> Helm 2
    {
        var p = key.Split('.');
        int i = Array.IndexOf(Pieces, p[0]);
        return (i < 0 ? p[0] : PieceNames[i]) + (p.Length < 2 ? "" : i > 2 ? ", no. " + p[1] : " " + p[1]);
    }
    // One row for every piece the hero has (get: the hero's or [all]'s value of a key).
    void MakeRows(Func<string, string> get)
    {
        var keys = new List<string>();
        foreach (var p in Pieces)
        {
            string many = get == null ? "" : get(p + ".pieces");
            if (many.Length == 0 && get != null) many = get("pieces");
            keys.Add(p);
            for (int i = 2; i <= Count(many); i++) keys.Add(p + "." + i);
        }
        if (!keys.SequenceEqual(rowKeys))
        {
            rowKeys = keys;
            grid.Rows.Clear();
            foreach (var k in keys)
            {
                int r = grid.Rows.Add(PieceName(k), DEF, "", "", "", "", "", "");
                if (k.Contains(".")) { grid.Rows[r].Cells[7].ReadOnly = true; grid.Rows[r].Cells[7].Style.BackColor = SystemColors.Control; }
            }
        }
        Fit(grid, gridBox);
    }
    static void Fit(DataGridView g, GroupBox box)
    {
        int h = g.ColumnHeadersHeight + Math.Max(g.Rows.Count, Pieces.Length) * g.RowTemplate.Height + 3;
        if (box != null) box.Height += h - g.Height;
        g.Height = h;
    }
    static string Val(ComboBox c) { return c.SelectedIndex <= 0 ? "" : c.Text; }

    public GearPage()
    {
        Text = "Gear";
        Padding = new Padding(6);
        bold = new Font("Segoe UI", 9f, FontStyle.Bold);
        small = new Font("Segoe UI", 8f);

        // ---- hero list: switched-on heroes in bold with a green ON tag
        lst = new ListBox { Dock = DockStyle.Left, Width = 260, IntegralHeight = false, DrawMode = DrawMode.OwnerDrawFixed, ItemHeight = 22 };
        lst.DrawItem += DrawHero;
        lst.SelectedIndexChanged += delegate { LoadHero(); };

        var right = new Panel { Dock = DockStyle.Fill, AutoScroll = true, Padding = new Padding(12, 0, 0, 0) };
        var flow = new FlowLayoutPanel { Location = new Point(12, 0), AutoSize = true, FlowDirection = FlowDirection.TopDown, WrapContents = false };
        right.Controls.Add(flow);

        lblHero = new Label { AutoSize = true, Font = new Font("Segoe UI", 13f, FontStyle.Bold), Margin = new Padding(3, 2, 3, 0) };
        lblStatus = new Label { AutoSize = true, Margin = new Padding(3, 2, 3, 8) };
        flow.Controls.Add(lblHero);
        flow.Controls.Add(lblStatus);

        var bar = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0, 0, 0, 6) };
        bar.Controls.AddRange(new Control[] {
            UI.B("Apply", delegate { Apply(); }), UI.B("Max everything", delegate { Max(); }),
            UI.B("Reset hero", delegate { ResetHero(); }), UI.B("Reload", delegate { ReloadAll(); }) });
        flow.Controls.Add(bar);

        // ---- hero
        chkOn = new CheckBox { Text = "Switched on: this hero gets generated gear", AutoSize = true, Margin = new Padding(3, 2, 3, 6) };
        tRep = new TextBox { Width = 60 }; tHeroLevel = new TextBox { Width = 60 };
        flow.Controls.Add(Box("Hero", chkOn, Grid2("Reputation (0-99)", tRep, "Hero level (1-20)", tHeroLevel)));

        // ---- gear level (all pieces)
        cRarity = UI.Combo(false, new[] { DEF }.Concat(Rarities).ToArray()); cRarity.Width = 100;
        cLevel = UI.Combo(false, DEF, "max", "0", "1", "2", "3", "4", "5"); cLevel.Width = 80;
        cOvercraft = UI.Combo(false, DEF, "max", "0", "1", "2", "3", "4"); cOvercraft.Width = 80;
        cPieces = UI.Combo(false, new[] { DEF }.Concat(Enumerable.Range(1, MAX_PIECES).Select(i => i.ToString())).ToArray()); cPieces.Width = 80;
        tGearLevel = new TextBox { Width = 60 }; tGearScore = new TextBox { Width = 60 };
        flow.Controls.Add(Box("Gear (every piece)",
            Grid2("Rarity", cRarity, "Level (0-5)", cLevel, "Overcraft (0-4)", cOvercraft, null,
                  "Gear level (25-30)", tGearLevel, "Gear score (150-180)", tGearScore, "Pieces of each part", cPieces),
            Hint("Set one of Level, Gear level or Gear score. Left on default / empty = max Legendary. With more than one piece of each part you choose on the gear screen; after Apply every piece has its own row below.")));

        // ---- perks
        chkAuto = new CheckBox { Text = "Auto (as many perks active as possible)", AutoSize = true, Margin = new Padding(3, 2, 3, 6) };
        chkAuto.CheckedChanged += delegate { for (int i = 0; i < 7; i++) { perkOn[i].Enabled = !chkAuto.Checked; perkVal[i].Enabled = !chkAuto.Checked; } };
        var pr = new TableLayoutPanel { AutoSize = true, ColumnCount = 7, RowCount = 2, Margin = new Padding(0) };
        for (int i = 0; i < 7; i++)
        {
            perkOn[i] = new CheckBox { Text = "Row " + (i + 1), AutoSize = true, Margin = new Padding(3, 0, 18, 2) };
            perkVal[i] = new TextBox { Width = 60, Margin = new Padding(3, 0, 18, 0) };
            pr.Controls.Add(perkOn[i], i, 0); pr.Controls.Add(perkVal[i], i, 1);
        }
        flow.Controls.Add(Box("Perks", chkAuto, pr,
            Hint("Rows are the perk rows on the gear screen, top to bottom. Tick the ones you want; the value (e.g. 700) is optional, empty = as high as possible. Up to 3 can be active.")));

        // ---- single pieces
        grid = new DataGridView { Width = W - 24, AllowUserToAddRows = false, AllowUserToDeleteRows = false, RowHeadersVisible = false, AllowUserToResizeRows = false,
                                  AllowUserToResizeColumns = false, AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.Fill, ScrollBars = ScrollBars.None,
                                  BackgroundColor = SystemColors.Window, ColumnHeadersHeightSizeMode = DataGridViewColumnHeadersHeightSizeMode.DisableResizing,
                                  Margin = new Padding(3, 2, 3, 2) };
        grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Piece", ReadOnly = true, FillWeight = 105 });
        var rc = new DataGridViewComboBoxColumn { HeaderText = "Rarity", FlatStyle = FlatStyle.Flat, FillWeight = 95 };
        rc.Items.Add(DEF); rc.Items.AddRange(Rarities);
        grid.Columns.Add(rc);
        foreach (var h in new[] { "Level (0-5)", "Gear level", "Overcraft", "Look", "Perks", "How many" })
            grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = h, FillWeight = h == "Look" ? 110 : 70 });
        grid.Columns[0].DefaultCellStyle.BackColor = SystemColors.Control;
        MakeRows(null);
        grid.DataError += (s, ev) => { ev.ThrowException = false; };
        flow.Controls.Add(gridBox = Box("Single pieces (optional)", grid,
            Hint("Only fill in what should differ from the settings above. Look = look number (1 = first) or a look id. Perks = two rows, e.g. 1,4. How many = pieces of this part (1-30).")));

        // ---- current gear
        lblSummary = new Label { AutoSize = true, MaximumSize = new Size(W - 30, 0), Margin = new Padding(3, 2, 3, 6) };
        reportGrid = new DataGridView { Width = W - 24, ReadOnly = true, AllowUserToAddRows = false, AllowUserToDeleteRows = false, RowHeadersVisible = false,
                                        AllowUserToResizeRows = false, AllowUserToResizeColumns = false, AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.Fill,
                                        ScrollBars = ScrollBars.None, BackgroundColor = SystemColors.Window, Margin = new Padding(3, 2, 3, 2),
                                        ColumnHeadersHeightSizeMode = DataGridViewColumnHeadersHeightSizeMode.DisableResizing, SelectionMode = DataGridViewSelectionMode.FullRowSelect };
        foreach (var h in new[] { "Piece", "Rarity", "Gear level", "Overcraft", "Look", "Perk points" })
            reportGrid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = h, FillWeight = h == "Perk points" ? 140 : h == "Piece" ? 105 : 70 });
        reportGrid.Height = reportGrid.ColumnHeadersHeight + Pieces.Length * reportGrid.RowTemplate.Height + 3;
        reportGrid.SelectionChanged += delegate { reportGrid.ClearSelection(); };
        flow.Controls.Add(reportBox = Box("Current gear (what the last apply made)", lblSummary, reportGrid));

        // ---- all heroes
        tCurrency = new TextBox { Width = 90 };
        chkDevGear = new CheckBox { Text = "Dev gear: every look as an extra level 1 piece", AutoSize = true, Margin = new Padding(24, 6, 3, 0) };
        var gf = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0) };
        var bResetAll = UI.B("Reset all gear...", delegate { ResetAll(); });
        bResetAll.ForeColor = Color.DarkRed; bResetAll.Margin = new Padding(24, 3, 3, 3);
        gf.Controls.AddRange(new Control[] { UI.L("Steel / salvage"), tCurrency, chkDevGear, UI.B("Save", delegate { SaveGlobal(); }), bResetAll });
        flow.Controls.Add(Box("All heroes (applies at the next start)", gf));

        Controls.Add(right);
        Controls.Add(new Splitter { Dock = DockStyle.Left, Width = 4, Enabled = false });
        Controls.Add(lst);
        var t = new Timer { Interval = 1500 };
        t.Tick += delegate { WatchCurrent(); };
        t.Start();
        ReloadAll();
    }

    void DrawHero(object sender, DrawItemEventArgs e)
    {
        if (e.Index < 0) return;
        e.DrawBackground();
        bool selected = (e.State & DrawItemState.Selected) != 0;
        Color fg = selected ? SystemColors.HighlightText : SystemColors.WindowText;
        Color grey = selected ? SystemColors.HighlightText : Color.Gray;
        var r = e.Bounds;
        int x = r.X + 4;
        if (e.Index == 0)
        {
            var c = heroes.FirstOrDefault(h => h.Internal == CurrentInternal());
            TextRenderer.DrawText(e.Graphics, "Current hero in game", bold, new Point(x, r.Y + 3), fg);
            if (c != null) TextRenderer.DrawText(e.Graphics, c.Title, Font, new Point(x + 150, r.Y + 3), grey);
        }
        else if (e.Index - 1 < heroes.Count)
        {
            var h = heroes[e.Index - 1];
            var f = h.On ? bold : Font;
            TextRenderer.DrawText(e.Graphics, h.Title, f, new Point(x, r.Y + 3), fg);
            if (h.Name.Length > 0)
            {
                int w = TextRenderer.MeasureText(h.Title, f).Width;
                TextRenderer.DrawText(e.Graphics, h.Internal, small, new Point(x + w + 2, r.Y + 5), grey);
            }
            if (h.On)
            {
                var tag = new Rectangle(r.Right - 34, r.Y + 3, 28, r.Height - 6);
                using (var b = new SolidBrush(Color.FromArgb(46, 140, 70))) e.Graphics.FillRectangle(b, tag);
                TextRenderer.DrawText(e.Graphics, "ON", small, tag, Color.White, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
            }
        }
        else TextRenderer.DrawText(e.Graphics, lst.Items[e.Index].ToString(), Font, new Point(x, r.Y + 3), grey);
        if (e.Index == 0)
            using (var p = new Pen(SystemColors.ControlDark)) e.Graphics.DrawLine(p, r.Left, r.Bottom - 1, r.Right, r.Bottom - 1);
    }

    void ReloadAll()
    {
        heroes.Clear();
        string txt = Paths.ReadShared(Path.Combine(Paths.Root, "gear_heroes.txt")) ?? "";
        foreach (var line in txt.Split('\n'))
        {
            var p = line.Trim().Split('|');
            int idx;
            if (p.Length < 5 || !int.TryParse(p[0], out idx)) continue;
            heroes.Add(new GearHero { Idx = idx, Internal = p[1], Name = p[2], On = p[4] == "1" });
        }
        heroes = heroes.OrderBy(h => h.Name.Length > 0 ? 0 : 1).ThenBy(h => h.Title).ToList();
        int sel = lst.SelectedIndex;
        lst.Items.Clear();
        lst.Items.Add("current");
        foreach (var h in heroes) lst.Items.Add(h.Title);
        if (heroes.Count == 0) lst.Items.Add("(start the game once to fill this list)");
        lst.SelectedIndex = sel >= 0 && sel < lst.Items.Count ? sel : 0;
        tCurrency.Text = Ini.Get(Paths.GearIni, "all", "currency");
        chkDevGear.Checked = Ini.Get(Paths.GearIni, "all", "dev_gear") != "0";
        LoadHero();
    }

    string CurrentInternal()
    {
        return (Paths.ReadShared(Path.Combine(Paths.Root, "gear_current.txt")) ?? "").Trim();
    }

    void WatchCurrent()
    {
        string c = CurrentInternal();
        if (c != lastCurrentFile) { lastCurrentFile = c; lst.Invalidate(); if (lst.SelectedIndex == 0) LoadHero(); }
    }

    GearHero Selected()
    {
        if (lst.SelectedIndex <= 0)
        {
            string c = CurrentInternal();
            return heroes.FirstOrDefault(h => h.Internal == c);
        }
        int i = lst.SelectedIndex - 1;
        return i < heroes.Count ? heroes[i] : null;
    }

    // The hero's gear.ini section: an existing one (name or internal), else the name.
    string SectionOf(GearHero h)
    {
        var secs = Ini.Sections(Paths.GearIni);
        foreach (var s in secs)
            if (s.Equals(h.Name, StringComparison.OrdinalIgnoreCase) || s.Equals(h.Internal, StringComparison.OrdinalIgnoreCase)) return s;
        return h.Name.Length > 0 ? h.Name : h.Internal;
    }

    void LoadHero()
    {
        cur = Selected();
        if (cur == null)
        {
            lblHero.Text = lst.SelectedIndex == 0 ? "Current hero: none yet" : "";
            lblStatus.Text = lst.SelectedIndex == 0 ? "Open a hero's gear screen in the game and it shows up here." : "";
            lblStatus.ForeColor = Color.DimGray;
            lblSummary.Text = ""; reportGrid.Rows.Clear();
            return;
        }
        curSection = SectionOf(cur);
        string f = Paths.GearIni;
        Func<string, string> g = k => Ini.Get(f, curSection, k);
        lblHero.Text = (lst.SelectedIndex == 0 ? "Current hero: " : "") + cur.Title;
        lblStatus.Text = cur.On ? "Switched on: has generated gear" : "Fresh: game default gear, reputation 0";
        lblStatus.ForeColor = cur.On ? Color.FromArgb(30, 120, 50) : Color.DimGray;
        bool hasSection = Ini.Sections(f).Any(s => s.Equals(curSection, StringComparison.OrdinalIgnoreCase));
        chkOn.Checked = hasSection && g("enabled") != "0";
        UI.SetCombo(cRarity, g("rarity")); UI.SetCombo(cLevel, g("level")); UI.SetCombo(cOvercraft, g("overcraft")); UI.SetCombo(cPieces, g("pieces"));
        tGearLevel.Text = g("gearlevel"); tGearScore.Text = g("gearscore");
        tRep.Text = g("reputation"); tHeroLevel.Text = g("hero_level");
        string perks = g("perks");
        chkAuto.Checked = perks == "" || perks.Equals("auto", StringComparison.OrdinalIgnoreCase);
        for (int i = 0; i < 7; i++) { perkOn[i].Checked = false; perkVal[i].Text = ""; }
        if (!chkAuto.Checked)
            foreach (var part in perks.Split(','))
            {
                var kv = part.Trim().Replace('=', ':').Split(':');
                int n;
                if (int.TryParse(kv[0], out n) && n >= 1 && n <= 7)
                {
                    perkOn[n - 1].Checked = true;
                    perkVal[n - 1].Text = kv.Length > 1 && kv[1] != "max" ? kv[1] : "";
                }
            }
        MakeRows(k => { string v = g(k); return v.Length > 0 ? v : Ini.Get(f, "all", k); });
        for (int r = 0; r < rowKeys.Count; r++)
        {
            string p = rowKeys[r];
            var row = grid.Rows[r];
            string rar = g(p + ".rarity");
            row.Cells[1].Value = Rarities.FirstOrDefault(x => x.Equals(rar, StringComparison.OrdinalIgnoreCase)) ?? DEF;
            row.Cells[2].Value = g(p + ".level"); row.Cells[3].Value = g(p + ".gearlevel");
            row.Cells[4].Value = g(p + ".overcraft"); row.Cells[5].Value = g(p + ".look"); row.Cells[6].Value = g(p + ".perks");
            row.Cells[7].Value = p.Contains(".") ? "" : g(p + ".pieces");
        }
        ShowReport();
    }

    // gear_report.txt (from --gen-gear), the hero's block:
    //   KnightChampion   Warden   rep 10 lvl 20, perks active: 1 (650), 4 (600)
    //       helm     Legendary  level 5 + 4 overcraft, look 28/40, perks 5:145 7:145
    void ShowReport()
    {
        reportGrid.Rows.Clear();
        if (cur == null) return;
        string txt = Paths.ReadShared(Path.Combine(Paths.Root, "gear_report.txt")) ?? "";
        bool inHero = false;
        string head = null;
        var pieceRx = new System.Text.RegularExpressions.Regex(@"^([\w.]+)\s+(\w+)\s+level (\d+) \+ (\d+) overcraft, look (\S+), perks ?(.*)$");
        foreach (var raw in txt.Split('\n'))
        {
            string l = raw.TrimEnd('\r');
            if (l.StartsWith("  ") && !l.StartsWith("   ")) { inHero = l.Trim().StartsWith(cur.Internal + " "); if (inHero) head = l.Trim(); continue; }
            if (!l.StartsWith(" ")) { inHero = false; continue; }
            if (!inHero) continue;
            var m = pieceRx.Match(l.Trim());
            if (!m.Success) continue;
            int lv = int.Parse(m.Groups[3].Value);
            string rar = m.Groups[2].Value;
            string perkPts = string.Join(",  ", m.Groups[6].Value.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries)
                                                   .Select(x => x.Contains(":") ? "row " + x.Split(':')[0] + ": " + x.Split(':')[1] : x));
            reportGrid.Rows.Add(PieceName(m.Groups[1].Value), rar,
                                rar == "Legendary" ? (25 + lv).ToString() : lv.ToString(), m.Groups[4].Value, m.Groups[5].Value.Replace("/", " of "), perkPts);
        }
        reportGrid.ClearSelection();
        Fit(reportGrid, reportBox);
        if (head == null) { lblSummary.Text = "No generated gear yet. Tick 'Switched on' (or press Max everything), then Apply."; return; }
        var hm = System.Text.RegularExpressions.Regex.Match(head, @"rep (\d+) lvl (\d+), perks active: ?(.*)$");
        lblSummary.Text = hm.Success
            ? "Reputation " + hm.Groups[1].Value + ",  hero level " + hm.Groups[2].Value + ".   Active perks (600+ points): " +
              (hm.Groups[3].Value.Trim().Length > 0 ? "row " + hm.Groups[3].Value.Replace(", ", ",  row ") : "none")
            : head;
    }

    string PerkString()
    {
        if (chkAuto.Checked) return "auto";
        var parts = new List<string>();
        for (int i = 0; i < 7; i++)
            if (perkOn[i].Checked) parts.Add(perkVal[i].Text.Trim().Length > 0 ? (i + 1) + ":" + perkVal[i].Text.Trim() : (i + 1).ToString());
        return parts.Count > 0 ? string.Join(",", parts) : "auto";
    }

    void WriteHero()
    {
        string f = Paths.GearIni, s = curSection;
        Ini.Set(f, s, "enabled", chkOn.Checked ? "1" : "0");
        Ini.Set(f, s, "rarity", Val(cRarity)); Ini.Set(f, s, "level", Val(cLevel)); Ini.Set(f, s, "overcraft", Val(cOvercraft)); Ini.Set(f, s, "pieces", Val(cPieces));
        Ini.Set(f, s, "gearlevel", tGearLevel.Text.Trim()); Ini.Set(f, s, "gearscore", tGearScore.Text.Trim());
        Ini.Set(f, s, "reputation", tRep.Text.Trim()); Ini.Set(f, s, "hero_level", tHeroLevel.Text.Trim());
        Ini.Set(f, s, "perks", PerkString());
        grid.EndEdit();
        string[] keys = { null, "rarity", "level", "gearlevel", "overcraft", "look", "perks", "pieces" };
        for (int r = 0; r < rowKeys.Count; r++)
            for (int c = 1; c < keys.Length; c++)
            {
                if (c == 7 && rowKeys[r].Contains(".")) continue;
                object v = grid.Rows[r].Cells[c].Value;
                string sv = v == null ? "" : v.ToString().Trim();
                if (sv == DEF) sv = "";
                Ini.Set(f, s, rowKeys[r] + "." + keys[c], sv);
            }
    }

    bool Ready()
    {
        if (cur == null) { MainForm.Instance.Log("Pick a hero first (or open a hero's gear screen in the game for 'Current hero')."); return false; }
        return true;
    }

    void Apply()
    {
        if (!Ready()) return;
        bool wasOn = cur.On;
        WriteHero();
        if (MainForm.Instance.Live)
        {
            if (!chkOn.Checked && wasOn) MainForm.Instance.Send("fh_gear " + cur.Internal + " off");
            else if (chkOn.Checked) MainForm.Instance.Send("fh_gear " + cur.Internal + " apply");
            RefreshSoon();
        }
        else MainForm.Instance.Log("Saved " + (cur.Name.Length > 0 ? cur.Name : cur.Internal) + " to save\\gear.ini; applies at the next start.");
    }

    void Max()
    {
        if (!Ready()) return;
        string perks = PerkString();
        if (MainForm.Instance.Live)
        {
            MainForm.Instance.Send("fh_gear " + cur.Internal + " max" + (perks != "auto" ? " " + perks : ""));
            RefreshSoon();
            return;
        }
        string f = Paths.GearIni, s = curSection;
        Ini.Set(f, s, "enabled", "1"); Ini.Set(f, s, "rarity", "Legendary"); Ini.Set(f, s, "level", "max");
        Ini.Set(f, s, "overcraft", "max"); Ini.Set(f, s, "reputation", "max"); Ini.Set(f, s, "hero_level", "max");
        MainForm.Instance.Log("Saved max for " + cur.Title + "; applies at the next start.");
        LoadHero();
    }

    void ResetHero()
    {
        if (!Ready()) return;
        if (MessageBox.Show("Reset " + (cur.Name.Length > 0 ? cur.Name : cur.Internal) + " to fresh (no generated gear, reputation 0)?",
                            "Reset hero", MessageBoxButtons.OKCancel) != DialogResult.OK) return;
        if (MainForm.Instance.Live) { MainForm.Instance.Send("fh_gear " + cur.Internal + " reset"); RefreshSoon(); return; }
        Ini.DeleteSection(Paths.GearIni, curSection);
        if (cur.Name.Length > 0) Ini.DeleteSection(Paths.GearIni, cur.Internal);
        MainForm.Instance.Log("Reset " + cur.Title + " in save\\gear.ini; applies at the next start.");
        LoadHero();
    }

    // Every hero back to fresh: all hero sections of save\gear.ini removed ([all] currency and dev gear kept).
    // With the game running the game resets too (fh_gear all reset); otherwise it applies at the next start.
    void ResetAll()
    {
        if (MessageBox.Show("Reset the gear of ALL heroes?\r\n\r\nEvery hero goes back to fresh: no generated gear, perks, levels, looks, reputation or hero level " +
                            "set by OfflineTool / fh_gear.\r\nSteel / salvage and the dev gear option are kept.",
                            "Reset all gear", MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
        string f = Paths.GearIni;
        int n = 0;
        if (File.Exists(f))
        {
            foreach (var sec in Ini.Sections(f))
                if (!sec.Equals("all", StringComparison.OrdinalIgnoreCase)) { Ini.DeleteSection(f, sec); n++; }
            Ini.Set(f, "all", "enabled", null);
        }
        bool live = GameLink.Running() && MainForm.Instance.Send("fh_gear all reset");
        MainForm.Instance.Log("Reset all gear: " + n + " hero section(s) removed from save\\gear.ini" +
                              (live ? "; the running game resets now." : "; applies at the next start."));
        if (live) RefreshSoon(); else ReloadAll();
    }

    void SaveGlobal()
    {
        Ini.Set(Paths.GearIni, "all", "currency", tCurrency.Text.Trim());
        Ini.Set(Paths.GearIni, "all", "dev_gear", chkDevGear.Checked ? "1" : "0");
        MainForm.Instance.Log("Saved currency and dev gear; they apply at the next start.");
    }

    void RefreshSoon()
    {
        var t = new Timer { Interval = 4000 };
        t.Tick += delegate { t.Stop(); t.Dispose(); ReloadAll(); };
        t.Start();
    }
}

// ---------------------------------------------------------------- Arcade
class Enemy { public string hero = ""; public int rank = 2; public List<string> mods = new List<string>(); }
class Chapter
{
    public string style = "2v1", diff = "Medium", map = "";
    public string name = "", text = "";   // own chapter title / loading-screen text (chapters 1-4)
    public long enc; public bool exact; public int layout;
    public List<string> player = new List<string>();
    public List<Enemy> enemies = new List<Enemy>();
}

class ArcadeData
{
    public List<Dictionary<string, object>> encounters, maps, bots, modifiers, bases;
    static List<Dictionary<string, object>> L(object o) { return ((System.Collections.IList)o).Cast<Dictionary<string, object>>().ToList(); }
    public static ArcadeData Load()
    {
        string s = Paths.ReadShared(Paths.ArcadeData);
        if (s == null) return null;
        s = s.Substring(s.IndexOf('{'));
        s = s.Substring(0, s.LastIndexOf('}') + 1);
        var j = (Dictionary<string, object>)new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.DeserializeObject(s);
        return new ArcadeData { encounters = L(j["encounters"]), maps = L(j["maps"]), bots = L(j["bots"]), modifiers = L(j["modifiers"]), bases = L(j["bases"]) };
    }
}

class ArcadePage : TabPage
{
    static readonly Random rnd = new Random();
    static readonly string[] StyleOrder = { "2v1", "3v1", "Minions", "RespawningMinions", "FriendlyMinions", "RespawningSupport", "AllRespawn",
        "Ambush", "FiringSquad", "AOEStorm", "Traps", "Fire", "OnFire", "EnvKill", "Unkillable", "Boost", "Experimental" };
    static readonly Dictionary<string, int> RANK = new Dictionary<string, int> { { "Easy", 1 }, { "Medium", 2 }, { "Hard", 3 } };
    const int MAX_MODS = 40, GAME_MODS = 4;     // the game's record has 4 for one fighter, the others go into "more" (src/features/arcmods.c)

    ArcadeData D;
    List<string> styles, weeklies, heroes, mapNames, buffs, debuffs;
    Dictionary<long, Dictionary<string, object>> encById = new Dictionary<long, Dictionary<string, object>>();
    List<Chapter> chapters = new List<Chapter>();
    bool loading;

    TextBox tName, tTitle, tStory, tStory2;
    ComboBox cBotLevel, cBase, cGenDiff;
    NumericUpDown nGenCount;
    ListBox lstCh;
    ComboBox cStyle, cDiff, cMap, cLayout, cMission;
    Label lblChapter, lblStyleInfo, lblPlayerMods, lblMission, lblCard;
    CheckBox chkExact;
    TextBox tChName, tChText;
    Label lblChTextNote;
    const int TEXT_CHAPTERS = 4;   // the text quest (Weekly 33 Infiltration) has 4 chapters with their own text
    FlowLayoutPanel pMission;
    DataGridView gEnemies;
    Form cardDlg;
    bool listing;

    static readonly Dictionary<string, string> STYLE_NAME = new Dictionary<string, string> {
        { "2v1", "2 vs 1" }, { "3v1", "3 vs 1" }, { "AOEStorm", "Storm zones" }, { "EnvKill", "Environment kills" }, { "OnFire", "Burning arena" } };
    static readonly Dictionary<string, string> STYLE_INFO = new Dictionary<string, string> {
        { "2v1", "Fight two enemy heroes at once." }, { "3v1", "Up to three enemy heroes at once." },
        { "Minions", "Enemy heroes fight alongside soldiers." }, { "RespawningMinions", "Enemy soldiers keep coming back." },
        { "FriendlyMinions", "You get soldiers on your side." }, { "RespawningSupport", "Enemy helpers respawn while you fight." },
        { "AllRespawn", "Everyone respawns; keep killing to win." }, { "Ambush", "More enemies show up during the fight." },
        { "FiringSquad", "Archers shoot at you while you duel." }, { "AOEStorm", "Damaging zones keep appearing on the ground." },
        { "Traps", "Spike and fire traps (only on map layouts that have them)." }, { "Fire", "Fire hazards on the battlefield." },
        { "OnFire", "Fire everywhere." }, { "EnvKill", "Use ledges, spikes and hazards to kill enemies." },
        { "Unkillable", "An enemy who won't die until something is done first." }, { "Boost", "Boost pickups on the map." },
        { "Experimental", "Developer test missions; may not work properly." } };

    class Opt { public string Key, Text; public override string ToString() { return Text; } }
    static string StyleName(string s)
    {
        if (s.Length == 0) return "Any type";
        if (s.StartsWith("Weekly")) return "Weekly mission: " + Pretty(s.Replace("Weekly: ", ""));
        string n;
        return STYLE_NAME.TryGetValue(s, out n) ? n : Pretty(s);
    }

    public ArcadePage()
    {
        Text = "Arcade quests";
        Padding = new Padding(6);
        D = ArcadeData.Load();
        if (D == null) { Controls.Add(new Label { Text = "tools\\arcade_builder_data.js not found.", AutoSize = true }); return; }
        foreach (var e in D.encounters) encById[Convert.ToInt64(e["id"])] = e;
        styles = StyleOrder.Where(s => D.encounters.Any(e => Group(e) == s)).ToList();
        weeklies = D.encounters.Select(Group).Where(g => g.StartsWith("Weekly")).Distinct().OrderBy(x => x).ToList();
        heroes = D.bots.Select(b => (string)b["hero"]).Distinct().OrderBy(x => x).ToList();
        mapNames = D.maps.Select(m => (string)m["name"]).Distinct().OrderBy(x => x).ToList();
        buffs = D.modifiers.Where(m => !Internal(m) && new[] { "Offensive", "Defensive", "Buff" }.Contains(S(m, "category"))).Select(m => S(m, "id")).ToList();
        debuffs = D.modifiers.Where(m => !Internal(m) && S(m, "category") == "Drawback").Select(m => S(m, "id")).ToList();

        // ---- top: the quest file, then quest-wide settings
        tName = new TextBox { Width = 150, Text = "myquest", Margin = new Padding(3, 4, 10, 3) };
        var row1 = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true };
        row1.Controls.AddRange(new Control[] { UI.L("Quest name"), tName,
            UI.B("New", delegate { NewQuest(); }), UI.B("Open...", delegate { Open(); }), UI.B("Save", delegate { Save(); }),
            new Label { Width = 30 },
            UI.B("Play in game", delegate { Play(); }), UI.B("Back to the real weekly", delegate { MainForm.Instance.Send("fh_arcade off"); }) });

        cBotLevel = UI.Combo(false, "Auto (matches your gear)", "1", "2", "3", "4"); cBotLevel.Width = 170; cBotLevel.SelectedIndex = 0;
        lblCard = new Label { AutoSize = true, ForeColor = Color.DimGray, Margin = new Padding(3, 8, 3, 0) };
        var row2 = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Margin = new Padding(0, 0, 0, 6) };
        row2.Controls.AddRange(new Control[] { UI.L("Enemy level"), cBotLevel, new Label { Width = 20 },
                                               UI.B("Card text...", delegate { EditCard(); }), lblCard });
        BuildCardDialog();

        // ---- left: chapters
        var chPanel = new Panel { Dock = DockStyle.Left, Width = 250, Padding = new Padding(0, 6, 6, 0) };
        lstCh = new ListBox { Dock = DockStyle.Fill, IntegralHeight = false };
        lstCh.SelectedIndexChanged += delegate { if (!listing) ShowChapter(); };
        var chBar = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true };
        chBar.Controls.AddRange(new Control[] {
            UI.B("Add", delegate { chapters.Add(NewChapter(cGenDiff.Text)); ShowList(chapters.Count - 1); }),
            UI.B("Copy", delegate { var c = Cur(); if (c != null) { chapters.Insert(lstCh.SelectedIndex + 1, Clone(c)); ShowList(lstCh.SelectedIndex + 1); } }),
            UI.B("Remove", delegate { if (chapters.Count > 1 && Cur() != null) { int i = lstCh.SelectedIndex; chapters.RemoveAt(i); ShowList(Math.Max(0, i - 1)); } }),
            UI.B("Up", delegate { MoveChapter(-1); }), UI.B("Down", delegate { MoveChapter(1); }) });
        var gen = new GroupBox { Text = "Random quest", Dock = DockStyle.Bottom, Height = 58 };
        nGenCount = new NumericUpDown { Minimum = 1, Maximum = 8, Value = 4, Width = 40, Left = 8, Top = 22 };
        cGenDiff = UI.Combo(false, "Easy", "Medium", "Hard"); cGenDiff.SelectedIndex = 1; cGenDiff.Width = 70; cGenDiff.Left = 112; cGenDiff.Top = 21;
        var bGen = UI.B("Make", delegate { Generate(); }); bGen.Left = 188; bGen.Top = 20; bGen.AutoSize = false; bGen.Width = 50; bGen.Height = 25;
        gen.Controls.AddRange(new Control[] { nGenCount, new Label { Text = "chapters,", Left = 52, Top = 25, AutoSize = true }, cGenDiff, bGen });
        chPanel.Controls.Add(lstCh);
        chPanel.Controls.Add(new Label { Text = "Chapters", Dock = DockStyle.Top, Height = 18 });
        chPanel.Controls.Add(chBar);
        chPanel.Controls.Add(gen);

        // ---- right: the selected chapter
        var editor = new Panel { Dock = DockStyle.Fill, AutoScroll = true, Padding = new Padding(10, 0, 0, 0) };
        var t = new TableLayoutPanel { AutoSize = true, ColumnCount = 2, Location = new Point(10, 4) };
        t.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 110));
        t.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        lblChapter = new Label { AutoSize = true, Font = new Font("Segoe UI", 11f, FontStyle.Bold), Margin = new Padding(3, 0, 3, 8) };
        t.Controls.Add(lblChapter, 0, 0); t.SetColumnSpan(lblChapter, 2); t.RowCount = 1;

        cStyle = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 250 };
        cStyle.Items.Add(new Opt { Key = "", Text = StyleName("") });
        foreach (var s in styles) cStyle.Items.Add(new Opt { Key = s, Text = StyleName(s) });
        foreach (var w in weeklies) cStyle.Items.Add(new Opt { Key = w, Text = StyleName(w) });
        lblStyleInfo = new Label { AutoSize = true, ForeColor = Color.DimGray, Margin = new Padding(3, 7, 3, 0) };
        AddRow(t, "Type", cStyle, lblStyleInfo);

        cDiff = UI.Combo(false, "Easy", "Medium", "Hard"); cDiff.Width = 100;
        AddRow(t, "Difficulty", cDiff);

        cMap = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200 };
        cMap.Items.Add("Random map");
        foreach (var m in mapNames) cMap.Items.Add(m);
        cLayout = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 120 };
        AddRow(t, "Map", cMap, cLayout);

        tChName = new TextBox { Width = 300 };
        lblChTextNote = new Label { AutoSize = true, ForeColor = Color.DimGray, Margin = new Padding(3, 7, 3, 0) };
        AddRow(t, "Chapter name", tChName, lblChTextNote);
        tChText = new TextBox { Width = 520, Height = 50, Multiline = true, ScrollBars = ScrollBars.Vertical };
        AddRow(t, "Chapter text", tChText);
        tChName.TextChanged += delegate { var c = Cur(); if (c == null || loading) return; c.name = tChName.Text; UpdateCard(); };
        tChText.TextChanged += delegate { var c = Cur(); if (c == null || loading) return; c.text = tChText.Text; };

        lblPlayerMods = new Label { AutoSize = true, MaximumSize = new Size(480, 0), Margin = new Padding(3, 7, 3, 0) };
        AddRow(t, "Your modifiers", UI.B("Change...", delegate { var c = Cur(); if (c != null && EditMods("Your modifiers", c.player)) ShowChapter(); }), lblPlayerMods);

        gEnemies = new DataGridView { Width = 640, Height = 150, AllowUserToAddRows = false, AllowUserToDeleteRows = false, RowHeadersVisible = false,
                                      AllowUserToResizeRows = false, SelectionMode = DataGridViewSelectionMode.FullRowSelect, MultiSelect = false,
                                      AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.Fill, BackgroundColor = SystemColors.Window };
        gEnemies.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "#", ReadOnly = true, FillWeight = 8 });
        var hc = new DataGridViewComboBoxColumn { HeaderText = "Hero", FillWeight = 30, FlatStyle = FlatStyle.Flat };
        hc.Items.Add("Random"); foreach (var h in heroes) hc.Items.Add(h);
        gEnemies.Columns.Add(hc);
        var rc = new DataGridViewComboBoxColumn { HeaderText = "Rank", FillWeight = 12, FlatStyle = FlatStyle.Flat };
        rc.Items.AddRange("1", "2", "3");
        gEnemies.Columns.Add(rc);
        gEnemies.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Modifiers", ReadOnly = true, FillWeight = 60 });
        gEnemies.Columns.Add(new DataGridViewButtonColumn { HeaderText = "", Text = "Change...", UseColumnTextForButtonValue = true, FillWeight = 16 });
        gEnemies.DataError += (s, ev) => { ev.ThrowException = false; };
        gEnemies.CurrentCellDirtyStateChanged += delegate { if (gEnemies.IsCurrentCellDirty) gEnemies.CommitEdit(DataGridViewDataErrorContexts.Commit); };
        gEnemies.CellValueChanged += (s, ev) => EnemyChanged(ev.RowIndex, ev.ColumnIndex);
        gEnemies.CellContentClick += (s, ev) =>
        {
            var c = Cur();
            if (c == null || ev.RowIndex < 0 || ev.ColumnIndex != 4 || ev.RowIndex >= c.enemies.Count) return;
            if (EditMods("Enemy " + (ev.RowIndex + 1) + " modifiers", c.enemies[ev.RowIndex].mods)) ShowChapter();
        };
        var enBar = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0) };
        enBar.Controls.AddRange(new Control[] {
            UI.B("Add enemy", delegate { var c = Cur(); if (c == null) return;
                if (c.enemies.Count >= MaxEnemies(c.style)) { MainForm.Instance.Log("This mission type has at most " + MaxEnemies(c.style) + " enemies."); return; }
                c.enemies.Add(new Enemy { rank = RANK[c.diff] }); Choose(c, true); ShowChapter(); }),
            UI.B("Remove enemy", delegate { var c = Cur(); if (c == null || c.enemies.Count <= 1 || gEnemies.CurrentRow == null) return;
                c.enemies.RemoveAt(gEnemies.CurrentRow.Index); Choose(c, true); ShowChapter(); }) });
        var enBox = new FlowLayoutPanel { AutoSize = true, FlowDirection = FlowDirection.TopDown, WrapContents = false, Margin = new Padding(0) };
        enBox.Controls.Add(gEnemies); enBox.Controls.Add(enBar);
        AddRow(t, "Enemies", enBox);

        chkExact = new CheckBox { Text = "Pick the exact mission myself", AutoSize = true, Margin = new Padding(3, 10, 3, 0) };
        chkExact.CheckedChanged += delegate { pMission.Visible = chkExact.Checked; };
        t.Controls.Add(chkExact, 1, t.RowCount);
        t.RowCount++;
        cMission = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 420 };
        lblMission = new Label { AutoSize = true, ForeColor = Color.DimGray, Margin = new Padding(3, 7, 3, 0) };
        pMission = new FlowLayoutPanel { AutoSize = true, Visible = false, Margin = new Padding(0) };
        pMission.Controls.AddRange(new Control[] { cMission,
            UI.B("Another one", delegate { var c = Cur(); if (c != null) { Choose(c, true); ShowChapter(); } }), lblMission });
        t.Controls.Add(pMission, 1, t.RowCount);
        t.RowCount++;
        editor.Controls.Add(t);

        cStyle.SelectedIndexChanged += delegate { var c = Cur(); if (c == null || loading) return; c.style = ((Opt)cStyle.SelectedItem).Key; c.enemies = c.enemies.Take(MaxEnemies(c.style)).ToList(); c.exact = false; Choose(c, true); ShowChapter(); };
        cDiff.SelectedIndexChanged += delegate { var c = Cur(); if (c == null || loading) return; c.diff = cDiff.Text; c.exact = false; Choose(c, true); ShowChapter(); };
        cMap.SelectedIndexChanged += delegate { var c = Cur(); if (c == null || loading) return; c.map = cMap.SelectedIndex == 0 ? "" : cMap.Text; c.layout = 0; ShowChapter(); };
        cLayout.SelectedIndexChanged += delegate { var c = Cur(); if (c == null || loading) return; c.layout = cLayout.SelectedIndex <= 0 ? 0 : int.Parse(cLayout.Text.Replace("Layout ", "")); };
        cMission.SelectedIndexChanged += delegate { var c = Cur(); if (c == null || loading || cMission.SelectedItem == null) return; c.enc = ((Item)cMission.SelectedItem).Id; c.exact = true; ShowChapter(); };

        Controls.Add(editor);
        Controls.Add(chPanel);
        Controls.Add(row2);
        Controls.Add(row1);
        NewQuest();
    }

    static void AddRow(TableLayoutPanel t, string label, params Control[] ctl)
    {
        var l = UI.L(label);
        t.Controls.Add(l, 0, t.RowCount);
        Control c = ctl[0];
        if (ctl.Length > 1)
        {
            var f = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0) };
            f.Controls.AddRange(ctl);
            c = f;
        }
        t.Controls.Add(c, 1, t.RowCount);
        t.RowCount++;
    }

    void BuildCardDialog()
    {
        tTitle = new TextBox { Width = 380 }; tStory = new TextBox { Width = 380 }; tStory2 = new TextBox { Width = 380 };
        cBase = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 380 };
        foreach (var b in D.bases) cBase.Items.Add(Pretty((string)b["name"]));
        cBase.SelectedIndex = 0;
        cardDlg = new Form { Text = "Weekly card text", FormBorderStyle = FormBorderStyle.FixedDialog, MaximizeBox = false, MinimizeBox = false,
                             StartPosition = FormStartPosition.CenterParent, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Padding = new Padding(10) };
        var t = new TableLayoutPanel { AutoSize = true, ColumnCount = 2, Dock = DockStyle.Fill };
        t.Controls.Add(new Label { Text = "Your own text (leave the title empty to use a real weekly's text instead):", AutoSize = true, Margin = new Padding(3, 3, 3, 8) }, 0, 0);
        t.SetColumnSpan(t.GetControlFromPosition(0, 0), 2);
        t.RowCount = 1;
        AddRow(t, "Title", tTitle); AddRow(t, "Story line 1", tStory); AddRow(t, "Story line 2", tStory2);
        AddRow(t, "Real weekly", cBase);
        var ok = new Button { Text = "OK", DialogResult = DialogResult.OK, Width = 80 };
        t.Controls.Add(ok, 1, t.RowCount); t.RowCount++;
        cardDlg.Controls.Add(t);
        cardDlg.AcceptButton = ok;
        tTitle.TextChanged += delegate { cBase.Enabled = tTitle.Text.Trim().Length == 0; };
    }

    void EditCard()
    {
        cardDlg.Font = MainForm.Instance.Font;
        cardDlg.ShowDialog(this);
        UpdateCard();
    }

    void UpdateCard()
    {
        bool chText = chapters.Take(TEXT_CHAPTERS).Any(c => (c.name ?? "").Trim().Length > 0 || (c.text ?? "").Trim().Length > 0);
        lblCard.Text = tTitle.Text.Trim().Length > 0 ? "Card: \"" + tTitle.Text.Trim() + "\""
                     : chText ? "Card: Infiltration weekly text (chapters have their own text; set a card title too)"
                     : "Card: real weekly text (" + cBase.Text + ")";
    }

    void EnemyChanged(int r, int col)
    {
        var c = Cur();
        if (loading || c == null || r < 0 || r >= c.enemies.Count) return;
        object v = gEnemies.Rows[r].Cells[col].Value;
        if (col == 1) c.enemies[r].hero = v == null || (string)v == "Random" ? "" : (string)v;
        else if (col == 2 && v != null) c.enemies[r].rank = int.Parse((string)v);
        else return;
        ListText(lstCh.SelectedIndex);
    }

    class Item { public long Id; public string Text; public override string ToString() { return Text; } }

    static string Group(Dictionary<string, object> e) { return (string)e["group"]; }
    static string StyleOf(Dictionary<string, object> e) { return Group(e).StartsWith("Weekly") ? "Weekly" : Group(e); }
    static int Bots(Dictionary<string, object> e) { return ((System.Collections.IList)e["bots"]).Count; }
    // An enemy of a mission can come more than once ("fighters": how many for each).
    static int[] Fighters(Dictionary<string, object> e) { return e.ContainsKey("fighters") ? ((System.Collections.IList)e["fighters"]).Cast<object>().Select(x => Convert.ToInt32(x)).ToArray() : Enumerable.Repeat(1, Bots(e)).ToArray(); }
    static string MissionNote(Dictionary<string, object> e, int chosen)
    {
        int bots = Bots(e), all = Fighters(e).Sum();
        if (all == chosen && bots == chosen) return "";
        string s = "this mission has " + all + (all == 1 ? " enemy" : " enemies"), more = "";
        for (int i = 0; i < bots; i++) if (Fighters(e)[i] > 1) more += (more.Length > 0 ? ", " : "") + "enemy " + (i + 1) + " comes " + (Fighters(e)[i] == 2 ? "twice" : Fighters(e)[i] + " times");
        if (bots > chosen) more += (more.Length > 0 ? ", " : "") + "the ones you haven't chosen are like enemy 1";
        return "(" + s + (more.Length > 0 ? ": " + more : "") + ")";
    }
    static string Pretty(string s)
    {
        s = s.Replace("_", " ");
        var sb = new StringBuilder();
        for (int i = 0; i < s.Length; i++) { if (i > 0 && char.IsUpper(s[i]) && char.IsLower(s[i - 1])) sb.Append(' '); sb.Append(s[i]); }
        return sb.ToString().Replace("DMG", "Damage");
    }
    static T Pick<T>(IList<T> a) { return a[rnd.Next(a.Count)]; }
    static List<T> Shuffle<T>(IEnumerable<T> src) { return src.OrderBy(x => rnd.Next()).ToList(); }

    List<Dictionary<string, object>> Candidates(string style, int n, string diff)
    {
        var pool = D.encounters.Where(e => style.Length > 0 ? Group(e) == style : !Group(e).StartsWith("Weekly") && Group(e) != "Experimental").ToList();
        var byCount = pool.Where(e => Bots(e) == n).ToList();
        if (byCount.Any(e => Fighters(e).Sum() == n)) byCount = byCount.Where(e => Fighters(e).Sum() == n).ToList();      // none of them twice
        if (byCount.Count > 0) pool = byCount;
        var byDiff = pool.Where(e => (string)e["diff"] == diff).ToList();
        return byDiff.Count > 0 ? byDiff : pool;
    }
    int MaxEnemies(string style)
    {
        var pool = D.encounters.Where(e => style.Length == 0 || Group(e) == style).ToList();
        return Math.Max(1, pool.Count == 0 ? 1 : pool.Max(e => Bots(e)));
    }
    Chapter NewChapter(string diff)
    {
        var ch = new Chapter { diff = diff };
        ch.enemies.Add(new Enemy { rank = RANK[diff] });
        Choose(ch, false);
        return ch;
    }
    void Choose(Chapter ch, bool reshuffle)
    {
        if (ch.exact && encById.ContainsKey(ch.enc) && !reshuffle) return;
        var c = Candidates(ch.style, ch.enemies.Count, ch.diff);
        Dictionary<string, object> cur;
        encById.TryGetValue(ch.enc, out cur);
        if (!reshuffle && cur != null && c.Contains(cur)) return;
        var other = c.Where(e => Convert.ToInt64(e["id"]) != ch.enc).ToList();
        ch.enc = Convert.ToInt64(Pick(other.Count > 0 ? other : c)["id"]);
        ch.exact = false;
    }
    Chapter RandomChapter(string diff)
    {
        var ch = NewChapter(diff);
        ch.style = Pick(styles.Where(s => s != "Experimental").ToList());
        int n = Math.Min(MaxEnemies(ch.style), diff == "Hard" ? Pick(new[] { 1, 2, 2, 3 }) : diff == "Medium" ? Pick(new[] { 1, 1, 2 }) : 1);
        int per = RANK[diff] - 1;
        ch.enemies = Enumerable.Range(0, n).Select(i => new Enemy { rank = RANK[diff], mods = Shuffle(buffs).Take(per).ToList() }).ToList();
        ch.player = new List<string> { Pick(buffs) };
        ch.player.AddRange(Shuffle(debuffs).Take(RANK[diff] - 1));
        Choose(ch, true);
        return ch;
    }
    static Chapter Clone(Chapter c)
    {
        var s = new JavaScriptSerializer();
        return s.Deserialize<Chapter>(s.Serialize(c));
    }

    Chapter Cur() { return lstCh.SelectedIndex >= 0 && lstCh.SelectedIndex < chapters.Count ? chapters[lstCh.SelectedIndex] : null; }
    void MoveChapter(int d) { int i = lstCh.SelectedIndex, j = i + d; if (i < 0 || j < 0 || j >= chapters.Count) return; var t = chapters[i]; chapters[i] = chapters[j]; chapters[j] = t; ShowList(j); }

    string ChapterText(int i)
    {
        var c = chapters[i];
        return (i + 1) + ".  " + StyleName(c.style) + "  -  " + c.diff + ", " + c.enemies.Count + (c.enemies.Count == 1 ? " enemy" : " enemies");
    }

    // Updates one list line. The ListBox raises SelectedIndexChanged when a selected
    // item is replaced, so `listing` keeps that from re-entering ShowChapter.
    void ListText(int i)
    {
        if (i < 0 || i >= chapters.Count || i >= lstCh.Items.Count) return;
        string s = ChapterText(i);
        if ((string)lstCh.Items[i] == s) return;
        listing = true;
        try { lstCh.Items[i] = s; } finally { listing = false; }
    }

    void ShowList(int select)
    {
        listing = true;
        try
        {
            lstCh.Items.Clear();
            for (int i = 0; i < chapters.Count; i++) lstCh.Items.Add(ChapterText(i));
            lstCh.SelectedIndex = Math.Min(Math.Max(select, 0), chapters.Count - 1);
        }
        finally { listing = false; }
        UpdateCard();
        ShowChapter();
    }

    static string S(Dictionary<string, object> m, string k) { object v; return m.TryGetValue(k, out v) && v != null ? v.ToString() : ""; }
    static bool Internal(Dictionary<string, object> m) { object v; return m.TryGetValue("internal", out v) && v is bool && (bool)v; }

    string ModName(string entry)
    {
        string id = entry.Split('@')[0];
        int lv = entry.Contains("@") ? int.Parse(entry.Split('@')[1]) : 0;
        var m = D.modifiers.FirstOrDefault(x => (string)x["id"] == id);
        string n = m == null ? id : Internal(m) || S(m, "title").Length == 0 ? Pretty(S(m, "name")) : S(m, "title");
        return n + " " + (lv >= 1 && lv <= 3 ? new[] { "", "I", "II", "III" }[lv] : "(Auto)");
    }

    void ShowChapter()
    {
        var c = Cur();
        if (c == null || loading) return;
        loading = true;
        try
        {
            int idx = lstCh.SelectedIndex;
            Choose(c, false);
            var e = encById[c.enc];
            lblChapter.Text = "Chapter " + (idx + 1) + " of " + chapters.Count;
            int si = 0;
            for (int i = 0; i < cStyle.Items.Count; i++) if (((Opt)cStyle.Items[i]).Key == c.style) si = i;
            cStyle.SelectedIndex = si;
            string info;
            lblStyleInfo.Text = STYLE_INFO.TryGetValue(c.style, out info) ? info
                              : c.style.Length == 0 ? "Any mission type, picked at random." : "A mission from a real weekly quest.";
            UI.SetCombo(cDiff, c.diff);
            cMap.SelectedIndex = c.map.Length == 0 ? 0 : Math.Max(0, cMap.Items.IndexOf(c.map));
            cLayout.Items.Clear();
            cLayout.Items.Add(c.map.Length > 0 ? "Any layout" : "");
            foreach (var m in D.maps.Where(m => (string)m["name"] == c.map)) cLayout.Items.Add("Layout " + m["layout"]);
            cLayout.Visible = c.map.Length > 0;
            cLayout.SelectedIndex = c.layout == 0 ? 0 : Math.Max(0, cLayout.Items.IndexOf("Layout " + c.layout));
            lblPlayerMods.Text = c.player.Count > 0 ? string.Join(", ", c.player.Select(ModName)) : "none";
            bool own = idx < TEXT_CHAPTERS;
            tChName.Text = own ? c.name ?? "" : ""; tChText.Text = own ? c.text ?? "" : "";
            tChName.Enabled = tChText.Enabled = own;
            lblChTextNote.Text = own ? "Empty = the game's text for this chapter" : "Only chapters 1-" + TEXT_CHAPTERS + " can have their own name and text";

            gEnemies.Rows.Clear();
            for (int i = 0; i < c.enemies.Count; i++)
            {
                var en = c.enemies[i];
                gEnemies.Rows.Add((i + 1).ToString(), en.hero.Length > 0 && heroes.Contains(en.hero) ? en.hero : "Random",
                                  Math.Min(Math.Max(en.rank, 1), 3).ToString(), en.mods.Count > 0 ? string.Join(", ", en.mods.Select(ModName)) : "none");
            }

            if (c.exact) chkExact.Checked = true;
            cMission.Items.Clear();
            var cands = Candidates(c.style, c.enemies.Count, c.diff);
            if (!cands.Contains(e)) cands.Add(e);
            foreach (var x in cands)
            {
                var it = new Item { Id = Convert.ToInt64(x["id"]), Text = StyleName(Group(x)) + "  -  " + x["label"] };
                cMission.Items.Add(it);
                if (it.Id == c.enc) cMission.SelectedItem = it;
            }
            lblMission.Text = MissionNote(e, c.enemies.Count);
            ListText(idx);
        }
        finally { loading = false; }
    }

    // Modifier picker (ModChooser.cs): each with a strength (Auto, I, II, III).
    bool EditMods(string title, List<string> list)
    {
        var order = new[] { "Offensive", "Defensive", "Buff", "Special", "Drawback" };
        var items = new List<ModItem>();
        foreach (var m in D.modifiers.OrderBy(m => Internal(m) ? 9 : Array.IndexOf(order, S(m, "category"))).ThenBy(m => Internal(m) ? S(m, "name") : S(m, "title")))
        {
            string id = (string)m["id"], entry = list.FirstOrDefault(x => x.Split('@')[0] == id);
            if (Internal(m) && entry == null) continue;
            int level = entry != null && entry.Contains("@") ? int.Parse(entry.Split('@')[1]) : 0;
            items.Add(new ModItem { Id = id, Title = Internal(m) ? Pretty(S(m, "name")) : S(m, "title"), Kind = Internal(m) ? "Internal" : S(m, "category"),
                                    Desc = Internal(m) ? "Internal part of another modifier (advanced)." : S(m, "desc"), On = entry != null, Level = Math.Min(3, Math.Max(0, level)) });
        }
        using (var f = new ModChooser(title, items, MAX_MODS, true, MainForm.Instance.Font, null))
        {
            if (f.ShowDialog(this) != DialogResult.OK) return false;
            list.Clear();
            list.AddRange(f.Picked.Select(m => m.Id + (m.Level > 0 ? "@" + m.Level : "")).Take(MAX_MODS));
        }
        return true;
    }

    void NewQuest()
    {
        chapters.Clear();
        chapters.Add(NewChapter("Medium"));
        tName.Text = "myquest"; tTitle.Text = ""; tStory.Text = ""; tStory2.Text = "";
        ShowList(0);
    }

    void Generate()
    {
        chapters.Clear();
        for (int i = 0; i < (int)nGenCount.Value; i++) chapters.Add(RandomChapter(cGenDiff.Text));
        ShowList(0);
    }

    string CleanName()
    {
        var sb = new StringBuilder();
        foreach (char ch in tName.Text.Trim()) sb.Append(char.IsLetterOrDigit(ch) || ch == '_' || ch == '-' ? ch : '_');
        return sb.Length > 0 ? sb.ToString() : "myquest";
    }

    static Dictionary<string, object> Prop(string name, object values) { return new Dictionary<string, object> { { "nameId", name }, { "values", values } }; }
    static Dictionary<string, object> Val(object v) { return new Dictionary<string, object> { { "value", v.ToString() } }; }
    static string ModVal(string entry)
    {
        var p = entry.Split('@');
        int lv = p.Length > 1 ? int.Parse(p[1]) : 0;
        return lv > 0 ? (ulong.Parse(p[0]) + ((ulong)lv << 56)).ToString() : p[0];
    }

    static void More(List<string> more, int chapter, int who, List<string> mods)
    {
        foreach (var x in mods.Skip(GAME_MODS)) { var p = x.Split('@'); more.Add(chapter + ":" + who + ":" + (p.Length > 1 ? p[1] : "0") + ":" + p[0]); }
    }

    Dictionary<string, object> BuildItem()
    {
        var encounters = new List<object>();
        foreach (var ch in chapters)
        {
            var maps = D.maps.Where(m => (ch.map.Length == 0 || (string)m["name"] == ch.map) && (ch.layout == 0 || Convert.ToInt32(m["layout"]) == ch.layout)).ToList();
            if (maps.Count == 0) maps = D.maps;
            var m0 = Pick(maps);
            var props = new List<object>();
            props.Add(Prop("mapChoices", new object[] { new Dictionary<string, object> { { "properties",
                new[] { "worldID", "divisionID", "contextID", "locationID" }.Select(k => (object)Prop(k, new object[] { Val(m0[k]) })).ToList() } } }));
            int there = encById.ContainsKey(ch.enc) ? Bots(encById[ch.enc]) : 0;                   // more than were chosen: the others are like the first one, his modifiers too
            for (int b = 0; b < 4; b++)
            {
                var en = b < ch.enemies.Count ? ch.enemies[b] : ch.enemies[0];
                var mine = D.bots.Where(x => en.hero.Length == 0 || (string)x["hero"] == en.hero).ToList();
                if (mine.Count == 0) mine = D.bots;
                var r = mine.Where(x => Convert.ToInt32(x["rank"]) == en.rank).ToList();
                props.Add(Prop("bot_" + b + "_bsdChoices", new object[] { Val(Pick(r.Count > 0 ? r : mine)["id"]) }));
                if (b < Math.Max(ch.enemies.Count, there))
                    for (int j = 0; j < Math.Min(GAME_MODS, en.mods.Count); j++)
                        props.Add(Prop("bot_" + b + "_modifierSlot_" + j + "_choices", new object[] { Val(ModVal(en.mods[j])) }));
            }
            for (int j = 0; j < Math.Min(GAME_MODS, ch.player.Count); j++)
                props.Add(Prop("playerModifierSlot_" + j + "_choices", new object[] { Val(ModVal(ch.player[j])) }));
            encounters.Add(new Dictionary<string, object> { { "definitionId", ch.enc }, { "properties", props } });
        }
        string title = tTitle.Text.Trim();
        var custom = new Dictionary<string, object> { { "botLevel", cBotLevel.SelectedIndex } };
        if (title.Length > 0) { custom["title"] = title; custom["story"] = tStory.Text.Trim(); custom["story2"] = tStory2.Text.Trim(); }
        bool chapterText = false;
        for (int i = 0; i < Math.Min(TEXT_CHAPTERS, chapters.Count); i++)
        {
            string n = (chapters[i].name ?? "").Trim(), x = (chapters[i].text ?? "").Trim();
            if (n.Length > 0) { custom["ch" + (i + 1)] = n; chapterText = true; }
            if (x.Length > 0) { custom["ch" + (i + 1) + "text"] = x; chapterText = true; }
        }
        // "more": <chapter>:<fighter>:<level>:<id>; fighter 0-3 = the enemies as they come (one who comes twice is two of them), 4 = you
        var more = new List<string>();
        for (int c = 0; c < chapters.Count; c++)
        {
            var many = encById.ContainsKey(chapters[c].enc) ? Fighters(encById[chapters[c].enc]) : new int[0];
            int who = 0;
            for (int b = 0; b < Math.Max(chapters[c].enemies.Count, many.Length); b++)
                for (int k = 0; k < (b < many.Length ? many[b] : 1) && who < 4; k++) More(more, c, who++, chapters[c].enemies[b < chapters[c].enemies.Count ? b : 0].mods);
            More(more, c, 4, chapters[c].player);
        }
        if (more.Count > 0) custom["more"] = string.Join(" ", more.ToArray());
        var textBase = D.bases.FirstOrDefault(b => ((string)b["name"]).Contains("Infiltration")) ?? D.bases[0];
        string baseId = (string)D.bases[Math.Max(0, cBase.SelectedIndex)]["itemId"];
        return new Dictionary<string, object> {
            { "id", "weekly" }, { "itemId", title.Length > 0 || chapterText ? (string)textBase["itemId"] : baseId }, { "quantity", 1 }, { "creationDate", "" },
            { "obj", new Dictionary<string, object> { { "data", new Dictionary<string, object> { { "encounters", encounters } } } } },
            { "custom", custom },
            { "builder", new Dictionary<string, object> { { "version", 3 }, { "name", tName.Text }, { "base", baseId }, { "custom", custom }, { "chapters", chapters } } },
        };
    }

    bool Save()
    {
        string name = CleanName();
        tName.Text = name;
        Directory.CreateDirectory(Paths.Arcade);
        string path = Path.Combine(Paths.Arcade, name + ".json");
        File.WriteAllText(path, new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Serialize(BuildItem()), new UTF8Encoding(false));
        MainForm.Instance.Log("Saved custom_arcade\\" + name + ".json");
        return true;
    }

    void Play()
    {
        if (!Save()) return;
        if (MainForm.Instance.Live) MainForm.Instance.Send("fh_arcade " + CleanName());
        else MainForm.Instance.Log("Start the game, then press 'Play in game' (or type fh_arcade " + CleanName() + " in the console).");
    }

    void Open()
    {
        var d = new OpenFileDialog { InitialDirectory = Paths.Arcade, Filter = "Arcade quest (*.json)|*.json" };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        LoadFile(d.FileName);
    }

    // A quest file written by hand (no "builder" block): chapters from its missions, modifiers and bot heroes.
    void ImportRaw(Dictionary<string, object> j, string name)
    {
        chapters.Clear();
        var obj = (Dictionary<string, object>)j["obj"];
        var data = (Dictionary<string, object>)obj["data"];
        foreach (Dictionary<string, object> enc in (System.Collections.IList)data["encounters"])
        {
            long id = Convert.ToInt64(enc["definitionId"]);
            if (!encById.ContainsKey(id)) continue;
            var e = encById[id];
            var ch = new Chapter { enc = id, exact = true, style = Group(e), diff = (string)e["diff"] ?? "Medium" };
            int n = Math.Max(1, Bots(e));
            for (int b = 0; b < n; b++) ch.enemies.Add(new Enemy { rank = RANK.ContainsKey(ch.diff) ? RANK[ch.diff] : 2 });
            if (enc.ContainsKey("properties"))
                foreach (Dictionary<string, object> pr in (System.Collections.IList)enc["properties"])
                {
                    string pn = (string)pr["nameId"];
                    var vals = (System.Collections.IList)pr["values"];
                    if (pn == "mapChoices" && vals.Count > 0 && vals[0] is Dictionary<string, object>)
                    {
                        var mp = (Dictionary<string, object>)vals[0];
                        string world = null;
                        if (mp.ContainsKey("properties"))
                            foreach (Dictionary<string, object> q in (System.Collections.IList)mp["properties"])
                                if ((string)q["nameId"] == "locationID") world = ((Dictionary<string, object>)((System.Collections.IList)q["values"])[0])["value"].ToString();
                        var m = D.maps.FirstOrDefault(x => (string)x["locationID"] == world);
                        if (m != null) { ch.map = (string)m["name"]; ch.layout = Convert.ToInt32(m["layout"]); }
                        continue;
                    }
                    if (vals.Count == 0 || !(vals[0] is Dictionary<string, object>) || !((Dictionary<string, object>)vals[0]).ContainsKey("value")) continue;
                    string v = ((Dictionary<string, object>)vals[0])["value"].ToString();
                    ulong u;
                    string mod = null;
                    if (ulong.TryParse(v, out u)) { ulong lv = u >> 56; mod = (u & 0x00FFFFFFFFFFFFFFUL) + (lv > 0 ? "@" + lv : ""); }
                    if (pn.StartsWith("playerModifierSlot_") && mod != null) ch.player.Add(mod);
                    else if (pn.StartsWith("bot_"))
                    {
                        int b;
                        var parts = pn.Split('_');
                        if (!int.TryParse(parts[1], out b) || b >= n) continue;
                        if (pn.Contains("modifierSlot") && mod != null) ch.enemies[b].mods.Add(mod);
                        else if (pn.EndsWith("bsdChoices"))
                        {
                            var bot = D.bots.FirstOrDefault(x => (string)x["id"] == v);
                            if (bot != null) { ch.enemies[b].hero = (string)bot["hero"]; ch.enemies[b].rank = Convert.ToInt32(bot["rank"]); }
                        }
                    }
                }
            chapters.Add(ch);
        }
        if (chapters.Count == 0) chapters.Add(NewChapter("Medium"));
        tName.Text = name;
        cBotLevel.SelectedIndex = 0; tTitle.Text = ""; tStory.Text = ""; tStory2.Text = "";
        if (j.ContainsKey("custom") && j["custom"] is Dictionary<string, object>)
        {
            var cu = (Dictionary<string, object>)j["custom"];
            if (cu.ContainsKey("botLevel")) cBotLevel.SelectedIndex = Math.Min(4, Math.Max(0, Convert.ToInt32(cu["botLevel"])));
            if (cu.ContainsKey("title")) tTitle.Text = (string)cu["title"];
            if (cu.ContainsKey("story")) tStory.Text = (string)cu["story"];
            if (cu.ContainsKey("story2")) tStory2.Text = (string)cu["story2"];
        }
        int bi = D.bases.FindIndex(x => (string)x["itemId"] == (string)j["itemId"]);
        if (bi >= 0) cBase.SelectedIndex = bi;
        ShowList(0);
        MainForm.Instance.Log("Imported " + name + ".json (written by hand).");
    }

    void LoadFile(string fileName)
    {
        var d = new { FileName = fileName };
        try
        {
            var j = (Dictionary<string, object>)new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.DeserializeObject(File.ReadAllText(d.FileName));
            if (!j.ContainsKey("builder")) { ImportRaw(j, Path.GetFileNameWithoutExtension(fileName)); return; }
            var b = (Dictionary<string, object>)j["builder"];
            tName.Text = b.ContainsKey("name") ? (string)b["name"] : Path.GetFileNameWithoutExtension(d.FileName);
            int bi = D.bases.FindIndex(x => (string)x["itemId"] == (string)b["base"]);
            cBase.SelectedIndex = Math.Max(0, bi);
            var cu = b.ContainsKey("custom") ? (Dictionary<string, object>)b["custom"] : new Dictionary<string, object>();
            cBotLevel.SelectedIndex = cu.ContainsKey("botLevel") ? Convert.ToInt32(cu["botLevel"]) : 0;
            tTitle.Text = cu.ContainsKey("title") ? (string)cu["title"] : "";
            tStory.Text = cu.ContainsKey("story") ? (string)cu["story"] : "";
            tStory2.Text = cu.ContainsKey("story2") ? (string)cu["story2"] : "";
            chapters.Clear();
            foreach (Dictionary<string, object> c in (System.Collections.IList)b["chapters"])
            {
                long enc = Convert.ToInt64(c["enc"]);
                if (!encById.ContainsKey(enc)) continue;
                var e = encById[enc];
                var ch = new Chapter
                {
                    enc = enc,
                    style = c.ContainsKey("style") ? (string)c["style"] ?? "" : Group(e),
                    diff = c.ContainsKey("diff") && c["diff"] != null ? (string)c["diff"] : ((string)e["diff"] ?? "Medium"),
                    exact = !c.ContainsKey("exact") || (c["exact"] is bool && (bool)c["exact"]),
                    map = c.ContainsKey("map") && mapNames.Contains((string)c["map"] ?? "") ? (string)c["map"] : "",
                    layout = c.ContainsKey("layout") ? Convert.ToInt32(c["layout"]) : 0,
                    name = c.ContainsKey("name") && c["name"] != null ? c["name"].ToString() : "",
                    text = c.ContainsKey("text") && c["text"] != null ? c["text"].ToString() : "",
                };
                if (c.ContainsKey("player") && c["player"] != null) foreach (var p in (System.Collections.IList)c["player"]) if (p != null) ch.player.Add(p.ToString());
                if (c.ContainsKey("enemies") && c["enemies"] != null)
                    foreach (Dictionary<string, object> x in (System.Collections.IList)c["enemies"])
                    {
                        var en = new Enemy { hero = x.ContainsKey("hero") ? (string)x["hero"] ?? "" : "", rank = x.ContainsKey("rank") ? Convert.ToInt32(x["rank"]) : 2 };
                        if (!heroes.Contains(en.hero)) en.hero = "";   // a hero the data file no longer has: random
                        if (x.ContainsKey("mods") && x["mods"] != null) foreach (var mm in (System.Collections.IList)x["mods"]) if (mm != null) en.mods.Add(mm.ToString());
                        ch.enemies.Add(en);
                    }
                if (ch.enemies.Count == 0) ch.enemies.Add(new Enemy { rank = RANK.ContainsKey(ch.diff) ? RANK[ch.diff] : 2 });
                Choose(ch, false);                     // an old quest: a mission with the right number of enemies (one you picked yourself stays)
                chapters.Add(ch);
            }
            if (chapters.Count == 0) chapters.Add(NewChapter("Medium"));
            ShowList(0);
            MainForm.Instance.Log("Opened " + Path.GetFileName(d.FileName));
        }
        catch (Exception ex) { MessageBox.Show("Couldn't open that file: " + ex.Message); }
    }
}

// ---------------------------------------------------------------- Settings
// ---------------------------------------------------------------- Modifiers (presets for fh_mods)
// Files: <mod>\mod_presets\<name>.json, the same format version.dll's fh_mods save/load uses:
// {"name":..,"modifiers":[{"id":"..","title":"..","level":1-3,"who":"all|players|bots|team1-4|player","player":"..","life":false}]}
class ModsPage : TabPage
{
    const int MAX = 40;
    static readonly string[] WhoText = { "Everyone", "Players", "Bots", "Team 1", "Team 2", "Team 3", "Team 4", "One player (name)" };
    static readonly string[] WhoKey = { "all", "players", "bots", "team1", "team2", "team3", "team4", "player" };
    ListBox lst;
    TextBox tName;
    DataGridView g;
    Label lblCount;
    Dictionary<string, string> titleToId = new Dictionary<string, string>(), idToTitle = new Dictionary<string, string>(), idToDesc = new Dictionary<string, string>();
    List<string> titles = new List<string>();
    bool dirty, filling;

    static string S(Dictionary<string, object> m, string k) { object v; return m.TryGetValue(k, out v) && v != null ? v.ToString() : ""; }

    public ModsPage()
    {
        Text = "Modifiers";
        var D = ArcadeData.Load();
        if (D != null)
        {
            var order = new[] { "Offensive", "Defensive", "Buff", "Special", "Drawback" };
            foreach (var m in D.modifiers.Where(m => !(m.ContainsKey("internal") && m["internal"] is bool && (bool)m["internal"]))
                                         .OrderBy(m => Array.IndexOf(order, S(m, "category"))).ThenBy(m => S(m, "title")))
            {
                string t = S(m, "title"), id = S(m, "id");
                if (t.Length == 0 || titleToId.ContainsKey(t)) continue;
                titles.Add(t); titleToId[t] = id; idToTitle[id] = t; idToDesc[id] = S(m, "category") + ": " + S(m, "desc");
            }
        }

        var left = new Panel { Dock = DockStyle.Left, Width = 230, Padding = new Padding(6) };
        lst = new ListBox { Dock = DockStyle.Fill, IntegralHeight = false };
        lst.SelectedIndexChanged += delegate { if (!filling && lst.SelectedItem != null) Open(lst.SelectedItem.ToString()); };
        var lb = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true };
        lb.Controls.AddRange(new Control[] {
            UI.B("New", delegate { if (AskDiscard()) New(); }),
            UI.B("Delete", delegate { DeletePreset(); }),
            UI.B("Refresh", delegate { RefreshList(null); }) });
        left.Controls.Add(lst);
        left.Controls.Add(lb);
        left.Controls.Add(new Label { Text = "Presets (FHUnchained\\mod_presets)", Dock = DockStyle.Top, Height = 20 });

        var right = new Panel { Dock = DockStyle.Fill, Padding = new Padding(6) };
        var top = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true };
        tName = new TextBox { Width = 220 };
        tName.TextChanged += delegate { if (!filling) dirty = true; };
        lblCount = new Label { AutoSize = true, Margin = new Padding(20, 7, 3, 0) };
        top.Controls.AddRange(new Control[] { UI.L("Preset name:"), tName, lblCount });

        g = new DataGridView { Dock = DockStyle.Fill, AllowUserToAddRows = true, AllowUserToResizeRows = false, RowHeadersWidth = 28,
                               AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.Fill, EditMode = DataGridViewEditMode.EditOnEnter };
        var cMod = new DataGridViewComboBoxColumn { HeaderText = "Modifier", FillWeight = 40, FlatStyle = FlatStyle.Flat };
        cMod.Items.AddRange(titles.ToArray());
        var cLv = new DataGridViewComboBoxColumn { HeaderText = "Level", FillWeight = 10, FlatStyle = FlatStyle.Flat };
        cLv.Items.AddRange("1", "2", "3");
        var cWho = new DataGridViewComboBoxColumn { HeaderText = "For", FillWeight = 24, FlatStyle = FlatStyle.Flat };
        cWho.Items.AddRange(WhoText);
        g.Columns.Add(cMod);
        g.Columns.Add(cLv);
        g.Columns.Add(cWho);
        g.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Player name (for One player)", FillWeight = 24 });
        g.Columns.Add(new DataGridViewCheckBoxColumn { HeaderText = "Until they die", FillWeight = 14 });
        g.DefaultValuesNeeded += (s2, e) => { e.Row.Cells[1].Value = "1"; e.Row.Cells[2].Value = WhoText[0]; e.Row.Cells[4].Value = false; };
        g.CurrentCellDirtyStateChanged += delegate { if (g.IsCurrentCellDirty) g.CommitEdit(DataGridViewDataErrorContexts.Commit); };
        g.CellValueChanged += delegate { if (!filling) { dirty = true; ShowCount(); } };
        g.RowsRemoved += delegate { if (!filling) { dirty = true; ShowCount(); } };
        g.UserAddedRow += delegate { ShowCount(); };
        g.DataError += (s2, e) => { e.ThrowException = false; };
        g.CellToolTipTextNeeded += (s2, e) =>
        {
            if (e.RowIndex < 0 || e.ColumnIndex != 0) return;
            var v = g.Rows[e.RowIndex].Cells[0].Value as string;
            string id, d;
            if (v != null && titleToId.TryGetValue(v, out id) && idToDesc.TryGetValue(id, out d)) e.ToolTipText = d;
        };

        var bottom = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true };
        bottom.Controls.AddRange(new Control[] {
            UI.B("Choose modifiers...", delegate { ChooseMany(); }),
            UI.B("Remove rows", delegate { RemoveRows(); }),
            UI.B("Save", delegate { Save(); }),
            new Label { Width = 30 },
            UI.B("Load in game", delegate { LoadInGame(); }),
            UI.B("Clear in game", delegate { if (MainForm.Instance.Live) MainForm.Instance.Send("fh_mods clear"); else MainForm.Instance.Log("Clear in game needs the game running (Live)."); }),
            UI.B("Show game's list", delegate { if (MainForm.Instance.Live) MainForm.Instance.Send("fh_mods"); else MainForm.Instance.Log("The game is not running."); }) });
        var note = new Label { Dock = DockStyle.Bottom, Height = 64, ForeColor = Color.DimGray, Text =
            "Up to 40 modifiers. \"For\" picks who gets it; \"One player\" uses the in-game name (bots have names too). " +
            "\"Until they die\" takes it off when that fighter dies.\r\n" +
            "Load in game (Live) replaces the game's modifier list. During a match you host it changes for everyone about 1 second later; " +
            "otherwise it applies from the next match. Players who join use the host's list. The game forgets the list when it closes: load the preset again." };
        // many rows at once: choose them (at the left edge, Shift / Ctrl, or drag), then
        var many = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true };
        many.Controls.Add(UI.L("The chosen rows:"));
        foreach (string lv in new[] { "1", "2", "3" }) { string v = lv; var b = UI.B("Level " + v, delegate { SetRows(1, v); }); many.Controls.Add(b); }
        var cAll = new ComboBox { Width = 130, DropDownStyle = ComboBoxStyle.DropDownList, Margin = new Padding(16, 4, 3, 0) };
        cAll.Items.AddRange(WhoText.Take(7).ToArray()); cAll.SelectedIndex = 0;
        many.Controls.Add(cAll);
        many.Controls.Add(UI.B("Give them to these", delegate { SetRows(2, cAll.Text); }));
        chkStory = new CheckBox { Text = "Not in story / arcade", AutoSize = true, Margin = new Padding(30, 7, 3, 0), Checked = !(File.Exists(Paths.OfflineIni) && Ini.Get(Paths.OfflineIni, "mods", "nostory") == "0") };
        chkStory.CheckedChanged += delegate { SetStory(); };
        new ToolTip().SetToolTip(chkStory, "On: the game's modifier list and presets are only for normal matches; the story, the weekly quest and custom quests keep their own modifiers. Saved at once.");
        top.Controls.Add(chkStory);
        chkIcons = new CheckBox { Text = "All icons over the fighters", AutoSize = true, Margin = new Padding(16, 7, 3, 0), Checked = File.Exists(Paths.OfflineIni) && Ini.Get(Paths.OfflineIni, "hud", "all_modifiers") == "1" };
        chkIcons.CheckedChanged += delegate { SetIcons(); };
        new ToolTip().SetToolTip(chkIcons, "The game shows the icons of 4 modifiers over a fighter. On: with more than 4 they take turns, the next 4 every 2.5 seconds. Off: as in the game. Saved at once.");
        top.Controls.Add(chkIcons);
        g.MultiSelect = true;
        right.Controls.Add(g);
        right.Controls.Add(many);
        right.Controls.Add(top);
        right.Controls.Add(note);
        right.Controls.Add(bottom);

        Controls.Add(right);
        Controls.Add(left);
        RefreshList(null);
        New();
    }

    CheckBox chkStory;                           // offline.ini [mods] nostory (fh_mods nostory)
    CheckBox chkIcons;                           // offline.ini [hud] all_modifiers (fh_mods icons)

    void SetIcons()
    {
        Ini.Set(Paths.OfflineIni, "hud", "all_modifiers", chkIcons.Checked ? "1" : "0");
        if (MainForm.Instance.Live) MainForm.Instance.Send("fh_mods icons " + (chkIcons.Checked ? "1" : "0"));
    }

    void SetStory()
    {
        Ini.Set(Paths.OfflineIni, "mods", "nostory", chkStory.Checked ? "1" : "0");
        if (MainForm.Instance.Live) MainForm.Instance.Send("fh_mods nostory " + (chkStory.Checked ? "1" : "0"));
    }

    List<DataGridViewRow> ChosenRows() { return g.SelectedCells.Cast<DataGridViewCell>().Select(c => c.OwningRow).Concat(g.SelectedRows.Cast<DataGridViewRow>()).Distinct().Where(r => !r.IsNewRow).ToList(); }

    void SetRows(int column, string value)
    {
        g.EndEdit();
        foreach (var r in ChosenRows()) r.Cells[column].Value = value;
    }

    // Many modifiers at once, all for the same fighters: the ones these have already are ticked; what is ticked afterwards is what they have.
    void ChooseMany()
    {
        g.EndEdit();
        var extra = new FlowLayoutPanel { AutoSize = true, Padding = new Padding(4) };
        var who = new ComboBox { Width = 150, DropDownStyle = ComboBoxStyle.DropDownList };
        who.Items.AddRange(WhoText);
        who.SelectedIndex = 0;
        var name = new TextBox { Width = 170, Enabled = false };
        var life = new CheckBox { Text = "Until they die", AutoSize = true, Margin = new Padding(12, 7, 3, 0) };
        extra.Controls.AddRange(new Control[] { UI.L("For:"), who, UI.L("Player name:"), name, life });
        var items = titles.Select(t => new ModItem { Id = titleToId[t], Title = t, Kind = idToDesc[titleToId[t]].Split(':')[0], Desc = idToDesc[titleToId[t]].Substring(idToDesc[titleToId[t]].IndexOf(':') + 2) }).ToList();
        Func<DataGridViewRow, bool> theirs = r => !r.IsNewRow && (r.Cells[2].Value as string) == who.Text && (who.SelectedIndex < 7 || string.Equals((r.Cells[3].Value as string ?? "").Trim(), name.Text.Trim(), StringComparison.OrdinalIgnoreCase));
        using (var f = new ModChooser("Choose modifiers", items, MAX, false, MainForm.Instance.Font, extra))
        {
            Action load = delegate
            {
                f.Set(items, false, -1);
                foreach (DataGridViewRow r in g.Rows) if (theirs(r)) { var m = items.FirstOrDefault(x => x.Title == r.Cells[0].Value as string); int lv; if (m != null) f.Set(new[] { m }, true, int.TryParse(r.Cells[1].Value as string, out lv) ? lv : 1); }
                f.Fill();
            };
            who.SelectedIndexChanged += delegate { name.Enabled = who.SelectedIndex == 7; load(); };
            name.Leave += delegate { load(); };
            load();
            if (f.ShowDialog(this) != DialogResult.OK) return;
            foreach (var r in g.Rows.Cast<DataGridViewRow>().Where(theirs).ToList()) g.Rows.Remove(r);
            foreach (var m in f.Picked) g.Rows.Add(m.Title, m.Level.ToString(), who.Text, who.SelectedIndex == 7 ? name.Text.Trim() : "", life.Checked);
        }
        dirty = true;
        ShowCount();
    }

    void RemoveRows()
    {
        g.EndEdit();
        var rows = ChosenRows();
        if (rows.Count == 0 && g.CurrentRow != null && !g.CurrentRow.IsNewRow) rows.Add(g.CurrentRow);
        foreach (var r in rows) g.Rows.Remove(r);
    }

    void ShowCount()
    {
        int n = g.Rows.Cast<DataGridViewRow>().Count(r => !r.IsNewRow);
        lblCount.Text = n + " of " + MAX + " modifiers" + (n > MAX ? ": too many, remove some" : "");
        lblCount.ForeColor = n > MAX ? Color.Firebrick : SystemColors.ControlText;
    }

    void RefreshList(string select)
    {
        filling = true;
        lst.Items.Clear();
        try
        {
            if (Directory.Exists(Paths.Presets))
                foreach (var f in Directory.GetFiles(Paths.Presets, "*.json").OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
                    lst.Items.Add(Path.GetFileNameWithoutExtension(f));
        }
        catch { }
        if (select != null) lst.SelectedItem = lst.Items.Cast<object>().FirstOrDefault(x => string.Equals(x.ToString(), select, StringComparison.OrdinalIgnoreCase));
        filling = false;
    }

    bool AskDiscard()
    {
        if (!dirty) return true;
        return MessageBox.Show("Discard the changes to this preset?", "Modifiers", MessageBoxButtons.YesNo) == DialogResult.Yes;
    }

    void New()
    {
        filling = true;
        tName.Text = "";
        g.Rows.Clear();
        filling = false;
        dirty = false;
        lst.ClearSelected();
        ShowCount();
    }

    static bool NameOk(string n)
    {
        n = n.Trim();
        return n.Length > 0 && n.Length < 60 && n[0] != '.' && n.All(c => char.IsLetterOrDigit(c) && c < 128 || c == ' ' || c == '-' || c == '_' || c == '.');
    }

    void Open(string name)
    {
        if (!AskDiscard()) return;
        string text = Paths.ReadShared(Path.Combine(Paths.Presets, name + ".json"));
        if (text == null) { MainForm.Instance.Log("Could not read preset " + name); return; }
        Dictionary<string, object> j;
        try { j = (Dictionary<string, object>)new JavaScriptSerializer().DeserializeObject(text); }
        catch (Exception ex) { MainForm.Instance.Log("Preset " + name + " is not valid: " + ex.Message); return; }
        filling = true;
        tName.Text = name;
        g.Rows.Clear();
        object mo;
        if (j != null && j.TryGetValue("modifiers", out mo) && mo is System.Collections.IList)
            foreach (var o in (System.Collections.IList)mo)
            {
                var m = o as Dictionary<string, object>;
                if (m == null) continue;
                string id = S(m, "id"), t;
                if (!idToTitle.TryGetValue(id, out t))
                {
                    t = S(m, "title").Length > 0 ? S(m, "title") : "id " + id;
                    if (!titleToId.ContainsKey(t)) { titleToId[t] = id; idToTitle[id] = t; ((DataGridViewComboBoxColumn)g.Columns[0]).Items.Add(t); }
                }
                int lv; int.TryParse(S(m, "level"), out lv);
                int wi = Array.IndexOf(WhoKey, S(m, "who").ToLowerInvariant());
                g.Rows.Add(t, Math.Max(1, Math.Min(3, lv == 0 ? 1 : lv)).ToString(), WhoText[wi < 0 ? 0 : wi], S(m, "player"),
                           S(m, "life").Equals("true", StringComparison.OrdinalIgnoreCase));
            }
        filling = false;
        dirty = false;
        ShowCount();
    }

    // returns the saved name, or null
    string Save()
    {
        g.EndEdit();
        string name = tName.Text.Trim();
        if (!NameOk(name)) { MessageBox.Show("Give the preset a name (letters, numbers, spaces, - and _).", "Modifiers"); return null; }
        var rows = g.Rows.Cast<DataGridViewRow>().Where(r => !r.IsNewRow && r.Cells[0].Value is string).ToList();
        if (rows.Count > MAX) { MessageBox.Show("At most " + MAX + " modifiers.", "Modifiers"); return null; }
        var list = new List<object>();
        foreach (var r in rows)
        {
            string t = (string)r.Cells[0].Value, id;
            if (!titleToId.TryGetValue(t, out id)) continue;
            int wi = Array.IndexOf(WhoText, r.Cells[2].Value as string);
            string who = WhoKey[wi < 0 ? 0 : wi];
            string player = ((r.Cells[3].Value as string) ?? "").Trim().Replace("|", "").Replace(",", "");
            if (who == "player" && player.Length == 0)
            {
                MessageBox.Show("\"" + t + "\" is for one player: type the player's in-game name.", "Modifiers");
                return null;
            }
            var d = new Dictionary<string, object>();
            d["id"] = id;
            d["title"] = t;
            d["level"] = int.Parse((r.Cells[1].Value as string) ?? "1");
            d["who"] = who;
            d["player"] = who == "player" ? player : "";
            d["life"] = r.Cells[4].Value is bool && (bool)r.Cells[4].Value;
            list.Add(d);
        }
        var root = new Dictionary<string, object>();
        root["name"] = name;
        root["modifiers"] = list;
        try
        {
            Directory.CreateDirectory(Paths.Presets);
            File.WriteAllText(Path.Combine(Paths.Presets, name + ".json"), new JavaScriptSerializer().Serialize(root), new UTF8Encoding(false));
        }
        catch (Exception ex) { MessageBox.Show("Could not save: " + ex.Message, "Modifiers"); return null; }
        dirty = false;
        MainForm.Instance.Log("Saved preset " + name + " (" + list.Count + " modifier(s)).");
        RefreshList(name);
        return name;
    }

    void DeletePreset()
    {
        if (lst.SelectedItem == null) return;
        string name = lst.SelectedItem.ToString();
        if (MessageBox.Show("Delete preset \"" + name + "\"?", "Modifiers", MessageBoxButtons.YesNo) != DialogResult.Yes) return;
        try { File.Delete(Path.Combine(Paths.Presets, name + ".json")); } catch { }
        RefreshList(null);
        New();
    }

    void LoadInGame()
    {
        if (!MainForm.Instance.Live) { MainForm.Instance.Log("Load in game needs the game running (Live). The preset file is saved either way."); Save(); return; }
        string name = dirty || lst.SelectedItem == null ? Save() : lst.SelectedItem.ToString();
        if (name == null) return;
        MainForm.Instance.Send("fh_mods load " + name);
    }
}

class SettingsPage : TabPage
{
    TextBox tIp;
    TextBox[] names = new TextBox[4];
    NumericUpDown nMax, nDelay;
    ComboBox cCoop, cStory, cAfk;
    // offline.ini [performance]: key, checkbox text, default
    static readonly string[][] PerfKeys = {
        new[] { "mod_diagnostics", "Mod diagnostics (detail lines in fh_console.log)", "0" },
        new[] { "mod_log", "Mod start-up log (version_proxy.log)", "0" },
        new[] { "game_log", "Game engine log (game_internal.log)", "0" },
        new[] { "telemetry", "Game telemetry (the game's own usage reporting)", "1" },
        new[] { "fast_cloth", "Faster cloth in crowds: more fps in big matches, with the same result (off = the game's own)", "0" },
    };
    CheckBox[] perf = new CheckBox[5];
    TextBox tConKey;
    CheckBox chkConsole;
    string conKey = "default";   // offline.ini [console] key, in version.dll's format (e.g. shift+`)
    ComboBox cMode;              // offline.ini [mods] gamemode (game modes added by mods)
    CheckBox chkSelf;            // offline.ini [mods] selfmods
    CheckBox chkNoNet;           // offline.ini [lan] nonetworkadapter
    CheckBox chkBigAudio;        // offline.ini [sound] bigmatch_audio
    Label lModeDesc;
    List<string[]> modes = new List<string[]>();   // name, description (mods\gamemodes.txt, written by the game)

    // .NET key -> the name version.dll understands (null = not usable / modifier only)
    static string ConKeyName(System.Windows.Forms.Keys k)
    {
        if (k >= System.Windows.Forms.Keys.A && k <= System.Windows.Forms.Keys.Z) return ((char)('a' + (k - System.Windows.Forms.Keys.A))).ToString();
        if (k >= System.Windows.Forms.Keys.D0 && k <= System.Windows.Forms.Keys.D9) return ((char)('0' + (k - System.Windows.Forms.Keys.D0))).ToString();
        if (k >= System.Windows.Forms.Keys.F1 && k <= System.Windows.Forms.Keys.F24) return "f" + (1 + (k - System.Windows.Forms.Keys.F1));
        if (k >= System.Windows.Forms.Keys.NumPad0 && k <= System.Windows.Forms.Keys.NumPad9) return "numpad" + (k - System.Windows.Forms.Keys.NumPad0);
        switch (k)
        {
            case System.Windows.Forms.Keys.Oemtilde: return "`";
            case System.Windows.Forms.Keys.OemMinus: return "-";
            case System.Windows.Forms.Keys.Oemplus: return "=";
            case System.Windows.Forms.Keys.OemOpenBrackets: return "[";
            case System.Windows.Forms.Keys.Oem6: return "]";
            case System.Windows.Forms.Keys.Oem5: return "\\";
            case System.Windows.Forms.Keys.Oem1: return ";";
            case System.Windows.Forms.Keys.Oem7: return "'";
            case System.Windows.Forms.Keys.Oemcomma: return ",";
            case System.Windows.Forms.Keys.OemPeriod: return ".";
            case System.Windows.Forms.Keys.OemQuestion: return "/";
            case System.Windows.Forms.Keys.Insert: return "insert";
            case System.Windows.Forms.Keys.Delete: return "delete";
            case System.Windows.Forms.Keys.Home: return "home";
            case System.Windows.Forms.Keys.End: return "end";
            case System.Windows.Forms.Keys.PageUp: return "pageup";
            case System.Windows.Forms.Keys.PageDown: return "pagedown";
            case System.Windows.Forms.Keys.Pause: return "pause";
            case System.Windows.Forms.Keys.Scroll: return "scrolllock";
            case System.Windows.Forms.Keys.Tab: return "tab";
            case System.Windows.Forms.Keys.Space: return "space";
        }
        return null;
    }

    // "ctrl+shift+`" -> "Ctrl+Shift+`", "default" -> "Default (`)"
    static string ConKeyPretty(string v)
    {
        if (string.IsNullOrEmpty(v) || v == "default") return "Default (`)";
        return string.Join("+", v.Split('+').Select(p => p.Length == 1 ? p.ToUpperInvariant()
            : p.StartsWith("numpad") ? "Num" + p.Substring(6) : char.ToUpperInvariant(p[0]) + p.Substring(1)));
    }

    public SettingsPage()
    {
        Text = "Settings";
        Padding = new Padding(10);
        var flow = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true };

        var g1 = new GroupBox { Text = "offline.ini (applies at the next start)", Width = 700, Height = 275 };
        tIp = new TextBox { Left = 230, Top = 25, Width = 160 };
        g1.Controls.Add(new Label { Text = "LAN address (empty = automatic)", Left = 10, Top = 28, AutoSize = true });
        g1.Controls.Add(tIp);
        g1.Controls.Add(new Label { Text = "e.g. 26.x.x.x to play over Radmin VPN", Left = 400, Top = 28, AutoSize = true, ForeColor = Color.DimGray });
        for (int i = 0; i < 4; i++)
        {
            names[i] = new TextBox { Left = 230, Top = 60 + i * 30, Width = 160, MaxLength = 15 };
            g1.Controls.Add(new Label { Text = i == 0 ? "Player name" : "Split-screen player " + (i + 1), Left = 10, Top = 63 + i * 30, AutoSize = true });
            g1.Controls.Add(names[i]);
        }
        var save = UI.B("Save", delegate { Save(); });
        chkNoNet = new CheckBox { Text = "Start without a network adapter", Left = 10, Top = 182, AutoSize = true };
        g1.Controls.Add(chkNoNet);
        g1.Controls.Add(new Label { Text = "For PCs where every adapter is disabled or unplugged: without it the game stops with the Ethernet cable error.",
                                    Left = 10, Top = 206, Width = 680, AutoSize = false, Height = 18, ForeColor = Color.DimGray });
        save.Left = 560; save.Top = 235;
        g1.Controls.Add(save);
        flow.Controls.Add(g1);

        var gp = new GroupBox { Text = "Performance (applies at the next start)", Width = 700, Height = 216 };
        gp.Controls.Add(new Label { Text = "Unticked = off. Logs off means less writing to disk while you play; turn them on only to report a problem.",
                                    Left = 10, Top = 22, Width = 680, AutoSize = false, Height = 18, ForeColor = Color.DimGray });
        for (int i = 0; i < PerfKeys.Length; i++)
        {
            perf[i] = new CheckBox { Text = PerfKeys[i][1], Left = 10, Top = 45 + i * 26, AutoSize = true };
            gp.Controls.Add(perf[i]);
        }
        var savePerf = UI.B("Save", delegate { Save(); });
        savePerf.Left = 560; savePerf.Top = 171;
        gp.Controls.Add(savePerf);
        flow.Controls.Add(gp);

        var gs = new GroupBox { Text = "Sound (applies at the next start)", Width = 700, Height = 95 };
        chkBigAudio = new CheckBox { Text = "Big match sound", Left = 10, Top = 22, AutoSize = true };
        gs.Controls.Add(chkBigAudio);
        gs.Controls.Add(new Label { Text = "More sound memory and sounds at once, missing sounds are loaded; over 8 fighters the announcer stays quieter. Off = the game's own.",
                                    Left = 10, Top = 48, Width = 680, AutoSize = false, Height = 18, ForeColor = Color.DimGray });
        var saveSound = UI.B("Save", delegate { Save(); });
        saveSound.Left = 560; saveSound.Top = 62;
        gs.Controls.Add(saveSound);
        flow.Controls.Add(gs);

        var gk = new GroupBox { Text = "Console key (the ~ console; default ` is also the quick chat key)", Width = 700, Height = 110 };
        gk.Controls.Add(new Label { Text = "Click the box, then press the key or combo you want (e.g. Shift+`, F10, Insert).",
                                    Left = 10, Top = 22, Width = 680, Height = 18, ForeColor = Color.DimGray });
        tConKey = new TextBox { Left = 10, Top = 48, Width = 200, ReadOnly = true, BackColor = SystemColors.Window, ShortcutsEnabled = false };
        tConKey.PreviewKeyDown += (s, e) => { e.IsInputKey = true; };
        tConKey.KeyDown += (s, e) =>
        {
            e.SuppressKeyPress = true;
            e.Handled = true;
            string k = ConKeyName(e.KeyCode);
            if (k == null) return;   // a modifier alone, or a key the game console can't use
            conKey = (e.Control ? "ctrl+" : "") + (e.Shift ? "shift+" : "") + (e.Alt ? "alt+" : "") + k;
            tConKey.Text = ConKeyPretty(conKey);
        };
        var bDefault = UI.B("Default (`)", delegate { conKey = "default"; tConKey.Text = ConKeyPretty(conKey); });
        bDefault.Left = 220; bDefault.Top = 46;
        chkConsole = new CheckBox { Text = "Allow opening the console", Left = 330, Top = 49, AutoSize = true, Checked = true };
        var bSaveKey = UI.B("Save", delegate
        {
            Save();
            if (MainForm.Instance.Live) MainForm.Instance.Send("fh_console " + (chkConsole.Checked ? "1" : "0"), "fh_consolekey " + conKey);
        });
        bSaveKey.Left = 560; bSaveKey.Top = 46;
        gk.Controls.AddRange(new Control[] { tConKey, bDefault, chkConsole, bSaveKey,
            new Label { Text = "Saved to offline.ini. Applies at the next start, or right away when Live.", Left = 10, Top = 80, AutoSize = true, ForeColor = Color.DimGray } });
        flow.Controls.Add(gk);

        var gm = new GroupBox { Text = "Game mode and modifiers (host; players who join get them)", Width = 700, Height = 160 };
        cMode = new ComboBox { Left = 230, Top = 25, Width = 200, DropDownStyle = ComboBoxStyle.DropDownList };
        lModeDesc = new Label { Left = 10, Top = 55, Width = 680, Height = 18, ForeColor = Color.DimGray };
        cMode.SelectedIndexChanged += delegate {
            int i = cMode.SelectedIndex - 1;
            lModeDesc.Text = i >= 0 && i < modes.Count ? modes[i][1] : "The normal game.";
        };
        var bSendMode = UI.B("Send to game", delegate
        {
            if (!MainForm.Instance.Live) { MessageBox.Show("The game mode is set in the running game (Live): start the game first.", "Game mode"); return; }
            MainForm.Instance.Send("fh_gamemode " + ModeValue());
        });
        bSendMode.Left = 440; bSendMode.Top = 23;
        chkSelf = new CheckBox { Text = "Players in my matches can give themselves modifiers (fh_selfmods)", Left = 10, Top = 85, AutoSize = true };
        var bSaveMode = UI.B("Save", delegate
        {
            Save();
            if (MainForm.Instance.Live) MainForm.Instance.Send("fh_selfmods " + (chkSelf.Checked ? "1" : "0"));
        });
        bSaveMode.Left = 560; bSaveMode.Top = 81;
        gm.Controls.AddRange(new Control[] { new Label { Text = "Game mode (this session)", Left = 10, Top = 28, AutoSize = true }, cMode, bSendMode, lModeDesc, chkSelf, bSaveMode,
            new Label { Text = "Game mode: Live only, for this session; every start begins on the normal game. Modes come from the mods in the mods folder.",
                        Left = 10, Top = 115, Width = 680, Height = 18, ForeColor = Color.DimGray },
            new Label { Text = "fh_selfmods: saved; applies at the next start, or right away when Live.",
                        Left = 10, Top = 133, Width = 680, Height = 18, ForeColor = Color.DimGray } });
        flow.Controls.Add(gm);

        var g2 = new GroupBox { Text = "Match settings (Live only; reset when the game closes)", Width = 700, Height = 207 };
        nMax = new NumericUpDown { Left = 230, Top = 25, Width = 60, Minimum = 0, Maximum = 24 };
        nDelay = new NumericUpDown { Left = 230, Top = 57, Width = 60, Minimum = 0, Maximum = 300 };
        cCoop = UI.Combo(false, "0", "1"); cCoop.Left = 230; cCoop.Top = 89; cCoop.Width = 60; cCoop.SelectedIndex = 0;
        cStory = UI.Combo(false, "0", "1"); cStory.Left = 230; cStory.Top = 121; cStory.Width = 60; cStory.SelectedIndex = 0;
        cAfk = UI.Combo(false, "0", "1"); cAfk.Left = 230; cAfk.Top = 153; cAfk.Width = 60; cAfk.SelectedIndex = 0;
        g2.Controls.AddRange(new Control[] {
            new Label { Text = "Players per team (0 = default)", Left = 10, Top = 28, AutoSize = true }, nMax,
            new Label { Text = "Extra start delay seconds", Left = 10, Top = 60, AutoSize = true }, nDelay,
            new Label { Text = "(not needed for bots: the countdown waits until every bot is in)", Left = 300, Top = 60, AutoSize = true, ForeColor = Color.DimGray },
            new Label { Text = "Arcade LAN co-op (host)", Left = 10, Top = 92, AutoSize = true }, cCoop,
            new Label { Text = "(other PC: CUSTOM MATCH > JOIN MATCH)", Left = 300, Top = 92, AutoSize = true, ForeColor = Color.DimGray },
            new Label { Text = "Story LAN co-op (host)", Left = 10, Top = 124, AutoSize = true }, cStory,
            new Label { Text = "(other PC joins right after you start the mission)", Left = 300, Top = 124, AutoSize = true, ForeColor = Color.DimGray },
            new Label { Text = "Kick for inactivity", Left = 10, Top = 156, AutoSize = true }, cAfk });
        var send = UI.B("Send to game", delegate {
            MainForm.Instance.Send("fh_maxplayers " + nMax.Value, "fh_startdelay " + nDelay.Value,
                                   "fh_arcadecoop " + cCoop.Text, "fh_storycoop " + cStory.Text, "fh_afkkick " + cAfk.Text);
        });
        send.Left = 370; send.Top = 152;
        g2.Controls.Add(send);
        flow.Controls.Add(g2);

        var g4 = new GroupBox { Text = "Delete save (start over)", Width = 700, Height = 95 };
        g4.Controls.Add(new Label { Text = "Removes your offline progress: campaign, profile, faction, emblem, inventory and customization.\r\nThe files go to the Recycle Bin. The game must be closed.",
                                    Left = 10, Top = 22, Width = 680, Height = 34 });
        var bDel = UI.B("Delete save...", delegate { DeleteSave(); });
        bDel.Left = 560; bDel.Top = 57; bDel.ForeColor = Color.DarkRed;
        g4.Controls.Add(bDel);
        flow.Controls.Add(g4);

        Controls.Add(flow);
        Load();
    }

    void DeleteSave()
    {
        if (GameLink.Running()) { MessageBox.Show("Close the game first, then delete the save.", "Delete save"); return; }
        var all = Directory.Exists(Paths.Save) ? Directory.GetFiles(Paths.Save, "*", SearchOption.AllDirectories) : new string[0];
        Func<string, bool> isGear = f => Path.GetFileName(f).StartsWith("gear.ini", StringComparison.OrdinalIgnoreCase);
        if (all.Length == 0) { MessageBox.Show("There is no save to delete.", "Delete save"); return; }
        if (MessageBox.Show("Delete your offline save?\r\n\r\nCampaign progress, profile, faction, emblem, inventory and customization will be removed.",
                            "Delete save", MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
        if (MessageBox.Show("Are you REALLY sure?\r\n\r\nThe game starts over from the beginning (faction choice, prologue).",
                            "Delete save", MessageBoxButtons.YesNo, MessageBoxIcon.Exclamation, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
        bool gearToo = all.Any(isGear) &&
            MessageBox.Show("Also reset your gear settings?\r\n\r\nYes = gear, perks and hero levels set in OfflineTool / fh_gear are removed too.\r\nNo = keep them.",
                            "Delete save", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) == DialogResult.Yes;
        var files = all.Where(f => gearToo || !isGear(f)).ToArray();
        int done = 0, failed = 0;
        foreach (var f in files)
        {
            try
            {
                Microsoft.VisualBasic.FileIO.FileSystem.DeleteFile(f, Microsoft.VisualBasic.FileIO.UIOption.OnlyErrorDialogs,
                                                                  Microsoft.VisualBasic.FileIO.RecycleOption.SendToRecycleBin);
                done++;
            }
            catch { failed++; }
        }
        MainForm.Instance.Log("Delete save: " + done + " file(s) moved to the Recycle Bin" + (failed > 0 ? ", " + failed + " failed" : "") + ".");
        MessageBox.Show(failed == 0 ? "Save deleted. The next start begins fresh." : failed + " file(s) could not be deleted (see the log below).", "Delete save");
    }

    static readonly string[] Keys = { "name", "name2", "name3", "name4" };
    string OldLan { get { return Path.Combine(Paths.Root, "lan.ini"); } }
    string OldPlayer { get { return Path.Combine(Paths.Root, "player.ini"); } }

    // lan.ini has "ip=" without a section; read it the way version.dll does.
    string OldLanIp()
    {
        try
        {
            foreach (var raw in File.ReadAllLines(OldLan))
            {
                string l = raw.Trim();
                if (l.StartsWith("ip", StringComparison.OrdinalIgnoreCase) && l.Contains("="))
                    return new string(l.Substring(l.IndexOf('=') + 1).Trim().TakeWhile(c => char.IsDigit(c) || c == '.').ToArray());
            }
        }
        catch { }
        return "";
    }

    string ModeValue() { int i = cMode.SelectedIndex - 1; return i >= 0 && i < modes.Count ? modes[i][0] : "off"; }

    void LoadModes(string current)
    {
        modes.Clear();
        try
        {
            string f = Path.Combine(Path.Combine(Paths.Root, "mods"), "gamemodes.txt");
            if (File.Exists(f))
                foreach (var raw in File.ReadAllLines(f))
                {
                    if (raw.StartsWith("#") || raw.Trim().Length == 0) continue;
                    var p = raw.Split(new[] { '\t' }, 2);
                    modes.Add(new[] { p[0].Trim(), p.Length > 1 ? p[1].Trim() : "" });
                }
        }
        catch { }
        cMode.Items.Clear();
        cMode.Items.Add("Normal");
        foreach (var m in modes) cMode.Items.Add(m[0]);
        int sel = modes.FindIndex(m => m[0].Equals(current, StringComparison.OrdinalIgnoreCase));
        cMode.SelectedIndex = sel + 1;
    }

    void Load()
    {
        if (File.Exists(Paths.OfflineIni))
        {
            tIp.Text = Ini.Get(Paths.OfflineIni, "lan", "ip");
            for (int i = 0; i < 4; i++) names[i].Text = Ini.Get(Paths.OfflineIni, "player", Keys[i]);
        }
        else
        {   // not made yet (the game makes it at its next start): show the old files' values
            tIp.Text = OldLanIp();
            for (int i = 0; i < 4; i++) names[i].Text = Ini.Get(OldPlayer, "player", Keys[i]);
        }
        for (int i = 0; i < PerfKeys.Length; i++)
        {
            string v = File.Exists(Paths.OfflineIni) ? Ini.Get(Paths.OfflineIni, "performance", PerfKeys[i][0]) : "";
            if (v.Length == 0) v = PerfKeys[i][2];
            perf[i].Checked = v == "1" || v.Equals("on", StringComparison.OrdinalIgnoreCase) || v.Equals("true", StringComparison.OrdinalIgnoreCase);
        }
        string ck = File.Exists(Paths.OfflineIni) ? Ini.Get(Paths.OfflineIni, "console", "key") : "";
        conKey = ck.Length == 0 ? "default" : ck.ToLowerInvariant().Replace(" ", "");
        tConKey.Text = ConKeyPretty(conKey);
        string ce = File.Exists(Paths.OfflineIni) ? Ini.Get(Paths.OfflineIni, "console", "enabled") : "";
        chkConsole.Checked = !(ce == "0" || ce.Equals("off", StringComparison.OrdinalIgnoreCase) ||
                               ce.Equals("false", StringComparison.OrdinalIgnoreCase) || ce.Equals("no", StringComparison.OrdinalIgnoreCase));
        LoadModes("");
        chkSelf.Checked = File.Exists(Paths.OfflineIni) && Ini.Get(Paths.OfflineIni, "mods", "selfmods") == "1";
        string nn = File.Exists(Paths.OfflineIni) ? Ini.Get(Paths.OfflineIni, "lan", "nonetworkadapter") : "";
        chkNoNet.Checked = nn == "1" || nn.Equals("true", StringComparison.OrdinalIgnoreCase) ||
                           nn.Equals("on", StringComparison.OrdinalIgnoreCase) || nn.Equals("yes", StringComparison.OrdinalIgnoreCase);
        chkBigAudio.Checked = SoundKey("bigmatch_audio", "0") == "1";
    }

    // [sound] comparison switches: no UI, but Save keeps what the file has
    static string SoundKey(string key, string def)
    {
        string v = File.Exists(Paths.OfflineIni) ? Ini.Get(Paths.OfflineIni, "sound", key) : "";
        return v == "0" || v == "1" ? v : def;
    }

    // section, key (both in small letters), value of every line
    static List<string[]> Entries(string file)
    {
        var l = new List<string[]>(); string sec = "";
        if (File.Exists(file))
            foreach (var raw in File.ReadAllLines(file))
            {
                string s = raw.Trim(); int i = s.IndexOf('=');
                if (s.StartsWith("[") && s.EndsWith("]")) sec = s.Substring(1, s.Length - 2).ToLowerInvariant();
                else if (i > 0 && s[0] != ';' && s[0] != '#') l.Add(new[] { sec, s.Substring(0, i).Trim().ToLowerInvariant(), s.Substring(i + 1).Trim() });
            }
        return l;
    }

    void Save()
    {
        string ip = tIp.Text.Trim();
        System.Net.IPAddress a;
        if (ip.Length > 0 && (!System.Net.IPAddress.TryParse(ip, out a) || a.AddressFamily != System.Net.Sockets.AddressFamily.InterNetwork))
        { MessageBox.Show("That is not an IPv4 address."); return; }
        // Whole file rewritten (same layout as version.dll makes); the old lan.ini / player.ini become *.old.
        var n = names.Select(t => t.Text.Trim()).ToArray();
        string mixed = File.Exists(Paths.OfflineIni) && Ini.Get(Paths.OfflineIni, "looks", "mixed_armor") == "1" ? "1" : "0";   // (the Mixed looks tab)
        string sPools = SoundKey("pools", "1"), sHooks = SoundKey("hooks", "1");
        var before = Entries(Paths.OfflineIni);
        File.WriteAllText(Paths.OfflineIni,
            "; Offline settings (also editable in OfflineTool.exe). Changes apply at the next start.\r\n" +
            ";\r\n" +
            "; [lan] ip: the IPv4 address this PC tells other players to connect to.\r\n" +
            ";   Empty = automatic (your normal network adapter); e.g. 26.x.x.x for Radmin VPN.\r\n" +
            ";   nonetworkadapter: 1 = the game also starts when every network adapter is disabled or\r\n" +
            ";   unplugged (no \"Ethernet cable\" error). 0 = the game's own check.\r\n" +
            "; [player] names: empty = the game's default (Gamer0, Gamer1, ...); max 15 characters.\r\n" +
            ";   name2..name4 are the extra local players in split screen.\r\n" +
            "; [performance]: 1 = on, 0 = off. Logs off = less disk writing. mod_diagnostics: detail\r\n" +
            ";   lines in fh_console.log. mod_log: version_proxy.log. game_log: game_internal.log.\r\n" +
            ";   telemetry: the game's telemetry (telemetry.ini).\r\n" +
            ";   fast_cloth: 1 = the game's cloth physics (capes, skirts) is worked out faster when many\r\n" +
            ";   fighters are in view, with the same result: more fps in big matches. 0 = the game's own.\r\n" +
            "\r\n[lan]\r\nip=" + ip + "\r\nnonetworkadapter=" + (chkNoNet.Checked ? "1" : "0") + "\r\n\r\n[player]\r\nname=" + n[0] + "\r\nname2=" + n[1] + "\r\nname3=" + n[2] + "\r\nname4=" + n[3] + "\r\n" +
            "\r\n[performance]\r\n" + string.Concat(PerfKeys.Select((k, i) => k[0] + "=" + (perf[i].Checked ? "1" : "0") + "\r\n")) +
            "\r\n[console]\r\n" +
            "; enabled: 1 = the in-game console can be opened, 0 = never opens.\r\n" +
            "; key: default (the ` key, same as quick chat; empty = default too)\r\n" +
            ";   or a combo, e.g. shift+`  ctrl+`  alt+`  f10  insert  ctrl+shift+c\r\n" +
            "enabled=" + (chkConsole.Checked ? "1" : "0") + "\r\n" +
            "key=" + conKey + "\r\n" +
            "\r\n[mods]\r\n" +
            "; selfmods: 1 = players in your matches can give themselves modifiers (fh_selfmods).\r\n" +
            "selfmods=" + (chkSelf.Checked ? "1" : "0") + "\r\n" +
            "; nostory: 1 = the modifier list and presets are for normal matches only, not for story missions and the arcade (Modifiers tab).\r\n" +
            "nostory=" + (Ini.Get(Paths.OfflineIni, "mods", "nostory") == "0" ? "0" : "1") + "\r\n" +
            "\r\n[sound]\r\n" +
            "; bigmatch_audio: 1 = more sound memory (else many fighters stay silent), more copies of a sound at once,\r\n" +
            ";   and missing sounds are loaded; with more than 8 fighters the announcer does not quieten the fight.\r\n" +
            ";   0 = the game's own sound.\r\n" +
            "bigmatch_audio=" + (chkBigAudio.Checked ? "1" : "0") + "\r\n" +
            "; with it on: pools=0 keeps the game's sound memory, hooks=0 leaves out the limits, ducking and sound logs.\r\n" +
            "pools=" + sPools + "\r\n" +
            "hooks=" + sHooks + "\r\n" +
            "\r\n[looks]\r\n" +
            "; mixed_armor: 1 = heroes wear the pieces chosen on the Mixed looks page (save\\mixed_looks.ini). Your\r\n" +
            ";   gear and saves stay as they are. 0 = normal looks.\r\n" +
            "mixed_armor=" + mixed + "\r\n",
            new UTF8Encoding(false));
        var now = Entries(Paths.OfflineIni);                       // what this page doesn't know (the console and other pages save there too) stays
        foreach (var e in before) if (!now.Any(x => x[0] == e[0] && x[1] == e[1])) Ini.Set(Paths.OfflineIni, e[0], e[1], e[2]);
        foreach (var old in new[] { OldLan, OldPlayer })
            try { if (File.Exists(old)) { if (File.Exists(old + ".old")) File.Delete(old + ".old"); File.Move(old, old + ".old"); } } catch { }
        MainForm.Instance.Log("Saved offline.ini; applies at the next start.");
    }
}
