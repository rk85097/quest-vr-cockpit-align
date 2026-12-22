from pathlib import Path
exec((Path(__file__).parent/'live-bus.py').read_text().split('events=[]')[0])
query=fn("RequestSystemState",[H,D,S])
define=fn("AddToDataDefinition",[H,D,S,S,D,c.c_float,D])
get=fn("RequestDataOnSimObject",[H,D,D,D,D,D,D,D,D])
last=fn("GetLastSentPacketID",[H,c.POINTER(D)])
h=H(); assert op(c.byref(h),b"Alignment read-only flight status",None,0,None,0)==0
labels={}
def tag(label):
    pid=D(); last(h,c.byref(pid)); labels[pid.value]=label
try:
    for i,s in enumerate(["Sim","DialogMode","AircraftLoaded"],1):
        query(h,i,s.encode()); tag(s)
    for name,unit,t in [("TITLE",None,9),("CAMERA STATE","Number",1),("CAMERA SUBSTATE","Number",1),
            ("CAMERA VIEW TYPE AND INDEX:0","Number",1),("CAMERA VIEW TYPE AND INDEX:1","Number",1),
            ("SIM ON GROUND","Bool",1),("GROUND VELOCITY","Knots",4)]:
        assert define(h,1,name.encode(),unit.encode() if unit else None,t,0,0xFFFFFFFF)==0
        tag(name)
    define(h,2,b"GROUND VELOCITY",b"Knots",4,0,0xFFFFFFFF); get(h,10,2,0,1,0,0,0,0)
    get(h,9,1,0,1,0,0,0,0); tag("camera read")
    for i in range(25):
        ptr=H(); size=D()
        while next_packet(h,c.byref(ptr),c.byref(size))==0 and ptr and size.value>=12:
            packet=c.string_at(ptr,size.value); kind=struct.unpack_from("<I",packet,8)[0]
            if kind==0:break
            if kind==15:
                req,val=struct.unpack_from("<2I",packet,12)
                print(["","Sim","DialogMode","AircraftLoaded"][req],val,packet[24:].split(b'\0')[0].decode(errors='replace'))
            if kind==8:
                data=packet[40:]
                if len(data)==284:
                    print("Camera snapshot:",len(data),data[:256].split(b'\0')[0],struct.unpack_from('<5id',data,256))
                elif len(data)==8:print("Standalone ground velocity:",struct.unpack_from("<d",data))
                else:raise ValueError(f"Unexpected camera packet size {len(data)}")
            if kind==1:
                ex,send,index=struct.unpack_from('<3I',packet,12); print("Exception",ex,"for",labels.get(send,send),index)
        time.sleep(.1)
finally:close(h)
