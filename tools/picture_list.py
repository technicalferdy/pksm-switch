"""Makes romfs/pictures.txt, the list PKSM-NX downloads the Pokemon pictures by. It holds git object names only, no pictures.
Usage: picture_list.py <clone of PokeAPI/sprites> <clone of kwsch/PKHeX> <output>. Clones made with --filter=blob:none --no-checkout are enough.
Keep it in step with pack_art.py, which makes the same set on a computer."""
import os, re, subprocess, sys


def files(repo, folder):
    """Every file in the folder, and the name git knows its contents by."""
    lines = subprocess.run(["git", "-C", repo, "ls-tree", "-r", "-z", "HEAD", folder], capture_output=True, text=True, check=True).stdout.split("\0")[:-1]
    return {path: info.split()[2] for info, path in (x.split("\t", 1) for x in lines)}


def head(repo):
    return subprocess.run(["git", "-C", repo, "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()


def main(api, pkhex, target):
    home = "sprites/pokemon/other/home/"
    there = {f[len(home):]: id for f, id in files(api, home).items() if f.endswith(".png")}
    forms, listed = {str(n): [str(n)] for n in range(1, 1026)}, set()
    for line in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "forms.txt")):
        if line.startswith("#"):
            continue
        species, form, file = line.split()
        if species not in listed:
            listed.add(species)
            forms[species].remove(species)
        name = species if form == "0" else species + "-" + form
        name = {"25-8": "25-8p", "133-1": "133-1p"}.get(name, name)
        if species == "869":
            name = "869-%s-0" % form
        forms.setdefault(file, []).append(name)
    out, have = {}, set()
    # The everyday ones come first, so most boxes fill up early.
    for sub, end in (("", ""), ("shiny/", "s"), ("female/", "f"), ("shiny/female/", "fs")):
        for file, names in sorted(forms.items(), key=lambda x: int(re.match(r"\d+", x[0])[0])):
            if names and sub + file + ".png" in there:
                out.setdefault(there[sub + file + ".png"], []).extend(n + end for n in names)
                have.update(n + end for n in names)
    img, gaps = "PKHeX.Drawing.PokeSprite/Resources/img/", {}
    for folder, prefix in (("ball", "_"), ("Big Pokemon Sprites", "b_"), ("Big Shiny Sprites", "b_"), ("Artwork Pokemon Sprites", "a_"), ("Artwork Shiny Sprites", "a_")):
        for f, id in sorted(files(pkhex, img + folder).items()):
            f = f.rsplit("/", 1)[1]
            n = f[len(prefix):-4]
            if f.startswith(prefix) and f.endswith(".png") and n not in have and n != "0":  # 0 is an empty picture
                have.add(n)
                gaps.setdefault(id, []).append(n)
    with open(target, "w") as f:
        f.write("# Made by tools/picture_list.py. Where each Pokemon picture is, and the names PKSM knows it by. The pictures belong to Nintendo and its partners.\n")
        f.write("# From %s at %s, and %s at %s.\n" % (home, head(api), img, head(pkhex)))
        f.write("@P https://github.com/kwsch/PKHeX\n" + "".join("P %s %s\n" % (id, ",".join(n)) for id, n in gaps.items()))
        f.write("@H https://github.com/PokeAPI/sprites\n" + "".join("H %s %s\n" % (id, ",".join(n)) for id, n in out.items()))
    print(len(out), "3D pictures,", len(gaps), "others,", len(have), "names")


if __name__ == "__main__":
    main(*sys.argv[1:4])
