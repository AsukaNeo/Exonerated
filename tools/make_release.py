#!/usr/bin/env python3
"""make_release.py - build Exonerated's downloadable zip. Run from deathrow/.

  py -3 tools/make_release.py [--version 0.9.0-beta] [--skip-build]

Release builds can only be made here, on a machine with the game: the code
inside the exe is lifted from the player's own default.xbe at build time, so
no CI can build it. This script:

  1. configures build-release/ with -DDR_RELEASE=ON (no search of this
     machine's game folders; see CMakeLists.txt) and builds it;
  2. assembles dist/Exonerated-<version>/ from an allow-list: the exe, a short
     player README, the shader presets and librashader, and the licences
     (no exonerated.ini: the exe writes one from its linked defaults on
     first start, so unzipping an update never resets settings);
  3. zips it, then checks the zip holds exactly the allow-list, no game files,
     and no copy of the game's default.xbe inside the exe.

Run on Linux, it makes the Linux download instead, a .tar.gz: the exe alone,
with SDL2 and the rest linked in, so that it needs only glibc (GLIBC_MAX or
newer). SDL2 has to be a static build of its own that loads the system's
libraries as it starts, which a distribution's libSDL2.a does not; give its
folder with SDL2_DIR. docs/developers.md has the commands.

Nothing is published: upload the zip yourself (a GitHub release draft).
"""
import argparse
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tarfile
import zipfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
TOOLKIT = os.path.abspath(os.path.join(ROOT, "..", "xboxrecomp"))
BUILD = os.path.join(ROOT, "build-release")
DIST = os.path.join(ROOT, "dist")
LINUX = sys.platform.startswith("linux")
GLIBC_MAX = (2, 35)         # Ubuntu 22.04, Debian 12, Fedora 36

# The Shader setting: the presets in assets/shaders, and the librashader build
# that runs them. That build is made by hand once per version and isn't kept in
# this repository; the hash stops any other zip from shipping by accident.
LIBRASHADER_ZIP = os.environ.get("LIBRASHADER_ZIP") or os.path.join(
    ROOT, "..", "..", "librashader-build", "out",
    "librashader-x86_64-windows-d3d11-v0.12.0-asukaneo1.zip")
LIBRASHADER_SHA256 = "a47c8a3be8677cedb4722360d680ca2c2fb6cf90df713a7b6dc06ba689e9c50d"
# AMD's headers, which the FSR preset includes: the one place .h may ship.
SHADER_HEADERS = ("shaders/edge-smoothing/fsr/shaders/ffx_a.h",
                  "shaders/edge-smoothing/fsr/shaders/ffx_fsr1.h")


def librashader_dir():
    """Unpacks the pinned librashader zip under build-release/."""
    if not os.path.isfile(LIBRASHADER_ZIP):
        sys.exit("missing %s (set LIBRASHADER_ZIP)" % LIBRASHADER_ZIP)
    got = hashlib.sha256(open(LIBRASHADER_ZIP, "rb").read()).hexdigest()
    if got != LIBRASHADER_SHA256:
        sys.exit("%s is not the pinned build: sha256 %s" % (LIBRASHADER_ZIP, got))
    out = os.path.join(BUILD, "librashader")
    with zipfile.ZipFile(LIBRASHADER_ZIP) as z:
        z.extractall(out)
    return out


def shader_files():
    """Published name -> source for everything in assets/shaders."""
    root = os.path.join(ROOT, "assets", "shaders")
    files = {}
    for d, _, names in os.walk(root):
        for n in names:
            src = os.path.join(d, n)
            files["shaders/" + os.path.relpath(src, root).replace(os.sep, "/")] = src
    return files


