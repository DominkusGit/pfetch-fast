# pfetch-fast

> ## ⚠️⚠️⚠️ WARNING: THIS IS VIBECODED SLOP ⚠️⚠️⚠️
>
> **This script was rewritten entirely by an AI (Claude), not hand-written by a human who knows what they're doing.**
> It has been tested on one computer, one distro and one mood.
> It may not work, it may print nonsense, it may break on your hardware.

A rewrite of [pfetch](https://github.com/dylanaraps/pfetch) for **Fedora** that starts in a few milliseconds instead of over a second.

> ## 🐧 FEDORA ONLY
>
> **This version is made for Fedora and nothing else.** To get the speed, all the cross-platform features of the original were gutted: no BSD, no macOS, no other Linux distros, no distro detection (the Fedora logo is hardcoded), no package managers other than rpm.
> On another distro it will most likely show the wrong logo and wrong or missing info, and on non-rpm systems it will not work properly at all. If you need portability, use the [original pfetch](https://github.com/dylanaraps/pfetch).

**To make it fast you need `sqlite3` installed** (`sudo dnf install sqlite`). Without it there is no difference compared to the original.

## Why

The original pfetch counts packages with `rpm -qa`, which takes about 1 s on a typical Fedora install. It also calls `lsb_release` (a Python script), `uname`, `hostname` and `sed`.

Results on one machine (2623 packages), 50 runs:

| version | time for 50 runs | per run |
|---|---|---|
| original | ~52.8 s | ~1.05 s |
| pfetch-fast (with `sqlite3`) | ~0.28 s | ~5.5 ms |

## What changed

- Distro name, kernel, hostname, uptime and memory are read from `/proc`, `/sys` and `/etc` in plain shell, with no external processes.
- The package count comes straight from the rpm database via `sqlite3` (instead of `rpm -qa`). Without `sqlite3` it falls back to `rpm -qa` and is slow.
- ASCII art and info are printed in a single pass, with no cursor movement.
- Support for everything except Linux, and logos for everything except Fedora, were removed.

## What's missing

- Distro detection: the Fedora logo is hardcoded.
- Support for BSD, macOS and the rest.
- The `PF_*` variables, `PF_INFO` and other configuration options.
- Anything I haven't tested on your hardware.

## Requirements

- **Fedora** (other distros are unsupported and untested)
- POSIX `sh`
- **`sqlite3`: required if you want it to be fast.**

```sh
sudo dnf install sqlite
```

> **Without `sqlite3` the script still works, but slowly**: it falls back to `rpm -qa` and one run takes about 1 s, the same as the original. That defeats the whole point of this repo.
> Check whether you have it: `which sqlite3`

## Usage

```sh
chmod +x pfetch-fast
./pfetch-fast
```

To run it from anywhere:

```sh
mkdir -p ~/.local/bin
cp pfetch-fast ~/.local/bin/pfetch
```

## License and credits

Based on [pfetch](https://github.com/dylanaraps/pfetch) by Dylan Araps, MIT. Changes made by Claude (Anthropic) at the user's request. License in the `LICENSE` file.
