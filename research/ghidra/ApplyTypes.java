// Creates a structure for every type-registry class with fields (registry_named.txt: own fields + the
// parents', names resolved by fieldnames.py; unresolved = f_<offset>, guessed names keep no marker) in the data type
// category /FHU, and types the first parameter of each class's own methods (vtables.tsv: a method used by one class
// only) as "this" = pointer to that structure, so the decompiler shows this->WelderGroup instead of *(param_1 +
// 0x318). Only functions that already have a first parameter are changed. Saves the program (headless default).
//   -process -noanalysis -postScript ApplyTypes.java <re/out dir>
// @category FHU
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.pcode.HighFunction;
import ghidra.program.model.pcode.HighFunctionDBUtil;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.SourceType;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

public class ApplyTypes extends GhidraScript {
    static class Fld { long off; String name; }
    static class Cls { String name, parent; long size; List<Fld> own = new ArrayList<>(); }

    @Override
    public void run() throws Exception {
        String dir = getScriptArgs().length > 0 ? getScriptArgs()[0] : "out";
        Map<String, Cls> cls = new HashMap<>();
        Pattern ph = Pattern.compile("^== (\\S+) 0x[0-9a-f]+ parent (\\S+) size 0x([0-9a-f]+) ");
        Pattern pf = Pattern.compile("^   \\+0x([0-9a-f]+) type \\S+\\s+(\\S+)");
        Cls cur = null;
        for (String ln : Files.readAllLines(Paths.get(dir, "registry_named.txt"), StandardCharsets.UTF_8)) {
            Matcher m = ph.matcher(ln);
            if (m.find()) {
                cur = new Cls(); cur.name = m.group(1); cur.parent = m.group(2);
                try { cur.size = Long.parseLong(m.group(3), 16); } catch (Exception e) { cur.size = 0; }
                if (!cls.containsKey(cur.name)) cls.put(cur.name, cur); else cur = null;
                continue;
            }
            Matcher f = pf.matcher(ln);
            if (f.find() && cur != null) {
                Fld x = new Fld(); x.off = Long.parseLong(f.group(1), 16);
                String n = f.group(2);
                if (n.startsWith("?0x")) n = null;
                else if (n.startsWith("~")) n = n.substring(1);
                x.name = n; cur.own.add(x);
            }
        }
        DataTypeManager dtm = currentProgram.getDataTypeManager();
        CategoryPath cat = new CategoryPath("/FHU");
        Map<String, Structure> made = new HashMap<>();
        int nStruct = 0;
        int tx = dtm.startTransaction("FHU structures");
        try {
            for (Cls c : cls.values()) {
                if (c.size < 8 || c.size > 0x40000) continue;                 // enums and odd records: no struct
                TreeMap<Long, String> fields = new TreeMap<>();
                Set<String> seen = new HashSet<>();
                for (Cls p = c; p != null && seen.add(p.name); p = cls.get(p.parent))
                    for (Fld x : p.own)
                        if (x.off >= 8 && x.off < c.size && !fields.containsKey(x.off)) fields.put(x.off, x.name);
                if (fields.isEmpty()) continue;
                StructureDataType s = new StructureDataType(cat, c.name, (int) c.size, dtm);
                Set<String> used = new HashSet<>();
                for (Map.Entry<Long, String> e : fields.entrySet()) {
                    long off = e.getKey();
                    Long nx = fields.higherKey(off);
                    long gap = (nx == null ? c.size : nx) - off;
                    int len = gap >= 8 && off % 8 == 0 ? 8 : gap >= 4 && off % 4 == 0 ? 4 : gap >= 2 && off % 2 == 0 ? 2 : 1;
                    DataType dt = len == 8 ? Undefined8DataType.dataType : len == 4 ? Undefined4DataType.dataType : len == 2 ? Undefined2DataType.dataType : Undefined1DataType.dataType;
                    String nm = e.getValue() != null ? e.getValue() : String.format("f_%x", off);
                    if (!used.add(nm)) nm = nm + String.format("_%x", off);
                    try { s.replaceAtOffset((int) off, dt, len, nm, null); } catch (Exception ex) { }
                }
                made.put(c.name, (Structure) dtm.addDataType(s, DataTypeConflictHandler.REPLACE_HANDLER));
                nStruct++;
            }
        } finally { dtm.endTransaction(tx, true); }
        println("structures: " + nStruct);
        // methods used by one class only -> this = class*
        Map<Long, Set<String>> users = new HashMap<>();
        for (String ln : Files.readAllLines(Paths.get(dir, "vtables.tsv"), StandardCharsets.UTF_8)) {
            if (ln.startsWith("#")) continue;
            String[] p = ln.split("\t");
            if (p.length < 5 || p[1].isEmpty()) continue;
            for (String r : p[4].trim().split(" ")) if (!r.isEmpty()) users.computeIfAbsent(Long.parseLong(r, 16), k -> new HashSet<>()).add(p[1]);
        }
        int typed = 0, skipped = 0, committed = 0, done = 0;
        Address base = currentProgram.getImageBase();
        // most functions have no stored parameter list (the decompiler finds them each time): decompile such a
        // method once and store what it finds (like "Commit Params" in the GUI), then type the first one
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        for (Map.Entry<Long, Set<String>> e : users.entrySet()) {
            if (monitor.isCancelled()) break;
            if (e.getValue().size() != 1) continue;
            Structure st = made.get(e.getValue().iterator().next());
            if (st == null) continue;
            Function f = getFunctionAt(base.add(e.getKey()));
            if (f == null || f.isThunk()) { skipped++; continue; }
            if (++done % 1000 == 0) println("methods: " + done + " looked at, " + typed + " typed");
            if (f.getParameterCount() < 1) {
                try {
                    DecompileResults r = di.decompileFunction(f, 30, monitor);
                    HighFunction hf = r != null && r.decompileCompleted() ? r.getHighFunction() : null;
                    if (hf != null) {
                        HighFunctionDBUtil.commitParamsToDatabase(hf, true, HighFunctionDBUtil.ReturnCommitOption.NO_COMMIT, SourceType.ANALYSIS);
                        committed++;
                    }
                } catch (Exception ex) { }
            }
            if (f.getParameterCount() < 1) { skipped++; continue; }
            try {
                Parameter p0 = f.getParameter(0);
                p0.setDataType(new PointerDataType(st), SourceType.USER_DEFINED);
                p0.setName("this", SourceType.USER_DEFINED);
                typed++;
            } catch (Exception ex) { skipped++; }
        }
        di.dispose();
        println("parameters stored for " + committed + " methods");
        println("methods typed: " + typed + ", skipped: " + skipped);
    }
}
