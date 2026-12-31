"""Packs the downloaded artwork into romfs/art.pak. Usage: pack_art.py <pkhex folder> <pokeapi folder> <output>
Names: "6-1fs" is a box sprite (species, form, female, shiny), "h6s" a large image, "ball4" a Poke Ball."""
import io, os, re, struct, sys
from multiprocessing import Pool
from PIL import Image

LARGE = 240  # the size the details panel needs on a 1080p TV


def large(job):
    name, path = job
    im = Image.open(path).convert("RGBA")
    im.thumbnail((LARGE, LARGE), Image.LANCZOS)
    out = io.BytesIO()
    im.quantize(256, method=Image.Quantize.FASTOCTREE).save(out, "PNG", optimize=True)
    return name, out.getvalue()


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
    home, jobs = os.path.join(pokeapi, "sprites", "pokemon", "other", "home"), []
    for sub, end in (("", ""), ("shiny", "s"), ("female", "f"), (os.path.join("shiny", "female"), "fs")):
        folder = os.path.join(home, sub)
        for f in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
            m = re.fullmatch(r"(\d+)\.png", f)
            if m and 1 <= int(m[1]) <= 1025:
                jobs.append(("h" + m[1] + end, os.path.join(folder, f)))
    with Pool() as pool:
        art.update(pool.map(large, jobs, chunksize=16))
    if small < 2000 or len(jobs) < 2000:
        sys.exit("Only found %d small and %d large images, so something didn't download." % (small, len(jobs)))
    names = sorted(art, key=lambda n: n.encode())
    pos, head, body = 12 + 32 * len(names), [], []
    for n in names:
        head.append(struct.pack("<24sII", n.encode(), pos, len(art[n])))
        body.append(art[n])
        pos += len(art[n])
    with open(target + ".part", "wb") as f:
        f.write(b"PKSMART1" + struct.pack("<I", len(names)) + b"".join(head) + b"".join(body))
    os.replace(target + ".part", target)
    print("Artwork ready: %d box sprites and icons, %d large images, %.1f MB" % (small, len(jobs), pos / 1e6))


if __name__ == "__main__":
    main(*sys.argv[1:4])
