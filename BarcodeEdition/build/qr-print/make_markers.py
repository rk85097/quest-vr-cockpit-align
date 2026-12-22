import json
import re
import zipfile
from collections import defaultdict
from pathlib import Path
from xml.etree import ElementTree as ET

import cv2
import numpy as np


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUTPUT = ROOT / "BarcodeEdition" / "Print"
PROFILES = Path("E:/Program Files/Bambu Studio/resources/profiles/BBL")
CORE = "http://schemas.microsoft.com/3dmanufacturing/core/2015/02"
REL = "http://schemas.openxmlformats.org/package/2006/relationships"
MF = "http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"
THUMB = "http://schemas.openxmlformats.org/package/2006/relationships/metadata/thumbnail"
MODULE = 6200  # integer micrometres
GRID = 33
BOTTOM, SEAM, TOP = 0, 1600, 2200
MID = GRID * MODULE // 2
WHITE, BLACK = 0, 1
PARTS = ("White backing and border", "Black QR inlay")
MACHINE = "Bambu Lab H2C 0.4 nozzle"
PROCESS = "0.20mm Standard @BBL H2C"
FILAMENT = "Bambu PLA Basic @BBL H2C"


def target(letter):
    source = (ROOT / "BarcodePOC/android/CardCorners.java").read_text()
    match = re.search(r"String\[\]\s+" + letter + r"\s*=\s*\{(.*?)\};", source, re.S)
    rows = re.findall(r'"([01]{25})"', match.group(1))
    assert len(rows) == 25
    return rows


