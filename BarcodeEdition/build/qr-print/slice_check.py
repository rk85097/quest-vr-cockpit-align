import json
import os
import subprocess
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
for letter in sys.argv[1:] or ["A", "B"]:
    out = here / ("slice-" + letter)
    out.mkdir(exist_ok=True)
    env = os.environ.copy()
    for var,sub in (("TEMP","temp"),("TMP","temp"),("APPDATA","appdata"),
                    ("LOCALAPPDATA","local"),("USERPROFILE","home")):
        env[var] = str(here / sub)
    project = here.parents[1]/"Print"/f"Cockpit-QR-{letter}.3mf"
    args = ["E:/Program Files/Bambu Studio/bambu-studio.exe","--datadir",str(here/"data"),
            "--debug","3","--arrange","0","--outputdir",str(out),"--slice","1",
            "--export-3mf",f"sliced-{letter}.3mf",str(project)]
    with (out/"stdout.txt").open("wb") as log:
        proc = subprocess.run(args,cwd=out,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=150)
    print(letter,proc.returncode,(out/"result.json").read_text() if (out/"result.json").exists() else None)
