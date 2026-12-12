#!/usr/bin/env python3
"""build.py -- unified, portable CLI to build native DS games (clean or ROM hacks) for FullDex.

Auto-detects HeartGold (IPKE), SoulSilver (IPGE), or Platinum (CPUE) from the ROM header and builds both
the libntr kit (with FullDex's single-screen widescreen view and DS register layout) and the game binary.

Examples:
    # Native macOS or Linux desktop binary (auto-detects host OS and CPU arch)
    python3 tools/native/build.py --target desktop --rom /path/to/game.nds

    # Android arm64 shared library (.so) for FullDex on Android
    python3 tools/native/build.py --target android --rom /path/to/game.nds

    # Linux binary built inside Docker (native arm64 or x86_64, no bind-mount FD pressure)
    python3 tools/native/build.py --target linux-docker --rom /path/to/game.nds --out ./out-linux
"""
import argparse
import glob
import os
import platform
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
DESKTOP_DIR = os.path.join(HERE, "desktop")
LINUX_DOCKER_DIR = os.path.join(DESKTOP_DIR, "linux")
ANDROID_DIR = os.path.join(REPO, "tools", "android", "native")

sys.path.insert(0, DESKTOP_DIR)
import build_desktop_ntr_kit as dk  # noqa: E402

GAMES_BY_CODE = {
    "IRBO": ("eidos", "black", "fulldex-native-black"),
    "IPKE": ("hgss", "heartgold", "fulldex-native-heartgold"),
    "IPGE": ("hgss", "soulsilver", "fulldex-native-soulsilver"),
    "CPUE": ("plat", "platinum", "fulldex-native-platinum"),
}


def say(msg):
    print(msg, flush=True)


def die(msg):
    print("error: %s" % msg, file=sys.stderr, flush=True)
    sys.exit(1)


def detect_rom(rom_path):
    if not os.path.isfile(rom_path):
        die("no ROM at %s" % rom_path)
    with open(rom_path, "rb") as f:
        hdr = f.read(0x10)
    if len(hdr) < 0x10:
        die("ROM is too small to read DS header: %s" % rom_path)
    code = hdr[0x0C:0x10].decode("ascii", "replace")
    if code not in GAMES_BY_CODE:
        die("unsupported DS game code %r (supported: IPKE HeartGold, IPGE SoulSilver, CPUE Platinum, IRBO Black on Android)" % code)
    kind, kit_game, out_name = GAMES_BY_CODE[code]
    return code, kind, kit_game, out_name


def default_cache_root():
    base = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    return os.path.join(base, "fulldex-native")


def run(cmd, env=None, cwd=None):
    say("== " + " ".join(cmd))
    r = subprocess.run(cmd, env=env, cwd=cwd)
    if r.returncode != 0:
        sys.exit(r.returncode)


def find_ndk(given):
    candidates = [
        given,
        os.environ.get("ANDROID_NDK_HOME"),
        os.environ.get("ANDROID_NDK_ROOT"),
        os.environ.get("NDK"),
    ]
    for c in candidates:
        if c and os.path.isdir(c):
            return os.path.abspath(c)
    sdk_roots = [
        os.environ.get("ANDROID_HOME"),
        os.environ.get("ANDROID_SDK_ROOT"),
        os.path.expanduser("~/Library/Android/sdk"),
        os.path.expanduser("~/Android/Sdk"),
        "/opt/homebrew/share/android-commandlinetools",
    ]
    found = []
    for root in sdk_roots:
        if root and os.path.isdir(os.path.join(root, "ndk")):
            found.extend(sorted(glob.glob(os.path.join(root, "ndk", "*")), reverse=True))
    for c in found:
        if glob.glob(os.path.join(c, "toolchains", "llvm", "prebuilt", "*", "bin", "clang*")):
            return os.path.abspath(c)
    die("Android NDK not found; pass --ndk or set ANDROID_NDK_HOME")


def find_android_sdl2(sdl2_so, sdl2_inc):
    if sdl2_so and sdl2_inc:
        return os.path.abspath(sdl2_so), os.path.abspath(sdl2_inc)
    roots = []
    if os.environ.get("FULLDEX_ANDROID_SDL2"):
        roots.append(os.environ["FULLDEX_ANDROID_SDL2"])
    roots.append(os.path.join(REPO, "build-android-deps", "sdl2-arm64-v8a"))
    # Support git worktrees by checking the main checkout's build-android-deps
    try:
        common = subprocess.check_output(
            ["git", "-C", REPO, "rev-parse", "--git-common-dir"], stderr=subprocess.DEVNULL, text=True
        ).strip()
        if common:
            main_repo = os.path.abspath(os.path.join(REPO, common, ".."))
            roots.append(os.path.join(main_repo, "build-android-deps", "sdl2-arm64-v8a"))
    except Exception:
        pass
    for r in roots:
        so = sdl2_so or os.path.join(r, "lib", "libSDL2.so")
        inc = sdl2_inc or os.path.join(r, "include", "SDL2")
        if os.path.isfile(so) and os.path.isfile(os.path.join(inc, "SDL.h")):
            return os.path.abspath(so), os.path.abspath(inc)
    die("Android SDL2 not found (need libSDL2.so and include/SDL2/SDL.h); pass --sdl2-so/--sdl2-inc or set FULLDEX_ANDROID_SDL2")