def runtime_dlls():
    """Published name -> source: Microsoft's Visual C++ runtime, beside the exe.

    The exe imports it and a clean Windows has none, so without these the game
    does not start there. They can't be linked in: the Vulkan SDK's glslang is
    built for the DLL runtime. From Build Tools' redistributable folder."""
    roots = [os.environ.get("ProgramFiles(x86)", ""), os.environ.get("ProgramFiles", "")]
    found = []
    for r in filter(None, roots):
        found += glob.glob(os.path.join(r, "Microsoft Visual Studio", "*", "*", "VC", "Redist",
                                        "MSVC", "*", "x64", "Microsoft.VC*.CRT"))
    if not found:
        sys.exit("no Visual C++ redistributable folder found (Build Tools' VC\\Redist)")
    newest = max(found, key=lambda p: [int(n) for n in
                                       os.path.basename(os.path.dirname(os.path.dirname(p))).split(".")
                                       if n.isdigit()])
    return {n: os.path.join(newest, n)
            for n in ("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll")}


def toolkit_licenses():
    """The licences both downloads carry."""
    return {
        "licenses/Exonerated-LICENSE.txt": os.path.join(ROOT, "LICENSE"),
        "licenses/Exonerated-NOTICE.txt": os.path.join(ROOT, "NOTICE"),
        "licenses/xboxrecomp-LICENSE.txt": os.path.join(TOOLKIT, "LICENSE"),
        "licenses/xboxrecomp-NOTICE.txt": os.path.join(TOOLKIT, "NOTICE"),
        "licenses/LGPL-2.1.txt": os.path.join(TOOLKIT, "LICENSES", "LGPL-2.1.txt"),
        # glslang is linked in for the Vulkan renderer (xboxrecomp NOTICE).
        "licenses/glslang-LICENSE.txt": os.path.join(ROOT, "licenses", "glslang-LICENSE.txt"),
    }


# Published name -> source. Nothing else may be in the zip.
def allow_list(exe):
    if LINUX:
        return {
            "Exonerated": exe,
            "README.txt": None,                 # generated
            "hud_textures.txt": os.path.join(ROOT, "assets", "hud_textures.txt"),
            **toolkit_licenses(),
            "licenses/SDL2-LICENSE.txt": os.path.join(ROOT, "licenses", "SDL2-LICENSE.txt"),
            "licenses/zlib-LICENSE.txt": os.path.join(ROOT, "licenses", "zlib-LICENSE.txt"),
            "licenses/DejaVu-LICENSE.txt": os.path.join(ROOT, "licenses", "DejaVu-LICENSE.txt"),
        }
    lib = librashader_dir()
    return {
        "Exonerated.exe": exe,
        "README.txt": None,                     # generated
        # How RecompLauncher sets the game up; the game itself never reads it.
        "recomplauncher.json": os.path.join(ROOT, "recomplauncher.json"),
        **runtime_dlls(),
        # The match HUD's textures HUD upscaling redraws: keys only, no images.
        "hud_textures.txt": os.path.join(ROOT, "assets", "hud_textures.txt"),
        # No vulkan.pipelist: its vertex shaders are translated from the game's own
        # vertex programs. Each player's PC builds its own in shadercache.
        **toolkit_licenses(),
        "librashader.dll": os.path.join(lib, "librashader.dll"),
        "licenses/librashader-LICENSE.txt": os.path.join(lib, "LICENSE.md"),
        "licenses/librashader-SOURCE.txt": os.path.join(lib, "SOURCE.txt"),
        "licenses/librashader-THIRDPARTY.txt": os.path.join(lib, "THIRDPARTY.txt"),
        **shader_files(),
    }

FORBIDDEN_EXT = (".xbe", ".iso", ".xiso", ".wmv", ".xmv", ".par", ".wav", ".bmp",
                 ".png", ".log", ".c", ".h", ".pdb", ".json", ".pipelist")


def run(cmd):
    print(">", " ".join(cmd))
    subprocess.run(cmd, cwd=ROOT, check=True)


def git_version():
    try:
        out = subprocess.run(["git", "describe", "--tags", "--always", "--dirty"],
                             cwd=ROOT, capture_output=True, text=True, check=True)
        return out.stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "dev"


