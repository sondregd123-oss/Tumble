"""Makes Tumble.zip (with the guide, and the starter mod turned off) and Netherite.zip from build.sh's OUT:
python pack.py OUT_FOLDER ZIP_FOLDER"""
import os
import re
import sys
import zipfile

root, out = sys.argv[1:3]
guide = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "MODDING.md"), encoding="utf-8").read()
guide = re.sub(r"\[([^\]]+)\]\((?:source|tools|netherite-mod)/[^)]+\)", r"\1 (in the LegacyEX source)", guide)
for zip_name, mods in (("Tumble.zip", ("tumble", "starter")), ("Netherite.zip", ("netherite",))):
    with zipfile.ZipFile(os.path.join(out, zip_name), "w", zipfile.ZIP_DEFLATED) as z:
        if "tumble" in mods:
            z.writestr("TUMBLE.md", guide)
        for mod in mods:
            for folder, _, files in os.walk(os.path.join(root, "Windows64", "mods", mod)):
                for name in files:
                    path = os.path.join(folder, name)
                    inside = os.path.relpath(path, root).replace(os.sep, "/")
                    z.write(path, inside + ".off" if inside.endswith("starter/mod.json") else inside)
