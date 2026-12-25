(() => {
  "use strict";
  const $ = id => document.getElementById(id);
  if (!window.RainyKeyboard) return;
  let api;
  const effects = {
    solid: ["Solid", "One steady color across the entire keyboard.", "7574ff"],
    rainbow: ["Rainbow", "A continuous rainbow travels along the LED strip.", "ff546c ffa643 f6e854 64ec86 3ccff1 657bfc e376ff"],
    plasma: ["Plasma", "Two waves blend into shifting bands of color.", "6632d6 d72fff ff63a1 fb603e"],
    twinkle: ["Twinkle", "Random keys sparkle in different colors.", "68a1ff ffe57b d492ff"],
    comet: ["Comet", "A bright point sweeps across the keys, leaving a fading tail.", "ffbc60 ff774b"],
    aurora: ["Aurora", "Soft waves drift between neighboring colors.", "58f599 4bffda 39deff 5296ff 8167ff"],
    reactive: ["Reactive", "Each keystroke makes the entire board flash.", "f89444 ffdf54"],
    ripple: ["Ripple", "Rings of color spread from each key you press.", "60d5ff 797dff e885ff"],
    wave: ["Wave", "A diagonal wave of light rolls across the board.", "ff487e ff7898 ffaf54"],
    rain: ["Rain", "Streaks of light fall from the function row to the space bar.", "44d7ff 507bff"],
    heatmap: ["Heatmap", "Frequently pressed keys glow hotter, then slowly cool down.", "f8423d ff8927 ffe881"],
    speedcolour: ["Speed color", "The faster you type, the brighter and richer the color becomes.", "52de89 63ffc1"],
    "gpt-t9": ["GPT-T9", "G, P, T and 9 flash on selection. Hints appear as you type. Press Tab while it glows cyan to finish a word on the active output.", "a8f668 ffc350 af75ff 4ad8ee"],
  };
  const names = Object.keys(effects);
  const label = id => Object.hasOwn(effects, id) ? effects[id][0] : String(id);
  const icons = {
    plug: "M9 3v5m6-5v5M6 8h12v3a6 6 0 0 1-12 0V8Zm6 9v4",
    help: "M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M9 9a3 3 0 1 1 4.8 2.4c-1 .6-1.8 1.1-1.8 2.6m0 3h.01",
    github: "M9 22v-3.5c-3.5 1-4.1-1-5-2m11 5.5v-3.9c0-1-.3-1.5-.8-2 3.6-.4 6.3-2.1 6.3-6.1 0-1.5-.5-2.7-1.5-3.7.3-1 .3-2.3-.1-3.5-1.4 0-2.8.8-3.8 1.5a12 12 0 0 0-6.2 0c-1-.7-2.4-1.5-3.8-1.5C4.7 4 4.7 5.3 5 6.3A5.2 5.2 0 0 0 3.5 10c0 4 2.7 5.7 6.3 6.1-.5.5-.8 1-.8 2v.4",
    keyboard:"M3 5h18q1 0 1 1v12q0 1-1 1H3q-1 0-1-1V6q0-1 1-1M6 9h.1m3.9 0h.1m3.9 0h.1m3.9 0h.1M6 12h.1m3.9 0h.1m3.9 0h.1m3.9 0h.1M8 15h8",
    repeat:"M20 7H8a5 5 0 0 0-5 5m14-8 3 3-3 3M4 17h12a5 5 0 0 0 5-5M7 14l-3 3 3 3",
    ble:"M5 6 17 17l-5 5V2l5 5L5 18",
    left:"m15 6-6 6 6 6",right:"m9 6 6 6-6 6",pause:"M9 6v12m6-12v12",play:"M7 5v14l11-7z",
    tick:"m5 12 4 4L19 6",up:"m6 15 6-6 6 6",down:"m6 9 6 6 6-6",
    arrow:"M4 12h16m-6-6 6 6-6 6",close:"M6 6l12 12M6 18 18 6",
    undo:"M4 10a8.5 8.5 0 1 1 1 8M4 4v6h6",
    hue:"M12 2C10 6 5 10 5 14a7 7 0 0 0 14 0c0-4-5-8-7-12ZM9 14a3 3 0 0 0 3 3",
    sat:"M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M12 3v18m-3-4V7m-3 8V9",
    val:"M17 12a5 5 0 1 1-10 0 5 5 0 1 1 10 0M12 2v2m0 16v2M2 12h2m16 0h2M5 5l1 1m12 12 1 1M5 19l1-1M18 6l1-1",
    speed:"M3 18a10 10 0 1 1 18 0M12 14l5-6M6 12h1m1-4 1 1m3-3v1M17 12h1",
  };
  // Icon names and paths are local constants. Firmware-supplied names are always plain text.
  function icon(el, id) {
    el.innerHTML = '<svg aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="' +
      (id === "pause" ? '3' : '1.8') + '" stroke-linecap="round" stroke-linejoin="round"><path d="' + icons[id] + '"/></svg>';
  }
  document.querySelectorAll("[data-icon]").forEach(el => icon(el, el.dataset.icon));
  function make(tag, text, css) {
    const el = document.createElement(tag);
    if (text) el.textContent = text;
    if (css) el.className = css;
    return el;
  }

  function sample(name) {
    const el = make("canvas", "", "sample");
    el.width = 135; el.height = 72;
    el.setAttribute("aria-hidden", "true");
    const ctx = el.getContext("2d");
    const colors = (Object.hasOwn(effects, name) ? effects[name][2] : "999999").split(" ");
    for (let i = 0; i < 21; i++) {
      const x = i % 7, y = Math.floor(i / 7);
      const n = Math.abs(Math.sin((i + 11) * 39 + 9));
      const d = Math.hypot(x - 3, (y - 1) * 1.4);
      const light = {
        twinkle: n > .8 ? 1 : .16, comet: Math.max(.15, 1 - Math.abs(i-11)*.19),
        wave: .2 + .8 * Math.abs(Math.sin((x + y) * .68)),
        rain: [1,4,0,3,7,9,10,12,16,19].includes(i) ? .97 : .18,
        reactive: Math.max(.15, 1 - d * .24), heatmap: n > .97 ? 1 : .16 + n ** 4 * .76,
        "gpt-t9": [3,9,12,14].includes(i) ? 1 : .18, speedcolour: .16 + x/7.2,
        ripple: Math.abs(d - 2) < .56 ? 1 : .28,
      }[name] ?? .94;
      const col = name === "gpt-t9" ? Math.max(0, [3,9,12,14].indexOf(i)) :
        ["heatmap","twinkle"].includes(name) ? (i * 13 + y) % 3 :
        Math.min(colors.length - 1, Math.floor(colors.length * ((x + y * .2) / 7)));
      ctx.fillStyle = "#" + colors[col];
      ctx.globalAlpha = light;
      ctx.beginPath(); ctx.roundRect(x*19 + 3, y*21 + 7, 14, 15, 3); ctx.fill();
    }
    return el;
  }

  const original = {
    "rgb.on":true, "rgb.effect":"aurora", "rgb.val":220, "rgb.speed":70,
    "rgb.hue":122, "rgb.sat":210, "rgb.boot_effect":"last", "rgb.cycle":names.slice(),
  };
  const kinds = {usb:"USB",ble:"Bluetooth",demo:"Simulation"};
  const keyboard = new RainyKeyboard($("keyboard"));
  let state = {connected:false, busy:false, schema:{}};
  let draft = {...original}, baseline = {...original}, list = names;
  const edits = new Set();
  const equal = (a,b) => JSON.stringify(a) === JSON.stringify(b);
  let paused = matchMedia("(prefers-reduced-motion: reduce)").matches;
  const writable = k => !state.connected || (state.schema[k] && !state.schema[k].ro);
  const range = (k, part) => state.schema[k]?.[part] ?? (part === "max" ? 255 : k === "rgb.val" ? 16 : k === "rgb.speed" ? 1 : 0);
  const isDisabled = k => state.busy || !writable(k);
  let action = "", selectedOffline = false;
  function message(text, style = "") {
    $("message").textContent = text;
    $("message").className = style;
  }
  function status() {
    if (state.busy) return message(action || "Reading settings…");
    if (state.error) return message(state.error, "bad");
    if (!state.connected) return message("Connect your keyboard to save changes.");
    if (edits.size) return message("Previewing unsaved changes.");
    message(state.kind === "demo" ? "Simulated keyboard · No hardware changes" :
      "Settings match your keyboard.", "good");
  }
  function edit(k, v) {
    draft[k] = v;
    if (equal(v,baseline[k])) edits.delete(k);
    else edits.add(k);
  }
  function renderList() {
    const buttons = list.map(id => {
      const b = make("button", "", "effect");
      const check = make("span", "", "tick");
      icon(check, "tick");
      b.append(sample(id), make("span", label(id)), check);
      b.dataset.effect = id;
      b.addEventListener("click", () => select(id));
      return b;
    });
    $("effects").replaceChildren(...buttons);
    $("count").textContent = list.length;
  }
  function select(id) {
    if (!list.includes(id) || isDisabled("rgb.effect")) return;
    if (!state.connected) selectedOffline = true;
    edit("rgb.effect", id);
    update();
    showSelected();
  }
  function showSelected() {
    const item = $("effects").querySelector('[aria-pressed="true"]');
    if (!item || $("effects").scrollWidth <= $("effects").clientWidth) return;
    const strip = $("effects");
    const offset = item.getBoundingClientRect().left - strip.getBoundingClientRect().left;
    strip.scrollLeft += offset - (strip.clientWidth - item.offsetWidth) / 2;
  }
  function step(delta) {
    const index = list.indexOf(draft["rgb.effect"]);
    select(list[(index + delta + list.length) % list.length]);
  }
  $("prev").onclick = () => step(-1);
  $("next").onclick = () => step(1);
  $("pause").onclick = () => { paused = !paused; update(); };
  $("power").onclick = () => { edit("rgb.on",!draft["rgb.on"]); update(); };
  $("reset").onclick = () => {
    selectedOffline = false;
    draft = {...baseline}; edits.clear(); update(); showSelected();
  };

  const sliders = [["val","Brightness"],["speed","Speed"],["hue","Hue"],["sat","Saturation"]];
  for (const [id, title] of sliders) {
    const box = make("div", "", "slider");
    const text = make("label"); text.htmlFor = id;
    const glyph = make("span"); icon(glyph,id);
    const out = make("output"); out.id = id + "Out"; out.htmlFor.add(id);
    text.append(glyph, title, out);
    const input = make("input");
    input.type = "range"; input.step = 1; input.id = id;
    input.oninput = () => { edit("rgb."+id, Number(input.value)); update(); };
    box.append(text,input);
    $("sliders").append(box);
  }
  function paint() {
    const id = draft["rgb.effect"];
    keyboard.set({effect:id, hue:draft["rgb.hue"], sat:draft["rgb.sat"], val:draft["rgb.val"],
      speed:draft["rgb.speed"], on:draft["rgb.on"], paused:paused || document.hidden});
  }
  document.addEventListener("visibilitychange", paint);
  function update() {
    const id = draft["rgb.effect"], on = draft["rgb.on"];
    const known = Object.hasOwn(effects,id);
    $("name").textContent = label(id);
    $("description").textContent = !on ? "The backlight is off. Turn on Lighting to see this effect." :
      known ? effects[id][1] : "This effect is available on your keyboard. No preview is available.";
    for (const b of $("effects").children) {
      b.setAttribute("aria-pressed", b.dataset.effect === id);
      b.disabled = isDisabled("rgb.effect");
    }
    $("prev").disabled = $("next").disabled = isDisabled("rgb.effect") || list.length < 2;
    $("pause").title = paused ? "Play preview" : "Pause preview";
    $("pause").setAttribute("aria-label", $("pause").title);
    icon($("pause"), paused ? "play" : "pause");
    $("pause").disabled = !known || id === "solid" || !on;
    $("power").setAttribute("aria-checked",on);
    $("power").disabled = isDisabled("rgb.on");
    for (const [s] of sliders) {
      const k = "rgb." + s, val = draft[k], input = $(s);
      input.min = range(k,"min"); input.max = range(k,"max"); input.value = val;
      const inert = (s === "speed" && ["solid","reactive","heatmap","speedcolour","gpt-t9"].includes(id)) ||
        (["hue","sat"].includes(s) && ["heatmap","gpt-t9"].includes(id));
      const percent = Math.round(val / 255 * 100);
      input.disabled = isDisabled(k) || !on || inert;
      input.closest(".slider").classList.toggle("muted",input.disabled);
      input.style.setProperty("--progress", (val - input.min)/(input.max - input.min)*100 + "%");
      const shown = s === "hue" ? Math.round(val * 360/256)+"°" : percent + "%";
      $(s + "Out").textContent = shown;
      input.setAttribute("aria-valuetext",shown);
      input.title = inert ? "Fixed by this effect" : String(val);
    }
    $("sat").style.setProperty("--track","linear-gradient(90deg,#d9dbde,hsl("+draft["rgb.hue"]*360/256+" 95% 55%))");
    $("reset").disabled = !edits.size || state.busy;
    $("options").disabled = state.busy || (!writable("rgb.cycle") && !writable("rgb.boot_effect"));
    $("connectText").textContent = state.connected ? kinds[state.kind] + (state.kind === "demo" ? "" : " connected") : "Connect keyboard";
    $("connection").disabled = state.busy;
    $("connection").classList.toggle("online", state.connected);
    $("connection").classList.toggle("sim", state.kind === "demo");
    $("status").textContent = state.connected ?
      (state.kind === "demo" ? "Simulation" : edits.size ? "Preview" : "On keyboard") : "Preview";
    $("status").parentNode.classList.toggle("live",state.connected && !edits.size);
    $("apply").disabled = state.busy || (state.connected && !edits.size);
    $("apply").firstChild.textContent = !state.connected ? "Connect to apply" :
      state.kind === "demo" ? "Apply to demo" : "Apply to keyboard";
    status();
    paint();
  }

  const modal = $("modal");
  function openPanel(id,title) {
    for (const panel of modal.querySelectorAll("[id$=Panel]")) panel.hidden = panel.id !== id+"Panel";
    $("modalTitle").textContent = title;
    $("alert").textContent = "";
    modal.showModal();
  }
  $("help").onclick = () => openPanel("help","Quick guide");
  $("close").onclick = $("cancel").onclick = () => modal.close();
  modal.onclick = e => {
    const r = modal.getBoundingClientRect();
    if (e.target === modal && (e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom)) modal.close();
  };
  function connectionChoices() {
    const usb = !!navigator.serial, ble = !!navigator.bluetooth;
    for (const b of document.querySelectorAll(".choice")) {
      b.disabled = !api || state.busy || (b.dataset.kind === "usb" && !usb) ||
        (b.dataset.kind === "ble" && !ble);
    }
    // A cached copy of the previous page has no retry link or welcome panel.
    if ($("retry")) $("retry").hidden = !!api;
    if (!api) {
      $("hint").textContent = api === null ? "Could not load connection tools. Preview is still available." :
        "Loading connection tools… You can keep previewing effects.";
    } else {
      $("hint").textContent = usb && ble ? "" : "For hardware access use desktop Chrome or Edge over HTTPS. On Linux, Bluetooth may be unavailable.";
    }
  }
  function connection() {
    if (state.connected) {
      $("deviceInfo").textContent = (state.kind === "demo" ? "Simulated keyboard" : "Rainy 75 Pro · " + kinds[state.kind]) +
        (state.version ? " · v" + state.version : "") + (state.unconfirmed ? " · Test image" : "") +
        " · Current effect: " + label(state.values["rgb.effect"]);
      openPanel("device", "Connected keyboard");
    } else {
      connectionChoices();
      openPanel("connect","Connect keyboard");
    }
  }
  $("connection").onclick = connection;
  function showError(e) {
    if (modal.open) $("alert").textContent = e.message;
    message(e.message,"bad");
  }
  function readState(result, keepDraft) {
    const pending = keepDraft ? Array.from(edits).map(k => [k, draft[k]]) : [];
    if (keepDraft && selectedOffline && !edits.has("rgb.effect")) {
      pending.push(["rgb.effect",draft["rgb.effect"]]);
    }
    selectedOffline = false;
    baseline = {...original};
    for (const k of Object.keys(original)) if (k in result.values) baseline[k] = result.values[k];
    draft = {...baseline};
    edits.clear();
    let skipped = false;
    for (const [key,v] of pending) {
      try {
        if (!writable(key)) throw new Error();
        const rule = state.schema[key];
        if ((rule.type === "e" && !rule.names.includes(v)) ||
            (rule.type === "u" && (v < rule.min || v > rule.max)) ||
            (rule.type === "l" && v.some(id => !rule.names.includes(id)))) throw new Error();
        edit(key,v);
      } catch { skipped = true; }
    }
    list = result.effects;
    renderList(); update(); showSelected();
    if (skipped) message("Some preview settings are unavailable on this firmware.","bad");
  }
  for (const b of document.querySelectorAll(".choice")) {
    b.onclick = async () => {
      action = "Connecting…";
      $("alert").textContent = "";
      try {
        const result = await api.connect(b.dataset.kind);
        modal.close();
        readState(result,true);
      } catch (e) { showError(e); }
    };
  }
  $("disconnect").onclick = async () => {
    action = "Disconnecting…";
    try { await api.disconnect(); modal.close(); }
    catch(e) { showError(e); }
  };
  $("refresh").onclick = async () => {
    action = "Reading settings…";
    try {
      const result = await api.refresh();
      modal.close();
      readState(result,false);
    } catch (e) { showError(e); }
  };
  $("apply").onclick = async () => {
    if (!state.connected) {
      selectedOffline = true;
      return connection();
    }
    if (!edits.size) return;
    action = "Applying and checking settings…";
    try {
      const result = await api.apply(Object.fromEntries(Array.from(edits, k => [k,draft[k]])));
      readState(result,false);
      message(state.kind === "demo" ? "Saved to the simulated keyboard." : "Applied and verified on your keyboard.","good");
    } catch(e) {
      if (state.connected) readState(state,true);
      showError(e);
    }
  };

  let cycle = [];
  function cycleRows(focus) {
    const allowed = state.schema["rgb.cycle"]?.names || list;
    const rows = [...cycle, ...allowed.filter(id => !cycle.includes(id))].map((id,i) => {
      const row = make("div","","cycleRow");
      const text = make("label");
      const cb = make("input"); cb.type = "checkbox"; cb.checked = cycle.includes(id);
      cb.disabled = !writable("rgb.cycle") || (cb.checked ? cycle.length === 1 : cycle.length >= 16);
      cb.onchange = () => {
        if (cb.checked) cycle.push(id);
        else cycle.splice(i,1);
        cycleRows(id);
      };
      text.append(cb,label(id));
      row.append(text);
      for (const delta of [-1,1]) {
        const b = make("button","","icon");
        icon(b,delta === -1 ? "up" : "down");
        b.title = "Move " + label(id) + (delta === -1 ? " up" : " down");
        b.setAttribute("aria-label",b.title);
        b.disabled = !writable("rgb.cycle") || !cb.checked || i + delta < 0 || i + delta >= cycle.length;
        b.onclick = () => {
          cycle.splice(i,1); cycle.splice(i+delta,0,id); cycleRows(id);
        };
        row.append(b);
      }
      return row;
    });
    $("cycle").replaceChildren(...rows);
    if (focus) rows.find(r=>r.querySelector("label").textContent===label(focus))?.querySelector("input").focus();
  }
  $("options").onclick = () => {
    cycle = draft["rgb.cycle"].slice();
    const startup = $("startup");
    startup.disabled = !writable("rgb.boot_effect");
    const options = state.schema["rgb.boot_effect"]?.names || ["last",...list];
    startup.replaceChildren(...options.map(id => new Option(id==="last" ? "Last used" : label(id),id)));
    startup.value = draft["rgb.boot_effect"];
    cycleRows();
    openPanel("options","Startup & cycle");
    $("cycle").scrollTop = 0;
  };
  $("done").onclick = () => {
    if (writable("rgb.boot_effect")) edit("rgb.boot_effect",$("startup").value);
    if (writable("rgb.cycle")) edit("rgb.cycle",cycle.slice());
    modal.close(); update();
  };
  function deviceChanged(s) {
    const lost = state.connected && !s.connected;
    state = s;
    if (lost) {
      if (modal.open) modal.close();
      selectedOffline = false;
      list = names;
      baseline = {...original}; draft = {...original}; edits.clear();
      renderList();
    }
    connectionChoices();
    $("disconnect").disabled = $("refresh").disabled = s.busy;
    update();
  }

  // The driver scripts run after this one. Keep the local draft live while they load.
  document.addEventListener("DOMContentLoaded", () => {
    api = window.RainyCore?.ConfigModel && window.RainyDevice ? window.RainyDevice : null;
    if (api) api.subscribe(deviceChanged);
    else connectionChoices();
  }, {once:true});

  renderList();
  update();
  const workspace = document.querySelector("main");
  workspace.hidden = false;
  try {
    keyboard.resize();
  } catch (error) {
    workspace.hidden = true;
    keyboard.destroy();
    throw error;
  }
  document.querySelector(".tools").hidden = false;
  if ($("welcome")) $("welcome").hidden = true;
  showSelected();
  window.addEventListener("resize",showSelected);
})();
