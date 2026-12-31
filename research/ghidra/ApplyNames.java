// Names functions in the FH project from known_names.tsv (hooks + hand-found) and vtables.tsv
// (registry classes): a method used by one class only -> Class_vfNN; shared ones get a plate comment with the
// classes. Run headless: -postScript ApplyNames.java <re/out dir>. Saves the program (headless default).
// @category FHU
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.SourceType;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;

public class ApplyNames extends GhidraScript {
    private Address rva(long r) { return currentProgram.getImageBase().add(r); }

    private Function fn(Address a) throws Exception {
        Function f = getFunctionAt(a);
        if (f == null) {
            disassemble(a);
            f = createFunction(a, null);
        }
        return f;
    }

    @Override
    public void run() throws Exception {
        String dir = getScriptArgs().length > 0 ? getScriptArgs()[0] : "out";
        int named = 0, commented = 0, failed = 0;
        // 1. known names (always win)
        Set<Long> fixed = new HashSet<>();
        for (String ln : Files.readAllLines(Paths.get(dir, "known_names.tsv"), StandardCharsets.UTF_8)) {
            ln = ln.replace("﻿", "");
            if (ln.startsWith("#") || ln.isBlank()) continue;
            String[] p = ln.split("\t");
            long r = Long.parseLong(p[0], 16);
            try {
                Function f = fn(rva(r));
                if (f == null) { failed++; continue; }
                f.setName(p[1], SourceType.USER_DEFINED);
                if (p.length > 2) f.setComment("FHU: " + p[1] + " (" + p[2] + ")");
                fixed.add(r); named++;
            } catch (Exception e) { failed++; println("name " + p[1] + ": " + e.getMessage()); }
        }
        // 2. vtable methods: function -> set of "Class slot"
        Map<Long, List<String>> uses = new HashMap<>();
        for (String ln : Files.readAllLines(Paths.get(dir, "vtables.tsv"), StandardCharsets.UTF_8)) {
            ln = ln.replace("﻿", "");
            if (ln.startsWith("#") || ln.isBlank()) continue;
            String[] p = ln.split("\t", -1);
            if (p[1].isEmpty()) continue;
            String[] m = p[4].split(" ");
            for (int i = 0; i < m.length; i++) {
                long r = Long.parseLong(m[i], 16);
                uses.computeIfAbsent(r, k -> new ArrayList<>()).add(p[1] + " " + i);
            }
        }
        monitor.initialize(uses.size());
        for (Map.Entry<Long, List<String>> e : uses.entrySet()) {
            monitor.checkCancelled();
            monitor.incrementProgress(1);
            if (fixed.contains(e.getKey())) continue;
            try {
                Function f = fn(rva(e.getKey()));
                if (f == null) { failed++; continue; }
                Set<String> classes = new TreeSet<>();
                for (String u : e.getValue()) classes.add(u.split(" ")[0]);
                if (classes.size() == 1 && f.getName().startsWith("FUN_")) {
                    String[] u = e.getValue().get(0).split(" ");
                    f.setName(String.format("%s_vf%02d", u[0], Integer.parseInt(u[1])), SourceType.ANALYSIS);
                    named++;
                } else if (classes.size() > 1) {
                    StringBuilder sb = new StringBuilder("FHU vtable slot of " + classes.size() + " classes: ");
                    int k = 0;
                    for (String u : e.getValue()) { if (k++ == 12) { sb.append("..."); break; } sb.append(u).append("; "); }
                    f.setComment(sb.toString());
                    commented++;
                }
            } catch (Exception ex) { failed++; }
        }
        println(String.format("ApplyNames: %d named, %d commented, %d failed", named, commented, failed));
    }
}