def polygons(rows):
    def color(x, y):
        if 4 <= x < 29 and 4 <= y < 29:
            return int(rows[28 - y][x - 4])
        return WHITE

    # A microscopic white bridge at a diagonal contact keeps each solid manifold.
    clip = 20
    saddles = set()
    for x in range(1, GRID):
        for y in range(1, GRID):
            nw, ne, sw, se = color(x-1,y), color(x,y), color(x-1,y-1), color(x,y-1)
            if nw == se and ne == sw and nw != ne:
                saddles.add((x * MODULE, y * MODULE))
    for x in range(GRID):
        for y in range(GRID):
            corners = [(i*MODULE,j*MODULE) for i,j in ((x,y),(x+1,y),(x+1,y+1),(x,y+1))]
            points = []
            for i, (cx, cy) in enumerate(corners):
                if (cx,cy) in saddles:
                    for sx,sy in (corners[i-1], corners[(i+1)%4]):
                        points.append((cx + (sx-cx)*clip//MODULE, cy + (sy-cy)*clip//MODULE))
                else:
                    points.append((cx,cy))
            yield color(x,y), points
    for x,y in sorted(saddles):
        yield WHITE, [(x-clip,y),(x,y-clip),(x+clip,y),(x,y+clip)]


class Mesh:
    def __init__(self):
        self.vertices = {}
        self.faces = []

    def surface(self, xyz):
        ids = [self.vertices.setdefault(v,len(self.vertices)) for v in xyz]
        self.faces.extend((ids[0],ids[i],ids[i+1]) for i in range(1,len(ids)-1))

    def plane(self, points, z, down=False):
        self.surface([(x,y,z) for x,y in (reversed(points) if down else points)])

    def wall(self, a, b, lo, hi):
        self.surface([(*a,lo),(*b,lo),(*b,hi),(*a,hi)])


def geometry(rows):
    white, black = Mesh(), Mesh()
    sides = defaultdict(list)
    for color, points in polygons(rows):
        white.plane(points, BOTTOM, down=True)
        white.plane(points, TOP if color == WHITE else SEAM)
        if color == BLACK:
            black.plane(points, SEAM, down=True)
            black.plane(points, TOP)
        for a,b in zip(points,points[1:]+points[:1]):
            sides[tuple(sorted((a,b)))].append((color,a,b))
    for neighbors in sides.values():
        if len(neighbors) == 1:
            color,a,b = neighbors[0]
            assert color == WHITE
            white.wall(a,b,BOTTOM,TOP)
        else:
            assert len(neighbors) == 2
            if neighbors[0][0] != neighbors[1][0]:
                for color,a,b in neighbors:
                    (white,black)[color].wall(a,b,SEAM,TOP)
    return white, black


def xml(el):
    return ET.tostring(el,encoding="utf-8",xml_declaration=True)


def model(letter,meshes):
    root = ET.Element("model",{"unit":"millimeter","xml:lang":"en-US","xmlns":CORE,
                              "xmlns:BambuStudio":"http://schemas.bambulab.com/package/2021"})
    for key,value in (("Application","BambuStudio-02.08.02.61"),("BambuStudio:3mfVersion","1"),
                      ("Title",f"Cockpit QR {letter}"),("Thumbnail_Middle","/Metadata/plate_1.png")):
        ET.SubElement(root,"metadata",name=key).text = value
    resources = ET.SubElement(root,"resources")
    colors = ET.SubElement(resources,"basematerials",id="8")
    for name,rgba in (("White PLA","#FFFFFFFF"),("Black PLA","#161616FF")):
        ET.SubElement(colors,"base",name=name,displaycolor=rgba)
    for idx,mesh in enumerate(meshes):
        obj = ET.SubElement(resources,"object",id=str(idx+1),type="model",name=PARTS[idx],pid="8",pindex=str(idx))
        solid = ET.SubElement(obj,"mesh")
        verts = ET.SubElement(solid,"vertices")
        for x,y,z in mesh.vertices:
            ET.SubElement(verts,"vertex",x=f"{(x-MID)/1000:.3f}",y=f"{(y-MID)/1000:.3f}",z=f"{z/1000:.3f}")
        tris = ET.SubElement(solid,"triangles")
        for a,b,c in mesh.faces:
            ET.SubElement(tris,"triangle",v1=str(a),v2=str(b),v3=str(c))
    obj = ET.SubElement(resources,"object",id="3",type="model",name=f"Cockpit QR {letter}")
    components = ET.SubElement(obj,"components")
    for i in ("1","2"):
        ET.SubElement(components,"component",objectid=i)
    build = ET.SubElement(root,"build")
    ET.SubElement(build,"item",objectid="3",transform="1 0 0 0 1 0 0 0 1 165 161 0",printable="1")
    return xml(root)


def model_config(letter,meshes):
    root = ET.Element("config")
    def meta(el,k,v):
        ET.SubElement(el,"metadata",key=k,value=v)
    obj = ET.SubElement(root,"object",id="3")
    meta(obj,"name",f"Cockpit QR {letter}")
    meta(obj,"extruder","1")
    for i,mesh in enumerate(meshes,1):
        part = ET.SubElement(obj,"part",id=str(i),subtype="normal_part")
        meta(part,"name",PARTS[i-1])
        meta(part,"extruder",str(i))
        ET.SubElement(part,"mesh_stat",face_count=str(len(mesh.faces)),edges_fixed="0",degenerate_facets="0",
                      facets_removed="0",facets_reversed="0",backwards_edges="0")
    plate = ET.SubElement(root,"plate")
    for k,v in (("plater_id","1"),("plater_name",f"Cockpit QR {letter}"),("locked","false"),
                ("thumbnail_file","Metadata/plate_1.png"),("filament_map_mode","Auto For Flush")):
        meta(plate,k,v)
    instance = ET.SubElement(plate,"model_instance")
    for k,v in (("object_id","3"),("instance_id","0"),("identify_id","41")):
        meta(instance,k,v)
    return xml(root)


def stock(kind,name):
    path = next((PROFILES/kind).rglob(name+".json"))
    source = json.loads(path.read_text("utf-8"))
    result = stock(kind,source["inherits"]) if "inherits" in source else {}
    for included in source.get("include",[]):
        result.update(stock(kind,included))
    internal = {"inherits","include","from","name","type","setting_id","instantiation","description",
                "compatible_printers","compatible_prints","version","filament_id"}
    result.update({k:v for k,v in source.items() if k not in internal})
    return result


def settings():
    c = stock("machine",MACHINE)
    c.update(stock("process",PROCESS))
    for k,v in stock("filament",FILAMENT).items():
        c[k] = v*2 if isinstance(v,list) else v
    c.update({"version":"02.08.02.61","printer_settings_id":MACHINE,"print_settings_id":PROCESS,
              "filament_settings_id":[FILAMENT,FILAMENT],"filament_ids":["GFA00","GFA00"],
              "filament_colour":["#FFFFFF","#161616"],"filament_map":["1","2"],"filament_map_mode":"Auto For Flush",
              "filament_self_index":["1"]*3+["2"]*3,"nozzle_volume_type":["Standard","Standard"],
              "flush_multiplier":["1","1"],"flush_multiplier_fast":["1.2","1.2"],
              "filament_multi_colour":["#FFFFFF","#161616"],"filament_colour_type":["2","2"],
              "curr_bed_type":"Textured PEI Plate","wipe_tower_x":["115"],"wipe_tower_y":["273"],
              "flush_volumes_matrix":["0","250","900","0"]*2,"flush_volumes_vector":["140"]*4})
    return json.dumps(c,indent=1)


def make(letter):
    rows = target(letter)
    meshes = geometry(rows)
    image = np.ones((33,33),np.uint8)*255
    image[4:29,4:29] = [[0 if c=="1" else 255 for c in row] for row in rows]
    img = cv2.resize(image,(528,528),interpolation=cv2.INTER_NEAREST)
    thumb = cv2.imencode(".png",img)[1].tobytes()
    types = ET.Element("Types",xmlns="http://schemas.openxmlformats.org/package/2006/content-types")
    for ext,mime in (("rels","application/vnd.openxmlformats-package.relationships+xml"),
                     ("model","application/vnd.ms-package.3dmanufacturing-3dmodel+xml"),
                     ("config","application/octet-stream"),("png","image/png")):
        ET.SubElement(types,"Default",Extension=ext,ContentType=mime)
    rel = ET.Element("Relationships",xmlns=REL)
    ET.SubElement(rel,"Relationship",Id="model",Type=MF,Target="/3D/3dmodel.model")
    ET.SubElement(rel,"Relationship",Id="preview",Type=THUMB,Target="/Metadata/plate_1.png")
    OUTPUT.mkdir(exist_ok=True)
    out = OUTPUT/f"Cockpit-QR-{letter}.3mf"
    with zipfile.ZipFile(out,"w",zipfile.ZIP_DEFLATED,compresslevel=7) as z:
        for k,v in (("[Content_Types].xml",xml(types)),("_rels/.rels",xml(rel)),
                    ("3D/3dmodel.model",model(letter,meshes)),("Metadata/model_settings.config",model_config(letter,meshes)),
                    ("Metadata/project_settings.config",settings()),("Metadata/plate_1.png",thumb)):
            z.writestr(k,v)
    print(out, out.stat().st_size)


if __name__ == "__main__":
    for letter in "AB":
        make(letter)
