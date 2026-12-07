# Campaign file `res/beatdown.cpg`

Status: decoded, high confidence. A Windows INI file named by `[SYSTEM]
Campaign` in [cfg.md](cfg.md). The campaign is a straight list of 15 maps
with no branching. Titles, briefings and win conditions live in the maps
themselves ([map.md](map.md), [map-objects.md](map-objects.md)).
Decoder: `tools/campaign.py` (uses `mapfile.py` and `mapobjects.py`).

```
campaign.py --game GAME_DIR
```

## Layout

```
[CAMPAIGN]
numMission=15
m1=maps/m1.map
m2=maps/m2.map
...
m15=maps/m15.map
```

| key | meaning |
|---|---|
| `m<N>` (N = 1, 2, ...) | map file for mission N, relative to the game dir. Up to 63 chars. Windows resolves it case-insensitively: the shipped file says `maps/m1.map` and the disc file is `M1.map` |
| `numMission` | the mission count. Not read by the exe: the string does not occur in it. The end of the campaign is found by a missing key instead |

## How the exe uses it (`0x403130`)

1. Reads `[SYSTEM] Campaign` from `res/beatdown.cfg`, then opens
   `<game dir>/res/<that name>`.
2. Formats the key `m%d` with the current player profile's next-mission
   number and reads it from `[CAMPAIGN]` into the current-map buffer
   (`0x449418`, 64 bytes). The default is `err`.
3. If the result is `err`, the campaign is finished. The game plays the ending
   movie `nichodon.smk` through `smackplw.exe` (`0x4025c0`) and returns to the
   main menu.
4. Otherwise it shows the briefing screen (`0x404c60`) with the map's title
   and briefing text, then plays the mission. The map loader (`0x416db0`)
   opens `<game dir>/<value>`. A night map's `.lmp` is the same path with
   `.map` replaced by `.lmp`.
5. When the mission ends (`0x4142a0`) with the player's gang marked as the
   winner, the profile's next-mission number goes up by one, so the next
   campaign start loads `m<N+1>`. A lost mission leaves it unchanged, so the
   same mission is played again. **Guess:** the increment is skipped for a
   mission started from the briefing screen's second option (`0x405410`,
   which sets the flag at `0x44977c`). Tracing that menu would confirm it.

Win and lose conditions are the map's settings block, see
[map-objects.md](map-objects.md).

## Player progress `beatdown.pi` (created by the game, not on the disc)

`<game dir>/beatdown.pi`, 800 bytes: 8 profiles x 100 bytes. Read at
`0x4041f0`, written at `0x404020`. A new name takes the first empty slot
(`0x4040b0`), which starts its next-mission number at 1.

| off | type | field |
|---|---|---|
| 0x00 | char[] | player name, NUL terminated (an empty name = free slot) |
| 0x50 | u16 | next campaign mission N (1-based, the `m<N>` key) |
| 0x58 | u32 | total score. A won mission's score is added here (`0x4076d0`) |
| 0x5c | u32 | **guess:** last mission already scored. The score is only added when this differs from the mission number |

Other bytes: not seen in use. Saved games (`save/*.sav`, `0x417120`) store 66
bytes from the current-map buffer, the current profile record, both building
tables, the per-gang state, and then every unit record.

## The shipped campaign

`campaign.py` output, condensed (city from the map's tileset name, objective
from its settings):

| N | map | city | size | title | objective (settings) |
|---|---|---|---|---|---|
| 1 | m1 | LA | 68x50 | Terminate Wannabes | eliminate yellow |
| 2 | m2 | LA | 128x88 | O.G.'s Uncle | kill slot 141 (the shopkeeper) |
| 3 | m3 | Chicago | 52x130 | Warehouse War | eliminate yellow |
| 4 | m4 | LA | 118x124 | Protection | eliminate yellow before yellow reaches cell (55,71) |
| 5 | m5 | Chicago | 88x130 | Breakthrough | red reaches cell (19,105) |
| 6 | m6 | LA | 118x126 | Make an Offer She Can't Refuse! | kill slot 64 (the blue leader) |
| 7 | m7 | LA | 172x50 | Beat Down on the Courts | eliminate yellow, blue, green |
| 8 | m8 | NY | 114x90 | H Town | eliminate yellow, blue, green |
| 9 | m9 | LA | 180x178 | This Town Ain't Big Enough for the Three of Us! | eliminate yellow, green |
| 10 | m10 | Chicago | 122x132 | Warehouse District | eliminate yellow, blue, green |
| 11 | m11 | NY | 80x118 | Central Park | kill slot 116 |
| 12 | m12 | LA | 130x180 | Assassinate | kill slots 108 and 69 |
| 13 | m13 | NY | 114x144 | Park Slope | eliminate yellow, green |
| 14 | m14 | Chicago | 180x180 | It Pays To Win! | eliminate yellow, blue, green |
| 15 | m15 | NY | 184x172 | Urban Holocaust | eliminate yellow, blue, green |

Night maps (settings byte 0x20 set): 2, 3, 5, 6, 8-11, 14, 15. All 15 use a
random CD track. The `mp*.map` and `mpdthbowl.map` maps are not in the campaign.
The multiplayer map list comes from the file pattern `mp*.map` in `maps/`.

## How it was proven

- `campaign.py` reads the shipped cfg and cpg with the same lookup rules,
  resolves all 15 `m<N>` keys to existing maps, and stops at `m16` (missing),
  where the exe would play the ending.
- Each mission's decoded settings agree with what its briefing asks for (in
  paraphrase: m2 asks for the shopkeeper's death = kill slot 141, a 120-hp
  civilian; m5 is a delivery = red must reach a cell; m4 is keeping rivals out
  of a market = yellow wins if it reaches a cell inside the market).

## Open questions

1. What the second briefing-screen option does to progress (see step 5).
2. The meaning of profile +0x5c.
3. Whether a custom cpg may name maps outside `maps/`. The exe uses the path
   as given, so it should work.
