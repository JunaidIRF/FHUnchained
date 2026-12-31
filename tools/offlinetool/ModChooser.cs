// ModChooser.cs: the window that chooses modifiers, for you and the enemies of an arcade chapter and for the Modifiers tab. The strength is four buttons in every row (a click also ticks the row), and a strength or a tick
// for many rows at once: drag over them, or Shift / Ctrl and click, or take a whole kind, then the buttons above the list.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

class ModItem { public string Id, Title, Kind, Desc; public bool On; public int Level; }      // Level: 0 = Auto, 1-3

class ModChooser : Form
{
    static readonly string[] Names = { "Auto", "I", "II", "III" };
    const int USE = 0, TITLE = 1, KIND = 2, LV = 3, DESC = 7;
    readonly List<ModItem> items;
    readonly int max;
    readonly bool auto;                          // the arcade has Auto (the game chooses), a preset hasn't
    public readonly DataGridView Grid;
    readonly TextBox find;
    readonly Label count, picked;
    readonly Font bold;

    public ModChooser(string title, List<ModItem> mods, int maxOn, bool withAuto, Font font, Control extra)
    {
        items = mods; max = maxOn; auto = withAuto;
        Text = title; Width = 940; Height = 700; MinimumSize = new Size(760, 420); StartPosition = FormStartPosition.CenterParent; Font = font; KeyPreview = true; ShowInTaskbar = false; MinimizeBox = false;
        bold = new Font(font, FontStyle.Bold);

        Grid = new DataGridView { Dock = DockStyle.Fill, AllowUserToAddRows = false, AllowUserToDeleteRows = false, AllowUserToResizeRows = false, RowHeadersVisible = false, ReadOnly = true, MultiSelect = true,
                                  SelectionMode = DataGridViewSelectionMode.FullRowSelect, AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.Fill, BackgroundColor = SystemColors.Window, StandardTab = true };
        Grid.Columns.Add(new DataGridViewCheckBoxColumn { HeaderText = "Use", FillWeight = 9 });
        Grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Modifier", FillWeight = 38 });
        Grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Kind", FillWeight = 17 });
        for (int i = 0; i < 4; i++) Grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = i == 0 ? "Strength" : "", FillWeight = i == 0 ? 13 : 8, Visible = auto || i > 0 });
        if (!auto) Grid.Columns[LV + 1].HeaderText = "I - III";
        Grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = "Description", FillWeight = 88 });
        foreach (DataGridViewColumn c in Grid.Columns) c.SortMode = DataGridViewColumnSortMode.NotSortable;
        Grid.CellPainting += PaintCell;
        Grid.CellMouseDown += (s, e) =>
        {
            if (e.RowIndex < 0 || e.Button != MouseButtons.Left || (ModifierKeys & (Keys.Shift | Keys.Control)) != 0) return;
            var m = (ModItem)Grid.Rows[e.RowIndex].Tag;
            if (e.ColumnIndex == USE) Set(new[] { m }, !m.On, -1);
            else if (e.ColumnIndex >= LV && e.ColumnIndex < LV + 4) Set(new[] { m }, true, e.ColumnIndex - LV);
        };
        Grid.CellDoubleClick += (s, e) => { if (e.RowIndex >= 0 && (e.ColumnIndex == TITLE || e.ColumnIndex == KIND || e.ColumnIndex == DESC)) { var m = (ModItem)Grid.Rows[e.RowIndex].Tag; Set(new[] { m }, !m.On, -1); } };
        Grid.KeyDown += (s, e) =>
        {
            int k = e.KeyCode == Keys.D1 || e.KeyCode == Keys.NumPad1 ? 1 : e.KeyCode == Keys.D2 || e.KeyCode == Keys.NumPad2 ? 2 : e.KeyCode == Keys.D3 || e.KeyCode == Keys.NumPad3 ? 3
                  : auto && (e.KeyCode == Keys.D0 || e.KeyCode == Keys.NumPad0) ? 0 : -1;
            if (k >= 0) Set(Chosen(), true, k);
            else if (e.KeyCode == Keys.Space) { var c = Chosen(); Set(c, c.Any(m => !m.On), -1); }
            else return;
            e.Handled = e.SuppressKeyPress = true;
        };

        var top = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Padding = new Padding(4) };
        find = new TextBox { Width = 170 };
        find.TextChanged += delegate { Fill(); };
        top.Controls.AddRange(new Control[] { L("Search:"), find, L("   Choose:"), B("All", delegate { ChooseKind(null); }) });
        foreach (string kind in items.Select(m => m.Kind).Distinct()) { string k = kind; top.Controls.Add(B(k, delegate { ChooseKind(k); })); }
        var bar = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Padding = new Padding(4) };
        bar.Controls.Add(L("The chosen rows:"));
        for (int i = auto ? 0 : 1; i < 4; i++) { int lv = i; var b = B(Names[i], delegate { Set(Chosen(), true, lv); }); b.Width = 60; bar.Controls.Add(b); }
        bar.Controls.Add(L("  "));
        bar.Controls.Add(B("Tick", delegate { Set(Chosen(), true, -1); }));
        bar.Controls.Add(B("Untick", delegate { Set(Chosen(), false, -1); }));
        bar.Controls.Add(B("Untick all", delegate { Set(items, false, -1); }));
        bar.Controls.Add(new Label { Text = "Drag over rows, or Shift / Ctrl and click, to choose more than one.", ForeColor = Color.DimGray, AutoSize = true, Margin = new Padding(12, 8, 3, 0) });

        var bottom = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, FlowDirection = FlowDirection.RightToLeft, Padding = new Padding(6) };
        var ok = new Button { Text = "OK", DialogResult = DialogResult.OK, Width = 90 };
        var cancel = new Button { Text = "Cancel", DialogResult = DialogResult.Cancel, Width = 90 };
        count = new Label { AutoSize = true, Margin = new Padding(3, 8, 20, 0), Font = bold };
        bottom.Controls.AddRange(new Control[] { cancel, ok, count });
        picked = new Label { Dock = DockStyle.Bottom, Height = 52, Padding = new Padding(8, 6, 8, 0), AutoEllipsis = true };
        Controls.Add(Grid); Controls.Add(bar); Controls.Add(top);
        if (extra != null) { extra.Dock = DockStyle.Bottom; Controls.Add(extra); }
        Controls.Add(picked); Controls.Add(bottom);
        AcceptButton = ok; CancelButton = cancel;
        Fill(); Show_();
        Shown += delegate { Grid.ClearSelection(); Grid.Focus(); };
    }

    static Label L(string t) { return new Label { Text = t, AutoSize = true, Margin = new Padding(3, 8, 3, 0) }; }
    static Button B(string t, EventHandler h) { var b = new Button { Text = t, AutoSize = true }; b.Click += h; return b; }

    public IEnumerable<ModItem> Picked { get { return items.Where(m => m.On); } }
    public List<ModItem> Chosen() { return Grid.SelectedRows.Cast<DataGridViewRow>().OrderBy(r => r.Index).Select(r => (ModItem)r.Tag).ToList(); }
    public void ChooseKind(string kind) { Grid.ClearSelection(); foreach (DataGridViewRow r in Grid.Rows) if (kind == null || ((ModItem)r.Tag).Kind == kind) r.Selected = true; Grid.Focus(); }
    public string Search { set { find.Text = value; } }

    // The ticked ones first (as they were when the window or the search was opened: rows don't jump away under the mouse).
    public void Fill()
    {
        string f = find.Text.Trim();
        Grid.Rows.Clear();
        foreach (var m in items.Where(m => f.Length == 0 || (m.Title + " " + m.Kind + " " + m.Desc).IndexOf(f, StringComparison.OrdinalIgnoreCase) >= 0).OrderBy(m => m.On ? 0 : 1))
            Grid.Rows[Grid.Rows.Add(m.On, m.Title, m.Kind, Names[0], Names[1], Names[2], Names[3], m.Desc)].Tag = m;
        Grid.ClearSelection();
    }

    // on / off; level -1 = as it is
    public void Set(IEnumerable<ModItem> which, bool on, int level)
    {
        bool full = false;
        foreach (var m in which.ToList())
        {
            if (on && !m.On && items.Count(x => x.On) >= max) { full = true; continue; }
            m.On = on;
            if (level >= 0) m.Level = level;
            if (on && !auto && m.Level < 1) m.Level = 1;
        }
        foreach (DataGridViewRow r in Grid.Rows) r.Cells[USE].Value = ((ModItem)r.Tag).On;
        Grid.Invalidate();
        Show_();
        if (full) { count.Text = "At most " + max + ": untick one first"; count.ForeColor = Color.Firebrick; }
    }

    void Show_()
    {
        var on = items.Where(m => m.On).ToList();
        count.Text = on.Count + " of " + max + " ticked"; count.ForeColor = SystemColors.ControlText;
        picked.Text = on.Count == 0 ? "Nothing ticked yet." : "Ticked: " + string.Join(", ", on.Select(m => m.Title + " " + Names[m.Level]));
    }

    void PaintCell(object s, DataGridViewCellPaintingEventArgs e)
    {
        if (e.RowIndex < 0 || e.ColumnIndex < LV || e.ColumnIndex >= LV + 4) return;
        var m = (ModItem)Grid.Rows[e.RowIndex].Tag;
        if (m == null) return;
        bool set = m.On && m.Level == e.ColumnIndex - LV;
        e.PaintBackground(e.CellBounds, true);
        var r = e.CellBounds; r.Inflate(-2, -2); r.Width -= 1; r.Height -= 1;
        using (var br = new SolidBrush(set ? Color.FromArgb(40, 110, 190) : SystemColors.Control)) e.Graphics.FillRectangle(br, r);
        using (var pen = new Pen(set ? Color.FromArgb(25, 80, 150) : SystemColors.ControlDark)) e.Graphics.DrawRectangle(pen, r);
        TextRenderer.DrawText(e.Graphics, Names[e.ColumnIndex - LV], set ? bold : Font, r, set ? Color.White : SystemColors.ControlText, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPadding);
        e.Handled = true;
    }
}
