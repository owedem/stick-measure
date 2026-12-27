"""Checks that the DLL in release/Stick_Measure.zip is the one this source builds.

Run build.py first. The two files are compared byte for byte, leaving out only the build time and checksum
that every Windows DLL carries in its header."""
import hashlib, os, pathlib, struct, sys, zipfile
HERE = pathlib.Path(__file__).resolve().parent
ZIP = HERE / "release" / "Stick_Measure.zip"
WANT = {"README.txt", "mods/stick_measure/mod.toml", "mods/stick_measure/stick_measure.dll", "mods/stick_measure/stick_measure_licences.txt"}

def plain(data):
    b = bytearray(data); pe = struct.unpack_from("<I", b, 0x3C)[0]
    if b[pe:pe + 4] != b"PE\0\0": sys.exit("not a Windows DLL")
    b[pe + 8:pe + 12] = b[pe + 88:pe + 92] = bytes(4)      # build time, checksum
    return bytes(b)

def parts(data):                                           # the DLL's sections, to say where two builds differ
    pe = struct.unpack_from("<I", data, 0x3C)[0]; count, opt = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]; out = {}
    for i in range(count):
        at = pe + 24 + opt + 40 * i; size, start = struct.unpack_from("<II", data, at + 16); out[data[at:at + 8].rstrip(b"\0").decode()] = data[start:start + size]
    return out

def say(text): print(("::error::" if os.environ.get("GITHUB_ACTIONS") else "FAIL ") + text)

bad = 0
with zipfile.ZipFile(ZIP) as z:
    names = {n for n in z.namelist() if not n.endswith("/")}
    if names != WANT: print("FAIL unexpected files:", sorted(names ^ WANT)); bad += 1
    shipped = z.read("mods/stick_measure/stick_measure.dll"); built = (HERE / "mod" / "stick_measure.dll").read_bytes()
    if plain(shipped) == plain(built): print("OK   the DLL in the zip matches this source")
    else:
        a, b = parts(shipped), parts(built); bad += 1
        where = [f"{n} ({len(a.get(n, b''))} and {len(b.get(n, b''))} bytes, {sum(x != y for x, y in zip(a.get(n, b''), b.get(n, b'')))} differ)" for n in sorted(a.keys() | b.keys()) if a.get(n) != b.get(n)]
        i = next((i for i, (x, y) in enumerate(zip(plain(shipped), plain(built))) if x != y), -1)
        say(f"the DLL in the zip ({len(shipped)} bytes) is not what this source builds ({len(built)} bytes). Different: {', '.join(where) or 'header only'}. First at {i}: {shipped[i:i + 24].hex()} and {built[i:i + 24].hex()}")
    for n in ("mod.toml", "stick_measure_licences.txt"):
        same = z.read("mods/stick_measure/" + n).replace(b"\r\n", b"\n") == (HERE / "mod" / n).read_bytes().replace(b"\r\n", b"\n")
        print("OK  " if same else "FAIL", n); bad += not same
print("SHA-256 of the zip:", hashlib.sha256(ZIP.read_bytes()).hexdigest())
print("SHA-256 of its DLL:", hashlib.sha256(shipped).hexdigest())
sys.exit(1 if bad else 0)
