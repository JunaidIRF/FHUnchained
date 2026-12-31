// Decompiles every function of the FH program to text, in batches, with the parallel decompiler.
// Output <out dir>/decomp/<rva of the batch's first function>.c (functions in address order, each headed by
// "//== rva name size callers"), progress in <out dir>/decomp_progress.txt. Batches already written are skipped,
// so a stopped run continues where it was. Run headless:
//   -process -noanalysis -readOnly -postScript ExportDecomp.java <out dir> [batch size] [timeout s]
// @category FHU
import ghidra.app.decompiler.*;
import ghidra.app.decompiler.parallel.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.Reference;
import ghidra.util.task.TaskMonitor;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;

public class ExportDecomp extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] a = getScriptArgs();
        String out = a.length > 0 ? a[0] : "out";
        int batch = a.length > 1 ? Integer.parseInt(a[1]) : 1500;
        int timeout = a.length > 2 ? Integer.parseInt(a[2]) : 60;
        File dir = new File(out, "decomp");
        dir.mkdirs();
        long base = currentProgram.getImageBase().getOffset();
        List<Function> all = new ArrayList<>();
        for (Function f : currentProgram.getFunctionManager().getFunctions(true))
            if (!f.isThunk() && !f.isExternal()) all.add(f);
        int nb = (all.size() + batch - 1) / batch;
        long t0 = System.currentTimeMillis();
        int done = 0, failed = 0, skipped = 0;
        for (int b = 0; b < nb; b++) {
            monitor.checkCancelled();
            List<Function> part = all.subList(b * batch, Math.min(all.size(), (b + 1) * batch));
            File f = new File(dir, String.format("%07x.c", part.get(0).getEntryPoint().getOffset() - base));
            if (f.exists() && f.length() > 0) { skipped += part.size(); continue; }
            DecompilerCallback<String> cb = new DecompilerCallback<>(currentProgram, new DecompileConfigurer() {
                @Override public void configure(DecompInterface d) {
                    DecompileOptions o = new DecompileOptions();
                    o.setMaxPayloadMBytes(200);
                    d.setOptions(o);
                    d.toggleCCode(true);
                    d.toggleSyntaxTree(false);
                    d.setSimplificationStyle("decompile");
                }
            }) {
                @Override public String process(DecompileResults r, TaskMonitor m) {
                    Function fn = r.getFunction();
                    int callers = 0;
                    for (Reference x : fn.getProgram().getReferenceManager().getReferencesTo(fn.getEntryPoint()))
                        if (x.getReferenceType().isCall()) callers++;
                    String head = String.format("//== %x %s size=%d callers=%d\n", fn.getEntryPoint().getOffset() - base,
                        fn.getName(), fn.getBody().getNumAddresses(), callers);
                    if (r.decompileCompleted() && r.getDecompiledFunction() != null)
                        return head + r.getDecompiledFunction().getC() + "\n";
                    return head + "// decompile failed: " + r.getErrorMessage() + "\n\n";
                }
            };
            cb.setTimeout(timeout);
            List<String> res;
            try {
                res = ParallelDecompiler.decompileFunctions(cb, part, monitor);
            } finally {
                cb.dispose();
            }
            // results come back in any order: sort by the header's rva
            res.sort(Comparator.comparingLong(s -> Long.parseLong(s.substring(5, s.indexOf(" ", 5)), 16)));
            File tmp = new File(dir, f.getName() + ".tmp");
            try (Writer w = new BufferedWriter(new OutputStreamWriter(new FileOutputStream(tmp), StandardCharsets.UTF_8), 1 << 20)) {
                for (String s : res) { w.write(s); if (s.contains("// decompile failed")) failed++; }
            }
            if (!tmp.renameTo(f)) throw new IOException("rename " + tmp);
            done += part.size();
            long el = (System.currentTimeMillis() - t0) / 1000;
            int left = all.size() - done - skipped;
            String line = String.format("batch %d/%d  functions %d/%d  failed %d  elapsed %d s  left ~%d s%n", b + 1, nb,
                done + skipped, all.size(), failed, el, done > 0 ? el * left / done : -1);
            try (Writer w = new OutputStreamWriter(new FileOutputStream(new File(out, "decomp_progress.txt"), true), StandardCharsets.UTF_8)) { w.write(line); }
            println(line.trim());
        }
        println("ExportDecomp: done " + (done + skipped) + " functions, failed " + failed);
    }
}
