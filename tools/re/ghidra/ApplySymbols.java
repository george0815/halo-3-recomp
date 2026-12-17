// ApplySymbols.java: applies private/re/symbols.csv (address,name,kind,
// source,confidence,note) to the current program: function names (creating
// functions where needed), data labels, and a plate comment with the source.
// Run headless: -postScript ApplySymbols.java <path to symbols.csv>
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.SourceType;
import java.io.BufferedReader;
import java.io.FileReader;

public class ApplySymbols extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String path = getScriptArgs().length > 0 ? getScriptArgs()[0] : askFile("symbols.csv", "Apply").getPath();
        int functions = 0, labels = 0, created = 0, failed = 0;
        try (BufferedReader reader = new BufferedReader(new FileReader(path))) {
            String line = reader.readLine();  // header
            while ((line = reader.readLine()) != null) {
                String[] f = line.split(",", 6);
                if (f.length < 5)
                    continue;
                Address address = toAddr(Long.parseLong(f[0], 16));
                String name = f[1], kind = f[2], note = f.length > 5 ? f[5] : "";
                String comment = "[" + f[3] + ", " + f[4] + "] " + note;
                try {
                    if (kind.equals("func")) {
                        Function function = getFunctionAt(address);
                        if (function == null) {
                            disassemble(address);
                            function = createFunction(address, name);
                            created++;
                        }
                        if (function == null) {
                            failed++;
                            continue;
                        }
                        function.setName(name, SourceType.USER_DEFINED);
                        setPlateComment(address, comment);
                        functions++;
                    } else {
                        createLabel(address, name, true, SourceType.USER_DEFINED);
                        setEOLComment(address, comment);
                        labels++;
                    }
                } catch (Exception e) {
                    println("failed " + f[0] + " " + name + ": " + e.getMessage());
                    failed++;
                }
            }
        }
        println("ApplySymbols: " + functions + " functions (" + created + " created), " + labels + " labels, " + failed + " failed");
    }
}
