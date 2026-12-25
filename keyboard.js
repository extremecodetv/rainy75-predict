/* Rainy 75 Pro ANSI. A local lighting preview with synthetic typing only.
 * Coordinates follow the pinned board's physical layout and LED routing.
 * Effect models follow rainy_rgb in jfiedelak/rainy75-sk75-zmk. */
(() => {
  "use strict";

  const WIDTH = 1080, HEIGHT = 400;
  const keys = [];
  function row(y, x, items) {
    for (const item of items) {
      const [name, width = 1] = Array.isArray(item) ? item : [item];
      // The port's ANSI LED chain visits Page Up directly after Backslash.
      // Right Alt is a physical key with no separate LED on this board.
      const led = keys.length === 76 ? -1 : keys.length - (keys.length > 76 ? 1 : 0);
      keys.push({
        name, led,
        x: 20 + 64 * x, y: 16 + 59 * y, w: 64 * width,
        u: (x + width / 2) * 255 / 15.75, v: (y + 0.5) * 255 / 15.75,
      });
      x += width;
    }
  }

  row(0, 0, ["Esc"]);
  row(0, 1.3, ["F1", "F2", "F3", "F4"]);
  row(0, 5.6, ["F5", "F6", "F7", "F8"]);
  row(0, 9.8, ["F9", "F10", "F11", "F12"]);
  row(0, 14.25, ["Del", "Home"]);
  row(1.1, 0, [String.fromCharCode(96), ..."1234567890-=", ["Backspace", 2.25], "End"]);
  row(2.1, 0, [["Tab", 1.65], ..."QWERTYUIOP[]", ["\\", 1.6], "PgUp"]);
  row(3.1, 0, [["Caps", 1.85], ..."ASDFGHJKL;'", ["Enter", 2.4], "PgDn"]);
  row(4.1, 0, [["Shift", 2.25], ..."ZXCVBNM,./", ["Shift", 2], "↑"]);
  row(5.1, 0, [["Ctrl", 1.3], ["Win", 1.3], ["Alt", 1.3], [" ", 6.2], "Alt", "Fn", "Ctrl"]);
  row(5.1, 13.25, ["←", "↓", "→"]);

  const clamp = (x, max = 1) => Math.min(max, Math.max(0, x));
  const wave = x => (1 + Math.sin(x * Math.PI / 128)) * 0.5;
  const mod = (x, n) => ((x % n) + n) % n;
  const noise = x => mod(Math.sin((x + 1) * 131.71) * 43758.54, 1);
  const dark = [0, 0, 0];
  const sequence = "RAINY KEYBOARD";
  const replay = "SEE YOU TOMO";
  // Next-key ranks for each prefix in the firmware demo, ending in R/U/N.
  const predictions = "THE ANR NIK CSP FOE UWN RNT SCP HOA UON EIO RUN".split(" ");
  const hints = [[0, 1, 1/3], [1, 0.5, 0], [0.5, 0, 1], [0, 1, 1]];
  const lookup = new Map(keys.map(k => [k.name, k]));

  function hsv(hue, sat, value) {
    const h = mod(hue, 256) * 6 / 256;
    const channel = n => value * (1 - sat * clamp(2 - Math.abs((n + h) % 6 - 3)));
    return [channel(0), channel(4), channel(2)];
  }

  function lighting(options, time, phase) {
    const {effect, speed} = options;
    const h = options.hue, s = options.sat / 255, b = options.val / 255;
    const t = time * 50;
    const colors = new Map();
    let press = null;
    if (effect === "gpt-t9" && t < 36) {
      // The one-shot selection cue uses 36 frames at the firmware's 50 Hz.
      const age = Math.floor(t);
      const gain = age >= 20 ? 36 - age : Math.min(16, 4 + 2 * Math.abs(age - 12));
      for (const [i, key] of [..."GPT9"].entries()) {
        colors.set(key, hints[i].map(channel => channel * b * gain / 16));
      }
    } else if (effect === "gpt-t9") {
      const frame = (time - 0.72 + 3.05) % 4.65;
      const at = Math.min(11, Math.floor(frame / 0.22));
      for (let i = 0; i < 3; i++) {
        colors.set(predictions[at][i], hints[i].map(channel => channel * b));
      }
      if (frame >= 2.77) colors.set("Tab", hints[3].map(channel => channel * b));
      if (frame - at * 0.22 < 0.1) press = replay[at];
      if (frame > 4.53) press = "Tab";
    }

    // Rhythm of a short typing burst followed by a pause.
    const heat = new Map(), rings = [];
    let total = 0, last = Infinity;
    if (["heatmap", "speedcolour", "ripple", "reactive"].includes(effect)) {
      for (let i = 0; i < sequence.length; ++i) {
        const age = mod(t + 48 - i * 5, 138);
        if (age < 4) press = sequence[i];
        last = Math.min(last, age);
        const key = lookup.get(sequence[i]);
        heat.set(key, clamp((heat.get(key) || 0) + clamp((200 - age * 4) / 255)));
        const radius = age * (Math.floor(speed / 16) + 1) * 0.625;
        if (radius < 255) rings.push({key, radius});
      }
      for (const z of heat.values()) total += z;
    }
    const drops = [];
    if (effect === "rain") {
      for (let i = 0; i < 6; i++) {
        const travel = (Math.floor(speed / 32) + 1) * t + 21 + i * 31;
        const cycle = Math.floor(travel / 167);
        drops.push([noise(i + cycle * 13) * 255, travel % 167 - 44]);
      }
    }

    function sample(key) {
      const i = key.led;
      if (i < 0 || !options.on) return dark;
      switch (effect) {
        case "gpt-t9": return colors.get(key.name) || dark;
        case "solid": return hsv(h, s, b);
        case "rainbow": return hsv(h + phase + i * 256 / 83, s, b);
        case "plasma": return hsv(h + 127 * (wave(6 * i + phase) + wave(3 * i - phase * 2)), s, b);
        case "twinkle": return hsv(h + 256 * noise(i + 99), s, b * clamp(2 * wave(noise(i) * 256 + phase) - 1));
        case "comet": return hsv(h, s, b * clamp(1 - mod(phase - i, 83) / 12));
        case "aurora": return hsv(h + 64 * wave(i * 4 + phase), s, b);
        case "reactive": return hsv(h, s, clamp(b * 0.2 + clamp(1 - last / 32)));
        case "wave": {
          const mix = wave(key.u + key.v - phase);
          return hsv(h + mix * 127, s, b * mix);
        }
        case "rain": {
          let brightness = 0;
          for (const [x, y] of drops) {
            if (Math.abs(x - key.u) <= 14 && y >= key.v) {
              brightness = Math.max(brightness, 1 - (y - key.v) / 34);
            }
          }
          return hsv(h, s, b * brightness);
        }
        case "ripple": {
          const out = [0, 0, 0];
          for (const {key: center, radius} of rings) {
            const distance = Math.hypot(center.u - key.u, center.v - key.v);
            const intensity = (1 - radius / 255) * clamp(1 - Math.abs(distance - radius) / 22);
            if (intensity > 0) {
              const rgb = hsv(h + 2 * radius, s, b * intensity);
              for (let j = 0; j < 3; ++j) out[j] = Math.max(out[j], rgb[j]);
            }
          }
          return out;
        }
        case "heatmap": {
          const z = heat.get(key) || 0;
          return hsv(40 * z, 1 - 0.35 * z, b * z);
        }
        case "speedcolour": {
          const depth = clamp(total / 6);
          return hsv(h, s * (0.31 + 0.69 * depth), b * (0.38 + 0.62 * depth));
        }
        default: return dark;
      }
    }
    return {sample, press: options.on ? press : null};
  }

  function rect(c, x, y, w, height, radius, color, outline, weight = 1) {
    c.beginPath();
    c.roundRect(x, y, w, height, radius);
    c.fillStyle = color;
    c.fill();
    if (outline) {
      c.lineWidth = weight;
      c.strokeStyle = outline;
      c.stroke();
    }
  }

  function ramp(c, x, y, dx, dy, colors) {
    const g = c.createLinearGradient(x, y, x + dx, y + dy);
    colors.forEach((v, i) => g.addColorStop(i / (colors.length - 1), v));
    return g;
  }

  function brush(c, x, y, r, color) {
    const g = c.createRadialGradient(x, y, 0, x, y, r);
    g.addColorStop(0, color);
    g.addColorStop(1, "rgba(255,255,255,0)");
    c.fillStyle = g;
    c.fillRect(x - r, y - r, 2 * r, 2 * r);
  }

  function chassis(c) {
    const rim = ramp(c, 0, 0, WIDTH, 180,
      ["#505861", "#9099a4", "#484f56", "#32373e", "#6a7078", "#3b4148"]);
    rect(c, 1, 8, 1078, 390, 21, "#08090b", "#08090b", 2);
    rect(c, 1, 6, 1078, 390, 21, ramp(c, 0, 0, WIDTH, 0,
      ["#282d34", "#191d24", "#11151b", "#1a1d23", "#24292e"]), "#383d44");
    rect(c, 1, 1, 1078, 389, 20, rim, "#0b0d12");
    rect(c, 2.4, 2.6, 1075.2, 385.4, 18.5, ramp(c, 120, 0, 220, 390,
      ["#454b53", "#353942", "#30343c", "#21262d"]), "#272c35");
    rect(c, 5, 5, 1070, 380, 15, "transparent", "#ffffff0c");

    // Recesses leave a metal island between the navigation keys and arrows.
    const inset = new Path2D();
    for (const [x, y, w, h] of [
      [0, 0, 1, 1], [1.3, 0, 4, 1], [5.6, 0, 4, 1], [9.8, 0, 4, 1], [14.25, 0, 2, 1],
      [0, 1.1, 16.25, 3], [0, 3.2, 15.25, 1.9], [0, 4.5, 13.1, 1.6],
      [14.25, 4.5, 1, 1.6], [13.25, 5.1, 3, 1],
    ]) {
      inset.roundRect(18 + x * 64, 14 + y * 59, w * 64 + 4, h * 59 + 4, 8);
    }
    c.lineWidth = 2;
    c.strokeStyle = "#ffffff22";
    c.stroke(inset);
    c.fillStyle = "#07090e";
    c.fill(inset);
    c.save();
    c.translate(1029, 285);
    c.lineCap = "round";
    const cloud = new Path2D("M-10 4 C-18 4 -18 -6 -11 -6 C-9 -16 5 -16 7 -8 C17 -10 19 4 11 4 Z M-6 8 l-2 4 M1 8 l-2 4 M8 8 l-2 4");
    c.lineWidth = 2.2;
    c.strokeStyle = "#10131a";
    c.stroke(cloud);
    c.translate(0, 1.1);
    c.strokeStyle = "#6a717b";
    c.stroke(cloud);
    c.restore();
  }

  function legend(c, key, color) {
    const {name, x, y, w} = key;
    const cx = x + w / 2;
    const cy = y + 26;
    c.fillStyle = color;
    c.strokeStyle = color;
    if (name === " ") {
      rect(c, cx - 25, cy + 6, 50, 2.4, 1.2, color);
    } else if (name === "Win") {
      for (const dx of [-8, 1]) for (const dy of [-8, 1]) c.fillRect(cx + dx, cy + dy, 7, 7);
    } else if ("←↑↓→".includes(name)) {
      c.save();
      c.translate(cx, cy);
      c.rotate("→↓←↑".indexOf(name) * Math.PI / 2);
      c.lineWidth = 2.3;
      c.lineCap = c.lineJoin = "round";
      c.stroke(new Path2D("M-9 0 H9 M2 -7 L9 0 2 7"));
      c.restore();
    } else {
      const px = name.length === 1 ? 21 : name.length >= 4 && w < 80 ? 13 : 15;
      c.textBaseline = "alphabetic";
      c.textAlign = "center";
      c.font = '600 ' + px + 'px "Segoe UI", Arial, sans-serif';
      c.fillText(name, cx, cy + px * 0.348, w - 21);
    }
  }

  function keycap(c, mask, key) {
    const {name, x, y, w} = key;
    const plain = name.length === 1 && !"←↑↓→ ".includes(name);
    const fx = x + 7, fy = y + 4, fw = w - 14, fh = 43;
    const vertical = colors => ramp(c, x, fy, 0, fh, colors);

    // Dark PBT shell, scalloped edge and a shallow concave typing surface.
    rect(c, x + 2, y + 2, w - 4, 55, 7, "#07090e");
    rect(c, x + 2.5, y + 2, w - 5, 53.8, 7, vertical(["#393e47", "#21262c", "#15191e"]), "#02050b");
    rect(c, x + 3.7, y + 3.2, w - 7.4, 50, 6, ramp(c, x, y, w, 0,
      ["#343941", "#21262e", "#151921", "#20252c", "#11141a"]));
    rect(c, x + 6, y + 6, w - 12, 46, 6, vertical(["#262b34", "#12151c"]));
    const surface = plain ? ["#363d46", "#282d35", "#24282f", "#2c3139"]
                          : ["#30353d", "#23272e", "#1f222a", "#252931"];
    rect(c, fx, fy, fw, fh, 6, vertical(surface), vertical(["#646a74", "#444a53", "#3b4149"]), 1.1);
    rect(c, fx + 5, fy + 0.1, fw - 10, 0.85, 0.4, "#ffffff1e");
    if (name === "F" || name === "J") {
      rect(c, x + w / 2 - 5, fy + 36, 10, 2, 1, "#11151b");
      rect(c, x + w / 2 - 5, fy + 36, 10, 1, 0.5, "#555d6a");
    }
    legend(c, key, "#8b94a1");
    if (key.led === -1) return;

    // Cache the light transmission as alpha. Recolour it each frame without
    // redrawing legends, gradients or soft masks on the animation path.
    mask.save();
    mask.beginPath();
    mask.rect(x, y, w, 59);
    mask.clip();
    rect(mask, x, y, w, 59, 5, "#ffffff72");
    brush(mask, x + w / 2, y + 55, Math.max(38, w * 0.45), "#ffffffee");
    mask.globalCompositeOperation = "destination-out";
    rect(mask, x + 2.4, y + 2, w - 4.8, 54, 7, "white");
    mask.globalCompositeOperation = "source-over";
    rect(mask, x + 2.5, y + 2, w - 5, 54, 7, ramp(mask, x, y, 0, 56,
      ["#ffffff12", "#ffffff0c", "#ffffff0e", "#ffffff58"]), "#ffffff39");
    rect(mask, x + 7, y + 54, w - 14, 1.7, 1, "#ffffff4d");
    mask.save();
    mask.beginPath();
    mask.roundRect(fx, fy, fw, fh, 6);
    mask.clip();
    mask.clearRect(fx - 1, fy - 1, fw + 2, fh + 2);
    rect(mask, fx, fy, fw, fh, 6, "#ffffff07", "#ffffff19", 2);
    brush(mask, x + w / 2, y + 27, 23, "#ffffff13");
    mask.restore();
    legend(mask, key, "#fff");
    mask.restore();
  }

  function surface(width, height) {
    const canvas = document.createElement("canvas");
    canvas.width = width;
    canvas.height = height;
    return canvas.getContext("2d");
  }

  window.RainyKeyboard = class RainyKeyboard {
    constructor(canvas) {
      this.canvas = canvas;
      this.options = {effect: "aurora", hue: 122, sat: 210, val: 220, speed: 70, on: true, paused: false};
      this.elapsed = this.phase = this.lastTime = this.raf = 0;
      this.tick = time => {
        if (time - this.lastTime >= 31) {
          const dt = this.lastTime ? Math.min((time - this.lastTime) / 1000, 0.1) : 0;
          this.elapsed += dt;
          this.phase += dt * (7 + 0.5625 * this.options.speed);
          this.lastTime = time;
          this.draw();
        }
        this.raf = requestAnimationFrame(this.tick);
      };
      this.observer = new ResizeObserver(() => this.resize());
      this.observer.observe(canvas);
      this.resize();
      this.set({});
    }

    resize() {
      const dpr = Math.min(2, window.devicePixelRatio || 1);
      const width = Math.round(this.canvas.clientWidth * dpr);
      const height = Math.round(this.canvas.clientHeight * dpr);
      if (!width || !height || (this.base && this.canvas.width === width && this.canvas.height === height)) return;
      this.canvas.width = width;
      this.canvas.height = height;
      const scale = Math.min(width / WIDTH, height / HEIGHT);
      this.base = surface(width, height);
      this.mask = surface(width, height);
      this.tinted = surface(width, height);
      this.bloom = surface(Math.max(1, Math.round(width / 4)), Math.max(1, Math.round(height / 4)));
      this.bloom.filter = "blur(" + Math.max(0.7, scale) + "px)";
      for (const layer of [this.base, this.mask, this.tinted]) {
        layer.setTransform(scale, 0, 0, scale, (width - WIDTH * scale) / 2, (height - HEIGHT * scale) / 2);
      }
      chassis(this.base);
      for (const key of keys) keycap(this.base, this.mask, key);
      this.draw();
    }

    set(patch) {
      const o = this.options;
      if (patch.effect && o.effect !== patch.effect) this.elapsed = this.phase = this.lastTime = 0;
      Object.assign(o, patch);
      this.draw();
      if (o.paused || !o.on || o.effect === "solid") {
        cancelAnimationFrame(this.raf);
        this.raf = this.lastTime = 0;
      } else if (!this.raf) {
        this.raf = requestAnimationFrame(this.tick);
      }
    }

    draw() {
      if (!this.base) return;
      const canvas = this.canvas;
      const c = canvas.getContext("2d");
      c.globalCompositeOperation = "copy";
      c.drawImage(this.base.canvas, 0, 0);
      c.globalCompositeOperation = "source-over";
      if (!this.options.on) return;
      const layer = this.tinted;
      layer.save();
      layer.resetTransform();
      layer.globalCompositeOperation = "copy";
      layer.drawImage(this.mask.canvas, 0, 0);
      layer.restore();
      const {sample, press} = lighting(this.options, this.elapsed, this.phase);
      layer.globalCompositeOperation = "source-atop";
      for (const key of keys) {
        const rgb = sample(key);
        const intensity = Math.max(...rgb);
        const channels = rgb.map(n => Math.round(255 * clamp(n * 1.14 - intensity * 0.09)));
        layer.fillStyle = "rgb(" + channels.join(",") + ")";
        layer.fillRect(key.x - 0.5, key.y - 0.5, key.w + 1, 60);
      }
      c.globalCompositeOperation = "lighter";
      c.drawImage(layer.canvas, 0, 0);
      const glow = this.bloom;
      glow.globalCompositeOperation = "copy";
      glow.imageSmoothingQuality = "medium";
      glow.drawImage(layer.canvas, 0, 0, glow.canvas.width, glow.canvas.height);
      c.globalAlpha = 0.68;
      c.drawImage(glow.canvas, 0, 0, canvas.width, canvas.height);
      c.globalAlpha = 1;
      c.globalCompositeOperation = "source-over";
      if (press) {
        const key = lookup.get(press);
        c.save();
        c.setTransform(layer.getTransform());
        rect(c, key.x + 5, key.y + 4, key.w - 10, 46, 6, "#ffffff38", "#efefffa0", 1.5);
        c.restore();
      }
    }

    destroy() {
      this.observer.disconnect();
      cancelAnimationFrame(this.raf);
      this.base = this.mask = this.tinted = this.bloom = null;
    }
  };
})();
