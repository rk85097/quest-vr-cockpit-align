import ctypes
import json
import os
from pathlib import Path
import sys
import threading
import tkinter as tk
from tkinter import ttk

HERE = Path(__file__).resolve().parent
if not getattr(sys,"frozen",False):
    sys.path.insert(0,str(HERE.parent/"BarcodePOC"))
from alignment import atomic
from bus import PanelBus
from measure_pose import root
from qr_workflow import Workflow


def main():
    home = Path(os.environ.get("COCKPIT_QR_HOME",str(HERE)))
    data = home/"data"
    (root/"tmp").mkdir(exist_ok=True)
    data.mkdir(exist_ok=True)
    if getattr(sys,"frozen",False) and sys.stdout is None:
        sys.stdout = sys.stderr = open(os.devnull,"w")
    app = Workflow(data)
    bus = PanelBus(app)
    if "--self-test" in sys.argv:
        import cv2
        from hardware import run
        version = run([root/"tools/adb/adb.exe","version"],5).splitlines()[0]
        for name in ("SeatTrial.exe","StageCapture.exe","FocusWatch.exe","Cockpit-QR-Test.apk"):
            if not (root/"output"/name).is_file():
                raise RuntimeError("Missing "+name)
        ui=tk.Tk()
        ui.withdraw()
        if not bus.open_keyboard():
            raise RuntimeError("Could not register the Spacebar receiver")
        bus.close_keyboard()
        ui.update()
        ui.destroy()
        atomic(data/"package-check.json",dict(state=app.state(),opencv=cv2.__version__,adb=version,tk=True))
        return
    kernel = ctypes.WinDLL("kernel32",use_last_error=True)
    kernel.CreateMutexW.restype=ctypes.c_void_p
    mutex = kernel.CreateMutexW(None,False,"Local\\VRCockpitAlignBarcodeEdition1")
    if not mutex or ctypes.get_last_error()==183:
        user=ctypes.windll.user32
        user.FindWindowW.restype=ctypes.c_void_p
        handle=user.FindWindowW(None,"VR Cockpit Align QR")
        if handle:
            user.ShowWindow(ctypes.c_void_p(handle),9)
            user.SetForegroundWindow(ctypes.c_void_p(handle))
        return
    run_bus = threading.Thread(target=bus.listen,daemon=True)
    run_bus.start()
    window = tk.Tk()
    window.title("VR Cockpit Align QR")
    window.geometry("640x520")
    frame = ttk.Frame(window,padding=20)
    frame.pack(fill="both",expand=True)
    phase = ttk.Label(frame,font=("Segoe UI",19,"bold"))
    phase.pack(anchor="w")
    msg = ttk.Label(frame,font=("Segoe UI",13),wraplength=575)
    msg.pack(anchor="w",pady=12)
    buttons = ttk.Frame(frame)
    buttons.pack(fill="x")
    footer = ttk.Label(frame)
    footer.pack(side="bottom",anchor="w")
    last = []
    def refresh():
        state = app.state()
        phase.config(text=state["phase"])
        msg.config(text=state["message"])
        if last != [state["ticket"]]:
            for child in buttons.winfo_children():
                child.destroy()
            for i,(key,label) in enumerate(state["actions"]):
                if key=="step": label += " · "+state["step"]
                def choose(action=key,ticket=state["ticket"]):
                    import uuid
                    app.request(dict(v=1,action=action,id=uuid.uuid4().hex,ticket=ticket))
                ttk.Button(buttons,text=label,command=choose).grid(row=i//2,column=i%2,sticky="ew",padx=2,pady=3,ipady=5)
            buttons.columnconfigure((0,1),weight=1)
            last[:] = [state["ticket"]]
        footer.config(text=bus.status)
        window.after(350,refresh)
    def close():
        bus.close_keyboard()
        app.shutdown()
        bus.done.set()
        if app.busy:
            window.after(300,close)
            return
        window.destroy()
    if not bus.open_keyboard():
        app.update("Ready","Keyboard unavailable. Select Restore from cards or restart the companion.")
    window.protocol("WM_DELETE_WINDOW",close)
    refresh()
    window.mainloop()
    run_bus.join(3)


if __name__=="__main__":
    main()
