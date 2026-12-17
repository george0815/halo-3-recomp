// Decompiles every function that references a string containing one of the
// script arguments (or, for "@<hex>", the function at that address).
// Output: the decompiled C to stdout, one function after another.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.util.*;

public class DecompileByString extends GhidraScript {
    @Override
    public void run() throws Exception {
        DecompInterface decomp = new DecompInterface();
        decomp.openProgram(currentProgram);
        Set<Function> done = new LinkedHashSet<>();
        for (String needle : getScriptArgs()) {
            List<Function> targets = new ArrayList<>();
            if (needle.startsWith("@")) {
                Address a = toAddr(needle.substring(1));
                Function f = getFunctionContaining(a);
                if (f != null) targets.add(f);
            } else {
                for (Data d : currentProgram.getListing().getDefinedData(true)) {
                    Object v = d.getValue();
                    if (!(v instanceof String) || !((String) v).contains(needle)) continue;
                    for (Reference r : getReferencesTo(d.getAddress())) {
                        Function f = getFunctionContaining(r.getFromAddress());
                        if (f != null) targets.add(f);
                    }
                    println("STRING " + d.getAddress() + " \"" + v + "\" refs " + targets.size());
                }
            }
            for (Function f : targets) {
                if (!done.add(f)) continue;
                DecompileResults res = decomp.decompileFunction(f, 120, monitor);
                println("==== " + f.getName() + " @ " + f.getEntryPoint() + " (needle: " + needle + ")");
                println(res.decompileCompleted() ? res.getDecompiledFunction().getC() : "decompile failed: " + res.getErrorMessage());
            }
        }
    }
}
