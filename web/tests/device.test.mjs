import { test } from "node:test";
import assert from "node:assert/strict";
import "../vendor/rainy.js";
import "../device.js";

const C = globalThis.RainyCore;
const device = globalThis.RainyDevice;
const writes = sim => sim.requests.filter(req => req.op === C.SMP.WRITE);

// Emulate the browser's port, including the serial framing and paged SMP replies.
function fakePort(sim) {
  const decoder = new C.SerialDecoder();
  let input;
  return {
    closed: false,
    getInfo: () => C.USB_IDS,
    async open() {
      this.readable = new ReadableStream({ start(controller) { input = controller; } });
      this.writable = new WritableStream({
        write(bytes) {
          for (const packet of decoder.push(bytes)) {
            const reply = sim.handle(packet);
            for (const line of C.serialEncode(reply)) input.enqueue(line);
          }
        },
      });
    },
    unplug() { input.close(); },
    async close() { this.closed = true; },
  };
}

function installNavigator(t, value) {
  const original = Object.getOwnPropertyDescriptor(globalThis, "navigator");
  Object.defineProperty(globalThis, "navigator", { value, configurable: true });
  t.after(() => {
    if (original) Object.defineProperty(globalThis, "navigator", original);
    else delete globalThis.navigator;
  });
}

function installChooser(t, port) {
  const serial = { requestPort: async options => {
    assert.deepEqual(options.filters, [C.USB_IDS]);
    return port;
  } };
  installNavigator(t, { serial });
}

test("demo uses the 13 profiles and snapshots cannot change the device", async t => {
  t.after(() => device.disconnect());
  const updates = [];
  const unsubscribe = device.subscribe(s => updates.push(s));
  assert.equal(updates[0].connected, false);
  const state = await device.connect("demo");
  assert.equal(state.kind, "demo");
  assert.equal(state.effects.length, 13);
  assert.ok(state.effects.includes("gpt-t9"));
  assert.equal(state.schema["rgb.val"].min, 16);
  assert.equal(state.schema["rgb.speed"].max, 255);
  assert.equal(state.values["rgb.effect"], "solid");
  state.schema["rgb.effect"].names.push("fake");
  state.values["rgb.cycle"].pop();
  await assert.rejects(device.apply({ "rgb.effect": "fake" }), /not one of/);
  const settings = { "rgb.effect": "gpt-t9", "rgb.boot_effect": "last", "rgb.val": 120 };
  const after = await device.apply(settings);
  for (const [k, v] of Object.entries(settings)) assert.equal(after.values[k], v);
  assert.equal(after.values["rgb.cycle"].length, 13);
  assert.equal(after.error, "");
  assert.ok(updates.some(s => s.busy));
  unsubscribe();
  const n = updates.length;
  const off = await device.disconnect();
  assert.equal(updates.length, n);
  assert.deepEqual(off.values, {});
  assert.equal(off.connected, false);
  await assert.rejects(device.refresh(), /Connect/);
});

test("USB uses reported effects and ranges, validates before setting and verifies readback", async t => {
  const sim = new C.SimKeyboard({ effects: ["solid", "test"], confirmed: false, version: "0.5.1" });
  sim.defs.find(d => d.key === "rgb.speed").max = 80;
  const port = fakePort(sim);
  installChooser(t, port);
  t.after(() => device.disconnect());
  const state = await device.connect("usb");
  assert.equal(state.version, "0.5.1");
  assert.equal(state.unconfirmed, true);
  assert.deepEqual(state.effects, ["solid", "test"]);
  assert.equal(state.schema["rgb.speed"].max, 80);
  assert.equal(state.values["kb.os"], undefined);
  await assert.rejects(device.apply({ "rgb.val": 45, "rgb.speed": 81 }), /outside/);
  await assert.rejects(device.apply({ "rgb.effect": "gpt-t9" }), /not one of/);
  await assert.rejects(device.apply({ "rgb.val": 45, "kb.os": "mac" }), /Unavailable/);
  await assert.rejects(device.apply({ "rgb.cycle": [] }), /at least one/);
  await assert.rejects(device.apply({ "rgb.cycle": ["solid", "solid"] }), /duplicates/);
  assert.equal(writes(sim).length, 0);
  const patch = { "rgb.effect": "test", "rgb.on": true, "rgb.cycle": ["test"] };
  await device.apply(patch);
  await device.apply(patch);
  assert.deepEqual(writes(sim).map(r => r.body.k), ["rgb.effect", "rgb.cycle"]);
  assert.ok(writes(sim).every(r => r.group === C.SMP.GROUP_CFG && r.cmd === C.CMD.SET));
  assert.equal(sim.requests.at(-1).cmd, C.CMD.GET);
  sim.values["rgb.effect"] = "solid";
  assert.equal((await device.refresh()).values["rgb.effect"], "solid");
  sim.failNextSet = 11;
  await assert.rejects(device.apply({ "rgb.val": 45 }), /refused/);
  assert.equal((await device.refresh()).values["rgb.val"], 200);
  const realSet = sim._set.bind(sim);
  sim._set = body => {
    const reply = realSet(body);
    sim.values["rgb.val"] = 200; // Device echoed the command but failed to save it.
    return reply;
  };
  await assert.rejects(device.apply({ "rgb.val": 45 }), /did not retain/);
  await device.disconnect();
  assert.equal(port.closed, true);
});

