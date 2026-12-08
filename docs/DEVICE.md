# Retroid Pocket 6 / Armada OS

Target: 1080p, Mesa freedreno (GL) and Turnip (Vulkan), KDE in Desktop Mode, Gamescope in Game Mode. This milestone uses SDL2's renderer, not a custom GL backend.

The display path is a 640x480 (or 800x600) logical target, integer-scaled with nearest filtering and centered. 1920x1080 with a 640x480 base is 2x, 1280x960, with black bars.

An FPS and frame-time counter is drawn in the top bar so it can be read on the device. Options turns it off, and the choice is saved under the XDG config directory. `DisplayFPS` in `res/beatdown.cfg` is the default until then. `--bench N` in a window prints average and p95 presented frame time after N frames. This tree does not record device numbers.

## Rear buttons (InputPlumber)

Measured on the OpenSpades port (SDL 2.32.10, InputPlumber 0.85.0): the RP6 rear buttons are `gpio-keys` codes `BTN_Z` and `BTN_C`. InputPlumber grabs that node. On the stock `xbox-series` composite they are dropped, so SDL never sees them.

They arrive as paddles only after the composite target is `xbox-elite` and the `gpio-keys` source has a paddle capability map. SDL then reports:

| SDL button | evdev | InputPlumber | gpio-keys | This engine |
| --- | --- | --- | --- | --- |
| `SDL_CONTROLLER_BUTTON_PADDLE1` | `BTN_TRIGGER_HAPPY5` | `RightPaddle1` | `BTN_C` | add to selection (Shift) |
| `SDL_CONTROLLER_BUTTON_PADDLE2` | `BTN_TRIGGER_HAPPY7` | `LeftPaddle1` | `BTN_Z` | queue command (Ctrl) |
| `PADDLE3` / `PADDLE4` | `HAPPY6` / `HAPPY8` | `RightPaddle2` / `LeftPaddle2` | none | unbound |

`HAPPY5` is paddle 1 and `HAPPY7` is paddle 2. They are not numbered in evdev order. The engine reads the SDL paddle buttons. It does not open `/dev/input` itself.

Paddle 1 and paddle 2 are modifier keys in `config/bindings.cfg` (`add_select`, `queue`). Keyboard Shift and Ctrl do the same thing on a desktop.

### One-shot, until reboot

On the handheld:

```bash
inputplumber devices list
sudo inputplumber device 0 targets set xbox-elite mouse touchpad keyboard
inputplumber device 0 targets list
```

The gamepad row has to say `xbox-elite`. A reboot runs `armada-controller-type.service`, which puts the target back to `xbox-series` (plus keyboard, mouse, and touchpad). `xbox-elite` is not a type that service will store.

### Across reboots

A user unit that starts after InputPlumber and `armada-controller-type.service` can reapply the target:

```bash
sudo tee /etc/systemd/system/beatdown-rp6-rear-buttons.service >/dev/null <<'EOF'
[Unit]
Description=Expose RP6 rear buttons as Xbox Elite paddles
After=inputplumber.service armada-controller-type.service
[Service]
Type=oneshot
ExecStart=/bin/sh -c 'i=0; while [ "$i" -lt 15 ]; do inputplumber device 0 targets set xbox-elite mouse touchpad keyboard && exit 0; i=$((i+1)); sleep 1; done; exit 1'
RemainAfterExit=yes
[Install]
WantedBy=multi-user.target
EOF
sudo systemctl daemon-reload
sudo systemctl enable --now beatdown-rp6-rear-buttons.service
```

Check with `inputplumber device 0 targets list` and with `evtest` on `Microsoft X-Box One Elite 2 pad`: `BTN_C` is `BTN_TRIGGER_HAPPY5`, `BTN_Z` is `BTN_TRIGGER_HAPPY7`.

The longer measurement notes, including why a capability-map file alone does not survive Armada's controller-type service, are in `PORTING.md` of the owner's OpenSpades tree: <https://github.com/LardOn4Bacon/openspades/blob/master/PORTING.md>.

## Controls

Left stick moves a virtual cursor (deadzone and acceleration). Right stick or d-pad scrolls the camera. A confirms and, held and dragged, draws a box-select rectangle. B cancels. X and Y are command slots. Shoulders cycle, triggers change group. Start opens a two-line menu. Back or F2 opens the on-screen keyboard skeleton (a grid that writes into a text field). Keyboard and mouse cover the same actions when no pad is attached. Pads hot-plug through `SDL_GameController`.
