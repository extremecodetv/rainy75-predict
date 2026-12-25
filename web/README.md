# Rainy75 Lighting Studio

[Open Lighting Studio](https://extremecodetv.github.io/rainy75-predict/) or open `web/index.html` in a desktop browser from a local checkout. The page uses local assets and has no external runtime dependencies. The preview approximates the Rainy 75 Pro ANSI LED layout. Animations use synthetic keystrokes.

## Connect

You can browse all 13 effects and adjust the preview without a device. To keep your edits, choose **Connect to apply** and review the settings before applying them. Connecting alone never writes the preview to the keyboard.

Use Chrome or Edge on a desktop computer with compatible Rainy75 ZMK firmware. Choose **Connect keyboard**.

- **USB cable** uses Web Serial. Select the MCUmgr console port (USB interface 00). The port used by ZMK Studio (interface 03) does not answer lighting requests. Windows assigns the COM numbers. If the probe fails, close other configurators and try the other Rainy port.
- **Bluetooth** uses Web Bluetooth where available. Select a paired Bluetooth profile and connect to the keyboard first.
- **Try a simulated keyboard** exercises the settings flow in memory. Disconnecting discards this session.

The stock 2.4 GHz receiver does not expose the settings service. You can connect the cable for configuration while typing through the receiver. The stock keyboard firmware lacks the configuration protocol used by this page.

GPT-T9 sends completions through the selected typing output, even when Studio uses a different connection. With Caps Lock off, release all keys and tap **Tab** while it glows cyan. The preview simulates this cue. On the [tested Rainy 75 Pro ANSI](../docs/benchmarks.md#hardware-coverage), Tab worked over USB, Bluetooth and the 2.4 GHz receiver. Earlier builds only supported USB completion.

## Change effects

1. Choose an effect. Drag the sliders to preview it. Controls that do not affect the current preview are disabled. The GPT-T9 preview starts with a brief pulse on G, P, T and 9, then loops through simulated typing. Earlier firmware builds skip the pulse on the physical board.
2. **Startup & cycle** lets you choose the power-on effect and reorder the list used by **Fn + Backslash**. **Done** updates the preview.
3. **Apply to keyboard** sends only edited settings and reads them back. Each setting is an independent write. If interrupted, reconnect and check what was saved. **Revert** discards local edits. To reload after using hardware shortcuts, click the connection button and **Reload settings**.

The page never flashes firmware, confirms an image or listens to typed text. For key bindings, open [ZMK Studio](https://jfiedelak.github.io/zmk-studio/) and press **Fn + Esc** to unlock it.

## Test

Run from the repository root with Node.js 22 or newer.

```sh
node --test web/tests/device.test.mjs
python3 -m http.server 8000 --bind 127.0.0.1 --directory web
```

Open [localhost](http://127.0.0.1:8000/) and try the simulated keyboard. Check an effect, reorder the cycle, apply, reload and verify the saved state. Test an unsupported browser by disabling Web Serial and Web Bluetooth. Preview and simulation should still work.

To test startup, block `vendor/rainy.js` in the browser's network tools and reload. The keyboard, 13 effects and four sliders should work. **Connect keyboard** should explain the missing connection tools. Unblock the script and reload to restore connections.

Our hardware check used the JavaScript client's read requests over a local serial adapter with Rainy 75 Pro firmware 0.5.1. It returned all 13 effects and the current GPT-T9 settings. Automated writes use simulated USB and Bluetooth devices.

## Sources

[RainyCore](vendor/rainy.js) contains the six `script[data-core]` blocks extracted in order from [the pinned configurator](https://github.com/jfiedelak/rainy75-sk75-zmk/blob/4cd7dee59e8f230de1898f81bd919bd7637eef17/web/config/index.html). See [Apache-2.0](vendor/LICENSE.txt) and [NOTICE](vendor/NOTICE.txt). The original interface, renderer and device adapter use the [project license](../LICENSE).

GitHub Pages serves the static application from the root of `gh-pages`. The deployment contains the HTML, CSS, JS, icon, licenses, notice and `.nojekyll`. Keep source changes on a feature branch for review. The site requires no backend or build step.
