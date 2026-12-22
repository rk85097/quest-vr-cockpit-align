import json
import math
import re
import subprocess
import zipfile
from collections import Counter
from pathlib import Path
from xml.etree import ElementTree as ET

import cv2
import numpy as np
from make_markers import CORE, HERE, OUTPUT, ROOT, target


def inspect_mesh(model, letter):
    ns = {"m":CORE}
    assert model.get("unit")=="millimeter"
    assert [c.get("objectid") for c in model.findall("m:resources/m:object[@id='3']/m:components/m:component", ns)] == ["1","2"]
    item = model.find("m:build/m:item", ns)
    assert item.get("objectid")=="3" and item.get("transform").split()[:9]==list("100010001")
    vol = 0
    for i in range(2):
        obj = model.find(f"m:resources/m:object[@id='{i+1}']", ns)
        assert obj.get("pindex")==str(i) and obj.get("pid")=="8"
        xyz = np.array([[float(v.get(k)) for k in "xyz"] for v in obj.findall("m:mesh/m:vertices/m:vertex", ns)])
        tris = np.array([[int(t.get(k)) for k in ("v1","v2","v3")] for t in obj.findall("m:mesh/m:triangles/m:triangle", ns)])
        counts = Counter((a,b) for a,b,c in tris for a,b in ((a,b),(b,c),(c,a)))
        assert all(n==1 and counts[(b,a)]==n for (a,b),n in counts.items())
        a,b,c = xyz[tris].transpose(1,0,2)
        normals = np.cross(b-a,c-a)
        assert np.all(np.linalg.norm(normals,axis=1)>0)
        part_vol = (a*np.cross(b,c)).sum()/6
        assert part_vol>0
        vol+=part_vol
        assert np.allclose(np.ptp(xyz,axis=0), (204.6,204.6,2.2) if i==0 else (155.,155.,.6))
        assert np.allclose(xyz[:,:2].min(axis=0), (-102.3,-102.3) if i==0 else (-77.5,-77.5))
        assert np.isclose(xyz[:,2].max(),2.2)
    assert np.isclose(vol,204.6**2*2.2,atol=1e-5,rtol=0)


def top_layer(gcode):
    # Independently render the *extrusion paths* at the final height in build plate coordinates.
    lines=gcode.splitlines()
    start=max(i for i,line in enumerate(lines) if line=="; CHANGE_LAYER")
    assert lines[start+1]=="; Z_HEIGHT: 2.2"
    x,y,tool,role=None,None,None,None
    px=8
    im=np.full((1800,1800),255,np.uint8)
    def pixel(x,y):
        return round((x-52.5)*px),round((273.5-y)*px)
    for i,line in enumerate(lines):
        if re.match(r"^T[01]( |$)",line):
            tool=int(line[1])
        if i<start:
            continue
        if line.startswith("; FEATURE: "):
            role=line[11:]
        if line.startswith(("G0 ","G1 ","G2 ","G3 ")):
            fields={k:float(v) for k,v in re.findall(r"\b([XYE])(-?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+))",line.split(";")[0])}
            nx,ny=fields.get("X",x),fields.get("Y",y)
            if (role in ("Outer wall","Inner wall","Top surface","Gap infill") and
                    tool in (0,1) and fields.get("E",0)>0 and None not in (x,y,nx,ny)):
                cv2.line(im,pixel(x,y),pixel(nx,ny),0 if tool else 255,4)
            x,y=nx,ny
    return im,pixel


for letter in "AB":
    project=OUTPUT/f"Cockpit-QR-{letter}.3mf"
    with zipfile.ZipFile(project) as z:
        assert z.testzip() is None
        inspect_mesh(ET.fromstring(z.read("3D/3dmodel.model")),letter)
        settings=ET.fromstring(z.read("Metadata/model_settings.config"))
        assert [p.get("value") for p in settings.findall("./object/part/metadata[@key='extruder']")]==["1","2"]
    folder=HERE/f"slice-{letter}"
    with zipfile.ZipFile(folder/f"sliced-{letter}.3mf") as z:
        info=ET.fromstring(z.read("Metadata/slice_info.config"))
        assert [p.get("color") for p in info.findall(".//plate/filament")]==["#FFFFFF","#161616"]
        assert all(p.get("used_for_object")=="true" for p in info.findall(".//plate/filament"))
        assert [(p.get("filament_list"),p.get("layer_ranges")) for p in info.findall(".//layer_filament_list")]==[("0","0 7"),("0 1","8 10")]
        im,px=top_layer(z.read("Metadata/plate_1.gcode").decode())
    rows=target(letter)
    for j in range(33):
        for i in range(33):
            x,y=px(62.7+(i+.5)*6.2,263.3-(j+.5)*6.2)
            black=4<=i<29 and 4<=j<29 and rows[j-4][i-4]=="1"
            patch=im[y-8:y+9,x-8:x+9]
            assert (np.mean(patch)<128)==black, (letter,i,j,patch.mean())
    src=np.float32([(0,0),(1799,0),(1799,1799),(0,1799)])
    dst=np.float32([(364,187),(964,257),(923,992),(291,1091)])
    angle=cv2.warpPerspective(im,cv2.getPerspectiveTransform(src,dst),(1280,1280),borderValue=238)
    for name,data in [("front",cv2.resize(im,(900,900))),("oblique",angle)]:
        png=folder/(name+".png")
        assert cv2.imwrite(str(png),data)
        cmd=["E:/Program Files/DataGrip 2024.3.3/jbr/bin/java.exe","-XX:-UsePerfData","-Djava.awt.headless=true",
             f"-Djava.io.tmpdir={HERE/'temp'}",f"-Duser.home={HERE/'home'}","-cp",
             str(ROOT/"BarcodePOC/build")+";"+str(ROOT/"BarcodePOC/tools/zxing-core-3.5.3.jar"),
             "local.cockpitalign.qrtest.VerifyCorners",str(png),letter]
        test=subprocess.run(cmd,check=True,capture_output=True,text=True)
        assert test.stdout.strip()
        print(f"{letter}: {name} sliced paths passed Quest decoder and corner estimator")
