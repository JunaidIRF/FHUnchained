// GearGen: builds <mod folder>\gear_items.json, gear_state.json and gear_heroes.txt
// from <mod folder>\save\gear.ini. C# port of an older Python script (same rules,
// same output), so nothing needs Python. Run as:
//   OfflineTool.exe --gen-gear [--adopt <hero> | --unequip <hero>] [--report <file>]
// launch_offline.bat runs it at every start; version.dll runs it after fh_gear changes.
//
// Online, gear is a Bazaar inventory item: "itemId" = a catalog Gear template
// (hero + slot + rarity) and "obj" = {visual, perkBundle, perks, overcraft,
// overcraftCap, progression} (parser FUN_1409589a8). Rules found in game:
//   - level = sum over the piece's perks of min(currentCraftingStep, maxCraftingStep)
//     (FUN_14095a600), 0..5; a Legendary piece shows 25 + level;
//   - steps above a perk's max are overcraft (0..4 for Legendary);
//   - perk points = bundle maxPoints - 20 at full crafting, -20 per missing step,
//     +10 per overcraft step, at most 2 overcraft steps per perk;
//   - a perk is active at 600 points (Setting_Gear perkActivationThreshold).
// Hero progression = Estate_Progression_<hero> item whose id equals its catalog itemId;
// obj.progression = reputation * 20 + (level - 1); obj.data.looted_visuals unlocks looks.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;

// ---------------------------------------------------------------- minimal JSON (keeps key order and number text)
class JNum { public readonly string Raw; public JNum(string raw) { Raw = raw; } public override string ToString() { return Raw; } }

class JObj
{
    public readonly List<string> Keys = new List<string>();
    readonly Dictionary<string, object> map = new Dictionary<string, object>();
    public object this[string k]
    {
        get { object v; return map.TryGetValue(k, out v) ? v : null; }
        set { if (!map.ContainsKey(k)) Keys.Add(k); map[k] = value; }
    }
    public bool Has(string k) { return map.ContainsKey(k); }
    public int Count { get { return Keys.Count; } }
    public IEnumerable<KeyValuePair<string, object>> Items { get { foreach (var k in Keys) yield return new KeyValuePair<string, object>(k, map[k]); } }
    public JObj Obj(string k) { return this[k] as JObj; }
    public string Str(string k) { var v = this[k]; return v == null ? null : v.ToString(); }
}

static class Json
{
    public static object Parse(string s)
    {
        int i = 0;
        if (s.Length > 0 && s[0] == '\uFEFF') i = 1;
        return Val(s, ref i);
    }

    static void Ws(string s, ref int i) { while (i < s.Length && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++; }

    static object Val(string s, ref int i)
    {
        Ws(s, ref i);
        char c = s[i];
        if (c == '{')
        {
            i++;
            var o = new JObj();
            Ws(s, ref i);
            if (s[i] == '}') { i++; return o; }
            while (true)
            {
                Ws(s, ref i);
                string k = Str(s, ref i);
                Ws(s, ref i);
                if (s[i] != ':') throw new FormatException("':' expected at " + i);
                i++;
                o[k] = Val(s, ref i);
                Ws(s, ref i);
                if (s[i] == ',') { i++; continue; }
                if (s[i] != '}') throw new FormatException("'}' expected at " + i);
                i++;
                return o;
            }
        }
        if (c == '[')
        {
            i++;
            var l = new List<object>();
            Ws(s, ref i);
            if (s[i] == ']') { i++; return l; }
            while (true)
            {
                l.Add(Val(s, ref i));
                Ws(s, ref i);
                if (s[i] == ',') { i++; continue; }
                if (s[i] != ']') throw new FormatException("']' expected at " + i);
                i++;
                return l;
            }
        }
        if (c == '"') return Str(s, ref i);
        if (string.CompareOrdinal(s, i, "true", 0, 4) == 0) { i += 4; return true; }
        if (string.CompareOrdinal(s, i, "false", 0, 5) == 0) { i += 5; return false; }
        if (string.CompareOrdinal(s, i, "null", 0, 4) == 0) { i += 4; return null; }
        int st = i;
        while (i < s.Length && "+-0123456789.eE".IndexOf(s[i]) >= 0) i++;
        if (i == st) throw new FormatException("value expected at " + i);
        return new JNum(s.Substring(st, i - st));
    }

    static string Str(string s, ref int i)
    {
        if (s[i] != '"') throw new FormatException("string expected at " + i);
        i++;
        var sb = new StringBuilder();
        while (true)
        {
            char c = s[i++];
            if (c == '"') return sb.ToString();
            if (c != '\\') { sb.Append(c); continue; }
            char e = s[i++];
            switch (e)
            {
                case 'n': sb.Append('\n'); break;
                case 'r': sb.Append('\r'); break;
                case 't': sb.Append('\t'); break;
                case 'b': sb.Append('\b'); break;
                case 'f': sb.Append('\f'); break;
                case 'u': sb.Append((char)int.Parse(s.Substring(i, 4), NumberStyles.HexNumber)); i += 4; break;
                default: sb.Append(e); break;
            }
        }
    }

    // Python json.dumps(..., separators=(',', ':')) with ensure_ascii.
    public static string Dump(object v) { var sb = new StringBuilder(); W(sb, v, -1, 0); return sb.ToString(); }

    // Python json.dump(..., indent=n).
    public static string Pretty(object v, int indent) { var sb = new StringBuilder(); W(sb, v, indent, 0); return sb.ToString(); }

    static void W(StringBuilder sb, object v, int indent, int level)
    {
        if (v == null) sb.Append("null");
        else if (v is string) Q(sb, (string)v);
        else if (v is JNum) sb.Append(((JNum)v).Raw);
        else if (v is bool) sb.Append((bool)v ? "true" : "false");
        else if (v is int || v is long) sb.Append(Convert.ToInt64(v).ToString(CultureInfo.InvariantCulture));
        else if (v is JObj)
        {
            var o = (JObj)v;
            if (o.Count == 0) { sb.Append("{}"); return; }
            sb.Append('{');
            bool first = true;
            foreach (var kv in o.Items)
            {
                if (!first) sb.Append(',');
                first = false;
                if (indent >= 0) { sb.Append('\n'); sb.Append(' ', indent * (level + 1)); }
                Q(sb, kv.Key);
                sb.Append(indent >= 0 ? ": " : ":");
                W(sb, kv.Value, indent, level + 1);
            }
            if (indent >= 0) { sb.Append('\n'); sb.Append(' ', indent * level); }
            sb.Append('}');
        }
        else if (v is IList)
        {
            var l = (IList)v;
            if (l.Count == 0) { sb.Append("[]"); return; }
            sb.Append('[');
            for (int k = 0; k < l.Count; k++)
            {
                if (k > 0) sb.Append(',');
                if (indent >= 0) { sb.Append('\n'); sb.Append(' ', indent * (level + 1)); }
                W(sb, l[k], indent, level + 1);
            }
            if (indent >= 0) { sb.Append('\n'); sb.Append(' ', indent * level); }
            sb.Append(']');
        }
        else Q(sb, v.ToString());
    }

    static void Q(StringBuilder sb, string s)
    {
        sb.Append('"');
        foreach (char c in s)
        {
            switch (c)
            {
                case '"': sb.Append("\\\""); break;
                case '\\': sb.Append("\\\\"); break;
                case '\n': sb.Append("\\n"); break;
                case '\r': sb.Append("\\r"); break;
                case '\t': sb.Append("\\t"); break;
                case '\b': sb.Append("\\b"); break;
                case '\f': sb.Append("\\f"); break;
                default:
                    if (c < 0x20 || c > 0x7e) sb.Append("\\u").Append(((int)c).ToString("x4"));
                    else sb.Append(c);
                    break;
            }
        }
        sb.Append('"');
    }
}

// ---------------------------------------------------------------- gear.ini (Python configparser rules)
class GearIni
{
    // Section name as written -> merged options (lower-case keys), in file order.
    public readonly List<KeyValuePair<string, Dictionary<string, string>>> Sections = new List<KeyValuePair<string, Dictionary<string, string>>>();

