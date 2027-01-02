// MapPage.cs: OfflineTool's "Map editor" tab: the objects of a layout (FHUnchained\maps\<name>.txt: name x y z heading size solid, and tilted back and right) or of the running match, seen from above and as a list.
// The names of all objects are in the program (src\features\prop_table.h, build.bat). The running match: "fh_prop watch" makes the game write maps\_running.txt a few times a second
// (src\features\props.c); changes go back as fh_prop add / move / remove. In the game itself: fh_mapedit.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

class MapPage : TabPage
{
    class Obj
    {
        public int Num;                                      // its number in the running match, 0 = in a layout
        public string Name = "";
        public float X, Y, Z, Heading, Size = 1, Back, Right; public int Link;   // Back, Right: tilted, in degrees
        public int Kind = 1;                                 // 0 only seen, 1 solid, 2 spikes, 3 fire, 4 wall, 5 breaks, 6 to use (fhu_prop_kind)
        public float[] Box;                                  // x0 y0 x1 y1, its own axes, size counted in; null = not known
        public DateTime Sent;                                // changed here just now: the game's answer is older
        public Obj Clone() { var o = (Obj)MemberwiseClone(); o.Num = 0; return o; }
        public string Line() { return string.Format(IC, "{0} {1:0.000} {2:0.000} {3:0.000} {4:0.0} {5:0.000} {6}", Name, X, Y, Z, Heading, Size, Kind) + (Back != 0 || Right != 0 || Link > 0 ? string.Format(IC, " {0:0.0} {1:0.0}", Back, Right) : "") + (Link > 0 ? " " + Link : ""); }
        public string Move() { return string.Format(IC, "fh_prop move {0} {1:0.000} {2:0.000} {3:0.000} {4:0.0} {5:0.000} {6:0.0} {7:0.0}", Num, X, Y, Z, Heading, Size, Back, Right); }
    }
    class Canvas : Panel { public Canvas() { DoubleBuffered = true; ResizeRedraw = true; SetStyle(ControlStyles.Selectable, true); TabStop = true; } }
    static readonly CultureInfo IC = CultureInfo.InvariantCulture;
    static readonly string[] Groups = { "Everything", "Things", "Buildings and walls", "Rocks, ground, water", "Trees and plants", "Lights, fire, smoke, weather", "Traps: spikes and fires", "Ladders", "Backdrops of the maps", "Experimental" };
    static readonly string[] Kinds = { "Only seen", "Solid", "Spikes", "Fire", "Wall", "Breaks", "To use" };
    const string Running = "(the running match)";

    readonly ComboBox cLayout, cGroup, cKind;
    readonly TextBox tFind;
    readonly ListBox lNames;
    readonly DataGridView grid;
    readonly Canvas map;
    readonly Label lInfo;
    readonly Button bSave, bSaveAs, bDelete, bPut, bUndo;
    readonly Timer watch = new Timer { Interval = 400 };
    readonly List<Obj> objs = new List<Obj>();
    readonly List<float[]> starts = new List<float[]>(), fighters = new List<float[]>();       // x y z; x y z team mine heading
    readonly List<string> allNames = new List<string>();
    readonly Stack<string[]> undo = new Stack<string[]>();
    float cx, cy, zoom = 8;                                  // the middle of the picture in metres, pixels for a metre
    bool filling, dirty, seenMap;
    Obj held; PointF grab; Point down; bool panning, moved;
    DateTime asked;

    static string Dir { get { return Path.Combine(Paths.Root, "maps"); } }
    bool Match { get { return (string)cLayout.SelectedItem == Running; } }
    Obj Sel { get { return grid.CurrentRow != null && grid.CurrentRow.Index >= 0 && grid.CurrentRow.Index < objs.Count ? objs[grid.CurrentRow.Index] : null; } }

