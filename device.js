// Lighting settings use MCUmgr group 67 on the console port, separate from ZMK Studio.
(() => {
  "use strict";
  const C = globalThis.RainyCore;
  const keys = new Set([
    "rgb.on", "rgb.effect", "rgb.hue", "rgb.sat", "rgb.val", "rgb.speed",
    "rgb.boot_effect", "rgb.cycle", "rgb.val_battery", "rgb.idle_s", "rgb.idle_mode",
  ]);
  const listeners = new Set();
  let link = null;
  let busy = false;
  let error = "";

  function snapshot() {
    const model = link?.model;
    const schema = {};
    const values = {};
    for (const [key, entry] of model?.entries || []) {
      if (!keys.has(key)) continue;
      const { type, ro, a, b } = entry;
      schema[key] = { type, ro };
      if (type === "u") Object.assign(schema[key], { min: a, max: b });
      if (Array.isArray(a)) schema[key].names = a.slice();
      const value = model.values.get(key);
      values[key] = Array.isArray(value) ? value.slice() : value;
    }
    return {
      connected: !!model?.info, busy, kind: link?.kind ?? null, error,
      effects: schema["rgb.effect"]?.names?.slice() ?? [], values, schema,
      version: model?.firmware?.version ?? "",
      unconfirmed: model?.firmware?.confirmed === false,
    };
  }

  function notify() {
    for (const listener of listeners) {
      try { listener(snapshot()); } catch (e) { console.error(e); }
    }
  }

  async function close() {
    const old = link;
    link = null;
    if (old) {
      old.client.close();
      await old.transport.close();
    }
  }

  // Keep the chooser inside the initiating click. Never reuse a previous grant automatically.
  async function open(kind) {
    if (kind === "usb") {
      if (!navigator.serial) throw new Error("USB needs desktop Chrome or Edge on a secure page.");
      const port = await C.pickPort(navigator.serial);
      if (!C.isKeyboardPort(port)) throw new Error("Choose the Rainy 75 Pro console port.");
      const result = await C.probeSerial(port);
      if (result.ok) return result;
      if (result.reason === "open") throw new Error(C.portBusyText(result.error));
      throw new Error("No reply. Try the other Rainy 75 Pro port. Lighting uses the console, not Studio.");
    }
    if (kind === "ble") {
      if (!navigator.bluetooth) throw new Error("This browser does not support Web Bluetooth.");
      return C.openBle(await C.pickDevice(navigator.bluetooth));
    }
    if (kind !== "demo") throw new Error("Choose USB, Bluetooth or demo mode.");
    const effects = [...new Set([...C.SIM_EFFECTS, "gpt-t9"])];
    const transport = new C.SimTransport(new C.SimKeyboard({ effects }), { latencyMs: 5 });
    return { transport, client: new C.SmpClient(transport, { timeoutMs: 2000 }) };
  }

  async function run(task) {
    if (busy) throw new Error("Wait for the current keyboard operation to finish.");
    busy = true;
    error = "";
    notify();
    try {
      await task();
    } catch (e) {
      error = e.name === "NotFoundError" && !/adapter|service|characteristic/i.test(e.message)
        ? "No keyboard selected." : C.errorText(e);
      if (e instanceof C.TransportError || !link?.model.info) await close();
      throw new Error(error, { cause: e });
    } finally {
      busy = false;
      notify();
    }
    return snapshot();
  }

  function connect(kind) {
    return run(async () => {
      if (link) throw new Error("Disconnect the current keyboard first.");
      const { client, transport } = await open(kind);
      const model = new C.ConfigModel(client);
      link = { kind, client, transport, model };
      client.onClose = () => {
        if (link?.client !== client) return;
        error = "Keyboard disconnected. Connect again.";
        void close();
        notify();
      };
      await model.load();
      const fx = model.entries.get("rgb.effect");
      if (fx?.type !== "e" || !Array.isArray(fx.a) || !fx.a.length || !model.values.has("rgb.effect")) {
        await close();
        throw new Error("The keyboard did not report any lighting effects.");
      }
    });
  }

  function connectedModel() {
    if (!link) throw new Error("Connect a keyboard first.");
    return link.model;
  }

  function apply(patch) {
    return run(async () => {
      const model = connectedModel();
      // Check the whole patch first. Each setting is an independent hardware write.
      const updates = Object.entries(patch).map(([key, value]) => {
        const entry = model.entries.get(key);
        if (!keys.has(key) || !entry || entry.ro) throw new Error("Unavailable lighting setting: " + key);
        const checked = C.checkValue(entry, value);
        if (entry.type === "l" && (!checked.length || checked.length !== value.length)) {
          throw new Error("The effect cycle needs at least one effect and no duplicates.");
        }
        return [key, checked];
      });
      if (!updates.length) return;
      const read = () => model.refresh([...keys]);
      await read();
      for (const [key, value] of updates) {
        if (!C.sameValue(model.values.get(key), value)) await model.set(key, value);
      }
      await read();
      for (const [key, value] of updates) {
        if (!C.sameValue(model.values.get(key), value)) {
          throw new Error("The keyboard did not retain " + key + ". Check the settings and try again.");
        }
      }
    });
  }

  globalThis.RainyDevice = {
    connect, apply,
    disconnect: () => run(close),
    refresh: () => run(() => connectedModel().refresh([...keys])),
    subscribe(listener) {
      listeners.add(listener);
      listener(snapshot());
      return () => listeners.delete(listener);
    },
  };
})();
