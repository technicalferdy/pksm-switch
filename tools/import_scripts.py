"""Builds romfs/scripts from a copy of FlagBrew's PKSM-Scripts. Usage: import_scripts.py <PKSM-Scripts folder> <romfs/scripts>
Their folders on the 3DS become the Switch ones. Left out: scripts that only help a 3DS (they patch it, or fetch from GPSS) and the examples."""
import os, shlex, shutil, sys

SKIP = {"poke-transporter-redirect.c", "dream-radar-redirect.c", "legal-living-dex.c", "script-receiver.c", "example.c", "edit-tester.c", "delete-script.c"}
src, out = os.path.join(sys.argv[1], "src"), sys.argv[2]
shutil.rmtree(out, ignore_errors=True)
count = [0, 0]


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if os.path.exists(path):
        print("two scripts share the name", path)
    with open(path, "wb") as f:
        f.write(data)


for game in ("LGPE", "USUM", "SM", "ORAS", "XY", "B2W2", "BW", "HGSS", "PT", "DP", "RS", "E", "FRLG"):
    listing = os.path.join(src, "scripts%s.txt" % game)
    if not os.path.exists(listing):
        continue
    for line in open(listing, encoding="utf-8"):
        if line.startswith("#") or not line.strip():
            continue
        a, name, sub, data = shlex.split(line), None, "", b"PKSMSCRIPT"
        i = 0
        while i < len(a):
            if a[i] == "-d":
                sub = a[i + 1]
                i += 2
            elif a[i] == "-i":
                offset, length, payload, repeat = a[i + 1:i + 5]
                length = int(length, 0)
                try:
                    payload = int(payload, 0).to_bytes(length, "little")
                except ValueError:
                    payload = open(os.path.join(sys.argv[1], payload), "rb").read()[:length]
                data += int(offset, 0).to_bytes(4, "little") + len(payload).to_bytes(4, "little") + payload + int(repeat, 0).to_bytes(4, "little")
                i += 5
            else:
                name = a[i]
                i += 1
        write(os.path.join(out, game.lower(), sub, name + ".pksm"), data)
        count[0] += 1
for folder, _, files in os.walk(src):
    for f in sorted(files):
        if not f.endswith(".c") or f in SKIP:
            continue
        text = open(os.path.join(folder, f), encoding="utf-8").read().replace("\r\n", "\n")
        text = text.replace("/3ds/PKSM", "/switch/pksm").replace("/3ds/pksm", "/switch/pksm").replace('"/3ds"', '"/switch"')
        if f == "RSE-RTC.c":  # the original writes outside the save: variable 0x4040 is number 0x40 in the list
            text = text.replace("(0x4040 * 2)", "(0x40 * 2)")
        write(os.path.join(out, os.path.relpath(folder, src), f), text.encode())
        count[1] += 1
print("%d simple scripts and %d longer ones" % tuple(count))
