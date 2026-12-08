#!/bin/bash
# The PC's half: the test game library, built the way Put On My iPhone builds the 3DS one (clang + ld64.lld,
# no Apple SDK), in the two ways a DS game could find FullDex's functions:
#   game_bundle: a bundle linked against FullDex's own program (-bundle_loader; the PC takes it from the .ipa)
#   game_lookup: a library whose FullDex functions are looked up when it loads (-undefined dynamic_lookup)
# usage: build_game.sh <clang> <host program> <target triple> <out dir>
set -e
CC="$1"; HOST="$2"; T="$3"; OUT="$4"; D="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$OUT"
"$CC" --target=$T -O2 -fPIC -ffreestanding -c "$D/game.c" -o "$OUT/game.o"
for n in game_bundle game_lookup; do mkdir -p "$OUT/$n.framework"; done
"$CC" --target=$T -fuse-ld=lld -nostdlib -bundle -Wl,-bundle_loader,"$HOST" "$OUT/game.o" "$D/libSystem.tbd" \
  -o "$OUT/game_bundle.framework/game_bundle"
"$CC" --target=$T -fuse-ld=lld -nostdlib -dynamiclib -Wl,-undefined,dynamic_lookup \
  -Wl,-install_name,@rpath/game_lookup.framework/game_lookup "$OUT/game.o" "$D/libSystem.tbd" \
  -o "$OUT/game_lookup.framework/game_lookup"
echo "built: $OUT"
