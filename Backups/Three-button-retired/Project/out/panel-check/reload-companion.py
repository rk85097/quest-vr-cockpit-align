import ctypes as c, hashlib, os, shutil, subprocess, sys, time
from ctypes import wintypes as wt
from pathlib import Path
root=Path.cwd()
live=Path(os.environ['LOCALAPPDATA'])/'Programs/VRCockpitAlign/1.0'
exe='VRCockpitAlign.exe'
pid=int(sys.argv[1])
u=c.WinDLL('user32',use_last_error=True)
u.GetWindowThreadProcessId.argtypes=[wt.HWND,c.POINTER(wt.DWORD)]
u.GetClassNameW.argtypes=[wt.HWND,wt.LPWSTR,c.c_int]
u.GetDlgItem.argtypes=[wt.HWND,c.c_int];u.GetDlgItem.restype=wt.HWND
u.SendMessageTimeoutW.argtypes=[wt.HWND,wt.UINT,wt.WPARAM,wt.LPARAM,wt.UINT,wt.UINT,c.POINTER(c.c_size_t)]
cb=c.WINFUNCTYPE(wt.BOOL,wt.HWND,wt.LPARAM)
windows=[]
@cb
def collect(h,data):
    owner=wt.DWORD();u.GetWindowThreadProcessId(h,c.byref(owner))
    cls=c.create_unicode_buffer(160);u.GetClassNameW(h,cls,len(cls))
    if owner.value==pid and cls.value=='VRCockpitAlign.Window.1':windows.append(h)
    return True
u.EnumWindows(collect,0)
assert len(windows)==1,"Unexpected companion window"
h=windows[0]
note=c.create_unicode_buffer(2000); result=c.c_size_t()
assert u.SendMessageTimeoutW(u.GetDlgItem(h,102),13,len(note),c.addressof(note),2,1000,c.byref(result))
assert note.value=="Open Setup wizard to begin.","Calibration activity detected; defer replacement."
tested=root/'build-verified'/'Release'/exe
source=root/'dist'/exe
assert hashlib.sha256(source.read_bytes()).digest()==hashlib.sha256(tested.read_bytes()).digest()
for file in ['CockpitAlignLayer.dll','CockpitSimClient.dll','vr-cockpit-align-panel.zip']:
    assert (live/file).read_bytes()==(root/'workspace-install/1.0'/file).read_bytes()
stage=live/'VRCockpitAlign.update.exe'
assert not stage.exists()
shutil.copyfile(source,stage)
assert stage.read_bytes()==source.read_bytes()
assert u.SendMessageTimeoutW(h,0x111,111,0,2,2000,c.byref(result))
try:
    for _ in range(100):
        try:os.replace(stage,live/exe);break
        except PermissionError:time.sleep(.05)
    assert (live/exe).read_bytes()==source.read_bytes(),"Update replacement failed"
finally:
    companion=subprocess.Popen([str(live/exe),'--tray'],cwd=live,creationflags=0x08000000)
    time.sleep(.5)
    assert companion.poll() is None,"Companion failed to start"
print("Updated and running",companion.pid)
