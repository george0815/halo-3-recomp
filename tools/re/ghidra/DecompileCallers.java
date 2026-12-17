// Decompiles every function that calls the function at each hex address.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.util.*;

public class DecompileCallers extends GhidraScript {
    @Override
    public void run() throws Exception {
        DecompInterface decomp = new DecompInterface();
        decomp.openProgram(currentProgram);
        for (String a : getScriptArgs()) {
            Function callee = getFunctionAt(toAddr(a));
            for (Function f : callee.getCallingFunctions(monitor)) {
                DecompileResults res = decomp.decompileFunction(f, 300, monitor);
                println("==== " + f.getName() + " @ " + f.getEntryPoint() + " calls " + callee.getName());
                println(res.decompileCompleted() ? res.getDecompiledFunction().getC() : "failed");
            }
        }
    }
}