def stage_builder(work, given):
    src_b = dk.get_builder(work, given)
    dst_b = os.path.join(work, "builder")
    if os.path.abspath(src_b) != os.path.abspath(dst_b):
        for part in ("hgss", "plat"):
            shutil.rmtree(os.path.join(dst_b, part), ignore_errors=True)
            shutil.copytree(os.path.join(src_b, part), os.path.join(dst_b, part),
                            ignore=shutil.ignore_patterns("__pycache__"))
    return dst_b


def build_desktop(args, rom, kind, kit_game, out_name):
    work = os.path.abspath(args.work or os.path.join(default_cache_root(), "desktop-" + kit_game))
    out_dir = os.path.abspath(args.out or os.path.join(work, "out"))
    os.makedirs(work, exist_ok=True)
    builder = stage_builder(work, args.builder)

    kit_cmd = [
        sys.executable, os.path.join(DESKTOP_DIR, "build_desktop_ntr_kit.py"),
        "--out", os.path.join(work, "kit"),
        "--work", os.path.join(work, "kit-work"),
        "--games", kit_game,
    ]
    if args.arch:
        kit_cmd += ["--arch", args.arch]
    if args.subprojects:
        kit_cmd += ["--reuse-subprojects", os.path.abspath(args.subprojects)]
    if args.firmware:
        kit_cmd += ["--firmware", os.path.abspath(args.firmware)]
    if args.sdl2_tgz:
        kit_cmd += ["--sdl2-tgz", os.path.abspath(args.sdl2_tgz)]
    if args.enet_tgz:
        kit_cmd += ["--enet-tgz", os.path.abspath(args.enet_tgz)]
    run(kit_cmd)

    script = "hgss_build_desktop.py" if kind == "hgss" else "plat_build_desktop.py"
    game_cmd = [
        sys.executable, os.path.join(DESKTOP_DIR, script),
        "--rom", rom,
        "--work", os.path.join(work, "game"),
        "--kit", os.path.join(work, "kit"),
        "--builder", builder,
        "--jobs", str(args.jobs),
        "--out", out_dir,
    ]
    if not args.clean_only:
        game_cmd.append("--hack")
    if args.tgz:
        game_cmd += ["--tgz", os.path.abspath(args.tgz)]
    if kind == "plat" and args.metang_tgz:
        game_cmd += ["--metang-tgz", os.path.abspath(args.metang_tgz)]
    run(game_cmd)
    say("done %s" % os.path.join(out_dir, out_name))


