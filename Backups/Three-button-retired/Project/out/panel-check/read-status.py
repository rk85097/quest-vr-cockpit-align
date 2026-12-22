import ctypes as c
from ctypes import wintypes as wt
u=c.WinDLL("user32",use_last_error=True)
u.FindWindowW.argtypes=[wt.LPCWSTR,wt.LPCWSTR]
u.FindWindowW.restype=wt.HWND
u.GetDlgItem.argtypes=[wt.HWND,c.c_int];u.GetDlgItem.restype=wt.HWND
u.SendMessageTimeoutW.argtypes=[wt.HWND,wt.UINT,wt.WPARAM,wt.LPARAM,wt.UINT,wt.UINT,c.POINTER(c.c_size_t)]
win=u.FindWindowW("VRCockpitAlign.Window.1",None)
for n in [100,101,102]:
    h=u.GetDlgItem(win,n)
    b=c.create_unicode_buffer(2000)
    result=c.c_size_t()
    if h and u.SendMessageTimeoutW(h,13,len(b),c.addressof(b),2,500,c.byref(result)):
        print(b.value.encode("ascii","replace").decode())
