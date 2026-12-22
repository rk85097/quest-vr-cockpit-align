import json
from pathlib import Path
import xml.etree.ElementTree as ET
from zipfile import ZipFile, ZIP_DEFLATED

HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
from spb import encode_panel

NAME="vr-cockpit-align-qr"

def build():
    doc=ET.parse(HERE/"panel/Panel.xml").getroot()
    spb=doc.findtext("Filename")
    html=(HERE/"panel/Panel.html").read_text(encoding="utf-8")
    prefix="html_ui/InGamePanels/VRCockpitAlignQR/"
    svg='''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" fill="none" stroke="white" stroke-width="4"><path d="M6 6h20v20H6zM38 6h20v20H38zM6 38h20v20H6z"/><path d="M13 16h6m26 0h6M13 48h6m20-11v9h9v11m-9-2v4m18-22v10m-4 7h6"/></svg>'''
    files={prefix+"Panel.html":html.encode(), "InGamePanels/"+spb:encode_panel(doc),
           "html_ui/icons/toolbar/ICON_TOOLBAR_VR_COCKPIT_QR.svg":svg.encode()}
    for name in ("Panel.js","Panel.css"):
        files[prefix+name]=(HERE/"panel"/name).read_bytes()
    rows=[{"path":k,"size":len(v),"date":134405568000000000} for k,v in sorted(files.items())]
    manifest=dict(dependencies=[],content_type="MISC",title="VR Cockpit Align QR",manufacturer="",
                  creator="VR Cockpit Align",package_version="1.0.0",minimum_game_version="1.9.0",
                  total_package_size=str(sum(r["size"] for r in rows)))
    files["layout.json"]=json.dumps({"content":rows},indent=2).encode()
    files["manifest.json"]=json.dumps(manifest,indent=2).encode()
    dest=HERE/"build"/NAME
    with ZipFile(HERE/"build"/(NAME+".zip"),"w",ZIP_DEFLATED) as z:
        for k,v in files.items():
            (dest/k).parent.mkdir(parents=True,exist_ok=True)
            (dest/k).write_bytes(v)
            z.writestr(NAME+"/"+k,v)
    return dest

if __name__=="__main__":
    build()
