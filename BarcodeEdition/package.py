"""Package the QR companion and its native tools."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile,ZIP_DEFLATED

from panel_build import build, HERE, ROOT

def main():
    panel = build()
    work = HERE/"build"
    poc = ROOT/"BarcodePOC"
    py = Path(sys.executable)
    scratch = work/"tmp"
    scratch.mkdir(exist_ok=True)
    env=dict(os.environ,TEMP=str(scratch),TMP=str(scratch),PYTHONDONTWRITEBYTECODE="1",
             PYINSTALLER_CONFIG_DIR=str(work/"pyi-cache"))
    def run(*args):
        subprocess.run(list(map(str,args)),cwd=work,env=env,check=True)
    args=[py,"-B","-m","PyInstaller","--noconfirm","--onedir","--windowed","--noupx","--name","CockpitQR",
          "--specpath",work,"--workpath",work/"pyi-work","--distpath",work/"packed","--paths",poc]
    for f in ("SeatTrial.exe","StageCapture.exe","FocusWatch.exe","CockpitSimClient.dll","CockpitAlignQRLayer.dll","Cockpit-QR-Test.apk"):
        args+=["--add-data",str(poc/"output"/f)+";output"]
    for name in ("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll"):
        args+=["--add-data",str(Path(os.environ["QR_CRT"])/name)+";output"]
    for name in ("adb.exe","AdbWinApi.dll","AdbWinUsbApi.dll","NOTICE.txt"):
        args+=["--add-data",str(Path(os.environ["ANDROID_HOME"])/"platform-tools"/name)+";tools/adb"]
    for f in (work/(panel.name+".zip"), HERE/"QuickStart.md", HERE/"Install-QRLayer.ps1"):
        args+=["--add-data",str(f)+";docs"]
    run(*args,HERE/"companion.py")
    packed=work/"packed/CockpitQR"
    bundle=work/"payload.zip"
    with ZipFile(bundle,"w",ZIP_DEFLATED,compresslevel=5) as archive:
        for f in sorted(packed.rglob("*")):
            if f.is_file(): archive.write(f,f.relative_to(packed))
    digest=hashlib.sha256(bundle.read_bytes()).hexdigest()[:20]
    (work/"bundle_id.h").write_text('#define BUNDLE_ID L"'+digest+'"\n')
    (work/"payload.rc").write_text('101 RCDATA "payload.zip"\n')
    vs=Path(os.environ["QR_VS"])/"VC/Auxiliary/Build/vcvars64.bat"
    env["QR_VCVARS"]=str(vs)
    cmd=('call "%QR_VCVARS%" >nul && rc /nologo /fo payload.res payload.rc && '
         'cl /nologo /O2 /EHsc /MT /std:c++17 /DUNICODE /D_UNICODE /I. '
         '"..\\launcher.cpp" payload.res /Fe"Barcode Cockpit Align.exe" /link /SUBSYSTEM:WINDOWS shell32.lib user32.lib')
    script=work/"build-launcher.cmd"
    script.write_text("@echo off\n"+cmd+"\n",encoding="ascii")
    run("cmd.exe","/d","/c",str(script))
    import shutil
    shutil.copy2(work/"Barcode Cockpit Align.exe",HERE/"Barcode Cockpit Align.exe")

if __name__=="__main__":
    main()
