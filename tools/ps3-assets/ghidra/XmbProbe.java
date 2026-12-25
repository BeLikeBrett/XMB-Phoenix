// Decompile the vsh functions that matter for XMB fidelity.
// @category XMB
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.DataIterator;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionManager;
import ghidra.program.model.symbol.Reference;

public class XmbProbe extends GhidraScript {

    private DecompInterface dec;
    private FunctionManager fm;

    private void dump(long a, String label) throws Exception {
        Address ad = toAddr(a);
        Function f = fm.getFunctionContaining(ad);
        if (f == null) {
            println("### " + label + ": no function at " + ad);
            return;
        }
        println("");
        println("==============================================================");
        println("### " + label + "   " + f.getName() + " @ " + f.getEntryPoint()
                + "  (" + f.getBody().getNumAddresses() + " bytes)");
        println("==============================================================");
        DecompileResults r = dec.decompileFunction(f, 180, monitor);
        if (r.decompileCompleted()) {
            println(r.getDecompiledFunction().getC());
        } else {
            println("  decompilation failed: " + r.getErrorMessage());
        }
    }

    @Override
    public void run() throws Exception {
        fm = currentProgram.getFunctionManager();
        dec = new DecompInterface();
        dec.openProgram(currentProgram);

        println("PROGRAM " + currentProgram.getName()
                + "  base " + currentProgram.getImageBase()
                + "  functions " + fm.getFunctionCount());

        dump(0x000bc17cL, "layout table loader (references layout_grid_table_720)");
        dump(0x00344710L, "snd_cursor reference");
        dump(0x00341a14L, "snd_decide reference");

        println("");
        println("==============================================================");
        println("### snd_* strings and their referrers");
        println("==============================================================");
        DataIterator it = currentProgram.getListing().getDefinedData(true);
        while (it.hasNext() && !monitor.isCancelled()) {
            Data d = it.next();
            Object v = d.getValue();
            if (v == null) continue;
            String s = v.toString();
            if (!s.startsWith("snd_")) continue;
            StringBuilder who = new StringBuilder();
            for (Reference r : getReferencesTo(d.getAddress())) {
                Function f = fm.getFunctionContaining(r.getFromAddress());
                who.append(r.getFromAddress())
                   .append(f == null ? " (?)" : " (" + f.getName() + ")")
                   .append("  ");
            }
            println(String.format("  %-24s %s   <- %s", s, d.getAddress(),
                                  who.length() == 0 ? "no refs" : who.toString()));
        }

        dec.dispose();
        println("DONE");
    }
}
