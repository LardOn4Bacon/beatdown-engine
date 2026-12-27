# Retroid Pocket 6 / Armada OS

Target: 1080p, Mesa freedreno (GL) and Turnip (Vulkan), KDE in Desktop Mode, Gamescope in Game Mode. This milestone uses SDL2's renderer, not a custom GL backend.

The display path is a 640x480 (or 800x600) logical target, integer-scaled with nearest filtering and centered in the physical drawable. KDE's global scale of 1.5 reports this 1920x1080 panel as a 1280x720 desktop. The window is fullscreen desktop, created with `SDL_WINDOW_ALLOW_HIGHDPI`. The integer scale is chosen from `SDL_GetRendererOutputSize` / `SDL_GL_GetDrawableSize`, so 640x480 on the 1920x1080 drawable is 2x (1280x960, letterboxed) and 800x600 stays 1x unless Options or `--scale` asks for a factor that still fits. `--windowed` opens a 2x window instead. `--scale N` (or `BEATDOWN_SCALE`) overrides the saved scale for this run; `0` or `fit` is the largest integer that fits. The log line names the logical size, the window size, the drawable size, and the scale that was chosen.

SDL 2.32.10, which the Fedora aarch64 build bundles, already implements the Wayland fractional-scale protocol. That is the newest SDL 2.x release, so the bundle was not bumped. `SDL_HINT_VIDEO_WAYLAND_SCALE_TO_DISPLAY` is not part of SDL 2.32 (it belongs to SDL3 and sdl2-compat). Setting it to 1 hides the compositor scale, which is the wrong hint for a high-DPI window, so the engine sets it to 0 for sdl2-compat and real SDL 2.32 ignores it. `SDL_HINT_VIDEO_WAYLAND_ALLOW_LIBDECOR` stays on so `--windowed` still gets a frame where the compositor has no server-side decorations. `launch-beatdown.sh` asks for Wayland, then X11, unless `--headless` is among its arguments. Inside Gamescope (`GAMESCOPE_WAYLAND_DISPLAY`) it asks for Wayland only, and it copies that socket into `WAYLAND_DISPLAY` when the latter is empty. `SteamAppId` is ignored. Headless forces the dummy video and audio drivers inside the engine. Mouse events are in window coordinates; the controller cursor is in logical pixels. Both go through one transform, so a click and the stick land on the same view pixel.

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

Left stick moves a virtual cursor (deadzone and acceleration). Right stick or d-pad scrolls the camera. A confirms and, held and dragged, draws a box-select rectangle. B cancels a selection. With nothing selected and no box being dragged, B does nothing: it does not leave the map. X and Y are command slots. Shoulders cycle, triggers change group. Start opens the pause menu during a match (Resume, Abort) and confirms or toggles the shell menus the same way it always has. Back during a match opens that same pause menu. On the campaign name row, A opens the on-screen keyboard. Back or F2 still opens it too. Inside the keyboard, d-pad and left stick move focus, A types the focused key, B deletes (or closes an empty field), X inserts a space, and Y or Start confirms. The overlay legend is `A:TYPE  B:DEL  X:SPACE  Y/START:DONE`. Keyboard and mouse cover the same actions when no pad is attached. Pads hot-plug through `SDL_GameController`.

Bindings are SDL names in `config/bindings.cfg`. Confirm is `button:a` (`SDL_CONTROLLER_BUTTON_A`). Cancel is `button:b` (`SDL_CONTROLLER_BUTTON_B`). A Retroid Pocket 6 target can print Nintendo labels on the faces, so the physical button that sends SDL B is the engine's B even when the plastic says otherwise. The engine does not swap A and B for `xbox-elite`.

### Debug screens

Two test screens from the milestone-1 scaffold used to open during a normal game.

The input test is `DrawFrame` in `src/engine/pattern.cpp`. It is four squares (red, green, blue, yellow) with a status line along the top (FPS, cycle, group, and ADD / QUE / CMD1 / CMD2 while those buttons are held). It opened because Cancel, with a map up and nothing selected, called `maps.Close()` and left the shell hidden. The next frame had no menu and no map, so it drew that pattern. The button is SDL B (`cancel = button:b`), or Backspace, which is the same action.

The other one is the cell and flag overlay (`maps.debug`). Back (`osk = button:back`, and F2) toggled it during a match. The main menu also had a VIEWER row that opened the palette and sprite browser, and the input-test screen had its own menu (MAPS, VIEWER, KEYBOARD).

None of those open from the controller unless the process was started with `--debug` or `BEATDOWN_DEBUG` set to something other than `0`, `false`, or `off`. With that flag, B and nothing selected still closes the map onto the input test, Back toggles the cell overlay instead of pause, and the main menu shows VIEWER. `--viewer` on the command line still opens the palette and sprite browser; that flag is the browser, not a controller shortcut.

## Gamescope Game Mode and Steam

Game Mode on Armada is Gamescope at 1920x1080. Steam launches a non-Steam shortcut inside that session. Use `launch-beatdown.sh` as the shortcut target, with START IN set to the bundle folder. The script sees `GAMESCOPE_WAYLAND_DISPLAY`, asks SDL for Wayland, and leaves `SteamAppId` alone. The engine fullscreen-desktops into the Gamescope drawable. On 1920x1080, 640x480 integer-scales 2x to 1280x960, letterboxed, with nearest-neighbor filtering.

`launch-beatdown-gamescope.sh` is the helper for the same launch. Inside Game Mode it just runs `launch-beatdown.sh`. From KDE Desktop Mode it starts `gamescope -W 1920 -H 1080 -f` when `gamescope` is installed, and otherwise falls back to the plain launcher.

To register the shortcut without the Steam UI:

```bash
./install-steam-shortcut.sh
```

That writes Beatdown into Steam's `shortcuts.vdf` for each userdata folder it finds (native Steam and the Flatpak path). It backs up the file first, keeps every other shortcut, and a second run updates the same Beatdown entry. `setup-from-disc.sh --steam` calls the same helper. Open Steam once before the first register so userdata exists. Restart Steam if the library was already open.

