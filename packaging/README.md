# Disc setup on Armada OS

`setup-from-disc.sh` turns a Beatdown BIN/CUE you legally own into `data/`, `music/`, and `movies/`, and writes `beatdown.conf` next to `launch-beatdown.sh`. It only reads the image. Re-running skips a step that already finished for that image.

## What the host has

Armada is a Fedora aarch64 atomic (ostree) system. The host is read-only. `rpm-ostree status` can crash there, so do not try to layer packages onto the host. `toolbox` and `distrobox` are installed. `ffmpeg` and a current `7z` are on the host. `flac`, `bchunk`, and `unshield` are not.

The toolbox image is Fedora 42. That image has no `7zip` package. `p7zip` provides `7za` 16.02, which cannot open this disc's data track. `isoinfo` from `genisoimage` can. A real-device run of this script inside the toolbox succeeded once `isoinfo` was installed.

## Splitting the image

`bchunk` is not required. The script parses each `INDEX 01` time (75 frames per second) and cuts the BIN on 2352-byte sectors:

- `MODE1/2352` keeps the 2048 bytes of user data that start 16 bytes into the sector, and writes `disc01.iso`.
- `MODE2/2352` keeps the 2048 bytes that start 24 bytes in.
- `AUDIO` is raw stereo 16-bit 44100 Hz PCM. It is written as wav, then flac.

`python3` does the split (it is on Fedora). If `python3` is missing and `bchunk` is on `PATH`, `bchunk -w` is the fallback. Audio is encoded with `flac` when it is installed, otherwise with `ffmpeg`. With neither, the tracks stay wav.

## Reading the data track

The ISO is tried with `7zz`, then `7z`, then `isoinfo`, then `7za`, then `bsdtar`. The first tool that lists `DATA1.CAB` wins. A `7z` or `7za` that cannot open the image is skipped, so `isoinfo` is used. `bsdtar` lists this disc as empty because the Joliet table is malformed, so it cannot be the only reader.

Fedora install command, including inside the toolbox:

```bash
sudo dnf install -y unshield flac genisoimage
```

`bchunk` is optional and is not part of that line. `genisoimage` provides `isoinfo`.

## Cabinet extraction

`unshield` unpacks `DATA1.CAB`. If it is missing, `toolbox` exists, and `--no-toolbox` was not passed, the script creates a Fedora toolbox named `beatdown-setup` when that container is absent and runs:

```bash
toolbox create --assumeyes --container beatdown-setup
toolbox run --container beatdown-setup -- sudo dnf install -y unshield flac genisoimage
```

`sudo` inside toolbox does not ask for a password. The cabinet is then unpacked with `toolbox run --container beatdown-setup -- unshield ...`. Toolbox only shares the home directory, so the install directory has to be under `$HOME` (the default is).

`--no-toolbox` skips the container and prints those commands. The same text is printed when `unshield` and `toolbox` are both missing.

`--steam` registers Beatdown as a non-Steam shortcut after the disc setup. The same job is `install-steam-shortcut.sh` in the bundle. It needs python3, backs up `shortcuts.vdf`, and a second run does not add a second Beatdown entry. Open Steam once first so a userdata folder exists.
