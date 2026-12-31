// Writes the searchable index of the FH program to <out dir>:
//   functions.tsv  rva, size (bytes), name, callers, callees
//   calls.tsv      caller rva, callee rva (direct calls / jumps to function entries)
//   strings.tsv    string rva, the functions that use it (rva list), the text
//   datarefs.tsv   function rva, the global data it reads/writes (rva list; .data/.rdata, not strings)
// Run headless: -process -noanalysis -postScript ExportIndex.java <out dir>
// @category FHU
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.*;
import ghidra.program.util.DefinedStringIterator;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;

public class ExportIndex extends GhidraScript {
    private long base;
    private String rv(Address a) { return Long.toHexString(a.getOffset() - base); }

    @Override
    public void run() throws Exception {
        String out = getScriptArgs().length > 0 ? getScriptArgs()[0] : "out";
        new File(out).mkdirs();
        base = currentProgram.getImageBase().getOffset();
        FunctionManager fm = currentProgram.getFunctionManager();
        ReferenceManager rm = currentProgram.getReferenceManager();
        Listing listing = currentProgram.getListing();
        int total = fm.getFunctionCount();
        monitor.initialize(total);
        monitor.setMessage("functions + calls + data refs");
        try (Writer wf = w(out, "functions.tsv"); Writer wc = w(out, "calls.tsv"); Writer wd = w(out, "datarefs.tsv")) {
            wf.write("# rva\tsize\tname\tcallers\tcallees\n");
            wc.write("# caller\tcallee\n");
            wd.write("# function\tglobals it references (rva)\n");
            int done = 0;
            for (Function f : fm.getFunctions(true)) {
                monitor.checkCancelled();
                Set<Long> callees = new TreeSet<>(), globals = new TreeSet<>();
                for (Instruction ins : listing.getInstructions(f.getBody(), true)) {
                    for (Reference r : ins.getReferencesFrom()) {
                        Address t = r.getToAddress();
                        if (!t.isMemoryAddress()) continue;
                        RefType rt = r.getReferenceType();
                        if (rt.isCall() || (rt.isJump() && fm.getFunctionAt(t) != null && !f.getBody().contains(t))) {
                            Function g = fm.getFunctionAt(t);
                            if (g != null) callees.add(t.getOffset() - base);
                        } else if (rt.isData() || rt.isRead() || rt.isWrite()) {
                            MemoryBlock b = currentProgram.getMemory().getBlock(t);
                            if (b != null && !b.isExecute()) {
                                Data d = listing.getDataContaining(t);
                                if (d == null || !d.hasStringValue()) globals.add(t.getOffset() - base);
                            }
                        }
                    }
                }
                int callers = 0;
                for (Reference r : rm.getReferencesTo(f.getEntryPoint())) if (r.getReferenceType().isCall()) callers++;
                wf.write(rv(f.getEntryPoint()) + "\t" + f.getBody().getNumAddresses() + "\t" + f.getName() + "\t" + callers + "\t" + callees.size() + "\n");
                for (long c : callees) wc.write(rv(f.getEntryPoint()) + "\t" + Long.toHexString(c) + "\n");
                if (!globals.isEmpty()) {
                    StringBuilder sb = new StringBuilder();
                    int k = 0;
                    for (long g : globals) { if (k++ > 0) sb.append(' '); sb.append(Long.toHexString(g)); if (k >= 400) break; }
                    wd.write(rv(f.getEntryPoint()) + "\t" + sb + "\n");
                }
                if (++done % 5000 == 0) { monitor.setProgress(done); println("index " + done + "/" + total); }
            }
        }
        monitor.setMessage("strings");
        int ns = 0;
        try (Writer ws = w(out, "strings.tsv")) {
            ws.write("# string rva\tfunctions using it\ttext\n");
            for (Data d : (Iterable<Data>) DefinedStringIterator.forProgram(currentProgram)) {
                monitor.checkCancelled();
                Set<Long> users = new TreeSet<>();
                for (Reference r : rm.getReferencesTo(d.getAddress())) {
                    Function g = fm.getFunctionContaining(r.getFromAddress());
                    if (g != null) users.add(g.getEntryPoint().getOffset() - base);
                }
                Object v = d.getValue();
                String s = v == null ? "" : v.toString().replace("\t", "\\t").replace("\r", "\\r").replace("\n", "\\n");
                if (s.length() > 300) s = s.substring(0, 300);
                StringBuilder sb = new StringBuilder();
                for (long u : users) { if (sb.length() > 0) sb.append(' '); sb.append(Long.toHexString(u)); }
                ws.write(rv(d.getAddress()) + "\t" + sb + "\t" + s + "\n");
                ns++;
            }
        }
        println("ExportIndex: " + total + " functions, " + ns + " strings -> " + out);
    }

    private Writer w(String dir, String name) throws IOException {
        return new BufferedWriter(new OutputStreamWriter(new FileOutputStream(new File(dir, name)), StandardCharsets.UTF_8), 1 << 20);
    }
}