    public static GearIni Read(string path)
    {
        var ini = new GearIni();
        var byName = new Dictionary<string, Dictionary<string, string>>();
        Dictionary<string, string> cur = null;
        string optname = null;
        int indentLevel = 0;
        string text = File.ReadAllText(path, new UTF8Encoding(false));
        if (text.Length > 0 && text[0] == '\uFEFF') text = text.Substring(1);
        foreach (var raw in text.Replace("\r\n", "\n").Replace('\r', '\n').Split('\n'))
        {
            string line = raw;
            // inline comments: ';' or '#' at the line start or after whitespace
            int commentStart = -1;
            for (int k = 0; k < line.Length; k++)
                if ((line[k] == ';' || line[k] == '#') && (k == 0 || char.IsWhiteSpace(line[k - 1]))) { commentStart = k; break; }
            string trimmed = line.Trim();
            if (trimmed.StartsWith("#") || trimmed.StartsWith(";")) commentStart = 0;
            string value = (commentStart >= 0 ? line.Substring(0, commentStart) : line).Trim();
            if (value.Length == 0) continue;
            int indent = 0;
            while (indent < line.Length && char.IsWhiteSpace(line[indent])) indent++;
            if (cur != null && optname != null && indent > indentLevel)
            {
                cur[optname] = cur[optname] + "\n" + value;
                continue;
            }
            indentLevel = indent;
            if (value.Length >= 2 && value[0] == '[' && value.EndsWith("]"))
            {
                string name = value.Substring(1, value.Length - 2);
                if (!byName.TryGetValue(name, out cur))
                {
                    cur = new Dictionary<string, string>();
                    byName[name] = cur;
                    ini.Sections.Add(new KeyValuePair<string, Dictionary<string, string>>(name, cur));
                }
                optname = null;
                continue;
            }
            if (cur == null) throw new Exception("gear.ini: line before the first [section]: " + value);
            int eq = value.IndexOf('='), co = value.IndexOf(':');
            int d = eq < 0 ? co : co < 0 ? eq : Math.Min(eq, co);
            if (d < 0) { optname = null; continue; }
            optname = value.Substring(0, d).TrimEnd().ToLowerInvariant();
            cur[optname] = value.Substring(d + 1).Trim();
        }
        return ini;
    }

    public Dictionary<string, string> Get(string name)
    {
        foreach (var s in Sections) if (s.Key == name) return s.Value;
        return null;
    }
}

// ---------------------------------------------------------------- the generator
static class GearGen
{
    static string Root, Analysis, OutPath, StatePath, HeroesPath, IniPath, EquipPath, SavePath;
    const int LegendaryBase = 25;
    const int OcPerPerk = 2;
    const int MaxReputation = 99, MaxHeroLevel = 20, MaxPieces = 30;
    const string Cache = @"C:\ProgramData\For Honor Data\download\bazaar\public";
    static readonly string[] Slots = { "Slot_Head", "Slot_Arms", "Slot_Body", "Slot_Weapon1", "Slot_Weapon2", "Slot_Weapon3" };
    static readonly string[][] Pieces = { new[] { "helm", "Slot_Head" }, new[] { "arms", "Slot_Arms" }, new[] { "chest", "Slot_Body" },
                                          new[] { "weapon1", "Slot_Weapon1" }, new[] { "weapon2", "Slot_Weapon2" }, new[] { "weapon3", "Slot_Weapon3" } };
    static readonly string[] Rarities = { "Basic", "Advanced", "Heroic", "Epic", "Legendary" };
    static readonly string[][] Defaults = { new[] { "rarity", "Legendary" }, new[] { "level", "max" }, new[] { "overcraft", "max" }, new[] { "perks", "auto" },
                                            new[] { "look", "1" }, new[] { "reputation", "10" }, new[] { "hero_level", "max" } };

    // Internal hero id -> name in game ("?" = not confirmed).
    static readonly string[][] NamesList = {
        new[] { "KnightChampion", "Warden" }, new[] { "KnightTank", "Conqueror" }, new[] { "KnightAssassin", "Peacekeeper" },
        new[] { "KnightHybrid", "Lawbringer" }, new[] { "KnightDLC1Centurion", "Centurion" }, new[] { "KnightDLC2Gladiator", "Gladiator" },
        new[] { "KnightH023Darkwarden", "Black Prior" }, new[] { "KnightH027Warmonger", "Warmonger" }, new[] { "KnightH028Gryphon", "Gryphon" },
        new[] { "VikingChampion", "Raider" }, new[] { "VikingTank", "Warlord" }, new[] { "VikingAssassin", "Berserker" },
        new[] { "VikingHybrid", "Valkyrie" }, new[] { "VikingDLC2Highlander", "Highlander" }, new[] { "VikingDLC3Huntress", "Shaman" },
        new[] { "VikingH025Zealot", "Jormungandr" }, new[] { "VikingH034Varangian", "Varangian Guard" },
        new[] { "SamuraiChampion", "Kensei" }, new[] { "SamuraiTank", "Shugoki" }, new[] { "SamuraiAssassin", "Orochi" },
        new[] { "SamuraiHybrid", "Nobushi" }, new[] { "SamuraiDLC1Ninja", "Shinobi" }, new[] { "SamuraiDLC3Ronin", "Aramusha" },
        new[] { "SamuraiH024Manslayer", "Hitokiri" }, new[] { "SamuraiH029Faceless", "Kyoshin" },
        new[] { "ChineseDLC4General", "Tiandi" }, new[] { "ChineseDLC4Shaolin", "Shaolin" },
        new[] { "ChineseDLC5Bodyguard", "Nuxia" }, new[] { "ChineseDLC5OldMaster", "Jiang Jun" }, new[] { "ChineseH026Betrayer", "Zhanhu" },
        new[] { "OutlandersH030PirateQueen", "Pirate" }, new[] { "OutlandersH031Medjay", "Medjay" }, new[] { "OutlandersH032Gazelle", "Afeera" },
        new[] { "OutlandersH033Aztec", "Ocelotl" }, new[] { "OutlandersH036Mongol", "Khatun" },
        new[] { "SamuraiH035Benkei", "Sohei" }, new[] { "SamuraiH039Brawler", "Arakure" }, new[] { "OutlandersH037Fencer", "Virtuosa" }, new[] { "ChineseH038Titan", "Juren" },
    };
    static readonly Dictionary<string, string> Names = NamesList.ToDictionary(p => p[0], p => p[1]);

