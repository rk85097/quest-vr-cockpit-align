from pathlib import Path
import hashlib, os, subprocess, sys, zipfile
root=Path.cwd()
community=Path(r'E:\MSFS2024\Community').resolve(strict=True)
name='vr-cockpit-align-panel'
target=(community/name).resolve(strict=True)
assert target.parent==community and target.name==name
live=Path(os.environ['LOCALAPPDATA'])/'Programs/VRCockpitAlign/1.0'
bundle=live/(name+'.zip')
new=root/'MSFS-Package'/(name+'.zip')
files=[]
with zipfile.ZipFile(bundle) as old, zipfile.ZipFile(new) as current:
    assert set(current.namelist())==set(old.namelist())
    for member in current.namelist():
        path=Path(member)
        dest=(community/path).resolve(strict=True)
        assert path.parts[0]==name and target in dest.parents and dest.is_file()
        data=current.read(member)
        assert (root/'MSFS-Package'/path).read_bytes()==data
        assert dest.read_bytes() in (old.read(member), data), 'Modified package file: '+str(dest)
        if dest.read_bytes()!=data: files.append((dest,data))
    if bundle.read_bytes()!=new.read_bytes(): files.append((bundle,new.read_bytes()))
for dest,data in files:
    stage=dest.with_name(dest.name+'.update')
    with stage.open('xb') as f:f.write(data)
    os.replace(stage,dest)
    assert dest.read_bytes()==data
print('Verified Community package and installed archive.')
subprocess.run([sys.executable,'-B',str(root/'out/panel-check/reload-companion.py'),sys.argv[1]],check=True)