def find_game_xbe():
    for d in (os.environ.get("RECOMP_GAME_DIR") or "", os.path.join(ROOT, "game"), os.path.join(TOOLKIT, "game_files")):
        p = os.path.join(d, "default.xbe")
        if os.path.isfile(p):
            return p
    return None


def verify_linux(tar_path, exe):
    """What the exe asks of the player's system, and that it can be run."""
    problems = []
    env = dict(os.environ, LC_ALL="C")
    out = subprocess.run(["objdump", "-p", exe], capture_output=True, text=True,
                         check=True, env=env).stdout
    needs = set(re.findall(r"NEEDED\s+(\S+)", out))
    extra = needs - {"libc.so.6", "libm.so.6", "ld-linux-x86-64.so.2"}
    if extra:
        problems.append("the exe needs %s from the player's system" % ", ".join(sorted(extra)))
    newest = max(tuple(int(n) for n in v.split("."))
                 for v in re.findall(r"GLIBC_([0-9]+(?:\.[0-9]+)+)", out))
    if newest > GLIBC_MAX:
        problems.append("the exe needs glibc %d.%d (see src/glibc_posix.c)" % newest[:2])
    with tarfile.open(tar_path) as t:
        for m in t:
            if m.mode != (0o755 if m.name.endswith("/Exonerated") else 0o644):
                problems.append("wrong permissions: " + m.name)
    return problems