    const string DefaultIni =
"; Offline gear and hero progression. Edit, save, restart the game, or use the\n" +
"; fh_gear console command in game (it edits this file for you).\n" +
";\n" +
"; Only heroes that have a section here get gear and progression; every other\n" +
"; hero stays fresh (reputation 0, level 1). [all] enabled = 1 switches every hero on.\n" +
"; Hero sections use the name in game or the internal name (list at the bottom),\n" +
"; e.g. [Warden] or [KnightChampion]. A hero section overrides [all].\n" +
";\n" +
";   rarity     = Basic | Advanced | Heroic | Epic | Legendary\n" +
";   level      = 0-5 | max     gear crafting level (Legendary shows 25 + level, 30 = top)\n" +
";   overcraft  = 0-4 | max     extra steps on top (Legendary only, the diamonds)\n" +
";   perks      = auto | up to 3 perk numbers 1-7 = the perk rows on the gear screen,\n" +
";                top to bottom, e.g. 1,4,6; add a value to aim a perk at it: 1:700,4:600,6\n" +
";                (no value = as high as possible). Not every 3 can all reach 600 (the game's\n" +
";                perk bundles decide); gear_report.txt (mod folder) shows the result.\n" +
";   look       = 1-n | max     which look each piece uses\n" +
";   gearlevel  = 25-30         level number shown on each piece (Legendary)\n" +
";   gearscore  = 150-180       total shown under the hero's name, spread over the pieces (Legendary)\n" +
";   reputation = 0-99 | max    hero reputation\n" +
";   hero_level = 1-20 | max    hero level within that reputation\n" +
";   enabled    = 0 | 1         0 = hero back to fresh (keeps the section)\n" +
";   currency   = amount        ([all] only) steel, salvage and other currencies you have (0 = off)\n" +
";\n" +
"; One piece only: put the piece name before the setting:\n" +
";   helm.look = 7   chest.level = 3   arms.rarity = Epic   weapon1.overcraft = 0\n" +
";   (pieces: helm, chest, arms, weapon1, weapon2, weapon3)\n" +
";   helm.perks = 1,4   this piece's 2 perks (perk rows); the first gets the bigger value\n" +
";                      (290) when the game has such a bundle. gear_report.txt shows the points.\n" +
";\n" +
"; More than one of each part, to choose from on the gear screen:\n" +
";   pieces = 4         4 of each part (1-30); one part only: helm.pieces = 4\n" +
";   helm.2.look = 7    the second helm; also level, rarity, overcraft, gearlevel, perks\n" +
";                      (not set: as the first one, with the look of its number)\n" +
";\n" +
";   dev_gear   = 0 | 1   ([all] only) 1 = also the dev 'Generate All Gear Locally' pieces\n" +
";                      (every look as a level 1 Common piece, all heroes)\n" +
"\n" +
"[all]\n" +
"enabled = 0\n" +
"rarity = Legendary\n" +
"level = max\n" +
"overcraft = max\n" +
"perks = auto\n" +
"look = 1\n" +
"reputation = 10\n" +
"hero_level = max\n" +
"currency = 999999\n" +
"dev_gear = 1\n" +
"\n" +
"; Example:\n" +
"; [Warden]\n" +
"; perks = 1,2,4\n" +
"; helm.look = 7\n" +
"\n";

    static StringBuilder log = new StringBuilder();
    static void Print(string s) { log.Append(s).Append('\n'); }

    // ------------------------------------------------ entry point
    public static int Run(string root, string[] args)
    {
        string report = null, adoptHero = null, unequipHero = null;
        for (int i = 0; i < args.Length; i++)
        {
            if (args[i] == "--report" && i + 1 < args.Length) report = args[++i];
            else if (args[i] == "--adopt" && i + 1 < args.Length) adoptHero = args[++i];
            else if (args[i] == "--unequip" && i + 1 < args.Length) unequipHero = args[++i];
        }
        int code = 0;
        try { Generate(root, adoptHero, unequipHero); }
        catch (Exception ex) { Print("gear generator error: " + ex.Message); code = 1; }
        string text = log.ToString();
        if (report != null) { try { File.WriteAllText(report, text, new UTF8Encoding(false)); } catch { code = code == 0 ? 2 : code; } }
        try { Console.Out.Write(text); Console.Out.Flush(); } catch { }
        return code;
    }

    // ------------------------------------------------ helpers
    static object Load(string name)
    {
        foreach (var p in new[] { Path.Combine(Analysis, name + ".json.dat"), Path.Combine(Cache, name + ".json") })
            if (File.Exists(p)) return Json.Parse(File.ReadAllText(p, Encoding.UTF8));
        throw new Exception("missing " + name + " data (looked in analysis\\ and the Bazaar cache)");
    }

    static int Clamp(int v, int lo, int hi) { return Math.Max(lo, Math.Min(hi, v)); }

    // Splits total into whole parts proportional to weights (largest remainders first, stable).
    static int[] Spread(int total, IList<int> weights)
    {
        int n = weights.Count;
        if (n == 0 || total <= 0) return new int[n];
        double sum = weights.Sum();
        var raw = weights.Select(w => (double)total * w / sum).ToArray();
        var parts = raw.Select(r => (int)r).ToArray();
        int extra = total - parts.Sum();
        var order = Enumerable.Range(0, n).OrderByDescending(i => raw[i] - parts[i]).Take(extra).ToList();
        foreach (var i in order) parts[i]++;
        return parts;
    }

    static string PyRepr(string s) { return s == null ? "None" : "'" + s.Replace("\\", "\\\\").Replace("'", "\\'") + "'"; }
    static string PyStr(string s) { return s ?? "None"; }

    // Python int(): optional sign, digits, surrounding spaces already stripped.
    static bool PyInt(string v, out long r)
    {
        return long.TryParse(v, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out r);
    }

    static int Num(string value, int lo, int hi, int maxval, List<string> warn, string key)
    {
        string v = PyStr(value).Trim().ToLowerInvariant();
        if (v == "max") return maxval;
        long r;
        if (PyInt(v, out r)) return (int)Math.Max(lo, Math.Min(hi, r));
        warn.Add(key + "=" + PyRepr(value) + " is not a number");
        return maxval;
    }

    static string Capitalize(string s) { return s.Length == 0 ? s : s.Substring(0, 1).ToUpperInvariant() + s.Substring(1).ToLowerInvariant(); }
    static bool IsDigits(string s) { return s.Length > 0 && s.All(char.IsDigit); }

    static IEnumerable<string> KeysOf(object o)
    {
        var j = o as JObj;
        if (j != null) return j.Keys;
        var l = o as IList;
        if (l != null) return l.Cast<object>().Select(x => x.ToString());
        return Enumerable.Empty<string>();
    }

    static string PieceOf(string slot) { return Pieces.First(p => p[1] == slot)[0]; }

    static string BigInt(string s)
    {
        s = s.Trim();
        bool neg = s.StartsWith("-");
        if (neg || s.StartsWith("+")) s = s.Substring(1);
        s = s.TrimStart('0');
        if (s.Length == 0) return "0";
        return (neg ? "-" : "") + s;
    }

    static ulong Low32(string v)
    {
        // int(v) & 0xFFFFFFFF for a non-negative decimal string of any length
        ulong r = 0;
        foreach (char c in v.Trim()) if (c >= '0' && c <= '9') r = (r * 10 + (ulong)(c - '0')) & 0xFFFFFFFFFFFFFFFFUL;
        return r & 0xFFFFFFFFUL;
    }

    // ------------------------------------------------ gear.ini
    static GearIni ReadIni()
    {
        if (!File.Exists(IniPath))
        {
            var sb = new StringBuilder(DefaultIni);
            sb.Append("; Heroes (internal name = name in game, \"?\" = not sure):\n");
            foreach (var kv in NamesList.OrderBy(p => p[1], StringComparer.Ordinal))
                sb.Append(string.Format(";   {0,-28} {1}\n", kv[0], kv[1]));
            Directory.CreateDirectory(Path.GetDirectoryName(IniPath));
            File.WriteAllText(IniPath, sb.ToString().Replace("\n", "\r\n"), new UTF8Encoding(false));
        }
        return GearIni.Read(IniPath);
    }

