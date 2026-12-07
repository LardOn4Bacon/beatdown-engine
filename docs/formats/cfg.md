# Game config `res/beatdown.cfg`

Status: decoded, high confidence. It is a Windows INI file. The exe reads it
with `GetPrivateProfileStringA`, so the usual Win32 profile rules apply:
section and key names are case-insensitive, spaces around values are
trimmed, and lines can end in CRLF.
Decoder: `tools/campaign.py` prints the keys (see [cpg.md](cpg.md)).

```
campaign.py --game GAME_DIR
```

## Path

`<game dir>/res/beatdown.cfg`. The game dir is the working directory at
startup (`GetCurrentDirectoryA` in `0x410b00`, stored at `0x449470`). The game
switches back to it before file access.

## Keys

The shipped file has one section:

```
[SYSTEM]
DisplayFPS=1
Campaign=beatdown.cpg
```

| section | key | read by | type | what the exe does |
|---|---|---|---|---|
| `SYSTEM` | `Campaign` | `0x403130` (single-player campaign start) | string, up to 63 chars | Names the campaign file, relative to `res/`. The default when the key is missing is the string `err`. The file is then opened as `<game dir>/res/<value>` (see [cpg.md](cpg.md)) |
| `SYSTEM` | `DisplayFPS` | nothing | | The key name does not appear anywhere in the exe, so this build ignores it. **Guess:** a debug frame counter switch left over from development |

This is the only read of this file. The exe imports one profile function,
`GetPrivateProfileStringA`, and calls it in two places, both in `0x403130`:
once for this key and once for the campaign file. It never writes either file.

The exe holds an error message "Config File Read Error. %s/beatdown.cfg" (error
code 200 in the error box at `0x410fd0`). No code path raises code 200, so a
missing or broken cfg is not reported. **Guess:** with no cfg, the
campaign path becomes `res/err`, every mission lookup returns `err`, and the
game treats the campaign as finished (see [cpg.md](cpg.md)). Running the game
without the file would confirm it.

## How it was proven

- Every string reference to `SYSTEM`, `Campaign`, `CAMPAIGN` and the cfg path in
  the exe was traced to `0x403130`. A full search of the exe for `DisplayFPS`
  and `FPS` (ASCII and UTF-16) finds nothing.
- `tools/campaign.py` follows the same lookup and resolves the shipped
  `Campaign=beatdown.cpg` to the 15-mission table in [cpg.md](cpg.md).

## For an engine

Read `[SYSTEM] Campaign`, default `beatdown.cpg` if absent. Ignore
`DisplayFPS` or reuse it as an FPS overlay switch. Accept unknown keys.