def build_android(args, rom, kind, kit_game, out_name):
    work = os.path.abspath(args.work or os.path.join(default_cache_root(), "android-" + kit_game))
    out_dir = os.path.abspath(args.out or os.path.join(work, "out"))
    os.makedirs(work, exist_ok=True)
    ndk = find_ndk(args.ndk)
    tc_bins = sorted(glob.glob(os.path.join(ndk, "toolchains", "llvm", "prebuilt", "*", "bin")))
    if not tc_bins:
        die("no LLVM toolchain under NDK %s" % ndk)
    tc_bin = tc_bins[0]
    sys.path.insert(0, ANDROID_DIR)
    from collection import install
    target = os.path.join(work, "staging") if args.collection else out_dir
    if kind == "eidos":
        from eidos.build import build
        builder = dk.get_builder(work, args.builder, eidos=True)
        game = build(builder, work, rom, tc_bin, args.jobs, target)
        say("done %s" % (install(game, out_dir) if args.collection else game))
        return
    sdl2_so, sdl2_inc = find_android_sdl2(args.sdl2_so, args.sdl2_inc)
    builder = stage_builder(work, args.builder)

    kit_work = os.path.join(work, "kit-work")
    os.makedirs(kit_work, exist_ok=True)
    if args.enet_tgz and not os.path.isdir(os.path.join(kit_work, "enet-1.3.18")):
        shutil.copyfile(os.path.abspath(args.enet_tgz), os.path.join(kit_work, "enet.tar.gz"))

    kit_cmd = [
        sys.executable, os.path.join(ANDROID_DIR, "build_android_ntr_kit.py"),
        "--ndk", ndk,
        "--sdl2-so", sdl2_so,
        "--sdl2-inc", sdl2_inc,
        "--out", os.path.join(work, "kit"),
        "--work", kit_work,
        "--games", kit_game,
    ]
    if args.subprojects:
        kit_cmd += ["--reuse-subprojects", os.path.abspath(args.subprojects)]
    if args.firmware:
        kit_cmd += ["--firmware", os.path.abspath(args.firmware)]
    run(kit_cmd)

    env = os.environ.copy()
    py_path = os.pathsep.join([os.path.join(builder, "plat"), os.path.join(builder, "hgss")])
    env["PYTHONPATH"] = py_path + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
    env["PYTHONDONTWRITEBYTECODE"] = "1"

    script = "hgss_build_android.py" if kind == "hgss" else "plat_build_android.py"
    kit_arg = os.path.join(work, "kit") if kind == "hgss" else os.path.join(work, "kit", "plat")
    game_cmd = [
        sys.executable, os.path.join(ANDROID_DIR, script),
        "--rom", rom,
        "--work", os.path.join(work, "game"),
        "--kit", kit_arg,
        "--ndk", ndk,
        "--clang", os.path.join(tc_bin, "clang"),
        "--lld", os.path.join(tc_bin, "ld.lld"),
        "--jobs", str(args.jobs),
        "--out", target,
    ]
    if not args.clean_only:
        game_cmd.append("--hack")
    if args.tgz:
        game_cmd += ["--tgz", os.path.abspath(args.tgz)]
    if kind == "plat" and args.metang_tgz:
        game_cmd += ["--metang-tgz", os.path.abspath(args.metang_tgz)]
    run(game_cmd, env=env)
    if args.collection:
        say("done %s" % install(os.path.join(target, out_name), out_dir))
        return
    say("done %s" % os.path.join(out_dir, out_name))