    // Sets key = value in [section] of gear.ini, keeping everything else.
    static void IniSet(string section, string key, string value)
    {
        string text = File.ReadAllText(IniPath, new UTF8Encoding(false));
        string nl = text.Contains("\r\n") ? "\r\n" : "\n";
        var lines = text.Split(new[] { nl }, StringSplitOptions.None).ToList();
        int start = lines.FindIndex(l => l.Trim().ToLowerInvariant() == "[" + section.ToLowerInvariant() + "]");
        string entry = key + " = " + value;
        if (start < 0)
        {
            int insert = lines.FindIndex(l => l.StartsWith("; Heroes (internal name"));
            if (insert < 0) insert = lines.Count;
            lines.InsertRange(insert, new[] { "[" + section + "]", entry, "" });
        }
        else
        {
            int end = lines.Count;
            for (int i = start + 1; i < lines.Count; i++) if (lines[i].StartsWith("[") || lines[i].StartsWith("; Heroes")) { end = i; break; }
            bool done = false;
            for (int i = start + 1; i < end; i++)
            {
                if (lines[i].Split('=')[0].Trim().ToLowerInvariant() == key.ToLowerInvariant() && !lines[i].TrimStart().StartsWith(";"))
                {
                    lines[i] = entry;
                    done = true;
                    break;
                }
            }
            if (!done)
            {
                int pos = end;
                while (pos > start + 1 && lines[pos - 1].Trim().Length == 0) pos--;
                lines.Insert(pos, entry);
            }
        }
        File.WriteAllText(IniPath, string.Join(nl, lines), new UTF8Encoding(false));
    }

    // The hero's own section (merged if written more than once), or null.
    static Dictionary<string, string> HeroSection(GearIni cp, string hero)
    {
        string shortName = hero.Substring("Hero_".Length);
        string n;
        Names.TryGetValue(shortName, out n);
        var names = new HashSet<string> { shortName.ToLowerInvariant(), hero.ToLowerInvariant(), (n ?? "").TrimEnd('?').Trim().ToLowerInvariant() };
        names.Remove("");
        Dictionary<string, string> found = null;
        foreach (var sec in cp.Sections)
        {
            if (!names.Contains(sec.Key.Trim().ToLowerInvariant())) continue;
            found = found == null ? new Dictionary<string, string>() : new Dictionary<string, string>(found);
            foreach (var kv in sec.Value) found[kv.Key] = kv.Value;
        }
        return found;
    }

    // ------------------------------------------------ bundle choice
    class Bundle { public string Name; public List<KeyValuePair<string, int>> Cfg; }

    static List<Bundle> PickBundles(List<Bundle> bundles, int threshold, List<string> wanted, Dictionary<string, int?> targets, int maxLevel)
    {
        var ranges = new List<List<KeyValuePair<string, int[]>>>();
        foreach (var b in bundles)
        {
            var maxs = Spread(maxLevel, b.Cfg.Select(c => c.Value).ToList());
            ranges.Add(b.Cfg.Select((c, k) => new KeyValuePair<string, int[]>(c.Key, new[] { c.Value - 20 - 20 * maxs[k], c.Value })).ToList());
        }
        if (wanted != null && wanted.Count == 0) wanted = null;   // Python: an empty tuple is "auto"
        List<int> pool;
        if (wanted != null)
        {
            pool = Enumerable.Range(0, bundles.Count).Where(i => bundles[i].Cfg.Any(c => wanted.Contains(c.Key))).ToList();
            if (pool.Count == 0) pool = Enumerable.Range(0, bundles.Count).ToList();
        }
        else pool = Enumerable.Range(0, bundles.Count).ToList();

        int r = Slots.Length, n = pool.Count;
        int[] idx = new int[r];
        int[] best = null;
        long[] bestKey = null;
        var lo = new Dictionary<string, int>();
        var hi = new Dictionary<string, int>();
        while (true)
        {
            lo.Clear(); hi.Clear();
            foreach (int p in idx)
                foreach (var kv in ranges[pool[p]])
                {
                    int a; lo.TryGetValue(kv.Key, out a); lo[kv.Key] = a + kv.Value[0];
                    hi.TryGetValue(kv.Key, out a); hi[kv.Key] = a + kv.Value[1];
                }
            long[] key;
            if (wanted != null)
            {
                long miss = 0;
                var free = new List<int>();
                foreach (var sl in wanted)
                {
                    int? t = targets.ContainsKey(sl) ? targets[sl] : null;
                    int l, h;
                    lo.TryGetValue(sl, out l); hi.TryGetValue(sl, out h);
                    if (t.HasValue) miss += (l <= t && t <= h) ? 0 : Math.Min(Math.Abs(t.Value - l), Math.Abs(t.Value - h));
                    else free.Add(h);
                }
                key = new long[] { -miss, free.Count(v => v >= threshold), free.Count > 0 ? free.Min() : 0, free.Sum() };
            }
            else
            {
                var active = hi.Values.Where(p => p >= threshold).ToList();
                key = new long[] { active.Count, active.Sum() };
            }
            if (bestKey == null || Greater(key, bestKey)) { bestKey = key; best = idx.Select(p => pool[p]).ToArray(); }
            // next combination with replacement (lexicographic, like itertools)
            int i = r - 1;
            while (i >= 0 && idx[i] == n - 1) i--;
            if (i < 0) break;
            int v2 = idx[i] + 1;
            for (int k = i; k < r; k++) idx[k] = v2;
        }
        return best.Select(i => bundles[i]).ToList();
    }

    static bool Greater(long[] a, long[] b)
    {
        for (int i = 0; i < a.Length; i++) { if (a[i] != b[i]) return a[i] > b[i]; }
        return false;
    }

    // ------------------------------------------------ adopt / unequip
    static JObj LoadSave()
    {
        try { return Json.Parse(File.ReadAllText(SavePath, Encoding.UTF8)) as JObj ?? new JObj(); }
        catch { var o = new JObj(); o["items"] = new List<object>(); return o; }
    }

    static IList SaveItems(JObj save) { return save["items"] as IList ?? new List<object>(); }

    static string NameIdOf(JObj catalog, object item)
    {
        var it = item as JObj;
        var c = it == null ? null : catalog.Obj(it.Str("itemId") ?? "");
        return c == null ? "" : (c.Str("nameId") ?? "");
    }

    static JObj DeepCopy(JObj o) { return (JObj)Json.Parse(Json.Dump(o)); }

    static JObj SetDefaultObj(JObj o, string k)
    {
        var v = o[k] as JObj;
        if (v == null && !o.Has(k)) { v = new JObj(); o[k] = v; }
        return v;
    }

