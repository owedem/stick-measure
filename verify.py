"""Checks that the DLL in release/Stick_Measure.zip is the one this source builds.

Run build.py first. The two files are compared byte for byte, leaving out only the build time and checksum
that every Windows DLL carries in its header."""
import hashlib, pathlib, struct, sys, zipfile
HERE = pathlib.Path(__file__).resolve().parent
ZIP = HERE / "release" / "Stick_Measure.zip"
WANT = {"README.txt", "mods/stick_measure/mod.toml", "mods/stick_measure/stick_measure.dll", "mods/stick_measure/stick_measure_licences.txt"}

def plain(data):
    b = bytearray(data); pe = struct.unpack_from("<I", b, 0x3C)[0]
    if b[pe:pe + 4] != b"PE\0\0": sys.exit("not a Windows DLL")
    b[pe + 8:pe + 12] = b[pe + 88:pe + 92] = bytes(4)      # build time, checksum
    return bytes(b)

bad = 0
with zipfile.ZipFile(ZIP) as z:
    names = {n for n in z.namelist() if not n.endswith("/")}
    if names != WANT: print("FAIL unexpected files:", sorted(names ^ WANT)); bad += 1
    shipped = z.read("mods/stick_measure/stick_measure.dll"); built = (HERE / "mod" / "stick_measure.dll").read_bytes()
    if plain(shipped) == plain(built): print("OK   the DLL in the zip matches this source")
    else: print("FAIL the DLL in the zip is not what this source builds"); bad += 1
    for n in ("mod.toml", "stick_measure_licences.txt"):
        same = z.read("mods/stick_measure/" + n).replace(b"\r\n", b"\n") == (HERE / "mod" / n).read_bytes().replace(b"\r\n", b"\n")
        print("OK  " if same else "FAIL", n); bad += not same
print("SHA-256 of the zip:", hashlib.sha256(ZIP.read_bytes()).hexdigest())
print("SHA-256 of its DLL:", hashlib.sha256(shipped).hexdigest())
sys.exit(1 if bad else 0)
