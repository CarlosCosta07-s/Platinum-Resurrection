#!/usr/bin/env python3
"""Gera o executável a partir da sua ROM, em um comando.

  python tools/build.py sua_rom.nds                    # para este computador
  python tools/build.py sua_rom.nds --windows SDL2DIR  # .exe compilado no Linux

No Windows, rode no terminal "MSYS2 UCRT64" (ver README). SDL2DIR é a pasta
x86_64-w64-mingw32 do pacote SDL2-devel-*-mingw.
"""
import argparse
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EIDOS = ROOT / "third_party" / "eidos"
XMAP_REPO = "https://github.com/pret/pokeplatinum"


def run(*cmd):
    subprocess.run([str(c) for c in cmd], check=True, cwd=ROOT)


def output(*cmd):
    return subprocess.run([str(c) for c in cmd], check=True, capture_output=True, text=True).stdout.split()


def sdl_flags(args):
    if args.windows:
        base = args.windows.resolve()
        cflags = [f"-I{base / 'include' / 'SDL2'}", "-Dmain=SDL_main"]
        libs = [f"-L{base / 'lib'}", "-static", "-lmingw32", "-lSDL2main", "-lSDL2", "-mwindows",
                "-ldinput8", "-ldxguid", "-ldxerr8", "-luser32", "-lgdi32", "-lwinmm", "-limm32",
                "-lole32", "-loleaut32", "-lshell32", "-lsetupapi", "-lversion", "-luuid"]
        return cflags, libs
    pkg = shutil.which("pkg-config") or shutil.which("pkgconf")
    if not pkg:
        raise SystemExit("instale o pkg-config e o SDL2 (ver README)")
    static = ["--static"] if os.name == "nt" else []
    cflags, libs = output(pkg, "--cflags", "sdl2"), output(pkg, *static, "--libs", "sdl2")
    if os.name == "nt":              # um .exe só, sem DLLs para levar junto
        libs = ["-static", *libs]
    return cflags, libs


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("rom", type=Path)
    ap.add_argument("--windows", type=Path, metavar="SDL2DIR", help="compilação cruzada com MinGW")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    args = ap.parse_args()
    rom = args.rom.resolve()

    prefix = "x86_64-w64-mingw32-" if args.windows else ""
    cc = os.environ.get("CC", prefix + "gcc")
    ar = prefix + "ar"
    for tool in (cc, ar, "git"):
        if not shutil.which(tool):
            raise SystemExit(f"'{tool}' não encontrado (ver README)")
    windows = bool(args.windows) or os.name == "nt"

    if not (ROOT / "pret-xmap" / "platinumus.xMAP").exists():
        run("git", "clone", "--depth", "1", "-b", "xmap", XMAP_REPO, "pret-xmap")
    py = sys.executable
    run(py, "tools/extract_rom.py", rom)
    run(py, "tools/import_symbols.py", "pret-xmap/platinumus.xMAP")
    run(py, "recompiler/recompile.py", "extract", "-s", "extract/symbols.json", "-o", "generated")

    out = Path("build") / ("windows" if windows else "linux")
    shutil.rmtree(ROOT / out, ignore_errors=True)
    (ROOT / out / "game").mkdir(parents=True)
    (ROOT / out / "rt").mkdir()

    cflags, libs = sdl_flags(args)
    inc = ["-Iruntime", f"-I{EIDOS / 'sdk'}", f"-I{EIDOS / 'engine' / 'g2d'}", f"-I{EIDOS / 'engine' / 'g3d'}", f"-I{EIDOS / 'engine' / 'frame'}", f"-I{EIDOS / 'engine' / 'audio'}", f"-I{EIDOS / 'sdk' / 'arm7'}"]
    jobs, game, rt = [], [], []
    for name in (ROOT / "generated" / "files.txt").read_text().split():
        obj = out / "game" / (name[:-2] + ".o")
        game.append(obj)
        jobs.append([cc, "-std=gnu11", "-O1", "-Iruntime", "-c", f"generated/{name}", "-o", obj])
    g3d = EIDOS / "engine" / "g3d"
    g3d_sources = [g3d / name for name in ("gx.c", "hw3d.c", "light.c", "mtx.c", "raster.c", "texture.c")]
    sound_sources = [EIDOS / "sdk" / "arm7" / "snd_seq.c", EIDOS / "sdk" / "arm7" / "snd_hw.c", EIDOS / "engine" / "audio" / "swav.c"]
    sources = sorted((ROOT / "runtime").glob("*.c")) + sorted((ROOT / "runtime" / "hud").glob("*.c")) + sorted((EIDOS / "engine" / "g2d").glob("*.c")) + g3d_sources + sound_sources
    for src in sources:
        obj = out / "rt" / (src.parent.name + "_" + src.stem + ".o")
        rt.append(obj)
        warn = ["-Wall", "-Wextra"] if "runtime" in src.parts else ["-ffunction-sections"]
        jobs.append([cc, "-std=gnu11", "-O2", *warn, *inc, *cflags, "-c", src, "-o", obj])

    print(f"compilando {len(jobs)} arquivos (leva alguns minutos)...", flush=True)
    with ThreadPoolExecutor(args.jobs) as pool:
        list(pool.map(lambda cmd: run(*cmd), jobs))

    lib = out / "libgame.a"
    run(ar, "rcs", lib, *game)
    exe = out / ("platinum.exe" if windows else "platinum")
    run(cc, *rt, "-Wl,--gc-sections", "-Wl,--whole-archive", lib, "-Wl,--no-whole-archive", *libs, "-lm", "-o", exe)
    print(f"pronto: {exe}")


if __name__ == "__main__":
    main()