    static void Adopt(string heroShort, JObj catalog, Dictionary<string, KeyValuePair<string, List<string>>> templates, GearIni cp, List<string> heroes)
    {
        string hero = "Hero_" + heroShort;
        string nm;
        Names.TryGetValue(heroShort, out nm);
        string sec = (nm ?? "").TrimEnd('?');
        if (sec.Length == 0) sec = heroShort;
        var own = HeroSection(cp, hero) ?? new Dictionary<string, string>();
        var save = LoadSave();
        string prefix = "Estate_Loadout_" + heroShort + "_";
        var loadouts = SaveItems(save).Cast<object>().Where(it => NameIdOf(catalog, it).StartsWith(prefix)).Cast<JObj>().ToList();
        var byLow = new Dictionary<ulong, KeyValuePair<string, string>>();
        foreach (var slot in Slots)
            foreach (var rarity in Rarities)
            {
                KeyValuePair<string, List<string>> t;
                if (!templates.TryGetValue(hero + "|" + slot + "|Rarity_" + rarity, out t)) continue;
                foreach (var v in t.Value) { ulong low = Low32(v); if (!byLow.ContainsKey(low)) byLow[low] = new KeyValuePair<string, string>(slot, v); }
            }
        var adopted = new List<KeyValuePair<string, string>>();
        Func<string, bool> has = s => adopted.Any(a => a.Key == s);
        foreach (var it in loadouts)
        {
            var data = it.Obj("obj") == null ? null : it.Obj("obj").Obj("data");
            var gear = data == null ? null : data["gear"] as IList;
            if (gear == null) continue;
            foreach (var g in gear)
            {
                var parts = g.ToString().Split('-');
                if (parts.Length == 5 && parts[0] == "00000000" && parts[1] == "0000")
                {
                    ulong low;
                    string hex = (parts[4].Length >= 4 ? parts[4].Substring(0, 4) : parts[4]) + parts[3];
                    if (!ulong.TryParse(hex, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out low)) continue;
                    KeyValuePair<string, string> sv;
                    if (byLow.TryGetValue(low, out sv) && !has(sv.Key)) adopted.Add(new KeyValuePair<string, string>(sv.Key, sv.Value));
                }
            }
        }
        // Slots with nothing equipped show the hero's default armor (analysis\default_looks.json),
        // else the first look of the Basic piece.
        JObj defaults = null;
        try { defaults = ((JObj)Json.Parse(File.ReadAllText(Path.Combine(Analysis, "default_looks.json"), Encoding.UTF8))).Obj(hero); } catch { }
        foreach (var slot in Slots)
        {
            if (has(slot)) continue;
            string d = defaults == null ? null : defaults.Str(slot);
            KeyValuePair<string, List<string>> basic;
            bool hasBasic = templates.TryGetValue(hero + "|" + slot + "|Rarity_Basic", out basic);
            if (!string.IsNullOrEmpty(d)) adopted.Add(new KeyValuePair<string, string>(slot, d));
            else if (hasBasic && basic.Value.Count > 0) adopted.Add(new KeyValuePair<string, string>(slot, basic.Value[0]));
        }
        foreach (var a in adopted)
        {
            string k = PieceOf(a.Key) + ".look";
            if (!own.ContainsKey(k)) IniSet(sec, k, a.Value);
        }
        int idx = heroes.IndexOf(hero);
        if (idx < 0) throw new Exception("unknown hero " + heroShort);
        var ours = Enumerable.Range(0, Slots.Length).Select(s => (object)string.Format("0000b6e3-{0:x4}-{1:x4}-0000-000000000000", idx, s)).ToList();
        var outLines = new List<string>();
        if (loadouts.Count == 0)
        {
            // Never customized: make loadout 1 (unique item, id == itemId) holding just the gear.
            string tmpl = catalog.Keys.FirstOrDefault(k => (catalog.Obj(k) ?? new JObj()).Str("nameId") == "Estate_Loadout_" + heroShort + "_0x00000001");
            if (tmpl != null)
            {
                var it = new JObj();
                it["id"] = tmpl; it["itemId"] = tmpl; it["quantity"] = 1; it["creationDate"] = "";
                var obj = new JObj(); obj["data"] = new JObj(); it["obj"] = obj;
                loadouts.Add(it);
            }
        }
        foreach (var src in loadouts)
        {
            var it = DeepCopy(src);
            var data = SetDefaultObj(SetDefaultObj(it, "obj"), "data");
            data["gear"] = ours;
            outLines.Add(Json.Dump(it));
        }
        if (outLines.Count > 0) File.WriteAllText(EquipPath, string.Join("\n", outLines) + "\n", new UTF8Encoding(false));
        Print(string.Format("adopt {0}: {1} look(s) kept, {2} loadout(s) will equip the gear", sec, adopted.Count, outLines.Count));
    }

    static void Unequip(string heroShort, JObj catalog, List<string> heroes)
    {
        string hero = "Hero_" + heroShort;
        int idx = heroes.IndexOf(hero);
        if (idx < 0) throw new Exception("unknown hero " + heroShort);
        string ours = string.Format("0000b6e3-{0:x4}-", idx);
        if (!File.Exists(SavePath)) return;
        JObj save;
        try { save = (JObj)Json.Parse(File.ReadAllText(SavePath, Encoding.UTF8)); } catch { return; }
        string prefix = "Estate_Loadout_" + heroShort + "_";
        var outLines = new List<string>();
        foreach (var o in SaveItems(save))
        {
            if (!NameIdOf(catalog, o).StartsWith(prefix)) continue;
            var it = (JObj)o;
            var data = it.Obj("obj") == null ? null : it.Obj("obj").Obj("data");
            var gear = (data == null ? null : data["gear"] as IList) ?? new List<object>();
            if (gear.Cast<object>().Any(g => g.ToString().StartsWith(ours)))
            {
                var copy = DeepCopy(it);
                copy.Obj("obj").Obj("data")["gear"] = gear.Cast<object>().Where(g => !g.ToString().StartsWith(ours)).ToList();
                outLines.Add(Json.Dump(copy));
            }
        }
        if (outLines.Count > 0) File.WriteAllText(EquipPath, string.Join("\n", outLines) + "\n", new UTF8Encoding(false));
        Print(string.Format("unequip {0}: {1} loadout(s) drop the generated gear", heroShort, outLines.Count));
    }

    // ------------------------------------------------ main
    class Built
    {
        public int S, No; public string Piece, RName, Template, BundleName; public int MaxOc, Look;
        public List<string> Visuals; public List<Tuple<string, int, long>> SlotsL; public int[] Maxs, Cur, Ocs;
    }

