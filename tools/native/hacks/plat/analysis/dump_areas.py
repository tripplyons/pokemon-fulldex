"""dump_areas.py -- write a Platinum ROM's ARM9 (decompressed) and overlays, and compare them with the clean
game's SHA-1 lists in a pokeplatinum tree.

    python3 dump_areas.py ROM TREE OUTDIR
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import nds  # noqa: E402
import importlib.util  # noqa: E402

rom, tree, out = sys.argv[1:4]
spec = importlib.util.spec_from_file_location("fd_hack_plat", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "__init__.py"),
                                              submodule_search_locations=[os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")])
plat = importlib.util.module_from_spec(spec); sys.modules[spec.name] = plat; spec.loader.exec_module(plat)
r = nds.Rom(rom)
os.makedirs(out, exist_ok=True)
open(os.path.join(out, "arm9.bin"), "wb").write(r.arm9)
for k, (_, b) in enumerate(r.overlays):
    open(os.path.join(out, "ov%03d.bin" % k), "wb").write(b)
diff = plat.differing_areas(tree, r)
print("%s %s: %d overlays; differ from clean: %s" % (r.title, r.code, len(r.overlays),
      "unknown" if diff is None else ", ".join("ARM9" if k < 0 else "ov%d" % k for k in diff) or "none"))