def verify(zip_path, names, exe_bytes):
    problems = []
    # Every Visual C++ runtime DLL the exe names has to be in the zip.
    for dll in set(re.findall(rb"(?:msvcp|vcruntime|concrt|vcomp)[0-9a-z_]*\.dll", exe_bytes.lower())):
        if dll.decode() not in names:
            problems.append("the exe needs %s, which the zip lacks" % dll.decode())
    if LINUX:
        with tarfile.open(zip_path) as t:
            listed = [m.name for m in t if not m.isdir()]
    else:
        with zipfile.ZipFile(zip_path) as z:
            listed = [i.filename for i in z.infolist() if not i.is_dir()]
    root = listed[0].split("/", 1)[0] + "/" if listed else ""
    rel = sorted(n[len(root):] for n in listed)
    if rel != sorted(names):
        problems.append("zip contents differ from the allow-list: %s" %
                        sorted(set(rel) ^ set(names)))
    for n in rel:
        if n.lower().endswith(FORBIDDEN_EXT) and n not in SHADER_HEADERS and n != "recomplauncher.json":
            problems.append("forbidden file type in zip: " + n)
    # The exe must not carry the game's own program file. Its header and a
    # few windows from inside it are looked for byte for byte.
    xbe = find_game_xbe()
    if xbe:
        data = open(xbe, "rb").read()
        probes = [data[:256]]
        # Windows of varied bytes only: padding (runs of zeros) is in any exe.
        for start in range(len(data) // 8, len(data), len(data) // 8):
            for o in range(start, min(start + 65536, len(data) - 128), 64):
                if len(set(data[o:o + 128])) >= 32:
                    probes.append(data[o:o + 128])
                    break
        hits = sum(1 for p in probes if p and p in exe_bytes)
        if hits:
            problems.append("%d of %d probes from default.xbe found inside the exe"
                            % (hits, len(probes)))
    else:
        print("note: no default.xbe found to check the exe against")
    # Paths from this machine are not secret, but they do not belong in a
    # player's download either.
    for marker in (ROOT.encode(), TOOLKIT.encode()):
        if marker.lower() in exe_bytes.lower():
            print("warning: the exe contains a path from this machine (%s)" % marker.decode())
    return problems


def uncommitted(repo, paths):
    """Uncommitted changes under paths in repo, as `git status --short` lines."""
    try:
        out = subprocess.run(["git", "status", "--short", "--"] + paths, cwd=repo,
                             capture_output=True, text=True, check=True)
        return out.stdout.splitlines()
    except (OSError, subprocess.CalledProcessError):
        return ["(could not run git in %s)" % repo]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--version", default=None)
    ap.add_argument("--skip-build", action="store_true",
                    help="package the existing build-release/ exe")
    ap.add_argument("--allow-dirty", action="store_true",
                    help="test build: allow uncommitted source changes")
    args = ap.parse_args()
    version = args.version or git_version()

    # A published build must be reproducible from commits: other work in
    # progress (diagnostic probes and the like) must not ride along.
    dirty = (["xboxrecomp: " + l for l in uncommitted(TOOLKIT, ["src"])] +
             ["deathrow: " + l for l in uncommitted(ROOT, ["src", "CMakeLists.txt",
                                                           "patches", "seeds"])])
    if dirty:
        print("uncommitted source changes:\n  " + "\n  ".join(dirty))
        if not args.allow_dirty:
            sys.exit("commit them first, or pass --allow-dirty for a test build "
                     "that must not be published")
        version += "-dirty" if not version.endswith("-dirty") else ""

    if not args.skip_build:
        conf = ["cmake", "-S", ".", "-B", BUILD, "-DDR_RELEASE=ON", "-DDR_VERSION=" + version]
        if LINUX:
            conf += ["-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_C_COMPILER=clang",
                     "-DCMAKE_CXX_COMPILER=clang++", "-DZLIB_USE_STATIC_LIBS=ON"]
        run(conf)
        run(["cmake", "--build", BUILD, "--config", "Release", "--parallel"])
    exe = os.path.join(BUILD, "Release", "deathrow_recomp.exe")
    if LINUX:
        built = os.path.join(BUILD, "deathrow_recomp")
        exe = built + ".stripped"
        if os.path.isfile(built):
            run(["strip", "-o", exe, built])
    if not os.path.isfile(exe):
        sys.exit("no release exe at %s; build it first" % exe)

    name = "Exonerated-%s" % version
    stage = os.path.join(DIST, name)
    if os.path.isdir(stage):
        shutil.rmtree(stage)
    os.makedirs(os.path.join(stage, "licenses"))
    files = allow_list(exe)
    for dest, src in files.items():
        out = os.path.join(stage, *dest.split("/"))
        os.makedirs(os.path.dirname(out), exist_ok=True)
        if src:
            if not os.path.isfile(src):
                sys.exit("missing %s (for %s)" % (src, dest))
            shutil.copyfile(src, out)
    readme = open(os.path.join(ROOT, "tools", "release_readme_linux.txt" if LINUX else
                               "release_readme.txt"), encoding="utf-8").read()
    with open(os.path.join(stage, "README.txt"), "w", encoding="utf-8",
              newline="\n" if LINUX else "\r\n") as f:
        f.write(readme.replace("{version}", version))

    zip_path = os.path.join(DIST, name + ("-linux-x64.tar.gz" if LINUX else "-windows-x64.zip"))
    if os.path.exists(zip_path):
        os.remove(zip_path)
    if LINUX:
        def plain(m):           # nothing about this machine's user in it
            m.uid = m.gid = 0
            m.uname = m.gname = ""
            m.mode = 0o755 if m.name.endswith("/Exonerated") else 0o644
            return m
        with tarfile.open(zip_path, "w:gz", compresslevel=9) as t:
            for dest in files:
                t.add(os.path.join(stage, *dest.split("/")), name + "/" + dest, filter=plain)
    else:
        with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for dest in files:
                z.write(os.path.join(stage, *dest.split("/")), name + "/" + dest)

    problems = verify(zip_path, list(files), open(exe, "rb").read())
    if LINUX:
        problems += verify_linux(zip_path, exe)
    if problems:
        for p in problems:
            print("PROBLEM:", p)
        sys.exit("the zip failed its checks; do not publish it")
    digest = hashlib.sha256(open(zip_path, "rb").read()).hexdigest()
    with open(os.path.join(DIST, "SHA256SUMS.txt"), "w", newline="\n") as f:
        f.write("%s  %s\n" % (digest, os.path.basename(zip_path)))
    print("ok: %s (%.1f MB)" % (zip_path, os.path.getsize(zip_path) / 1048576.0))
    print("sha256: %s" % digest)


if __name__ == "__main__":
    main()