    static void Generate(string root, string adoptHero, string unequipHero)
    {
        Root = root;
        Analysis = Path.Combine(Root, "analysis");
        OutPath = Path.Combine(Root, "gear_items.json");
        StatePath = Path.Combine(Root, "gear_state.json");
        HeroesPath = Path.Combine(Root, "gear_heroes.txt");
        IniPath = Path.Combine(Root, "save", "gear.ini");
        EquipPath = Path.Combine(Root, "gear_equip.json");
        SavePath = Path.Combine(Root, "save", "inventory.json");
        string oldIni = Path.Combine(Root, "gear.ini");
        if (!File.Exists(IniPath) && File.Exists(oldIni))
        {
            Directory.CreateDirectory(Path.GetDirectoryName(IniPath));
            File.Move(oldIni, IniPath);
        }

        var catalog = (JObj)Load("catalog");
        var settings = (JObj)Load("settings_public");
        JObj sg = null, prog = null;
        foreach (var kv in settings.Items)
        {
            var v = kv.Value as JObj;
            if (v == null) continue;
            if (sg == null && v.Str("nameId") == "Setting_Gear") sg = v.Obj("obj").Obj("components").Obj("Component_SettingGear");
            if (prog == null && v.Str("nameId") == "Setting_Progression") prog = v;
        }
        if (sg == null) throw new Exception("Setting_Gear not found");
        int threshold = int.Parse(sg.Str("perkActivationThreshold"), CultureInfo.InvariantCulture);

        // templates: (hero, slot, rarity) -> (item id, visuals); last one wins like a Python dict
        var templates = new Dictionary<string, KeyValuePair<string, List<string>>>();
        var progTemplates = new Dictionary<string, string>();
        var looksBySlot = new Dictionary<string, SortedDictionary<string, SortedSet<string>>>();
        foreach (var kv in catalog.Items)
        {
            var v = kv.Value as JObj;
            if (v == null) continue;
            string type = v.Str("type");
            if (type == "Gear")
            {
                var o = v.Obj("obj");
                var c = o.Obj("components").Obj("Component_Gear");
                var visuals = ((IList)c["visuals"]).Cast<object>().Select(x => x.ToString()).ToList();
                templates[o.Str("hero") + "|" + c.Str("slot") + "|" + c.Str("rarity")] = new KeyValuePair<string, List<string>>(kv.Key, visuals);
                SortedDictionary<string, SortedSet<string>> bySlot;
                if (!looksBySlot.TryGetValue(o.Str("hero"), out bySlot)) looksBySlot[o.Str("hero")] = bySlot = new SortedDictionary<string, SortedSet<string>>(StringComparer.Ordinal);
                SortedSet<string> set;
                if (!bySlot.TryGetValue(c.Str("slot"), out set)) bySlot[c.Str("slot")] = set = new SortedSet<string>(StringComparer.Ordinal);
                set.UnionWith(visuals);
            }
            else if (type == "Estate" && v.Obj("obj") != null && v.Obj("obj").Str("subtype") == "Estate_Progression")
                progTemplates[v.Obj("obj").Str("hero")] = kv.Key;
        }

        var heroes = sg.Obj("perks").Keys.OrderBy(k => k, StringComparer.Ordinal).ToList();
        var cp = ReadIni();
        if (adoptHero != null)
        {
            Adopt(adoptHero, catalog, templates, cp, heroes);
            cp = ReadIni();
        }
        if (unequipHero != null) Unequip(unequipHero, catalog, heroes);

        var allOpts = Defaults.ToDictionary(p => p[0], p => p[1]);
        var allSec = cp.Get("all");
        if (allSec != null) foreach (var kv in allSec) allOpts[kv.Key] = kv.Value;

        var bundleCache = new Dictionary<string, List<Bundle>>();
        var pickCache = new Dictionary<string, List<Bundle>>();
        Func<string, JObj> rarityTable = r => sg.Obj("rarities").Obj(r);
        Func<string, List<string>, Dictionary<string, int?>, List<Bundle>> chosenBundles = (rarity, wanted, targets) =>
        {
            if (!bundleCache.ContainsKey(rarity))
            {
                var refines = sg.Obj("perkBundles").Obj(rarity);
                string topKey = refines.Keys.OrderBy(k => long.Parse(k, CultureInfo.InvariantCulture)).Last();
                var top = refines.Obj(topKey);
                bundleCache[rarity] = top.Items.OrderBy(kv => kv.Key, StringComparer.Ordinal).Select(kv => new Bundle
                {
                    Name = kv.Key,
                    Cfg = ((JObj)kv.Value).Obj("perkConfigs").Items.Select(pc => new KeyValuePair<string, int>(pc.Key,
                        int.Parse(((JObj)pc.Value).Str("maxPoints"), CultureInfo.InvariantCulture))).ToList()
                }).ToList();
            }
            var tk = targets == null ? "" : string.Join(";", targets.OrderBy(kv => kv.Key, StringComparer.Ordinal).Select(kv => kv.Key + "=" + (kv.Value.HasValue ? kv.Value.Value.ToString() : "None")));
            string ck = rarity + "|" + (wanted == null ? "None" : string.Join(",", wanted)) + "|" + tk;
            if (!pickCache.ContainsKey(ck))
            {
                int maxLevel = KeysOf(rarityTable(rarity)["levels"]).Max(k => int.Parse(k, CultureInfo.InvariantCulture));
                pickCache[ck] = PickBundles(bundleCache[rarity], threshold, wanted, targets ?? new Dictionary<string, int?>(), maxLevel);
            }
            return pickCache[ck];
        };

        var progLevels = prog.Obj("obj").Obj("components").Obj("Component_SettingProgression").Obj("renowns").Obj("default")["levels"];
        int perRenown = progLevels is IList ? ((IList)progLevels).Count : ((JObj)progLevels).Count;

        var lines = new List<string>();
        var report = new List<string>();
        var state = new List<object>();
        string[] off = { "0", "no", "off", "false", "" };
        for (int h = 0; h < heroes.Count; h++)
        {
            string hero = heroes[h];
            string shortName = hero.Substring("Hero_".Length);
            string displayName;
            Names.TryGetValue(shortName, out displayName);
            displayName = displayName ?? "";
            var own = HeroSection(cp, hero);
            var opts = new Dictionary<string, string>(allOpts);
            if (own != null) foreach (var kv in own) opts[kv.Key] = kv.Value;
            Func<string, string> get = k => opts.ContainsKey(k) ? opts[k] : null;
            bool on;
            if (own != null) on = !off.Contains((own.ContainsKey("enabled") ? own["enabled"] : "1").Trim().ToLowerInvariant());
            else on = !off.Contains((allOpts.ContainsKey("enabled") ? allOpts["enabled"] : "0").Trim().ToLowerInvariant());
            var warn = new List<string>();
            var piecesState = new List<object>();
            int rep = 0, hlvl = 0;
            var active = new List<int>();
            if (on)
            {
                rep = Num(get("reputation"), 0, MaxReputation, MaxReputation, warn, "reputation");
                hlvl = Num(get("hero_level"), 1, MaxHeroLevel, MaxHeroLevel, warn, "hero_level");
                string perkOpt = PyStr(opts.ContainsKey("perks") ? opts["perks"] : "auto").Trim().ToLowerInvariant();
                List<string> wanted = null;
                var targets = new Dictionary<string, int?>();
                var targetOrder = new List<string>();
                if (perkOpt != "" && perkOpt != "auto")
                {
                    try
                    {
                        foreach (var part in perkOpt.Replace(" ", "").Split(',').Where(x => x.Length > 0))
                        {
                            string p2 = part.Replace('=', ':');
                            int c = p2.IndexOf(':');
                            string slotS = c < 0 ? p2 : p2.Substring(0, c), val = c < 0 ? "" : p2.Substring(c + 1);
                            long sn;
                            if (!PyInt(slotS, out sn)) throw new FormatException();
                            string ps = "PerkSlot_" + Clamp((int)Math.Max(int.MinValue, Math.Min(int.MaxValue, sn)), 1, 7);
                            int? tv;
                            if (val == "" || val == "max") tv = null;
                            else { long vv; if (!PyInt(val, out vv)) throw new FormatException(); tv = (int)Math.Max(vv, 0); }
                            if (!targets.ContainsKey(ps)) targetOrder.Add(ps);
                            targets[ps] = tv;
                        }
                        if (targets.Count > 3) warn.Add("only 3 perks can be active");
                        wanted = targets.Keys.OrderBy(k => k, StringComparer.Ordinal).Take(3).ToList();
                        targetOrder = targetOrder.Where(k => wanted.Contains(k)).ToList();
                        targets = targetOrder.ToDictionary(k => k, k => targets[k]);
                    }
                    catch (FormatException)
                    {
                        warn.Add("perks=" + PyRepr(perkOpt) + " not understood, using auto");
                        wanted = null; targets = new Dictionary<string, int?>(); targetOrder = new List<string>();
                    }
                }
                var heroPerks = new Dictionary<string, long>();
                foreach (var kv in sg.Obj("perks").Obj(hero).Items)
                    heroPerks[kv.Key] = long.Parse(KeysOf(kv.Value).First(), CultureInfo.InvariantCulture);

                // Pass 1: every piece at its settings (max unless set).
                // extra: the second, third ... piece of a part (pieces = n). Worn one at a time, so they don't count for the totals.
                var built = new List<Built>();
                var extra = new List<Built>();
                var order = new List<KeyValuePair<int, int>>();
                for (int s = 0; s < Slots.Length; s++)
                {
                    string part = PieceOf(Slots[s]);
                    string many = opts.ContainsKey(part + ".pieces") ? opts[part + ".pieces"] : get("pieces");
                    int count = string.IsNullOrEmpty(many) ? 1 : Num(many, 1, MaxPieces, MaxPieces, warn, part + ".pieces");
                    for (int no = 1; no <= count; no++) order.Add(new KeyValuePair<int, int>(s, no));
                }
                foreach (var sn in order)
                {
                    int s = sn.Key, no = sn.Value;
                    string slot = Slots[s];
                    string one = PieceOf(slot), piece = no == 1 ? one : one + "." + no;
                    Func<string, string> popt = k => opts.ContainsKey(piece + "." + k) ? opts[piece + "." + k] : opts.ContainsKey(one + "." + k) ? opts[one + "." + k] : get(k);
                    string rname = Capitalize(PyStr(popt("rarity")).Trim());
                    if (!Rarities.Contains(rname))
                    {
                        warn.Add(piece + " rarity=" + PyRepr(rname) + " unknown");
                        rname = "Legendary";
                    }
                    string rarity = "Rarity_" + rname;
                    var table = rarityTable(rarity);
                    int maxLevel = KeysOf(table["levels"]).Max(k => int.Parse(k, CultureInfo.InvariantCulture));
                    var ocKeys = KeysOf(table["overcraft"]).ToList();
                    int maxOc = ocKeys.Count == 0 ? 0 : ocKeys.Max(k => int.Parse(k, CultureInfo.InvariantCulture));
                    int level = Num(popt("level"), 0, maxLevel, maxLevel, warn, piece + ".level");
                    string gl = popt("gearlevel");
                    if (!string.IsNullOrEmpty(gl) && rname == "Legendary")
                        level = Clamp(Num(gl, 0, 999, LegendaryBase + maxLevel, warn, piece + ".gearlevel") - LegendaryBase, 0, maxLevel);
                    string score = get("gearscore");
                    if (!string.IsNullOrEmpty(score) && rname == "Legendary")
                    {
                        int total = Num(score, 0, 9999, 6 * (LegendaryBase + maxLevel), warn, "gearscore") - 6 * LegendaryBase;
                        if (total < 0) warn.Add("gearscore below " + (6 * LegendaryBase) + " needs lower rarities (not supported yet)");
                        int over = Clamp(total, 0, 6 * maxLevel);
                        level = over / 6 + (s < over % 6 ? 1 : 0);
                    }
                    int ocTotal = Num(popt("overcraft"), 0, maxOc, maxOc, warn, piece + ".overcraft");
                    KeyValuePair<string, List<string>> t;
                    if (!templates.TryGetValue(hero + "|" + slot + "|" + rarity, out t)) continue;
                    string templateId = t.Key;
                    var visuals = t.Value;
                    string rawLook = PyStr(popt("look")).Trim();
                    if (no > 1 && !opts.ContainsKey(piece + ".look")) rawLook = ((no - 1) % visuals.Count + 1).ToString(CultureInfo.InvariantCulture);
                    int look;
                    long rl;
                    if (IsDigits(rawLook) && visuals.Contains(rawLook)) look = visuals.IndexOf(rawLook) + 1;
                    else if (IsDigits(rawLook) && PyInt(rawLook, out rl) && rl > 100000)
                    {
                        warn.Add(piece + " look " + rawLook + " is not a " + rname + " look, using look 1");
                        look = 1;
                    }
                    else look = Num(rawLook, 1, visuals.Count, visuals.Count, warn, piece + ".look");
                    var chosen = chosenBundles(rarity, wanted, targets)[s];
                    string bundleName = chosen.Name;
                    var configs = chosen.Cfg;
                    string piecePerks = PyStr(opts.ContainsKey(piece + ".perks") ? opts[piece + ".perks"] : opts.ContainsKey(one + ".perks") ? opts[one + ".perks"] : "").Trim().ToLowerInvariant();
                    if (piecePerks.Length > 0 && piecePerks != "auto")
                    {
                        // This piece's own perks: the bundle with exactly those perk slots;
                        // the first number gets the bigger value if possible.
                        try
                        {
                            var want = new List<string>();
                            foreach (var x in piecePerks.Replace(" ", "").Split(',').Where(x => x.Length > 0))
                            {
                                long xv;
                                if (!PyInt(x, out xv)) throw new FormatException();
                                want.Add("PerkSlot_" + Clamp((int)Math.Max(int.MinValue, Math.Min(int.MaxValue, xv)), 1, 7));
                            }
                            want = want.Take(2).ToList();
                            int limit = Math.Max(want.Count, 1) + (want.Count == 1 ? 1 : 0);
                            var fits = bundleCache[rarity].Where(b => want.All(w => b.Cfg.Any(c => c.Key == w)) && b.Cfg.Count <= limit).ToList();
                            if (fits.Count > 0 && want.Count > 0)
                            {
                                Func<Bundle, int> first = b => b.Cfg.Where(c => c.Key == want[0]).Select(c => c.Value).FirstOrDefault();
                                var top = fits.OrderByDescending(b => first(b)).ThenByDescending(b => b.Cfg.Sum(c => c.Value)).First();
                                bundleName = top.Name;
                                configs = top.Cfg;
                            }
                            else warn.Add(piece + ".perks=" + piecePerks + ": no " + rname + " bundle has those perks");
                        }
                        catch (FormatException) { warn.Add(piece + ".perks=" + PyRepr(piecePerks) + " not understood"); }
                    }
                    var slotsL = configs.Where(c => heroPerks.ContainsKey(c.Key)).Select(c => Tuple.Create(c.Key, c.Value, heroPerks[c.Key])).ToList();
                    var mps = slotsL.Select(x => x.Item2).ToList();
                    var maxs = Spread(maxLevel, mps);
                    var lv = Spread(level, mps);
                    var cur = lv.Select((c, k) => Math.Min(c, maxs[k])).ToArray();
                    var ocs = new int[slotsL.Count];
                    int left = level == maxLevel ? ocTotal : 0;
                    for (int k = 0; k < slotsL.Count; k++) { ocs[k] = Math.Min(OcPerPerk, left); left -= ocs[k]; }
                    (no == 1 ? built : extra).Add(new Built
                    {
                        S = s, No = no, Piece = piece, RName = rname, MaxOc = maxOc, Template = templateId, Visuals = visuals, Look = look,
                        BundleName = bundleName, SlotsL = slotsL, Maxs = maxs, Cur = cur, Ocs = ocs
                    });
                }

                Func<Built, int, int> pts = (b, i) => Math.Max(b.SlotsL[i].Item2 - 20 - 20 * (b.Maxs[i] - b.Cur[i]) + 10 * b.Ocs[i], 0);
                Func<string, int> perkTotal = ps =>
                {
                    int sum = 0;
                    foreach (var b in built) for (int i = 0; i < b.SlotsL.Count; i++) if (b.SlotsL[i].Item1 == ps) sum += pts(b, i);
                    return sum;
                };

                // Pass 2: perks with a number come down to it (10 per overcraft step,
                // 20 per crafting step; a piece keeps overcraft only while fully crafted).
                var goal = targets.Where(kv => kv.Value.HasValue).Select(kv => new KeyValuePair<string, int>(kv.Key, kv.Value.Value)).ToList();
                for (int round = 0; round < 500; round++)
                {
                    bool moved = false;
                    foreach (var g in goal)
                    {
                        string ps = g.Key;
                        int wantPts = g.Value;
                        int excess = perkTotal(ps) - wantPts;
                        if (excess < 10) continue;
                        foreach (var b in built)
                        {
                            for (int i = 0; i < b.SlotsL.Count; i++)
                            {
                                if (b.SlotsL[i].Item1 != ps || moved) continue;
                                if (b.Ocs[i] > 0) { b.Ocs[i] -= 1; moved = true; }
                                else if (excess >= 20 && b.Cur[i] > 0)
                                {
                                    var saved = (int[])b.Ocs.Clone();
                                    b.Ocs = new int[b.Ocs.Length];
                                    b.Cur[i] -= 1;
                                    if (perkTotal(ps) >= wantPts - 10 && goal.All(gg => gg.Key == ps || perkTotal(gg.Key) >= gg.Value)) moved = true;
                                    else { b.Cur[i] += 1; b.Ocs = saved; }
                                }
                            }
                        }
                        if (moved) break;
                    }
                    if (!moved) break;
                }
                foreach (var g in goal)
                {
                    int got = perkTotal(g.Key);
                    char digit = g.Key[g.Key.Length - 1];
                    if (got < g.Value - 10) warn.Add("perk " + digit + ": " + got + " is the most these pieces give (asked " + g.Value + ")");
                    else if (got > g.Value + 10) warn.Add("perk " + digit + ": " + got + " is the lowest these pieces allow (asked " + g.Value + ")");
                }

                var totals = new List<KeyValuePair<string, int>>();
                Action<string, int> addTotal = (k, v) =>
                {
                    int i = totals.FindIndex(x => x.Key == k);
                    if (i < 0) totals.Add(new KeyValuePair<string, int>(k, v));
                    else totals[i] = new KeyValuePair<string, int>(k, totals[i].Value + v);
                };
                var pieceLines = new List<string>();
                foreach (var b in built.Concat(extra).OrderBy(x => x.S).ThenBy(x => x.No))
                {
                    var perks = new JObj();
                    var piecePerkPts = new JObj();
                    var perkPtsList = new List<KeyValuePair<int, int>>();
                    for (int i = 0; i < b.SlotsL.Count; i++)
                    {
                        var step = new JObj();
                        step["currentCraftingStep"] = b.Cur[i] + b.Ocs[i];
                        step["maxCraftingStep"] = b.Maxs[i];
                        perks[b.SlotsL[i].Item3.ToString(CultureInfo.InvariantCulture)] = step;
                        if (b.No == 1) addTotal(b.SlotsL[i].Item1, pts(b, i));
                        int pd = b.SlotsL[i].Item1[b.SlotsL[i].Item1.Length - 1] - '0';
                        piecePerkPts[pd.ToString()] = pts(b, i);
                        int pi = perkPtsList.FindIndex(x => x.Key == pd);
                        if (pi < 0) perkPtsList.Add(new KeyValuePair<int, int>(pd, pts(b, i)));
                        else perkPtsList[pi] = new KeyValuePair<int, int>(pd, pts(b, i));
                    }
                    var item = new JObj();
                    item["id"] = string.Format("0000b6e3-{0:x4}-{1:x4}-{2:x4}-000000000000", h, b.S, b.No - 1);
                    item["itemId"] = b.Template;
                    item["quantity"] = 1;
                    item["creationDate"] = "";
                    var obj = new JObj();
                    obj["visual"] = new JNum(BigInt(b.Visuals[b.Look - 1]));
                    obj["perkBundle"] = b.BundleName;
                    obj["perks"] = perks;
                    obj["overcraft"] = b.Ocs.Sum();
                    obj["overcraftCap"] = b.MaxOc;
                    obj["progression"] = 0;
                    item["obj"] = obj;
                    lines.Add(Json.Dump(item));
                    var ps2 = new JObj();
                    ps2["piece"] = b.Piece;
                    ps2["rarity"] = b.RName;
                    ps2["level"] = b.Cur.Sum();
                    ps2["overcraft"] = b.Ocs.Sum();
                    ps2["look"] = b.Look;
                    ps2["looks"] = b.Visuals.Count;
                    ps2["perks"] = piecePerkPts;
                    piecesState.Add(ps2);
                    var sortedPerks = perkPtsList.Select((kv, k) => new { kv, k }).OrderBy(x => -x.kv.Value).ThenBy(x => x.k).Select(x => x.kv);
                    pieceLines.Add(string.Format("      {0,-10} {1,-10} level {2} + {3} overcraft, look {4}/{5}, perks {6}",
                        b.Piece, b.RName, b.Cur.Sum(), b.Ocs.Sum(), b.Look, b.Visuals.Count,
                        string.Join(" ", sortedPerks.Select(kv => kv.Key + ":" + kv.Value))));
                }
                active = totals.Where(kv => kv.Value >= threshold).Select(kv => kv.Key[kv.Key.Length - 1] - '0').OrderBy(x => x).ToList();
                string activeText = string.Join(", ", totals.OrderBy(kv => kv.Key, StringComparer.Ordinal).Where(kv => kv.Value >= threshold)
                    .Select(kv => (kv.Key[kv.Key.Length - 1] - '0') + " (" + kv.Value + ")"));
                if (activeText.Length == 0) activeText = "none";
                report.Add(string.Format("  {0,-26} {1,-16} rep {2} lvl {3}, perks active: {4}{5}", shortName, displayName, rep, hlvl, activeText,
                    warn.Count > 0 ? "   (" + string.Join("; ", warn) + ")" : ""));
                report.AddRange(pieceLines);
            }
            var st = new JObj();
            st["hero"] = shortName;
            st["name"] = displayName;
            st["enabled"] = on;
            st["reputation"] = rep;
            st["hero_level"] = hlvl;
            st["perks_active"] = active.Cast<object>().ToList();
            st["pieces"] = piecesState;
            st["warnings"] = warn.Cast<object>().ToList();
            state.Add(st);

            // Progression: switched-on heroes get their level and every look unlocked;
            // the rest go back to fresh (reputation 0, level 1).
            string progId;
            if (progTemplates.TryGetValue(hero, out progId))
            {
                var looted = new JObj();
                SortedDictionary<string, SortedSet<string>> bySlot;
                if (on && looksBySlot.TryGetValue(hero, out bySlot))
                    foreach (var kv in bySlot)
                    {
                        var m = new JObj();
                        foreach (var x in kv.Value) m[x] = "Rarity_Legendary";
                        looted[kv.Key] = m;
                    }
                var item = new JObj();
                item["id"] = progId;
                item["itemId"] = progId;
                item["quantity"] = 1;
                item["creationDate"] = "";
                var obj = new JObj();
                obj["progression"] = on ? rep * perRenown + Math.Max(hlvl - 1, 0) : 0;
                var data = new JObj();
                data["looted_visuals"] = looted;
                obj["data"] = data;
                item["obj"] = obj;
                lines.Add(Json.Dump(item));
            }
        }

        // Currencies (steel, salvage, ...): unique template items, id == itemId,
        // quantity = amount. [all] currency = <amount> (0 = leave the save's).
        int amount = Num(allOpts.ContainsKey("currency") ? allOpts["currency"] : "999999", 0, 999999999, 999999, new List<string>(), "currency");
        if (amount != 0)
        {
            string[] kinds = { "Currency_Iron", "Currency_Gold", "Currency_Material", "Currency_Scavenger" };
            foreach (var k in catalog.Keys.OrderBy(x => x, StringComparer.Ordinal))
            {
                var v = catalog.Obj(k);
                if (v == null || v.Str("type") != "Currency") continue;
                var o = v.Obj("obj");
                if (o == null || !(o["qualifier"] is string) || (string)o["qualifier"] != "0" || !kinds.Contains(o.Str("subtype"))) continue;
                var item = new JObj();
                item["id"] = k; item["itemId"] = k; item["quantity"] = amount; item["creationDate"] = ""; item["obj"] = new JObj();
                lines.Add(Json.Dump(item));
            }
        }

        var utf8 = new UTF8Encoding(false);
        File.WriteAllText(OutPath, string.Join("\n", lines) + "\n", utf8);
        File.WriteAllText(StatePath, Json.Pretty(state, 1), utf8);
        var hsb = new StringBuilder();
        for (int h = 0; h < heroes.Count; h++)
        {
            string shortName = heroes[h].Substring("Hero_".Length);
            string nm;
            Names.TryGetValue(shortName, out nm);
            string pid;
            progTemplates.TryGetValue(heroes[h], out pid);
            hsb.Append(string.Format("{0}|{1}|{2}|{3}|{4}\n", h, shortName, (nm ?? "").TrimEnd('?'), pid ?? "", ((bool)((JObj)state[h])["enabled"]) ? 1 : 0));
        }
        File.WriteAllText(HeroesPath, hsb.ToString(), utf8);
        int onCount = state.Count(x => (bool)((JObj)x)["enabled"]);
        Print(string.Format("gear: {0} hero(es) switched on, {1} fresh (from gear.ini)", onCount, state.Count - onCount));
        Print(report.Count > 0 ? string.Join("\n", report) : "  (no hero sections in gear.ini: every hero is fresh)");
    }
}
