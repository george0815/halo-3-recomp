// For each function in [lo, hi) (hex script args 1 and 2), lists its callers
// outside that range: the module's entry points and who calls them.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;

public class ListExternalCallers extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        Address lo = toAddr(args[0]), hi = toAddr(args[1]);
        for (Function f : currentProgram.getFunctionManager().getFunctions(lo, true)) {
            if (f.getEntryPoint().compareTo(hi) >= 0) break;
            StringBuilder sb = new StringBuilder();
            for (Function c : f.getCallingFunctions(monitor)) {
                Address e = c.getEntryPoint();
                if (e.compareTo(lo) < 0 || e.compareTo(hi) >= 0) sb.append(" ").append(c.getName());
            }
            if (sb.length() > 0) println("EXT " + f.getName() + " <-" + sb);
        }
    }
}
