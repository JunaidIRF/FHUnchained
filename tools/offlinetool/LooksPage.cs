// LooksPage.cs: OfflineTool's "Mixed looks" tab: any hero's armour, weapon and hero skin on any hero.
// The looks come from looks_list.txt (the game writes it once: hero|piece|look id|name|picture id|...; hero|slots|part names); the choices are in
// save\mixed_looks.ini, the switch in offline.ini [looks] mixed_armor. Gear and saves are not touched (src\features\mixlooks.c).
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

class LooksPage : TabPage
{
    class Look { public string Id, Name, Id2, Id3; public int No;      // Id2, Id3: a whole weapon's other two parts
        public override string ToString() { return No + ".  " + (Name.Length > 0 ? Name : "look " + Id); } }
    class Hero
    {
        public string Internal, Name;
        public string[] Slots = { "", "", "" };            // what the game calls the three weapon parts
        public List<Look>[] Looks = Enumerable.Range(0, N).Select(i => new List<Look>()).ToArray();
        public override string ToString() { return Name; }
    }
    const int N = 7, Whole = 3;                                 // 3 = a whole weapon: the parts 4-6 at once
    static readonly string[] PieceKeys = { "helm", "chest", "arms", "weapon", "weapon1", "weapon2", "weapon3" };
    static readonly string[] PieceNames = { "Helmet", "Chest", "Arms", "Weapon", "Weapon part 1", "Weapon part 2", "Weapon part 3" };
    const string Normal = "(normal piece)";
    readonly CheckBox chkOn;
    readonly ListBox lst;
    readonly ComboBox[] cHero = new ComboBox[N], cLook = new ComboBox[N];
    readonly Label[] lPiece = new Label[N];
    readonly Label lInfo;
    readonly Button bRead;
    readonly Timer wait = new Timer { Interval = 1000 };
    readonly GroupBox box;
    List<Hero> heroes = new List<Hero>();
    DateTime listTime;
    bool filling;

    static string ListFile { get { return Path.Combine(Paths.Root, "looks_list.txt"); } }
    static string MixIni { get { return Path.Combine(Paths.Save, "mixed_looks.ini"); } }