def build_linux_docker(args, rom, kind, kit_game, out_name):
    arch = args.arch or dk.host_arch()
    if arch not in ("arm64", "x86_64"):
        die("--arch must be arm64 or x86_64 for linux-docker")
    plat = "linux/arm64" if arch == "arm64" else "linux/amd64"
    vol = args.docker_volume or ("fulldex-native-linux-%s-%s" % (kit_game, arch))
    img = args.docker_image or ("fulldex-native-linux-%s" % arch)
    out_dir = os.path.abspath(args.out or os.path.join(default_cache_root(), "linux-%s-%s" % (kit_game, arch), "out"))

    if args.fresh:
        subprocess.run(["docker", "volume", "rm", "-f", vol], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    run(["docker", "build", "--platform", plat, "-t", img,
         "-f", os.path.join(LINUX_DOCKER_DIR, "Dockerfile"), LINUX_DOCKER_DIR])
    run(["docker", "volume", "create", vol])

    # Stage repo files, ROM, and optional cached inputs inside the Docker volume (avoids host bind-mount FD limits).
    stage = subprocess.check_output(
        ["docker", "create", "--platform", plat, "-v", "%s:/w" % vol, img, "true"], text=True
    ).strip()
    try:
        def cp_in(src, dst):
            run(["docker", "cp", src, "%s:%s" % (stage, dst)])

        # Initialize /w/in structure
        run(["docker", "run", "--rm", "--platform", plat, "-v", "%s:/w" % vol, img,
             "sh", "-c", "rm -rf /w/in/repo /w/in/cache && mkdir -p /w/in/repo/tools /w/in/repo/melonDS /w/in/cache /w/build"])
        cp_in(rom, "/w/in/rom.nds")
        for rel in ("tools/native", "tools/android", "tools/mac", "tools/focus_symbols.txt", "frontend", "melonDS/src"):
            cp_in(os.path.join(REPO, rel), "/w/in/repo/" + rel)

        inner_flags = [
            "python3", "/w/in/repo/tools/native/build.py",
            "--target", "desktop",
            "--rom", "/w/in/rom.nds",
            "--work", "/w/build",
            "--out", "/w/build/out",
            "--jobs", str(args.jobs),
        ]
        if args.clean_only:
            inner_flags.append("--clean-only")
        if args.builder:
            cp_in(os.path.abspath(args.builder), "/w/in/cache/builder")
            inner_flags += ["--builder", "/w/in/cache/builder"]
        if args.subprojects:
            cp_in(os.path.abspath(args.subprojects), "/w/in/cache/subprojects")
            inner_flags += ["--subprojects", "/w/in/cache/subprojects"]
        if args.firmware:
            cp_in(os.path.abspath(args.firmware), "/w/in/cache/firmware.bin")
            inner_flags += ["--firmware", "/w/in/cache/firmware.bin"]
        if args.sdl2_tgz:
            cp_in(os.path.abspath(args.sdl2_tgz), "/w/in/cache/sdl2.tar.gz")
            inner_flags += ["--sdl2-tgz", "/w/in/cache/sdl2.tar.gz"]
        if args.enet_tgz:
            cp_in(os.path.abspath(args.enet_tgz), "/w/in/cache/enet.tar.gz")
            inner_flags += ["--enet-tgz", "/w/in/cache/enet.tar.gz"]
        if args.tgz:
            cp_in(os.path.abspath(args.tgz), "/w/in/cache/game.tar.gz")
            inner_flags += ["--tgz", "/w/in/cache/game.tar.gz"]
        if args.metang_tgz:
            cp_in(os.path.abspath(args.metang_tgz), "/w/in/cache/metang.tar.gz")
            inner_flags += ["--metang-tgz", "/w/in/cache/metang.tar.gz"]
    finally:
        subprocess.run(["docker", "rm", "-f", stage], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    run(["docker", "run", "--rm", "--platform", plat, "-v", "%s:/w" % vol, img] + inner_flags)

    # Copy built game folder back to the host out_dir
    os.makedirs(out_dir, exist_ok=True)
    dst_game = os.path.join(out_dir, out_name)
    shutil.rmtree(dst_game, ignore_errors=True)
    grab = subprocess.check_output(
        ["docker", "create", "--platform", plat, "-v", "%s:/w" % vol, img, "true"], text=True
    ).strip()
    try:
        run(["docker", "cp", "%s:/w/build/out/%s" % (grab, out_name), dst_game])
    finally:
        subprocess.run(["docker", "rm", "-f", grab], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    say("done %s (volume: %s, image: %s)" % (dst_game, vol, img))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--target", required=True, choices=("desktop", "android", "linux-docker"),
                    help="build target: host desktop (macOS/Linux), Android arm64, or Linux inside Docker")
    ap.add_argument("--rom", required=True, help="path to the DS ROM (clean or hack)")
    ap.add_argument("--work", help="working/cache directory (default: ~/.cache/fulldex-native/<target>-<game>)")
    ap.add_argument("--out", help="output directory for fulldex-native-<game>/ (default: WORK/out)")
    ap.add_argument("--collection", action="store_true",
                    help="Android: put each variant in a fingerprint subfolder under --out")
    ap.add_argument("--clean-only", action="store_true", help="enforce upstream clean-ROM checksum (reject hacks)")
    ap.add_argument("--arch", choices=("arm64", "x86_64"), help="target CPU arch for desktop or linux-docker")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2, help="parallel compile jobs")
    ap.add_argument("--builder", default=os.environ.get("FULLDEX_NATIVE_BUILDER"),
                    help="unpacked FullDex Native Builder directory (hgss/, plat/); downloaded if omitted")
    ap.add_argument("--subprojects", default=os.environ.get("FULLDEX_SUBPROJECTS"),
                    help="cached checkout dir containing libntr, libntrsystem, libntrwifi, libntrdwc, libvct")
    ap.add_argument("--firmware", default=os.environ.get("FULLDEX_FIRMWARE"), help="optional firmware.bin")
    ap.add_argument("--sdl2-tgz", default=os.environ.get("FULLDEX_SDL2_TGZ"), help="cached SDL2 source tarball")
    ap.add_argument("--enet-tgz", default=os.environ.get("FULLDEX_ENET_TGZ"), help="cached enet source tarball")
    ap.add_argument("--tgz", help="cached decomp source tarball (pokeheartgold-pc or pokeplatinum)")
    ap.add_argument("--metang-tgz", help="cached metang source tarball (Platinum only)")
    ap.add_argument("--ndk", help="Android NDK directory (android target)")
    ap.add_argument("--sdl2-so", help="Android arm64 libSDL2.so (android target)")
    ap.add_argument("--sdl2-inc", help="Android SDL2 include dir containing SDL.h (android target)")
    ap.add_argument("--docker-volume", help="Docker volume name (linux-docker target)")
    ap.add_argument("--docker-image", help="Docker image tag (linux-docker target)")
    ap.add_argument("--fresh", action="store_true", help="remove existing Docker volume before building (linux-docker)")
    args = ap.parse_args()

    rom = os.path.abspath(args.rom)
    code, kind, kit_game, out_name = detect_rom(rom)
    say("ROM %s -> %s (%s, output %s)" % (code, kit_game, "clean-only" if args.clean_only else "hack-enabled", out_name))

    if args.target != "android" and (kind == "eidos" or args.collection):
        die("Black and --collection require --target android")
    if args.target == "desktop":
        build_desktop(args, rom, kind, kit_game, out_name)
    elif args.target == "android":
        build_android(args, rom, kind, kit_game, out_name)
    else:
        build_linux_docker(args, rom, kind, kit_game, out_name)


if __name__ == "__main__":
    main()
