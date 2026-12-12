# Game Boy widescreen tools

The Game Boy games' wide patches (`gba/wide-patches/<game>-wide.ips`) and the places the wide layer reads
(`gba/frontend/gb_wide_syms.h`) are made from pret's disassemblies, whose unchanged builds match the cartridges.

1. Check out pret's `pokegold` and `pokecrystal`; build with rgbds 1.0.4 (`make`, and `make crystal11` for Crystal 1.1).
2. `python3 gen-syms.py` (expects the checkouts in `~/gen12-pret`) writes `gb_wide_syms.h`.
3. Copy each checkout to `<name>-wide`, run `python3 wide-src.py <copy>` (widens the people logic by 3 map
   squares each side), build it, and `python3 mkips.py original.gbc widened.gbc <game>-wide.ips`.