test("USB disconnection clears the session and prevents writes", async t => {
  const sim = new C.SimKeyboard();
  const port = fakePort(sim);
  installChooser(t, port);
  let state;
  t.after(device.subscribe(s => { state = s; }));
  await device.connect("usb");
  port.unplug();
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(state.connected, false);
  assert.match(state.error, /disconnected/);
  await assert.rejects(device.apply({ "rgb.on": false }), /Connect/);
  assert.equal(writes(sim).length, 0);
  assert.equal(port.closed, true);
});

test("USB rejects firmware without settings and releases the port", async t => {
  const sim = new C.SimKeyboard({ noConfig: true });
  const port = fakePort(sim);
  installChooser(t, port);
  await assert.rejects(device.connect("usb"), /no runtime settings/);
  assert.equal(port.closed, true);
  assert.equal(writes(sim).length, 0);
});

test("a silent Studio port receives only read probes and closes", async t => {
  const sim = new C.SimKeyboard();
  sim.handle = packet => { sim.requests.push(C.smpParse(packet)); return new Uint8Array(); };
  const port = fakePort(sim);
  installChooser(t, port);
  await assert.rejects(device.connect("usb"), /console/);
  assert.equal(port.closed, true);
  assert.ok(sim.requests.length);
  assert.ok(sim.requests.every(r => r.op === C.SMP.READ && r.group === C.SMP.GROUP_CFG && r.cmd === C.CMD.INFO));
});

test("Bluetooth reads the paired keyboard, writes only the selected RGB setting and closes", async t => {
  const sim = new C.SimKeyboard({ effects: ["solid", "gpt-t9"] });
  const decoder = new C.BleReassembler();
  let closed = false;
  const characteristic = Object.assign(new EventTarget(), {
    properties: { writeWithoutResponse: true },
    async startNotifications() {},
    async stopNotifications() {},
    async writeValueWithoutResponse(bytes) {
      for (const packet of decoder.push(bytes)) {
        for (const chunk of C.bleChunks(sim.handle(packet))) {
          this.value = new DataView(chunk.buffer, chunk.byteOffset, chunk.length);
          this.dispatchEvent(new Event("characteristicvaluechanged"));
        }
      }
    },
  });
  const gatt = {
    async connect() { return this; },
    async getPrimaryService(uuid) { assert.equal(uuid, C.BLE.SERVICE); return this; },
    async getCharacteristic(uuid) { assert.equal(uuid, C.BLE.CHAR); return characteristic; },
    disconnect() { closed = true; },
  };
  installNavigator(t, { bluetooth: {
    async requestDevice(options) {
      assert.deepEqual(options.optionalServices, [C.BLE.SERVICE]);
      return Object.assign(new EventTarget(), { gatt });
    },
  } });
  t.after(() => device.disconnect());
  const connecting = device.connect("ble");
  await assert.rejects(device.connect("usb"), /Wait/);
  const state = await connecting;
  assert.equal(state.kind, "ble");
  assert.equal(writes(sim).length, 0);
  assert.equal((await device.apply({ "rgb.effect": "gpt-t9" })).values["rgb.effect"], "gpt-t9");
  assert.deepEqual(writes(sim).map(r => r.body.k), ["rgb.effect"]);
  await device.disconnect();
  assert.equal(closed, true);
});
