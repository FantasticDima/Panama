"""Cross-check our C ZIP/DEFLATE reader against Python's zipfile."""
import hashlib
import os
import subprocess
import sys
import tempfile
import zipfile

ROOT = r"C:\3ds\j2me-3ds"
EXE = os.path.join(ROOT, "test", "out", "host_zip_test.exe")
MANIFEST_EXE = os.path.join(ROOT, "test", "out", "host_manifest_test.exe")
DATA = os.path.join(ROOT, "test", "data")

cases = []


def add_case(path, entry):
    cases.append((path, entry))


# 1. synthetic J2ME-style jar (deflated)
add_case(os.path.join(DATA, "sample.jar"), "META-INF/MANIFEST.MF")
add_case(os.path.join(DATA, "sample.jar"), "res/data.bin")
add_case(os.path.join(DATA, "sample.jar"), "com/example/snake/SnakeMidlet.class")

# 2. synthetic jar with STORED entries
stored_path = os.path.join(DATA, "stored.jar")
with zipfile.ZipFile(stored_path, "w", zipfile.ZIP_STORED) as z:
    z.writestr("META-INF/MANIFEST.MF", "MIDlet-Name: Stored Test\nMIDlet-1: Stored, , a.B\n")
    z.writestr("big.bin", bytes(range(256)) * 300)
add_case(stored_path, "META-INF/MANIFEST.MF")
add_case(stored_path, "big.bin")

# 3. real-world jars, if present
for jar in [
    r"C:\Users\dimam\Documents\Minecraft Folder\versions\26.2\26.2.jar",
]:
    if os.path.exists(jar):
        with zipfile.ZipFile(jar) as z:
            infos = sorted(z.infolist(), key=lambda i: i.file_size)
            # a mid-size deflated entry and the largest one
            for pick in (infos[len(infos) // 2], infos[-1]):
                add_case(jar, pick.filename)

fails = 0
for path, entry in cases:
    with zipfile.ZipFile(path) as z:
        try:
            expected = z.read(entry)
        except KeyError:
            print(f"SKIP  {entry} (not in archive)")
            continue
    with tempfile.NamedTemporaryFile(delete=False, suffix=".bin") as tf:
        out = tf.name
    r = subprocess.run([EXE, path, entry, out], capture_output=True, text=True)
    if r.returncode != 0:
        print(f"FAIL  {os.path.basename(path)}:{entry} -> {r.stdout.strip()} {r.stderr.strip()}")
        fails += 1
        os.unlink(out)
        continue
    got = open(out, "rb").read()
    os.unlink(out)
    if got == expected:
        print(f"PASS  {os.path.basename(path)}:{entry}  {len(got)} bytes")
    else:
        print(f"FAIL  {os.path.basename(path)}:{entry}  got {len(got)} want {len(expected)}")
        fails += 1

# 4. manifest parser on the synthetic J2ME jar
r = subprocess.run([MANIFEST_EXE, os.path.join(DATA, "sample.jar")], capture_output=True, text=True)
print("---- manifest parse ----")
print(r.stdout.strip())
if "midlets=2" not in r.stdout or "Snake Deluxe" not in r.stdout:
    fails += 1
    print("FAIL manifest expectations")

# 5. error paths
r = subprocess.run([EXE, os.path.join(DATA, "sample.jar"), "does/not/exist"], capture_output=True, text=True)
ok_missing = "rc=-1" in r.stdout
print("PASS  missing entry -> rc=-1" if ok_missing else f"FAIL missing entry: {r.stdout}")
fails += 0 if ok_missing else 1

print(f"\n{'ALL PASS' if fails == 0 else str(fails) + ' FAILURE(S)'}")
sys.exit(1 if fails else 0)