    public MapPage()
    {
        Text = "Map editor";
        using (var s = typeof(MapPage).Assembly.GetManifestResourceStream("prop_table.h"))
            if (s != null) using (var r = new StreamReader(s)) foreach (Match m in Regex.Matches(r.ReadToEnd(), "\\{ \"(\\w+)\", 0x")) allNames.Add(m.Groups[1].Value);

        var top = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 36, Padding = new Padding(6, 4, 0, 0), WrapContents = false };
        cLayout = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200 };
        cLayout.SelectedIndexChanged += delegate { if (!filling) Open(); };
        cLayout.DropDown += delegate { FillLayouts(); };
        bSave = UI.B("Save", delegate { Save(false); });
        bSaveAs = UI.B("Save as...", delegate { Save(true); });
        bDelete = UI.B("Delete layout", delegate { DeleteLayout(); });
        bPut = UI.B("Put into the running match", delegate { Put(); });
        bUndo = UI.B("Undo", delegate { Undo(); });
        top.Controls.AddRange(new Control[] { UI.L("Layout:"), cLayout, UI.B("New", delegate { New(); }), bSave, bSaveAs, bDelete, bPut, bUndo });

        var left = new Panel { Dock = DockStyle.Left, Width = 250, Padding = new Padding(6, 0, 6, 6) };
        lNames = new ListBox { Dock = DockStyle.Fill, IntegralHeight = false };
        lNames.DoubleClick += delegate { AddObject(cx, cy); };
        tFind = new TextBox { Dock = DockStyle.Top };
        tFind.TextChanged += delegate { FillNames(); };
        cGroup = new ComboBox { Dock = DockStyle.Top, DropDownStyle = ComboBoxStyle.DropDownList };
        cGroup.Items.AddRange(Groups); cGroup.SelectedIndex = 0;
        cGroup.SelectedIndexChanged += delegate { FillNames(); };
        cKind = new ComboBox { Dock = DockStyle.Bottom, DropDownStyle = ComboBoxStyle.DropDownList };
        cKind.Items.AddRange(new object[] { "What it does: as it should", "Only seen", "Solid", "Spikes: deadly to be thrown into", "Fire: burns who stands in it", "Wall: stuns who is thrown at it", "Breaks under who stands on it", "Can be used, as on the maps" });
        cKind.SelectedIndex = 0;
        var bAdd = new Button { Text = "Add it (or double-click)", Dock = DockStyle.Bottom, Height = 28 };
        bAdd.Click += delegate { AddObject(cx, cy); };
        left.Controls.Add(lNames); left.Controls.Add(tFind); left.Controls.Add(cGroup); left.Controls.Add(new Label { Text = "Objects of the game (search):", Dock = DockStyle.Top, Height = 20 });
        left.Controls.Add(cKind); left.Controls.Add(bAdd);

        grid = new DataGridView { Dock = DockStyle.Bottom, Height = 220, AllowUserToAddRows = false, AllowUserToDeleteRows = false, AllowUserToResizeRows = false, RowHeadersVisible = false,
            SelectionMode = DataGridViewSelectionMode.FullRowSelect, MultiSelect = true, BackgroundColor = SystemColors.Window, EditMode = DataGridViewEditMode.EditOnKeystrokeOrF2 };
        foreach (var c in new[] { "Object", "x", "y", "Height", "Turned", "Size" }) grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = c, Width = c == "Object" ? 280 : 75, ReadOnly = c == "Object", SortMode = DataGridViewColumnSortMode.NotSortable });
        var kc = new DataGridViewComboBoxColumn { HeaderText = "What it does", Width = 100, FlatStyle = FlatStyle.Flat, DisplayStyle = DataGridViewComboBoxDisplayStyle.Nothing };
        kc.Items.AddRange(Kinds);
        grid.Columns.Add(kc);
        foreach (var c in new[] { "Tilted back", "Tilted right" }) grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = c, Width = 85, SortMode = DataGridViewColumnSortMode.NotSortable });
        grid.CellEndEdit += (s, e) => Edited(e.RowIndex, e.ColumnIndex);
        grid.CurrentCellDirtyStateChanged += delegate { if (grid.CurrentCell is DataGridViewComboBoxCell && grid.IsCurrentCellDirty) grid.CommitEdit(DataGridViewDataErrorContexts.Commit); };
        grid.CellValueChanged += (s, e) => { if (!filling && e.ColumnIndex == 6) Edited(e.RowIndex, 6); };
        grid.SelectionChanged += delegate { if (!filling) map.Invalidate(); };
        grid.KeyDown += (s, e) => { if (e.KeyCode == Keys.Delete && !grid.IsCurrentCellInEditMode) { Remove(); e.Handled = true; } };

        lInfo = new Label { Dock = DockStyle.Bottom, Height = 52, Text = "", Padding = new Padding(4, 2, 0, 0) };
        map = new Canvas { Dock = DockStyle.Fill, BackColor = Color.FromArgb(28, 32, 36), Cursor = Cursors.Cross };
        map.Paint += (s, e) => Draw(e.Graphics);
        map.MouseDown += MapDown; map.MouseMove += MapMove; map.MouseUp += MapUp; map.MouseWheel += MapWheel;
        map.PreviewKeyDown += (s, e) => { e.IsInputKey = true; };
        map.KeyDown += (s, e) => MapKey(e);
        map.MouseEnter += delegate { if (!grid.IsCurrentCellInEditMode && !tFind.Focused) map.Focus(); };

        Controls.Add(map); Controls.Add(lInfo); Controls.Add(new Splitter { Dock = DockStyle.Bottom }); Controls.Add(grid); Controls.Add(left); Controls.Add(top);
        watch.Tick += delegate { Watch(); };
        Enter += delegate { FillLayouts(); watch.Start(); };
        FillNames(); FillLayouts();
        if (cLayout.Items.Count > 0) cLayout.SelectedIndex = 0;
        watch.Start();
    }

    // ---- names
    static int KindOf(string n)                                      // what the object is by itself, as examples\mapedit has it
    {
        if (n.StartsWith("GP_INT_") && n.Contains("Spike")) return 2;       // the game's own spike traps
        if (n.StartsWith("GP_INT_") && !n.Contains("_Spear") && !n.Contains("Broken") && !n.Contains("Contents") && !n.Contains("Cauldron") && new[] { "Ballista", "Lever", "PitCover" }.Any(n.Contains)) return 6;      // the game's own things to use
        if (n.Contains("BreakableIce")) return 5;                           // the ice of Ice Brawlers
        return n.Contains("GP_INT_") && (n.Contains("FireDamageVolume") || (n.Contains("FirePropagation") && !n.Contains("_Oil"))) ? 3 : 1;             // and its fires
    }
    static bool IsTrap(string n)                                     // the spike traps and fires that do all they do on the maps
    {
        if (n.Contains("GP_INT_FireDamageVolume")) return new[] { "LargeFire", "LargeFire_B", "LargeFire_Village", "MediumFire" }.Any(e => n.EndsWith(e, StringComparison.Ordinal));
        return n.Contains("GP_INT_") && (n.Contains("SpikeWall") || n.Contains("SpikeBarricade")) && !n.Contains("_C_");
    }
    static int GroupOf(string n)                                     // the same groups as in examples\mapedit
    {
        if (IsTrap(n)) return 6;
        if (n.Contains("_INT_N_Ladder") && n.EndsWith("m", StringComparison.Ordinal)) return 7;
        if (n.Contains("GP_INT_") && !n.Contains("FireDamageVisual") && !n.Contains("Loot_Token")) return 9;
        if (n.Contains("_VIS_")) return 8;
        if (new[] { "_LIG_", "_AMB_", "GFX_", "Ashfeld_", "Myre_", "Valkenheim_", "Fire", "Smoke", "Torch", "Light", "Fog", "Candle", "Glow", "Ember" }.Any(n.Contains)) return 5;
        if (n.Contains("_VEG_")) return 4;
        if (new[] { "_ROC_", "_GRD_", "_TER_", "_GRA_", "_WAT_" }.Any(n.Contains)) return 3;
        return new[] { "_STR_", "_ARC_", "_BLD_" }.Any(n.Contains) ? 2 : 1;
    }
    void FillNames()
    {
        var words = tFind.Text.Split(' ').Where(w => w.Length > 0).ToArray();
        lNames.BeginUpdate();
        lNames.Items.Clear();
        lNames.Items.AddRange(allNames.Where(n => (cGroup.SelectedIndex <= 0 || GroupOf(n) == cGroup.SelectedIndex) && words.All(w => n.IndexOf(w, StringComparison.OrdinalIgnoreCase) >= 0)).ToArray<object>());
        if (lNames.Items.Count > 0) lNames.SelectedIndex = 0;
        lNames.EndUpdate();
    }

    // ---- layouts
    void FillLayouts()
    {
        object was = cLayout.SelectedItem;
        filling = true;
        cLayout.Items.Clear();
        cLayout.Items.Add(Running);
        if (Directory.Exists(Dir)) cLayout.Items.AddRange(Directory.GetFiles(Dir, "*.txt").Select(Path.GetFileNameWithoutExtension).Where(n => !n.StartsWith("_")).OrderBy(n => n).ToArray<object>());
        if (was != null && !cLayout.Items.Contains(was)) cLayout.Items.Add(was);
        cLayout.SelectedItem = was ?? (cLayout.Items.Count > 1 ? cLayout.Items[1] : Running);
        filling = false;
    }
    static Obj Parse(string l)
    {
        var f = l.Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
        float x, y, z, h = 0, s = 1;
        if (f.Length < 4 || f[0][0] == '#' || !F(f[1], out x) || !F(f[2], out y) || !F(f[3], out z)) return null;
        if (f.Length > 4) F(f[4], out h);
        if (f.Length > 5) F(f[5], out s);
        float back = 0, right = 0;
        int link = 0;
        if (f.Length > 8) { F(f[7], out back); F(f[8], out right); }
        if (f.Length > 9) int.TryParse(f[9], out link);
        return new Obj { Name = f[0], X = x, Y = y, Z = z, Heading = h, Size = s > 0 ? s : 1, Back = back, Right = right, Link = link, Kind = f.Length > 6 && f[6].Length == 1 && f[6][0] >= '0' && f[6][0] <= '6' ? f[6][0] - '0' : 1 };
    }
    static bool F(string t, out float v) { return float.TryParse(t.Replace(',', '.'), NumberStyles.Float, IC, out v); }
    bool Drop() { return !dirty || Match || MessageBox.Show("Drop the changes that are not saved?", "Map editor", MessageBoxButtons.YesNo) == DialogResult.Yes; }
    string openName;
    void Open()
    {
        if (openName != null && dirty && openName != Running && MessageBox.Show("Drop the changes to " + openName + " that are not saved?", "Map editor", MessageBoxButtons.YesNo) != DialogResult.Yes)
        { filling = true; cLayout.SelectedItem = openName; filling = false; return; }
        openName = (string)cLayout.SelectedItem;
        dirty = false; undo.Clear(); objs.Clear(); starts.Clear(); fighters.Clear(); seenMap = false; asked = DateTime.MinValue;
        string file = Path.Combine(Dir, openName + ".txt");
        if (!Match && File.Exists(file)) objs.AddRange(File.ReadAllLines(file, Encoding.UTF8).Select(l => l.Trim()).Where(l => l.Length > 0).Select(Parse).Where(o => o != null));
        FillGrid(null);
        Middle();
    }
    void New()
    {
        if (!Drop()) return;
        string n = Ask("Name of the new layout:", "");
        if (n == null) return;
        dirty = false;
        if (!cLayout.Items.Contains(n)) cLayout.Items.Add(n);
        cLayout.SelectedItem = n;
    }
    static string Ask(string what, string text)                     // a name for a layout, as the game takes it
    {
        string n = Microsoft.VisualBasic.Interaction.InputBox(what, "Map editor", text).Trim();
        if (n.Length == 0) return null;
        if (n.Length > 40 || n.StartsWith("_") || !n.All(c => c < 128 && (char.IsLetterOrDigit(c) || c == '_' || c == '-'))) { MessageBox.Show("Letters, digits, _ and - only, up to 40.", "Map editor"); return null; }
        return n;
    }
    void Save(bool other)
    {
        string n = other || Match ? Ask("Save as:", Match ? "mymap" : openName) : openName;
        if (n == null) return;
        string file = Path.Combine(Dir, n + ".txt");
        if ((other || Match) && File.Exists(file) && MessageBox.Show(n + " exists already. Write over it?", "Map editor", MessageBoxButtons.YesNo) != DialogResult.Yes) return;
        Directory.CreateDirectory(Dir);
        File.WriteAllLines(file, new[] { "# objects for fh_prop load: name, place (x y z), heading, size, what it does (0 only seen, 1 solid, 2 spikes, 3 fire, 4 wall)" }.Concat(objs.Select(o => o.Line())).ToArray());
        MainForm.Instance.Log("Saved " + objs.Count + " objects: maps\\" + n + ".txt");
        dirty = false;
        if (!Match) { FillLayouts(); if (n != openName) { if (!cLayout.Items.Contains(n)) cLayout.Items.Add(n); cLayout.SelectedItem = n; } }
        ShowInfo();
    }
    void DeleteLayout()
    {
        string file = Path.Combine(Dir, openName + ".txt");
        if (Match || !File.Exists(file) || MessageBox.Show("Delete the layout " + openName + "?", "Map editor", MessageBoxButtons.YesNo) != DialogResult.Yes) return;
        Microsoft.VisualBasic.FileIO.FileSystem.DeleteFile(file, Microsoft.VisualBasic.FileIO.UIOption.OnlyErrorDialogs, Microsoft.VisualBasic.FileIO.RecycleOption.SendToRecycleBin);
        dirty = false;
        cLayout.Items.Remove(openName);
        openName = null;
        cLayout.SelectedIndex = 0;
    }
    void Put()                                                      // a layout into the running match, instead of what is there
    {
        if (Match) return;
        if (dirty || !File.Exists(Path.Combine(Dir, openName + ".txt"))) Save(false);
        if (MainForm.Instance.Send("fh_prop remove all", "fh_prop load " + openName)) lInfo.Text = "Sent. It works only in a match that you host.";
    }

    // ---- the running match
    void Watch()
    {
        if (!Match || !IsHandleCreated || Parent == null || ((TabControl)Parent).SelectedTab != this) return;
        if (!GameLink.Running()) { if (objs.Count > 0 || starts.Count > 0) { objs.Clear(); starts.Clear(); fighters.Clear(); FillGrid(null); } ShowInfo(); return; }
        if ((DateTime.Now - asked).TotalSeconds > 20) { asked = DateTime.Now; GameLink.Send("fh_prop watch 30"); }
        string file = Path.Combine(Dir, "_running.txt");
        if (held != null || grid.IsCurrentCellInEditMode || !File.Exists(file) || (DateTime.UtcNow - File.GetLastWriteTimeUtc(file)).TotalSeconds > 5) { ShowInfo(); return; }
        Take(Paths.ReadShared(file));
    }
    void Take(string text)                                           // what the game wrote about the match
    {
        if (text == null || !text.TrimEnd().EndsWith("end")) return;        // half written
        var now = new List<Obj>();
        starts.Clear(); fighters.Clear();
        foreach (var l in text.Split('\n').Select(x => x.Trim()))
        {
            var f = l.Split(' ');
            float[] v = f.Skip(1).Select(t => { float x; return F(t, out x) ? x : 0; }).ToArray();
            if (f[0] == "start" && v.Length >= 3) starts.Add(v);
            else if (f[0] == "fighter" && v.Length >= 6) fighters.Add(v);
            else if (f[0] == "object" && f.Length >= 13)
            {
                var o = Parse(string.Join(" ", f.Skip(2).Take(7)));
                if (o == null) continue;
                o.Num = (int)v[0];
                if (v.Length > 13) { o.Back = v[12]; o.Right = v[13]; }
                if (v[10] > v[8]) o.Box = new[] { v[8], v[9], v[10], v[11] };
                now.Add(o);
            }
        }
        var was = Sel;
        bool same = now.Count == objs.Count;
        for (int i = 0; i < now.Count; i++)                          // one changed here a moment ago stays as it is here
        {
            var o = objs.FirstOrDefault(x => x.Num == now[i].Num);
            if (o != null && (DateTime.Now - o.Sent).TotalSeconds < 1.5) { o.Box = now[i].Box ?? o.Box; now[i] = o; }
            if (same && (objs[i].Num != now[i].Num || objs[i].Line() != now[i].Line())) same = false;
            else if (same) objs[i].Box = now[i].Box;
        }
        if (!same) { objs.Clear(); objs.AddRange(now); FillGrid(was == null ? null : objs.FirstOrDefault(o => o.Num == was.Num)); }
        if (!seenMap && starts.Count > 0) { seenMap = true; Middle(); }
        map.Invalidate(); ShowInfo();
    }
    void Changed(Obj o)                                              // to the game, or not saved yet
    {
        if (o.Num > 0) { o.Sent = DateTime.Now; GameLink.Send(o.Move()); }
        else dirty = true;
    }

    // ---- changes
    void Remember() { if (!Match) { undo.Push(objs.Select(o => o.Line()).ToArray()); bUndo.Enabled = true; } }
    void Undo()
    {
        if (undo.Count == 0) return;
        int at = grid.CurrentRow == null ? -1 : grid.CurrentRow.Index;
        objs.Clear(); objs.AddRange(undo.Pop().Select(Parse));
        dirty = true;
        FillGrid(at >= 0 && at < objs.Count ? objs[at] : null);
    }
    void AddObject(float x, float y)
    {
        var name = lNames.SelectedItem as string;
        if (name == null) return;
        var near = objs.OrderBy(o => (o.X - x) * (o.X - x) + (o.Y - y) * (o.Y - y)).FirstOrDefault();     // as high as its neighbour, or the start places
        var st = starts.OrderBy(s => (s[0] - x) * (s[0] - x) + (s[1] - y) * (s[1] - y)).FirstOrDefault();
        var me = fighters.FirstOrDefault(f => f[4] > 0);
        if (me != null && x == cx && y == cy) { x = me[0] + 3 * (float)Math.Sin(me[5] * Math.PI / 180); y = me[1] + 3 * (float)Math.Cos(me[5] * Math.PI / 180); }
        var n = new Obj { Name = name, X = x, Y = y, Z = me != null ? me[2] : near != null ? near.Z : st != null ? st[2] : 0, Kind = cKind.SelectedIndex > 0 ? cKind.SelectedIndex - 1 : KindOf(name) };
        if (Match) { MainForm.Instance.Send("fh_prop add " + n.Line()); asked = DateTime.MinValue; return; }
        Remember();
        objs.Add(n); dirty = true;
        FillGrid(n);
    }
    List<Obj> Chosen() { return grid.SelectedRows.Cast<DataGridViewRow>().Where(r => r.Index < objs.Count).Select(r => objs[r.Index]).ToList(); }
    void Remove()
    {
        var c = Chosen();
        if (c.Count == 0) return;
        if (Match) { MainForm.Instance.Send(c.Select(o => "fh_prop remove " + o.Num).ToArray()); return; }
        Remember();
        foreach (var o in c)
        {
            int at = objs.IndexOf(o) + 1;                           // a lever knows its gate by its line
            foreach (var l in objs) if (l.Link == at) l.Link = 0; else if (l.Link > at) l.Link--;
            objs.Remove(o);
        }
        dirty = true;
        FillGrid(null);
    }
    void Copy()
    {
        var c = Chosen().Select(o => o.Clone()).ToList();
        if (c.Count == 0) return;
        foreach (var o in c) { o.X += 1; o.Y += 1; }
        if (Match) { MainForm.Instance.Send(c.Select(o => "fh_prop add " + o.Line()).ToArray()); return; }
        Remember();
        objs.AddRange(c); dirty = true;
        FillGrid(c[0]);
    }
    void Edited(int row, int col)
    {
        if (filling || row < 0 || row >= objs.Count) return;
        var o = objs[row];
        float v;
        if (col == 6)
        {
            int s = Array.IndexOf(Kinds, Convert.ToString(grid[6, row].Value));
            if (s < 0 || s == o.Kind) return;
            if (o.Num > 0) { o.Kind = s; MainForm.Instance.Send("fh_prop remove " + o.Num, "fh_prop add " + o.Line()); return; }      // (a new one: that is said when it is put there)
            Remember(); o.Kind = s; dirty = true;
        }
        else if (F(Convert.ToString(grid[col, row].Value), out v) && Math.Abs(v) < 10000 && (col != 5 || (v >= 0.05f && v <= 20)))
        {
            Remember();
            if (col == 1) o.X = v; else if (col == 2) o.Y = v; else if (col == 3) o.Z = v; else if (col == 4) o.Heading = v; else if (col == 5) o.Size = v; else if (col == 7) o.Back = v; else if (col == 8) o.Right = v;
            Changed(o);
        }
        ShowRow(row); map.Invalidate(); ShowInfo();
    }
    void ShowRow(int i)
    {
        bool f = filling; filling = true;
        var o = objs[i];
        object[] v = { o.Name, o.X.ToString("0.00", IC), o.Y.ToString("0.00", IC), o.Z.ToString("0.00", IC), o.Heading.ToString("0", IC), o.Size.ToString("0.00", IC), Kinds[o.Kind], o.Back.ToString("0", IC), o.Right.ToString("0", IC) };
        for (int c = 0; c < v.Length; c++) grid[c, i].Value = v[c];
        filling = f;
    }
    void FillGrid(Obj sel)
    {
        filling = true;
        grid.Rows.Clear();
        if (objs.Count > 0) grid.Rows.Add(objs.Count);
        for (int i = 0; i < objs.Count; i++) ShowRow(i);
        grid.ClearSelection();
        int at = sel == null ? -1 : objs.IndexOf(sel);
        if (at >= 0) { grid.CurrentCell = grid[0, at]; grid.Rows[at].Selected = true; } else grid.CurrentCell = null;
        filling = false;
        map.Invalidate(); ShowInfo();
    }
    void ShowInfo()
    {
        bSave.Enabled = !Match; bDelete.Enabled = !Match; bPut.Enabled = !Match; bUndo.Enabled = !Match && undo.Count > 0;
        string t = Match && !GameLink.Running() ? "The game is not running."
            : Match && starts.Count == 0 ? "Waiting for a match (you have to host it, alone or on LAN)."
            : objs.Count + " objects" + (dirty && !Match ? ", not saved" : "") + (Match ? ". Round: the fighters (blue: your team), small dots: start places." : ".");
        lInfo.Text = t + "\r\nDrag = move, wheel over the chosen one = turn it (Shift: finely, Ctrl: its size), wheel elsewhere = zoom, right button = shift the map, Del = remove, C = copy, double-click = add here";
    }

    // ---- the map from above: +y is up, as in the game's numbers
    PointF P(float x, float y) { return new PointF(map.Width / 2f + (x - cx) * zoom, map.Height / 2f - (y - cy) * zoom); }
    PointF W(Point p) { return new PointF(cx + (p.X - map.Width / 2f) / zoom, cy - (p.Y - map.Height / 2f) / zoom); }
    void Middle()
    {
        var xs = objs.Select(o => o.X).Concat(starts.Select(s => s[0])).ToList(); var ys = objs.Select(o => o.Y).Concat(starts.Select(s => s[1])).ToList();
        if (xs.Count == 0) { cx = cy = 0; zoom = 8; return; }
        cx = (xs.Min() + xs.Max()) / 2; cy = (ys.Min() + ys.Max()) / 2;
        zoom = Math.Max(1.5f, Math.Min(40, Math.Min(Math.Max(map.Width, 200) / (xs.Max() - xs.Min() + 16), Math.Max(map.Height, 200) / (ys.Max() - ys.Min() + 16))));
        map.Invalidate();
    }
    PointF[] Corners(Obj o)
    {
        float s = 0.5f * o.Size;
        var b = o.Box ?? new[] { -s, -s, s, s };
        double h = o.Heading * Math.PI / 180, c = Math.Cos(h), k = Math.Sin(h);
        return new[] { new[] { b[0], b[1] }, new[] { b[2], b[1] }, new[] { b[2], b[3] }, new[] { b[0], b[3] } }.Select(q => new PointF((float)(o.X + q[0] * c + q[1] * k), (float)(o.Y - q[0] * k + q[1] * c))).ToArray();
    }
    static Color KindColor(int k) { return k == 2 ? Color.FromArgb(215, 95, 95) : k == 3 ? Color.FromArgb(235, 140, 50) : k == 4 ? Color.FromArgb(215, 200, 150) : Color.FromArgb(150, 175, 200); }
    void Draw(Graphics g)
    {
        g.SmoothingMode = SmoothingMode.AntiAlias;
        float step = zoom > 25 ? 1 : zoom > 6 ? 5 : 20;
        PointF a = W(new Point(0, map.Height)), b = W(new Point(map.Width, 0));
        using (var p = new Pen(Color.FromArgb(44, 50, 56)))
        {
            for (float x = (float)Math.Floor(a.X / step) * step; x < b.X; x += step) g.DrawLine(p, P(x, a.Y), P(x, b.Y));
            for (float y = (float)Math.Floor(a.Y / step) * step; y < b.Y; y += step) g.DrawLine(p, P(a.X, y), P(b.X, y));
        }
        foreach (var s in starts) { var p = P(s[0], s[1]); g.FillEllipse(Brushes.DimGray, p.X - 3, p.Y - 3, 6, 6); }
        var chosen = new HashSet<Obj>(Chosen());
        using (var f = new Font("Segoe UI", 8f))
            foreach (var o in objs)
            {
                bool on = chosen.Contains(o);
                var q = Corners(o).Select(c => P(c.X, c.Y)).ToArray();
                using (var br = new SolidBrush(on ? Color.FromArgb(110, 255, 210, 110) : Color.FromArgb(o.Kind == 0 ? 40 : 90, KindColor(o.Kind)))) g.FillPolygon(br, q);
                using (var p = new Pen(on ? Color.FromArgb(255, 220, 140) : KindColor(o.Kind), on ? 2 : 1)) { if (o.Kind == 0) p.DashStyle = DashStyle.Dash; g.DrawPolygon(p, q); }
                var m = P(o.X, o.Y);
                g.FillEllipse(Brushes.White, m.X - 2, m.Y - 2, 4, 4);
                if (on || zoom > 14) g.DrawString(Regex.Replace(o.Name, "^([A-Z0-9]{3}_){1,2}([A-Z]_)?", "").Replace('_', ' '), f, on ? Brushes.Moccasin : Brushes.Silver, m.X + 5, m.Y + 3);
            }
        foreach (var w in fighters)
        {
            var p = P(w[0], w[1]); bool me = w[4] > 0;
            double h = w[5] * Math.PI / 180;
            var br = w[3] > 0 ? Brushes.DeepSkyBlue : Brushes.OrangeRed;
            g.FillEllipse(br, p.X - (me ? 6 : 4), p.Y - (me ? 6 : 4), me ? 12 : 8, me ? 12 : 8);
            g.DrawLine(me ? Pens.White : Pens.Gray, p.X, p.Y, p.X + (float)Math.Sin(h) * 14, p.Y - (float)Math.Cos(h) * 14);
        }
        using (var f = new Font("Segoe UI", 8f)) g.DrawString(step + " m a square", f, Brushes.Gray, 6, map.Height - 18);
    }
    static bool Inside(PointF[] q, PointF p)
    {
        bool r = false;
        for (int i = 0, j = q.Length - 1; i < q.Length; j = i++) if ((q[i].Y > p.Y) != (q[j].Y > p.Y) && p.X < (q[j].X - q[i].X) * (p.Y - q[i].Y) / (q[j].Y - q[i].Y) + q[i].X) r = !r;
        return r;
    }
    Obj At(Point p)
    {
        var w = W(p);
        return objs.Where(o => Inside(Corners(o), w) || (o.X - w.X) * (o.X - w.X) + (o.Y - w.Y) * (o.Y - w.Y) < 64 / zoom / zoom).OrderBy(o => (o.X - w.X) * (o.X - w.X) + (o.Y - w.Y) * (o.Y - w.Y)).FirstOrDefault();
    }
    void MapDown(object s, MouseEventArgs e)
    {
        map.Focus();
        down = e.Location; moved = false;
        if (e.Button == MouseButtons.Right || e.Button == MouseButtons.Middle) { panning = true; return; }
        var o = At(e.Location);
        if (e.Clicks == 2 && o == null) { var w = W(e.Location); AddObject(w.X, w.Y); return; }
        if (o == null) { grid.ClearSelection(); map.Invalidate(); return; }
        int i = objs.IndexOf(o);
        filling = true;
        if ((ModifierKeys & Keys.Control) != 0) grid.Rows[i].Selected = !grid.Rows[i].Selected;
        else if (!grid.Rows[i].Selected) { grid.ClearSelection(); grid.CurrentCell = grid[0, i]; grid.Rows[i].Selected = true; }
        filling = false;
        var at = W(e.Location);
        held = o; grab = new PointF(at.X - o.X, at.Y - o.Y);
        map.Invalidate();
    }
    void MapMove(object s, MouseEventArgs e)
    {
        if (panning) { cx -= (e.X - down.X) / zoom; cy += (e.Y - down.Y) / zoom; down = e.Location; map.Invalidate(); return; }
        if (held == null || (!moved && Math.Abs(e.X - down.X) + Math.Abs(e.Y - down.Y) < 4)) return;
        if (!moved) { Remember(); moved = true; }
        var w = W(e.Location);
        float dx = w.X - grab.X - held.X, dy = w.Y - grab.Y - held.Y;
        foreach (var o in Chosen()) { o.X += dx; o.Y += dy; ShowRow(objs.IndexOf(o)); if (o.Num == 0) dirty = true; }
        map.Invalidate();
    }
    void MapUp(object s, MouseEventArgs e)
    {
        panning = false;
        if (held != null && moved)
        {
            var c = Chosen();
            if (Match) { foreach (var o in c) o.Sent = DateTime.Now; GameLink.Send(c.Select(o => o.Move()).ToArray()); }
        }
        held = null; ShowInfo();
    }
    void MapWheel(object s, MouseEventArgs e)
    {
        var o = At(e.Location);
        int n = Math.Sign(e.Delta);
        if (o != null && Chosen().Contains(o))
        {
            Remember();
            if ((ModifierKeys & Keys.Control) != 0) o.Size = Math.Max(0.05f, Math.Min(20, o.Size * (n > 0 ? 1.1f : 1 / 1.1f)));
            else o.Heading = ((o.Heading + n * ((ModifierKeys & Keys.Shift) != 0 ? 1 : 15)) % 360 + 360) % 360;
            Changed(o); ShowRow(objs.IndexOf(o)); ShowInfo();
        }
        else { var w = W(e.Location); zoom = Math.Max(0.5f, Math.Min(120, zoom * (n > 0 ? 1.2f : 1 / 1.2f))); var v = W(e.Location); cx += w.X - v.X; cy += w.Y - v.Y; }
        map.Invalidate();
    }
    void MapKey(KeyEventArgs e)
    {
        float d = e.Shift ? 1 : 0.1f, dx = e.KeyCode == Keys.Left ? -d : e.KeyCode == Keys.Right ? d : 0, dy = e.KeyCode == Keys.Down ? -d : e.KeyCode == Keys.Up ? d : 0, dz = e.KeyCode == Keys.PageUp ? d : e.KeyCode == Keys.PageDown ? -d : 0;
        if (e.KeyCode == Keys.Delete) Remove();
        else if (e.KeyCode == Keys.C && !e.Control) Copy();
        else if (e.KeyCode == Keys.Z && e.Control) Undo();
        else if (dx != 0 || dy != 0 || dz != 0) { Remember(); foreach (var o in Chosen()) { o.X += dx; o.Y += dy; o.Z += dz; Changed(o); ShowRow(objs.IndexOf(o)); } map.Invalidate(); ShowInfo(); }
        else return;
        e.Handled = true;
    }
}
