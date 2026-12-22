"""Read-only compatibility probe using two temporary SimConnect clients and a private CommBus event."""
import ctypes as c
from pathlib import Path
import json, os, struct, time
folder=Path(os.environ["LOCALAPPDATA"])/"Programs/VRCockpitAlign/1.0"
with os.add_dll_directory(str(folder)):
    lib=c.WinDLL(str(folder/"CockpitSimClient.dll"))
H=c.c_void_p
D=c.c_uint32
S=c.c_char_p
def fn(name,types):
    f=getattr(lib,"SimConnect_"+name)
    f.argtypes=types
    f.restype=c.c_int32
    return f
op=fn("Open",[c.POINTER(H),S,H,D,H,D])
close=fn("Close",[H])
sub=fn("SubscribeToCommBusEvent",[H,D,S])
call=fn("CallCommBusEvent",[H,S,D,D,S])
next_packet=fn("GetNextDispatch",[H,c.POINTER(H),c.POINTER(D)])
name=("VRCockpitAlign.ReadOnlyProbe."+str(os.getpid())).encode()
events=[]
try:
    for title in [b"Alignment transport check receiver",b"Alignment transport check sender"]:
        h=H(); assert op(c.byref(h),title,None,0,None,0)==0, "SimConnect unavailable"
        events.append(h)
    receiver,sender=events
    assert sub(receiver,12,name)==0
    data=b'{"action":"status"}\0'
    for i in range(60):
        if i in (4,20,40):
            assert call(sender,name,8,len(data),data)==0, "CommBus send failed"
        ptr=H(); size=D()
        while next_packet(receiver,c.byref(ptr),c.byref(size))==0 and ptr and size.value>=12:
            packet=c.string_at(ptr,size.value)
            length,version,kind=struct.unpack_from("<3I",packet)
            if kind==0:break
            if len(packet)>=32 and packet[32:].rstrip(b"\0")==data[:-1]:
                req,count,entry,parts,event=struct.unpack_from("<5I",packet,12)
                print("Live CommBus delivered",json.dumps(dict(bytes=length,request=req,count=count,entry=entry,parts=parts,event=event,header=32)))
                assert entry==0 and parts==1 and event==12 and length<=len(packet)
                raise SystemExit(0)
        time.sleep(.1)
    raise SystemExit("No status probe returned")
finally:
    for h in events: close(h)
