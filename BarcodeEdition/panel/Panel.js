"use strict";
class CockpitQRPanel extends TemplateElement {
    connectedCallback() {
        super.connectedCallback();
        this.frame = this.querySelector("ingame-ui");
        this.client = Date.now().toString(36) + Math.random().toString(36).slice(2,8);
        this.serial = 0;
        this.receive = value => {
            let s;
            try { s = typeof value === "string" ? JSON.parse(value.replace(/\u0000+$/,"")) : value; } catch (_) { return; }
            if (!this.pending || !s || s.id !== this.pending.id) return;
            this.pending = null;
            this.state = s;
            this.draw();
        };
        this.open = () => {
            if (this.timer) return;
            this.tick();
            this.timer = window.setInterval(() => this.tick(),700);
        };
        this.close = () => {
            window.clearInterval(this.timer);
            this.timer = null;
            this.pending = null;
            if (this.listener) {
                this.listener.off("VRCockpitAlign.QR.State.v1",this.receive);
                this.listener.unregister();
                this.listener = null;
            }
        };
        this.frame.addEventListener("panelActive",this.open);
        this.frame.addEventListener("panelInactive",this.close);
        this.querySelector("#connect").onclick = () => { this.open(); this.tick(); };
        this.draw();
        if (this.frame.active === true && !document.hidden) this.open();
    }
    disconnectedCallback() {
        this.close();
        this.frame.removeEventListener("panelActive",this.open);
        this.frame.removeEventListener("panelInactive",this.close);
        super.disconnectedCallback();
    }
    tick() {
        if (!this.listener) {
            try {
                this.listener = RegisterCommBusListener();
                this.listener.on("VRCockpitAlign.QR.State.v1",this.receive);
            } catch (_) { this.listener=null; return; }
        }
        if (this.pending && Date.now()-this.pending.at < 3000) return;
        if (this.pending) { this.pending=null; this.state=null; this.draw(); }
        this.send("status");
    }
    send(action) {
        const id = this.client+"-"+(++this.serial);
        this.pending = {id,at:Date.now(),action};
        try {
            this.listener.callSimConnect("VRCockpitAlign.QR.Request.v1",JSON.stringify({
                v:1,id,action,ticket:this.state ? this.state.ticket : ""
            }));
        } catch (_) { this.pending=null; this.state=null; this.draw(); }
    }
    draw() {
        const s = this.state;
        this.querySelector("#phase").textContent = s ? s.phase : "Connect to the QR companion";
        this.querySelector("#message").textContent = s ? s.message : "Open Barcode Cockpit Align.exe on the PC, then connect.";
        this.querySelector("#connect").hidden = !!s;
        const grid = this.querySelector("#controls");
        const key = s ? s.ticket : "";
        if (this.rendered===key) return;
        this.rendered=key;
        grid.textContent="";
        (s ? s.actions : []).forEach(pair => {
            const button=document.createElement("button");
            button.textContent=pair[1]+(pair[0]==="step" ? " · "+s.step : "");
            button.onclick=() => {
                if (!this.state || this.state.ticket!==key || (this.pending && this.pending.action!=="status")) return;
                this.send(pair[0]);
            };
            grid.appendChild(button);
        });
    }
}
customElements.define("ingamepanel-vrcockpitalignqr",CockpitQRPanel);
checkAutoload();
