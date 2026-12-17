// Lists functions whose instructions use every one of the given memory
// displacements (hex script arguments), e.g. struct field offsets; a
// trailing "decompile" argument also decompiles them.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.scalar.Scalar;
import java.util.*;

public class FunctionsByDisplacements extends GhidraScript {
    @Override
    public void run() throws Exception {
        List<Long> wanted = new ArrayList<>();
        boolean decompile = false;
        for (String a : getScriptArgs()) {
            if (a.equals("decompile")) decompile = true; else wanted.add(Long.parseLong(a, 16));
        }
        DecompInterface decomp = new DecompInterface();
        decomp.openProgram(currentProgram);
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            Set<Long> seen = new HashSet<>();
            for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
                for (int i = 0; i < ins.getNumOperands(); i++) {
                    for (Object o : ins.getOpObjects(i)) {
                        if (o instanceof Scalar) seen.add(((Scalar) o).getUnsignedValue());
                    }
                }
            }
            if (!seen.containsAll(wanted)) continue;
            println("MATCH " + f.getName() + " @ " + f.getEntryPoint() + " size " + f.getBody().getNumAddresses());
            if (decompile) {
                DecompileResults res = decomp.decompileFunction(f, 120, monitor);
                println("==== " + f.getName());
                println(res.decompileCompleted() ? res.getDecompiledFunction().getC() : "failed");
            }
        }
    }
}
