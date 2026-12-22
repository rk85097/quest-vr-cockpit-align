"""Request status through MSFS CommBus. Does not send camera or setup commands."""
import ctypes as c
import json
from pathlib import Path
import struct
import sys
import time
from ctypes import wintypes as w

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"BarcodePOC"))
from bus import PanelBus, REQUEST, STATE

def main():
    client=PanelBus(None)
    sdk=client.sdk
    conn=w.HANDLE()
    if sdk.SimConnect_Open(c.byref(conn),b"Cockpit QR read-only check",None,0,None,0)<0:
        raise SystemExit("MSFS unavailable")
    try:
        if sdk.SimConnect_SubscribeToCommBusEvent(conn,83,STATE)<0: raise SystemExit("Subscription failed")
        deadline=time.monotonic()+10
        next_send=0
        while time.monotonic()<deadline:
            if time.monotonic()>=next_send:
                request=b'{"v":1,"action":"status","id":"read-only-check"}'
                sdk.SimConnect_CallCommBusEvent(conn,REQUEST,8,len(request)+1,request)
                next_send=time.monotonic()+1
            ptr,n=c.c_void_p(),w.DWORD()
            while sdk.SimConnect_GetNextDispatch(conn,c.byref(ptr),c.byref(n))>=0:
                if not ptr.value or n.value<12: break
                packet=c.string_at(ptr,n.value)
                if struct.unpack_from("<I",packet,8)[0]==43 and len(packet)>32:
                    doc=json.loads(packet[32:].rstrip(b"\0"))
                    if doc.get("id")=="read-only-check":
                        print(json.dumps(doc,indent=2)); return
            time.sleep(.1)
        raise SystemExit("No matching QR companion status reply in ten seconds")
    finally:
        sdk.SimConnect_Close(conn)

if __name__=="__main__":
    main()
