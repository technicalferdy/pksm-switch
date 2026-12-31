"""Packs the downloaded artwork into romfs/art.pak. Usage: pack_art.py <pkhex folder> <pokeapi folder> <output>
Names: "6-1fs" is a box sprite (species, form, female, shiny), "h6-1fs" the same as a large image, "_ball4" a Poke Ball.
Both come from Pokemon HOME's 3D pictures. tools/forms.txt says which one shows each form. PKHeX's sprites fill any gaps."""
import io, os, re, struct, sys
from multiprocessing import Pool
from PIL import Image

LARGE, SMALL = 240, 104  # what the details panel and a box slot need on a 1080p TV


def render(job):
    """One 3D picture, trimmed and in both sizes, for every name that uses it."""
    path, names = job
    im = Image.open(path).convert("RGBA")
    im = im.crop(im.getchannel("A").getbbox() or (0, 0) + im.size)
    made = {}
    for size, prefix in ((LARGE, "h"), (SMALL, "")):
        t = im.copy()
        t.thumbnail((size, size), Image.LANCZOS)
        out = io.BytesIO()
        t.quantize(256, method=Image.Quantize.FASTOCTREE).save(out, "PNG", optimize=True)
        for n in names:
            made[prefix + n] = out.getvalue()
    return made


def trimmed(path):
    """Cuts away the empty edges, so a small Pokemon isn't lost in its slot."""
    im = Image.open(path).convert("RGBA")
    out = io.BytesIO()
    im.crop(im.getchannel("A").getbbox() or (0, 0) + im.size).save(out, "PNG", optimize=True)
    return out.getvalue()


def main(pkhex, pokeapi, target):
    art = {}
    img = os.path.join(pkhex, "PKHeX.Drawing.PokeSprite", "Resources", "img")
    # Pixel sprites first. The newest Pokemon only exist in the second set.
    for folder, prefix in (("Big Pokemon Sprites", "b_"), ("Big Shiny Sprites", "b_"), ("Artwork Pokemon Sprites", "a_"), ("Artwork Shiny Sprites", "a_"), ("ball", "_")):
        for f in sorted(os.listdir(os.path.join(img, folder))):
            if f.startswith(prefix) and f.endswith(".png"):
                if f[len(prefix):-4] not in art:
                    art[f[len(prefix):-4]] = trimmed(os.path.join(img, folder, f))
    small = len(art)
    home, jobs = os.path.join(pokeapi, "sprites", "pokemon", "other", "home"), {}
    forms = {str(n): [str(n)] for n in range(1, 1026)}  # file -> the sprites it shows
    listed = set()
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "forms.txt")) as f:
        for line in f:
            if line.startswith("#"):
                continue
            species, form, file = line.split()
            if species not in listed:
                listed.add(species)
                forms[species].remove(species)
            # The app looks for "6", then "6-1". Partner Pikachu and Eevee, and Alcremie, are named as PKHeX names them.
            name = species if form == "0" else species + "-" + form
            name = {"25-8": "25-8p", "133-1": "133-1p"}.get(name, name)
            if species == "869":
                name = "869-%s-0" % form
            forms.setdefault(file, []).append(name)
    for sub, end in (("", ""), ("shiny", "s"), ("female", "f"), (os.path.join("shiny", "female"), "fs")):
        for file, names in forms.items():
            path = os.path.join(home, sub, file + ".png")
            if names and os.path.isfile(path):
                jobs[path] = [n + end for n in names]
    with Pool() as pool:
        for made in pool.map(render, sorted(jobs.items()), chunksize=16):
            art.update(made)
    if small < 2000 or len(jobs) < 2500:
        sys.exit("Only found %d sprites and %d 3D pictures, so something didn't download." % (small, len(jobs)))
    names = sorted(art, key=lambda n: n.encode())
    pos, head, body = 12 + 32 * len(names), [], []
    for n in names:
        head.append(struct.pack("<24sII", n.encode(), pos, len(art[n])))
        body.append(art[n])
        pos += len(art[n])
    with open(target + ".part", "wb") as f:
        f.write(b"PKSMART1" + struct.pack("<I", len(names)) + b"".join(head) + b"".join(body))
    os.replace(target + ".part", target)
    print("Artwork ready: %d 3D pictures, %d images in all, %.1f MB" % (len(jobs), len(art), pos / 1e6))


if __name__ == "__main__":
    main(*sys.argv[1:4])
