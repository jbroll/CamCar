// Car UI: joysticks, battery readout and drive calibration. Loaded after app.js,
// only in PROFILE=car builds. Depends on joystick.js (Joystick).

const motionJoystick = new Joystick(
    document.getElementById('motionJoystick'),
    (x, y) => { if (websocketControl) websocketControl.send(`tank ${x} ${y}`); }
);
const cameraPanTilt = new Joystick(
    document.getElementById('cameraPanTilt'),
    (x, y) => { if (websocketControl) websocketControl.send(`camr ${x} ${y}`); }
);

document.addEventListener("device-status", function (e) {
    if (e.detail.indexOf("bat ") !== 0) return;
    var p = e.detail.slice(4).split(" ");   // "<volts> <percent>"
    document.getElementById("battery").textContent =
        "bat " + p[0] + "V" + (p[1] !== undefined ? " (" + p[1] + "%)" : "");
});

// A held joystick command must not persist while the dialog covers the joysticks.
document.addEventListener("settings-open", function () {
    if (websocketControl) { websocketControl.send("tank 0 0"); websocketControl.send("camr 0 0"); }
});

document.addEventListener("settings-loaded", function (e) {
    var c = e.detail;
    var cb = function (id, v) { var el = document.getElementById(id); if (el) el.checked = (v == 1); };
    var nv = function (id, v) { var el = document.getElementById(id); if (el) el.value = v; };
    cb("cfgMotSwap", c.mot_swap); cb("cfgMotInvL", c.mot_inv_l); cb("cfgMotInvR", c.mot_inv_r);
    nv("cfgMotLMin", c.mot_l_min); nv("cfgMotLMax", c.mot_l_max);
    nv("cfgMotRMin", c.mot_r_min); nv("cfgMotRMax", c.mot_r_max);
    cb("cfgCamSwap", c.cam_swap); cb("cfgPanInv", c.pan_inv); cb("cfgTiltInv", c.tilt_inv);
    nv("cfgPanMin", c.pan_min); nv("cfgPanMax", c.pan_max);
    nv("cfgTiltMin", c.tilt_min); nv("cfgTiltMax", c.tilt_max);
});

// ---- Calibration save (applies live, no reboot) ----
document.getElementById("cfgCalSave").addEventListener("click", function () {
    var status = document.getElementById("cfgCalStatus");
    var p = new URLSearchParams();
    var cb = function (key, id) { p.set(key, document.getElementById(id).checked ? "1" : "0"); };
    var nv = function (key, id) { p.set(key, String(parseInt(document.getElementById(id).value, 10) || 0)); };
    cb("mot_swap", "cfgMotSwap"); cb("mot_inv_l", "cfgMotInvL"); cb("mot_inv_r", "cfgMotInvR");
    nv("mot_l_min", "cfgMotLMin"); nv("mot_l_max", "cfgMotLMax");
    nv("mot_r_min", "cfgMotRMin"); nv("mot_r_max", "cfgMotRMax");
    cb("cam_swap", "cfgCamSwap"); cb("pan_inv", "cfgPanInv"); cb("tilt_inv", "cfgTiltInv");
    nv("pan_min", "cfgPanMin"); nv("pan_max", "cfgPanMax");
    nv("tilt_min", "cfgTiltMin"); nv("tilt_max", "cfgTiltMax");

    status.textContent = "Saving…";
    fetch("/config", {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body: p.toString()
    }).then(function (r) {
        if (r.status === 401) { location.reload(); return null; }
        return r.text();
    }).then(function (t) {
        if (t !== null) status.textContent = "Saved.";
    }).catch(function () { status.textContent = "Save failed"; });
});
