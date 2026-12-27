"""Builds mod/stick_measure.dll from source. Needs Python 3 and git; see README.md."""
import os, pathlib, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent
LOADER = "https://github.com/veilednet/DirtTownModLoader"
COMMIT = "e55a108dc09c130a7b1e6e84776880ff147724eb"   # the version of the loader's SDK and Dear ImGui 1.92.9 this was made with

def run(*a, cwd=HERE):
    print("+", *a); subprocess.run([str(x) for x in a], cwd=cwd, check=True)

sdk = HERE / "third_party" / "DirtTownModLoader"
if not sdk.exists():
    run("git", "clone", LOADER, sdk)
run("git", "checkout", "--quiet", COMMIT, cwd=sdk)
imgui = sdk / "third_party" / "imgui-1.92.9-docking"
obj = HERE / "obj"; obj.mkdir(exist_ok=True)
cxx = [sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu"]
flags = ["-O2", "-std=c++20", "-DNDEBUG", "-DWIN32_LEAN_AND_MEAN", "-DNOMINMAX", f"-I{sdk / 'sdk'}", f"-I{imgui}", '-DIMGUI_USER_CONFIG="imconfig_game.h"']
objs = []
for f in [imgui / f"{n}.cpp" for n in ("imgui", "imgui_draw", "imgui_tables", "imgui_widgets")] + [HERE / "src" / "stick_measure.cpp"]:
    o = obj / (f.stem + ".o"); objs.append(o); run(*cxx, *flags, "-w", "-c", f, "-o", o)
out = HERE / "mod" / "stick_measure.dll"
run(*cxx, "-shared", "-s", "-o", out, *objs)
for extra in list((HERE / "mod").glob("*.lib")) + list((HERE / "mod").glob("*.pdb")):
    extra.unlink()
print("Built", out, os.path.getsize(out), "bytes")
