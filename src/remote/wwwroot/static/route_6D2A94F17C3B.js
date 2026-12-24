// Route Simulation: a drive played back to the phone, parked (nbt_remote's route_* messages; nbt_carplay's replay in
// cp_loc_feed.c for an iPhone, the Android Auto session's in aa_replay.hpp for an Android phone). The route comes from
// OSRM's public router, asked by this browser (the car has no internet); the drive
// is made here as scripts/fake_drive.py makes it: OSRM's speed for each stretch, slower before bends, 1.5 m/s2 up and
// 2 m/s2 down, from and to a standstill, a point a second, at 1x: the car plays it as fast as the factor says, live.
// Its start: one picked on the map (right click; again to clear it), else where the phone is told it is, the simulated
// position while a drive is there, else the car's. Its destination: a left click.
var route_active = false, route_map = null, route_state = null, route_plan = null, route_timer = null, route_sending = false;
var route_from = null, route_dest = null;   // [lat, lon] picked on the map
const route_layers = {};

function Route_Send(action, content) {
    if (socket !== undefined && socket.readyState === WebSocket.OPEN)
        socket.send(JSON.stringify({ "action": action, "content": JSON.stringify(content || {}) }));
}
function Route_Ask() {
    if (route_active && !document.hidden) Route_Send("route_state");
}
function Route_Display(e) {
    displayDefault(e);
    route_active = true;
    Route_Map();
    Route_Ask();
    if (!route_timer) route_timer = setInterval(Route_Ask, 1000);
    if (e) updateUrl(e);
}
function Route_Map() {
    if (typeof L === "undefined") {
        document.getElementById("routePlan").textContent = "Leaflet is missing (/static/leaflet/leaflet.js).";
        return;
    }
    if (!route_map) {
        route_map = L.map("routeMap", { zoomControl: true });
        L.tileLayer("https://tile.openstreetmap.org/{z}/{x}/{y}.png", {
            maxZoom: 19,
            attribution: '&copy; <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a> contributors'
        }).addTo(route_map);
        route_map.setView([45.94, 24.97], 7);
        route_map.on("click", (ev) => Route_Plan(ev.latlng.lat, ev.latlng.lng));
        route_map.on("contextmenu", (ev) => Route_From([ev.latlng.lat, ev.latlng.lng]));   // a long press on a phone
    }
    setTimeout(() => route_map.invalidateSize(), 60);   // the tab was hidden while the map was made
}
function Route_Dot(name, pos, color, radius) {
    if (!route_map) return;
    if (!pos) {
        if (route_layers[name]) { route_map.removeLayer(route_layers[name]); delete route_layers[name]; }
        return;
    }
    if (!route_layers[name])
        route_layers[name] = L.circleMarker(pos, { radius: radius, color: "#fff", weight: 2, fillColor: color, fillOpacity: 1 }).addTo(route_map);
    else route_layers[name].setLatLng(pos);
}
const Route_Time = (s) => { s = Math.max(0, Math.round(s)); return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0"); };
// the start picked (a right click), or none again (a right click while one is picked); the route to a destination
// already picked made again from it
function Route_From(pos) {
    route_from = route_from ? null : pos;
    Route_Dot("from", route_from, "#8a2be2", 7);
    if (route_dest) Route_Plan(route_dest[0], route_dest[1]);
    else document.getElementById("routePlan").textContent = route_from ? "[[Start picked: now click where the drive should go.]]" :
                                                                         "[[Click the map where the drive should go.]]";
}
// where the phone is now: the simulated position while a drive is loaded, else the car's
function Route_Here() {
    const st = route_state;
    if (!st) return null;
    if (st.loaded && st.sim && (st.sim.state == "playing" || st.sim.state == "end")) return [st.sim.lat, st.sim.lon];
    return st.car || null;
}
function Route_Km(a, b) {
    const r = Math.PI / 180, dla = (b[0] - a[0]) * r, dlo = (b[1] - a[1]) * r;
    const h = Math.sin(dla / 2) ** 2 + Math.cos(a[0] * r) * Math.cos(b[0] * r) * Math.sin(dlo / 2) ** 2;
    return 12742 * Math.asin(Math.sqrt(h));
}
// where a new drive starts: the start picked, else the simulated position while a drive is loaded (the phone is
// there), else the car's
function Route_Start() {
    if (route_from) return { pos: route_from, picked: true };
    const st = route_state;
    if (!st) return null;
    if (st.loaded && st.sim && (st.sim.state == "playing" || st.sim.state == "end")) return { pos: [st.sim.lat, st.sim.lon], sim: true };
    return st.car ? { pos: st.car, sim: false } : null;
}
function Route_Show() {
    const st = route_state;
    if (!st) return;
    document.getElementById("routeNoGps").classList.toggle("d-none", st.gpsOption);
    Route_Dot("car", st.car, "#1e90ff", 6);
    const s = st.sim, status = document.getElementById("routeStatus");
    const on = st.loaded && s && (s.state == "playing" || s.state == "end");
    Route_Dot("sim", on ? [s.lat, s.lon] : null, "#e8253a", 8);
    if (on && s.factor && !route_layers.factorSeen) {   // opened while a drive plays: its speed on the slider
        document.getElementById("routeFactor").value = s.factor;
        document.getElementById("routeFactorText").textContent = s.factor + "x";
    }
    if (on) route_layers.factorSeen = true;
    if (on && s.age > 5) status.textContent = "[[No news from the car for]] " + s.age + " [[s: is the phone connected?]]";
    else if (on && s.state == "playing")
        status.textContent = "[[Playing]] " + Route_Time(s.t) + " / " + Route_Time(s.total) + ", " + Math.round(s.kmh) + " km/h, " + s.factor + "x";
    else if (on) status.textContent = "[[At the destination, standing there.]]";
    else if (s && s.state == "stopped" && s.why && s.why != "its file was removed")
        status.textContent = "[[Stopped]]: " + Route_Why(s.why);
    else status.textContent = "[[Off: the phone gets the car's own position.]]";
    if (on && route_map && !route_layers.followed && s.state == "playing") {
        route_map.setView([s.lat, s.lon], Math.max(route_map.getZoom(), 14));
        route_layers.followed = true;
    }
    if (!route_layers.centred && st.car && route_map && !on) {
        route_map.setView(st.car, 15);
        route_layers.centred = true;
    }
}
function Route_Why(w) {
    return w == "the car moves" ? "[[the car moves]]" : w == "its file was removed" ? "[[its file was removed]]" : w == "no points" ? "[[no points]]" : w;
}

// ---- the drive, as scripts/fake_drive.py makes it ----
function Route_Bearing(a, b) {
    const r = Math.PI / 180, la1 = a[0] * r, la2 = b[0] * r, dl = (b[1] - a[1]) * r;
    const y = Math.sin(dl) * Math.cos(la2), x = Math.cos(la1) * Math.sin(la2) - Math.sin(la1) * Math.cos(la2) * Math.cos(dl);
    return (Math.atan2(y, x) / r + 360) % 360;
}
function Route_Cap(turn) {   // m/s at a corner turning this many degrees
    turn = Math.abs(turn);
    return turn < 20 ? 1e9 : turn < 45 ? 35 / 3.6 : turn < 90 ? 25 / 3.6 : 15 / 3.6;
}
function Route_Points(pts, seg) {   // pts: [lat, lon]; seg: { d: metres, s: m/s } per stretch -> "t lat lon v course 0" lines
    const n = seg.length, ACCEL = 1.5, DECEL = 2.0, course = [], cap = new Array(n + 1).fill(0);
    for (let i = 0; i < n; ++i) course.push(Route_Bearing(pts[i], pts[i + 1]));
    for (let i = 1; i < n; ++i) {
        const turn = (course[i] - course[i - 1] + 540) % 360 - 180;
        cap[i] = Math.min(seg[i - 1].s, seg[i].s, Route_Cap(turn));
    }
    for (let i = 1; i <= n; ++i) cap[i] = i < n ? Math.min(cap[i], Math.sqrt(cap[i - 1] * cap[i - 1] + 2 * ACCEL * seg[i - 1].d)) : 0;
    for (let i = n - 1; i >= 0; --i) cap[i] = Math.min(cap[i], Math.sqrt(cap[i + 1] * cap[i + 1] + 2 * DECEL * seg[i].d));
    const out = [];
    let t = 0, i = 0, x = 0, next = 0;
    const dt = 0.1;
    while (i < n) {
        const d = seg[i].d;
        let v = Math.min(seg[i].s, Math.sqrt(cap[i] * cap[i] + 2 * ACCEL * x), Math.sqrt(cap[i + 1] * cap[i + 1] + 2 * DECEL * Math.max(d - x, 0)));
        v = Math.max(v, 1.0);
        if (t >= next) {
            const w = d > 0 ? x / d : 0, a = pts[i], b = pts[i + 1];
            out.push(t.toFixed(1) + " " + (a[0] + (b[0] - a[0]) * w).toFixed(7) + " " + (a[1] + (b[1] - a[1]) * w).toFixed(7) + " " +
                     v.toFixed(2) + " " + course[i].toFixed(1) + " 0");
            next += 1;
        }
        x += v * dt;
        t += dt;
        while (i < n && x >= seg[i].d) { x -= seg[i].d; ++i; }
    }
    const end = pts[pts.length - 1];
    out.push(t.toFixed(1) + " " + end[0].toFixed(7) + " " + end[1].toFixed(7) + " 0.00 " + course[n - 1].toFixed(1) + " 0");
    return { text: "# Route Simulation, " + out.length + " points\n" + out.join("\n") + "\n", seconds: t };
}
async function Route_Plan(lat, lon) {
    const start = Route_Start(), plan = document.getElementById("routePlan");
    route_dest = [lat, lon];
    Route_Dot("dest", route_dest, "#2e8b57", 7);
    if (!start) { plan.textContent = "[[No position from the car yet: right click the map to pick a start.]]"; return; }
    plan.textContent = "[[Asking OSRM for the route...]]";
    document.getElementById("routeStart").disabled = true;
    route_plan = null;
    try {
        const url = "https://router.project-osrm.org/route/v1/driving/" + start.pos[1] + "," + start.pos[0] + ";" + lon + "," + lat +
                    "?overview=full&geometries=geojson&steps=false&annotations=distance,duration,speed";
        const r = await fetch(url), j = await r.json();
        if (j.code != "Ok" || !j.routes || !j.routes.length) throw new Error(j.message || j.code || r.status);
        const route = j.routes[0], pts = route.geometry.coordinates.map((c) => [c[1], c[0]]), seg = [];
        for (const leg of route.legs) {
            const a = leg.annotation;
            for (let k = 0; k < a.distance.length; ++k)
                seg.push({ d: a.distance[k], s: a.speed[k] > 0 ? a.speed[k] : (a.duration[k] > 0 ? a.distance[k] / a.duration[k] : 8) });
        }
        if (!seg.length) throw new Error("no road between the two points");
        const drive = Route_Points(pts, seg);
        route_plan = drive;
        if (route_layers.line) route_map.removeLayer(route_layers.line);
        route_layers.line = L.polyline(pts, { color: "#1e90ff", weight: 5, opacity: 0.8 }).addTo(route_map);
        route_map.fitBounds(route_layers.line.getBounds(), { padding: [30, 30] });
        // an iPhone takes a position only near its own (about 10 km, ChairPlay 2026-12-18): a start picked farther off
        // is not followed (an Android phone followed a jump of 20 km, car 2026-12-24)
        const here = Route_Here(), off = start.picked && here ? Route_Km(here, start.pos) : 0;
        plan.textContent = (start.picked ? "[[From the start picked]]" : start.sim ? "[[From the simulated position]]" : "[[From the car's position]]") +
                           ": " + (route.distance / 1000).toFixed(1) + " km, " + Route_Time(drive.seconds) + " at 1x" +
                           (off > 8 ? " ([[the start is]] " + off.toFixed(0) + " [[km from where the phone is: it may not follow a jump that far]])" : "");
        document.getElementById("routeStart").disabled = false;
    } catch (err) {
        plan.textContent = "[[No route:]] " + err.message;
    }
}
function Route_Go() {
    if (!route_plan || route_sending) return;
    route_sending = true;
    document.getElementById("routePlan").textContent = "[[Sending the drive to the car...]]";
    Route_Send("route_factor", { factor: document.getElementById("routeFactor").value });
    const text = route_plan.text, size = 6000, parts = Math.ceil(text.length / size);   // a socket frame holds 16 KB
    for (let k = 0; k < parts; ++k)
        Route_Send("route_drive", { part: k, last: k == parts - 1 ? 1 : 0, text: text.substr(k * size, size) });
    route_layers.followed = false;
    route_sending = false;
    document.getElementById("routePlan").textContent = Route_Time(route_plan.seconds) + " at 1x";
}

document.getElementById("routeStart").addEventListener("click", Route_Go);
document.getElementById("routeStop").addEventListener("click", () => Route_Send("route_stop"));
document.getElementById("routeFactor").addEventListener("input", (ev) => {
    document.getElementById("routeFactorText").textContent = ev.target.value + "x";
    Route_Send("route_factor", { factor: ev.target.value });
});
document.addEventListener("visibilitychange", Route_Ask);
cbDisplayDefault.push((e) => { route_active = false; });
cbSocketOnOpen.push((event) => { if (route_active) Route_Ask(); });
cbSocketOnMessage.push((event) => {
    if (typeof event.data != "string") return;
    if (event.data.startsWith('{"action":"route_state"')) {
        route_state = JSON.parse(event.data).data;
        if (route_active) Route_Show();
    } else if (event.data.startsWith('{"action":"route_error"')) {
        document.getElementById("routePlan").textContent = JSON.parse(event.data).data;
    }
});
