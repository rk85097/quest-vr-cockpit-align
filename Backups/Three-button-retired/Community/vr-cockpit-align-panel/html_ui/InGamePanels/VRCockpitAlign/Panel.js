"use strict";
const ALIGN_REQUEST = "VRCockpitAlign.Request.v1";
const ALIGN_STATE = "VRCockpitAlign.State.v1";
const ALIGN_STEPS = ["10 mm / 1°", "1 mm / 0.1°", "0.25 mm / 0.025°"];
const ALIGN_PROMPTS = {
    saveMount: "Does the virtual cockpit line up now? Secure the awake RIGHT Touch controller to the fixed cockpit in view of the headset. Keep it there for every restore. Use the mouse or left controller to confirm.",
    removeMount: "Remove the fixed controller reference? You will need to verify the room before using ordinary alignment.",
    applyRoom: "Are you back in the parked captain seat? Apply the measured cockpit position for this entry. MSFS will recenter automatically.",
    start: "Use Spacebar once while parallel to the cockpit. Already aligned? Approve below.",
    fine: "Check your manually recentered captain view. Approve it to fine-tune from what you see.",
    retry: "Check your current cockpit view. Use Spacebar yourself if you want to recenter, then approve.",
    save: "Lean and turn. Do both MCP ends, the PFD edge and a reference at another depth line up? Check stereo, hand passthrough and SSW. Confirm to begin two VR re-entry checks.",
    verify: "Do the ends of the virtual autopilot panel and the edge of the captain’s display still line up with the same parts on your real cockpit when you lean slightly?",
    manualConfirm: "Did you hold still, press your existing VR recenter binding once and see the cockpit recenter?",
    reset: "Return the tuning offsets to the start of this baseline?",
    cancel: "Discard the current candidate and keep the last verified profile?",
    testFinger: "Place your bare right index fingertip in five seconds. Look toward it and hold still for half a second until the beep.",
    recordPoints: "Touch guides 1, 2 and 3 twice with your right index finger. At each guide, take five seconds to place your finger and hold for half a second until the beep. Two touches at each guide must agree within 5 mm.",
    origin: "Use the measured room-origin change for a candidate? Return to the seat, capture a baseline and verify the physical references."
};
class CockpitAlignPanel extends TemplateElement {
    connectedCallback() {
        super.connectedCallback();
        this.frame = this.querySelector("ingame-ui");
        this.tab = "flight";
        this.active = false;
        this.serial = 0;
        this.client = Date.now().toString(36) + Math.random().toString(36).slice(2, 8);
        this.notice = "";
        this.receive = value => this.onReply(value);
        this.click = e => {
            const button = e.currentTarget;
            if (button.disabled) return;
            // A pointer click also establishes visibility when the host opened before our listener attached.
            if (!this.active) this.setActive(true);
            const tab = button.getAttribute("data-tab");
            const action = button.getAttribute("data-act");
            if (tab) { this.tab = tab; this.confirming = null; this.render(); }
            else if (button.id === "no") { this.confirming = null; this.render(); }
            else if (button.id === "yes" && this.confirming) {
                const confirm = this.confirming;
                this.confirming = null;
                if (this.state && (confirm.action === "start" || this.state.context === confirm.context)) this.sendAction(confirm.action);
                else this.render();
            } else if (action) this.choose(action);
        };
        this.open = () => this.setActive(true);
        this.close = () => this.setActive(false);
        this.visibility = () => this.setActive(!document.hidden && this.frame.active === true);
        this.buttons = Array.prototype.slice.call(this.querySelectorAll("#align button"));
        this.buttons.forEach(button => button.addEventListener("click", this.click));
        this.frame.addEventListener("panelActive", this.open);
        this.frame.addEventListener("panelInactive", this.close);
        document.addEventListener("visibilitychange", this.visibility);
        this.render();
        if (this.frame.active === true && !document.hidden) this.open();
    }
    disconnectedCallback() {
        this.setActive(false);
        this.buttons.forEach(button => button.removeEventListener("click", this.click));
        this.frame.removeEventListener("panelActive", this.open);
        this.frame.removeEventListener("panelInactive", this.close);
        document.removeEventListener("visibilitychange", this.visibility);
        super.disconnectedCallback();
    }
    setActive(active) {
        if (this.active === active) return;
        this.active = active;
        this.state = null;
        this.pending = null;
        this.confirming = null;
        this.notice = "";
        if (active) {
            this.tick();
            this.timer = window.setInterval(() => this.tick(), 750);
        } else {
            window.clearInterval(this.timer);
            window.clearTimeout(this.holdTimer);
            if (this.listener) {
                this.listener.off(ALIGN_STATE, this.receive);
                this.listener.unregister();
                this.listener = null;
            }
        }
        this.render();
    }
    tick() {
        if (!this.active) return;
        if (!this.listener) {
            try {
                this.listener = RegisterCommBusListener();
                this.listener.on(ALIGN_STATE, this.receive);
            } catch (_) { this.listener = null; return; }
        }
        if (this.pending && Date.now() - this.pending.at < 2400) return;
        if (this.pending) {
            if (this.pending.action !== "status") this.notice = "No acknowledgement. Check the current alignment before repeating the adjustment.";
            this.state = null;
            if (this.confirming && this.confirming.action !== "start") this.confirming = null;
            this.render();
        }
        this.send("status");
    }
    send(action) {
        const id = this.client + "-" + (++this.serial);
        this.pending = {id, action, at:Date.now()};
        const request = {v:1, id, action, ticket:this.state ? this.state.ticket : ""};
        try {
            const sent = this.listener.callSimConnect(ALIGN_REQUEST, JSON.stringify(request));
            if (sent && sent.catch) sent.catch(() => this.failed(id));
        } catch (_) { this.failed(id); }
    }
    failed(id) {
        if (!this.pending || id !== this.pending.id) return;
        this.pending = null;
        this.state = null;
        if (this.confirming && this.confirming.action !== "start") this.confirming = null;
        this.notice = "The simulator link is unavailable. Waiting for the desktop engine.";
        this.render();
    }
    onReply(payload) {
        let s;
        try { s = typeof payload === "string" ? JSON.parse(payload.replace(/\u0000+$/, "")) : payload; } catch (_) { return; }
        if (!this.active || !this.pending || !s || s.v !== 1 || s.id !== this.pending.id ||
            typeof s.ticket !== "string" || !Array.isArray(s.actions)) return;
        const previous = this.state;
        const action = this.pending.action;
        this.state = s;
        window.clearTimeout(this.holdTimer);
        const remaining = s.placementMs === undefined ? (s.seconds || 0) * 1000 : s.placementMs;
        this.placeUntil = Date.now() + remaining;
        if (s.pointMode && !s.pointRetry && remaining > 0)
            this.holdTimer = window.setTimeout(() => this.render(), remaining);
        this.pending = null;
        if (action !== "status" || s.feedback) this.notice = s.feedback || "";
        if (this.confirming && this.confirming.action !== "start" && this.confirming.context !== s.context) {
            this.confirming = null;
            this.notice = "The flight changed. Review the current status and select the action again.";
        }
        if (s.tuning && (!previous || !previous.tuning)) this.tab = "tune";
        if (s.pointMode && (!previous || previous.pointMode !== s.pointMode)) this.querySelector("#align").scrollTop = 0;
        if ((s.testing && (!previous || !previous.testing)) || action === "cancel" ||
            s.actions.indexOf("manualConfirm") >= 0) this.tab = "flight";
        this.render();
    }
    choose(action) {
        if (action !== "start" && (!this.state || this.state.actions.indexOf(action) < 0)) return;
        if (ALIGN_PROMPTS[action]) {
            this.confirming = {action, context:this.state ? this.state.context : null};
            this.render();
            this.querySelector("#align").scrollTop = 0;
        } else this.sendAction(action);
    }
    sendAction(action) {
        if (!this.active || !this.state || this.state.actions.indexOf(action) < 0 ||
            (this.pending && this.pending.action !== "status")) return;
        this.notice = "";
        this.send(action);
        this.querySelector("#align").scrollTop = 0;
        this.render();
    }
    render() {
        const s = this.state;
        const set = (id, text) => {
            const node = this.querySelector("#" + id);
            if (node.textContent !== text) node.textContent = text;
        };
        set("status", s ? s.status : "Waiting for VR Cockpit Align");
        set("flight", s ? [s.aircraft || "No aircraft", "Seat " + s.camera, s.runtime || "No XR session",
            "Entry " + s.entry, s.tracked ? "Tracked" : "Tracking pending"].join("  ·  ") : "");
        const verifying = s && s.testing;
        const can = action => s && s.actions.indexOf(action) >= 0;
        const verificationGuide = () => {
            if (can("verify")) return "Compare both ends of the virtual autopilot panel and the captain’s display edge with your real cockpit. Lean slightly. If they still line up, select Confirm this entry.";
            if (can("manualConfirm")) return "Hold still, press your usual VR recenter once, then select I saw the recenter.";
            if (s.status === "Alignment in progress") return "Keep your headset on and the aircraft parked while alignment is applied.";
            if (can("usePoints")) return "Select Three buttons. Touch the same three centers in order, then check the alignment.";
            if (can("retryVerify")) return "This entry is ready to retry. Select Retry this entry and wait for alignment to finish.";
            if (s.paused) return "Select Resume automation to continue verification.";
            if (s.status === "Waiting for the OpenXR layer") return "Enter MSFS VR and wait for a tracked cockpit view. Keep the companion running.";
            if (s.status !== "Waiting for another VR entry") return s.status + ". Wait here for the next step.";
            return "Switch MSFS to 2D, then enter VR again from a slightly different head position. Open this panel in the parked captain view and wait for alignment.";
        };
        const routineVerificationNote = verifying && /^(Candidate held separately|First entry confirmed|Alignment applied on a new VR entry)/.test(s.note);
        const recoverRoom = s && s.profile && s.recovery && !s.tuning && !s.testing && !s.resume;
        const roomGuide = () => {
            if (s.mounted) return "Wake the right controller and check it is seated in its original mount. Use Restore alignment while parked. Keep your headset on.";
            if (can("origin")) return "The runtime measured the room change. In Tools, select Review room-origin change, then check the recovered view against your cockpit.";
            if (!can("fine")) return "Your saved alignment is held for a room check. Enter the parked captain view in VR to see recovery options.";
            return "Face forward in your usual seat and press MSFS Spacebar once. Select Adjust saved alignment, then Use current alignment. Check both ends of the autopilot panel before verifying.";
        };
        set("message", this.notice || (this.pending && this.pending.action !== "status" ? "Waiting for the companion to acknowledge…" :
            (s ? (routineVerificationNote ? "" : s.note) : "Open Set up alignment for the connection status.")));
        const measuring = !!(s && s.pointMode);
        this.querySelector("#point-progress").hidden = !measuring;
        set("point-instruction", !measuring ? "" : s.pointMode === 1 ? "Test your right index fingertip" :
            (s.pointRound ? "Round " + s.pointRound + " of 2 · " : "") + "Guide " + (s.pointIndex + 1) + " of 3");
        const seconds = Math.max(0, Math.ceil((this.placeUntil - Date.now()) / 1000));
        set("point-count", !measuring ? "" : s.pointRetry ? "Retry this point when ready." :
            seconds ? seconds + (s.reseat ? " s · Lift and reseat your right index finger" : " s · Place your right index finger") :
            "HOLD · Keep still until the beep");
        set("guide", !s || measuring ? "" :
            verifying ? (s.checks + " of 2 entries confirmed. " + verificationGuide()) :
            can("applyRoom") && s.resume ? "Return to the captain seat. Select Apply measured alignment and compare the virtual and real panels." :
            s.resume ? "Return to the captain seat, recenter manually and approve the current view." :
            s.tuning ? "Line up the real and virtual cockpit with the Fine tune controls. When satisfied, select Record three buttons." :
            s.hasPoints ? (s.status === "Alignment applied" ? "Alignment applied. Check the real and virtual controls, then fly." : "Select Three buttons and touch your three physical controls in order. Keep the headset on.") :
            recoverRoom ? roomGuide() :
            s.mounted ? "The fixed right controller supplies the cockpit reference on each automatic restore." :
            s.profile && s.checks === 2 ? "2 of 2 entries confirmed. Your alignment is saved." :
            s.profile ? "Restore the saved alignment while parked, or adjust it for this rig." :
            "Park at a gate in the ordinary PMDG 737-800 captain view. Sit in your normal flying position.");
        const offset = s && s.tuning ? s.offset : null;
        set("offset", offset ? "Viewpoint offset from baseline" + "  ·  " +
            ["Right ", "Up ", "Forward ", "Yaw left "].map((v,i) => v + offset[i].toFixed(i === 3 ? 3 : 2) + (i === 3 ? "°" : " mm")).join("  ·  ") :
            "Approve the current alignment in Flight to enable adjustments.");
        set("scale", s && s.tuning ? "Nudge size  ·  " + ALIGN_STEPS[s.step] : "");
        set("settings", s ? [s.profile ? "Verified profile" : "No verified profile", s.hasPoints ? "Three buttons saved" : s.mounted ? "Right controller mount saved" : "",
            s.paused ? "Automation paused" : (s.auto ? "Auto-align enabled" : "Auto-align off"),
            s.manual ? "Manual recenter" : "Native recenter", s.trace ? "Trace recording" : ""].filter(Boolean).join("  ·  ") : "");
        const busy = !!(this.pending && this.pending.action !== "status");
        const views = this.querySelectorAll("[data-view]");
        for (let i = 0; i < views.length; i++) views[i].hidden = !!this.confirming || views[i].getAttribute("data-view") !== this.tab;
        this.querySelector("#align").classList.toggle("confirming", !!this.confirming);
        for (const btn of this.buttons) {
            const tab = btn.getAttribute("data-tab");
            if (tab) btn.setAttribute("aria-pressed", String(tab === this.tab));
            const a = btn.getAttribute("data-act");
            if (!a) continue;
            const allowed = !!s && s.actions.indexOf(a) >= 0;
            btn.disabled = (a !== "start" && !allowed) || busy || !!this.confirming;
            btn.hidden = (measuring && !["retryPoint","cancelPoints"].includes(a)) ||
                (recoverRoom && !s.mounted && can("fine") && ["start","restore"].includes(a)) ||
                (verifying && ["start","fine","restore"].includes(a)) ||
                (can("recordPoints") && ["save","saveMount"].includes(a)) ||
                (!allowed && ["recordPoints","usePoints","retryPoint","cancelPoints","applyRoom","removeMount","retry","retryVerify","manualConfirm","verify","cancel","origin","previewRecovery"].includes(a));
            if (a === "start") btn.textContent = s && s.resume ? "Approve recovery view" : "Set up alignment";
            if (a === "pause") btn.textContent = s && s.paused ? "Resume automation" : "Pause automation";
            if (a === "manual") btn.textContent = s && s.manual ? "Use native recenter" : "Use manual recenter";
            if (a === "auto") btn.textContent = s && s.auto ? "Turn auto-align off" : "Turn auto-align on";
        }
        this.querySelector("#prompt").hidden = !this.confirming;
        if (this.confirming) {
            const a = this.confirming.action;
            let question = ALIGN_PROMPTS[a];
            const allowed = !!s && s.actions.indexOf(a) >= 0;
            if (s && s.aircraft && ["start","fine","retry"].indexOf(a) >= 0)
                question = s.aircraft + " · Seat " + s.camera + ". " + question;
            set("prompt-title", a === "start" ? "Set up alignment" : "Confirm action");
            const approving = ["start","fine","retry"].indexOf(a) >= 0;
            const sampling = s && s.spaceObserved ? "Spacebar pose recorded. You can look at the panel."
                : "Hold the same head position and heading to approve.";
            set("readiness", allowed ? (approving ? sampling : "") : (!s ? "Waiting for the desktop companion. Keep it running; this screen updates automatically." :
                (s.setupHint || s.status)));
            set("yes", approving ? "Use current alignment" : a === "verify" ? "Yes, they line up" : "Confirm");
            this.querySelector("#yes").disabled = !allowed || busy;
            if (a === "save" && s.large) question = "This offset exceeds 250 mm or 15°. Check its direction and size. " + question;
            set("question", question);
        }
    }
}
customElements.define("ingamepanel-vrcockpitalign", CockpitAlignPanel);
checkAutoload();
