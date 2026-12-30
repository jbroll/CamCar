// Presence display and settings. Loaded after app.js, only in PROFILE=presence builds.

(function () {
    var el = function (id) { return document.getElementById(id); };

    function duration(seconds) {
        if (seconds < 60) return seconds + " s";
        if (seconds < 3600) return Math.floor(seconds / 60) + " min";
        return Math.floor(seconds / 3600) + " h " + Math.floor(seconds % 3600 / 60) + " min";
    }

    document.addEventListener("device-status", function (e) {
        if (e.detail.indexOf("presence ") !== 0) return;
        var p = JSON.parse(e.detail.slice(9));
        el("presenceState").textContent =
            (p.occupied ? "Occupied" : "Empty") + " for " + duration(p.for_s);
        el("presenceState").classList.toggle("occupied", p.occupied);

        var dot = el("presenceDot");
        if (p.motion) {
            dot.hidden = false;
            dot.style.left = (p.x * 100) + "%";
        }
        dot.classList.toggle("old", !p.motion);

        var percent = function (v) { return Math.round(v * 100); };
        el("presenceDetail").textContent = !p.camera ? "no picture from the camera" :
            "motion " + (p.motion ? "yes" : "no") +
            " | person L " + percent(p.score_left) + " R " + percent(p.score_right) +
            " | WiFi x" + p.radio_ratio.toFixed(1) +
            " | light " + p.light;
    });

    document.addEventListener("settings-loaded", function (e) {
        el("cfgHold").value = e.detail.hold_s;
        el("cfgPersonMin").value = e.detail.person_min;
        el("cfgUseRadio").checked = e.detail.use_radio == 1;
    });

    el("cfgPresenceSave").addEventListener("click", function () {
        var status = el("cfgPresenceStatus");
        status.textContent = "Saving…";
        fetch("/config", {
            method: "POST",
            body: new URLSearchParams({
                hold_s: el("cfgHold").value,
                person_min: el("cfgPersonMin").value,
                use_radio: el("cfgUseRadio").checked ? "1" : "0"
            })
        }).then(function (r) {
            if (r.status === 401) { location.reload(); return; }
            status.textContent = r.ok ? "Saved." : "Save failed";
        }).catch(function () { status.textContent = "Save failed"; });
    });
})();
