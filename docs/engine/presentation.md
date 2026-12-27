# Menus, shops, and movies (engine notes)

These notes record where the port follows [../rules/audio-video.md](../rules/audio-video.md) and [../rules/units.md](../rules/units.md), and where a missing original screen forces a smaller behaviour.

## Shops

A click on slots 128-131 is the ammo clerk (cursor mode 10) and buys ammo for the selected member. Entry 28 does not play. A click on slots 190-199 is the chemist (cursor mode 12). Entry 28 plays only when that menu was not already open. Type 10 is not a shop. The candy list itself is not drawn: no menu art is specified.

## Menu sounds

Entry 43 plays when a menu screen appears and when a choice is confirmed. Entry 44 plays when that screen is up. The original slides the screen; this port draws the menu in one frame, so 44 follows 43 immediately. Moving the highlight does not play 43 or 44.

## Movies

`.` skips the current movie. Esc ends that movie the way quitting the original player ends it, and the run continues. Space does not pause, because every Beatdown command line passes `/U1`. A click does not skip.