    public LooksPage()
    {
        Text = "Mixed looks";
        chkOn = new CheckBox { Text = "Mixed looks on: heroes wear the pieces chosen here (off = normal looks, the choices are kept)", AutoSize = true, Location = new Point(12, 12) };
        chkOn.CheckedChanged += delegate { if (!filling) Switch(); };
        lst = new ListBox { Location = new Point(12, 44), Size = new Size(230, 560), IntegralHeight = false, Anchor = AnchorStyles.Left | AnchorStyles.Top | AnchorStyles.Bottom };
        lst.SelectedIndexChanged += delegate { if (!filling) ShowHero(); };
        lst.Format += (s, e) => { var h = e.ListItem as Hero; if (h != null) e.Value = h.Name + (PieceKeys.Any(k => Want(h, k).Length > 0) ? "  *" : ""); };
        lst.FormattingEnabled = true;
        box = new GroupBox { Text = "Pieces", Location = new Point(256, 38), Size = new Size(760, 306) };
        for (int i = 0; i < N; i++)
        {
            int p = i;
            box.Controls.Add(lPiece[i] = new Label { Text = PieceNames[i], AutoSize = true, Location = new Point(12, 30 + 34 * i) });
            cHero[i] = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Location = new Point(170, 26 + 34 * i), Width = 170 };
            cLook[i] = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Location = new Point(348, 26 + 34 * i), Width = 400 };
            cHero[i].SelectedIndexChanged += delegate { if (!filling) HeroPicked(p); };
            cLook[i].SelectedIndexChanged += delegate { if (!filling) LookPicked(p); };
            box.Controls.Add(cHero[i]);
            box.Controls.Add(cLook[i]);
        }
        var bNormal = new Button { Text = "Everything normal", AutoSize = true, Location = new Point(12, 268) };
        bNormal.Click += delegate { var h = lst.SelectedItem as Hero; if (h != null) { for (int i = 0; i < N; i++) Set(h, i, ""); Tell(h.Internal + " off"); ShowHero(); Again(); } };
        box.Controls.Add(bNormal);
        lInfo = new Label { Location = new Point(256, 356), Size = new Size(760, 100) };
        bRead = new Button { Text = "Read the looks from the running game", AutoSize = true, Location = new Point(256, 460) };
        bRead.Click += delegate { if (MainForm.Instance.Send("fh_looks list")) { wait.Tag = 0; wait.Start(); lInfo.Text = "Reading the looks: be in the game's menus (not in a match), it takes a few seconds."; } };
        wait.Tick += delegate
        {
            int n = (int)wait.Tag + 1;
            wait.Tag = n;
            if (File.Exists(ListFile) && File.GetLastWriteTimeUtc(ListFile) != listTime) { wait.Stop(); Fill(); }
            else if (n > 60) { wait.Stop(); lInfo.Text = "Nothing came. Is the game in its menus?"; }
        };
        Controls.AddRange(new Control[] { chkOn, lst, box, lInfo, bRead });
        Enter += delegate { if (!wait.Enabled) Fill(); };
        Fill();
    }

    void Fill()
    {
        var keep = lst.SelectedItem as Hero;
        filling = true;
        chkOn.Checked = File.Exists(Paths.OfflineIni) && Ini.Get(Paths.OfflineIni, "looks", "mixed_armor") == "1";
        if (File.Exists(ListFile) && File.GetLastWriteTimeUtc(ListFile) != listTime)
        {
            var names = new Dictionary<string, string>();
            string gh = Path.Combine(Paths.Root, "gear_heroes.txt");           // index|internal|name|...
            if (File.Exists(gh)) foreach (var f in File.ReadAllLines(gh, Encoding.UTF8).Select(l => l.Split('|')).Where(f => f.Length > 2)) names[f[1]] = f[2].Length > 0 ? f[2] : f[1];
            var by = new Dictionary<string, Hero>();
            var seen = new HashSet<string>();
            foreach (var f in File.ReadAllLines(ListFile, Encoding.UTF8).Select(l => l.Split('|')))
            {
                int p = f.Length > 4 ? Array.IndexOf(PieceKeys, f[1]) : -1;
                bool slots = f.Length > 4 && f[1] == "slots";
                if (!slots) if (p < 0 || (p == Whole && f.Length < 8) || !seen.Add(f[0] + "|" + f[1] + "|" + f[2])) continue;
                Hero h;
                if (!by.TryGetValue(f[0], out h)) { string nm; by[f[0]] = h = new Hero { Internal = f[0], Name = names.TryGetValue(f[0], out nm) ? nm : f[0] }; }
                if (slots) { for (int i = 0; i < 3; i++) h.Slots[i] = f[2 + i]; continue; }
                h.Looks[p].Add(new Look { Id = f[2], Name = f[3], Id2 = p == Whole ? f[6] : null, Id3 = p == Whole ? f[7] : null, No = h.Looks[p].Count + 1 });
            }
            heroes = by.Values.OrderBy(h => h.Name, StringComparer.OrdinalIgnoreCase).ToList();
            listTime = File.GetLastWriteTimeUtc(ListFile);
        }
        lst.Items.Clear();
        lst.Items.AddRange(heroes.ToArray());
        for (int i = 0; i < N; i++) { cHero[i].Items.Clear(); cHero[i].Items.Add(Normal); cHero[i].Items.AddRange(heroes.ToArray()); }
        int at = keep == null ? -1 : heroes.FindIndex(h => h.Internal == keep.Internal);
        if (heroes.Count > 0) lst.SelectedIndex = Math.Max(at, 0);
        filling = false;
        box.Enabled = heroes.Count > 0;
        lInfo.Text = heroes.Count == 0
            ? "The list of looks is read from the game once: start the game, wait for the main menu, then press the button below."
            : "Pictures of every look: in the game, Unchained window > Mixed looks (console: fh_overlay looks).\r\n\r\n" +
              "Gear, perks and saves are not changed. A change shows in the game's Heroes screen and in your next match.";
        bRead.Visible = heroes.Count == 0;
        ShowHero();
    }

    static string Want(Hero h, string piece) { return File.Exists(MixIni) ? Ini.Get(MixIni, h.Internal, piece).Trim() : ""; }

    // Live: the game writes the file too (same value); files only: here
    static void Set(Hero h, int piece, string id) { if (piece != Whole) Ini.Set(MixIni, h.Internal, PieceKeys[piece], id); }
    static void SetWeapon(Hero h, Look l) { Set(h, 4, l == null ? "" : l.Id); Set(h, 5, l == null ? "" : l.Id2); Set(h, 6, l == null ? "" : l.Id3); }
    static void Tell(string rest) { if (MainForm.Instance != null && MainForm.Instance.Live) MainForm.Instance.Send("fh_looks " + rest); }

    void Switch()
    {
        Ini.Set(Paths.OfflineIni, "looks", "mixed_armor", chkOn.Checked ? "1" : "0");
        if (MainForm.Instance.Live) Tell(chkOn.Checked ? "on" : "off");
        else MainForm.Instance.Log("Mixed looks " + (chkOn.Checked ? "on" : "off") + " at the next start.");
    }

    void Again() { filling = true; int i = lst.SelectedIndex; lst.Items.Clear(); lst.Items.AddRange(heroes.ToArray()); lst.SelectedIndex = i; filling = false; }   // the * marks

    void ShowHero()
    {
        var h = lst.SelectedItem as Hero;
        if (h == null) return;
        filling = true;
        box.Text = h.Name;
        for (int p = 0; p < N; p++)
        {
            lPiece[p].Text = p > Whole && h.Slots[p - 4].Length > 0 ? "Weapon: " + h.Slots[p - 4] : PieceNames[p];
            string id = Want(h, PieceKeys[p == Whole ? 4 : p]);
            if (p == Whole)                                      // shown only when the three parts are one weapon
            {
                string b = Want(h, PieceKeys[5]), c = Want(h, PieceKeys[6]);
                if (!heroes.Any(x => x.Looks[p].Any(l => l.Id == id && l.Id2 == b && l.Id3 == c))) id = "";
            }
            var src = id.Length == 0 ? null : heroes.FirstOrDefault(x => x.Looks[p].Any(l => l.Id == id));
            cHero[p].SelectedIndex = src == null ? 0 : heroes.IndexOf(src) + 1;
            FillLooks(p, src);
            if (src != null) cLook[p].SelectedIndex = src.Looks[p].FindIndex(l => l.Id == id);
        }
        filling = false;
    }

    void FillLooks(int p, Hero src)
    {
        cLook[p].Items.Clear();
        if (src != null) cLook[p].Items.AddRange(src.Looks[p].ToArray());
        cLook[p].Enabled = src != null;
    }

    void HeroPicked(int p)
    {
        var h = lst.SelectedItem as Hero;
        var src = cHero[p].SelectedItem as Hero;
        if (h == null) return;
        filling = true;
        FillLooks(p, src);
        if (src != null && cLook[p].Items.Count > 0) cLook[p].SelectedIndex = 0;
        filling = false;
        if (src == null) { if (p == Whole) SetWeapon(h, null); else Set(h, p, ""); Tell(h.Internal + " " + PieceKeys[p] + " off"); if (p >= Whole) ShowHero(); Again(); }
        else LookPicked(p);
    }

    void LookPicked(int p)
    {
        var h = lst.SelectedItem as Hero;
        var l = cLook[p].SelectedItem as Look;
        if (h == null || l == null) return;
        if (l.Name.Contains("(whole hero skin)")) for (int q = 0; q < 3; q++) Set(h, q, "");      // one model: it takes all three pieces (the game sorts it to its own piece)
        if (p == Whole) SetWeapon(h, l); else Set(h, p, l.Id);
        Tell(h.Internal + " " + PieceKeys[p] + " " + l.Id);
        if (p >= Whole) ShowHero();                              // the whole weapon and its parts follow each other
        if (!chkOn.Checked) MainForm.Instance.Log("Chosen, but Mixed looks is off (the box at the top of the tab).");
        Again();
    }
}
