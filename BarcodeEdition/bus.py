import ctypes as c
import json
import struct
import threading
from ctypes import wintypes as w

from measure_pose import root

REQUEST = b"VRCockpitAlign.QR.Request.v1"
STATE = b"VRCockpitAlign.QR.State.v1"
SpaceCallback = c.WINFUNCTYPE(None,w.DWORD)


class PanelBus:
    def __init__(self, workflow):
        self.workflow = workflow
        self.done = threading.Event()
        self.connected = False
        self.keyboard = None
        self.space_count = 0
        self.sdk = c.WinDLL(str(root/"output/CockpitSimClient.dll"),winmode=0x1100)
        self.kernel = c.WinDLL("kernel32",use_last_error=True)
        self.kernel.CreateEventW.argtypes = [c.c_void_p,w.BOOL,w.BOOL,w.LPCWSTR]
        self.kernel.CreateEventW.restype = w.HANDLE
        self.kernel.WaitForSingleObject.argtypes = [w.HANDLE,w.DWORD]
        self.kernel.CloseHandle.argtypes = [w.HANDLE]
        for name,args in {
            "Open":[c.POINTER(w.HANDLE),c.c_char_p,w.HWND,w.DWORD,w.HANDLE,w.DWORD],
            "Close":[w.HANDLE],
            "SubscribeToCommBusEvent":[w.HANDLE,w.DWORD,c.c_char_p],
            "GetNextDispatch":[w.HANDLE,c.POINTER(c.c_void_p),c.POINTER(w.DWORD)],
            "CallCommBusEvent":[w.HANDLE,c.c_char_p,w.DWORD,w.DWORD,c.c_char_p]
        }.items():
            getattr(self.sdk,"SimConnect_"+name).argtypes = args

    def open_keyboard(self):
        # Keep the callback alive until the message-only window is destroyed.
        self.callback = SpaceCallback(self.space_pressed)
        self.sdk.CockpitListenSpace.argtypes = [SpaceCallback]
        self.sdk.CockpitListenSpace.restype = w.HWND
        self.keyboard = self.sdk.CockpitListenSpace(self.callback)
        return bool(self.keyboard)

    def close_keyboard(self):
        if self.keyboard:
            c.windll.user32.DestroyWindow(w.HWND(self.keyboard))
            self.keyboard = None

    def space_pressed(self, pid):
        self.space_count += 1
        self.workflow.on_space(pid)

    @property
    def status(self):
        if not self.keyboard:
            return "Spacebar unavailable. Use Restore from cards."
        connection = "MSFS connected" if self.connected else "Waiting for MSFS 2024"
        return f"{connection} · MSFS Spacebar presses received {self.space_count}"

    def listen(self):
        event = self.kernel.CreateEventW(None,False,False,None)
        if not event:
            return
        try:
            while not self.done.is_set():
                conn = w.HANDLE()
                if self.sdk.SimConnect_Open(c.byref(conn),b"VR Cockpit Align QR",None,0,event,0)>=0:
                    try:
                        if self.sdk.SimConnect_SubscribeToCommBusEvent(conn,71,REQUEST)>=0:
                            self.connected = True
                            while not self.done.is_set():
                                if self.kernel.WaitForSingleObject(event,900)==0 and not self.drain(conn):
                                    break
                    finally:
                        self.connected = False
                        self.sdk.SimConnect_Close(conn)
                self.done.wait(2.5)
        finally:
            self.kernel.CloseHandle(event)

    def drain(self, conn):
        ptr, size = c.c_void_p(),w.DWORD()
        while self.sdk.SimConnect_GetNextDispatch(conn,c.byref(ptr),c.byref(size))>=0:
            if not ptr.value or size.value < 12:
                break
            declared,_,kind = struct.unpack("<III",c.string_at(ptr,12))
            n = min(declared,size.value)
            if kind==3:  # SIMCONNECT_RECV_ID_QUIT
                return False
            if kind!=43 or not 32<n<=544:
                continue
            packet = c.string_at(ptr,n)
            if struct.unpack_from("<III",packet,20)!=(0,1,71):
                continue
            try:
                req = json.loads(packet[32:].rstrip(b"\0"))
                if not isinstance(req,dict) or not isinstance(req.get("id"),str) or len(req["id"])>96:
                    continue
                answer = json.dumps(self.workflow.request(req),separators=(",",":")).encode()
                # JS is the toolbar; SimConnect also permits an independent read-only status probe.
                self.sdk.SimConnect_CallCommBusEvent(conn,STATE,9,len(answer)+1,answer)
            except (TypeError,ValueError,KeyError):
                continue
        return True
