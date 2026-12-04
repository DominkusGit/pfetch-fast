# pfetch-fast

A fast rewrite of [pfetch](https://github.com/dylanaraps/pfetch) for **Fedora Linux**, available both as a **C binary** (~1.5 ms per run) and an improved **POSIX shell fallback** (`pfetch-fast.sh`).

> ## 🐧 FEDORA ONLY
>
> **This version is made for Fedora and nothing else.** To keep startup minimal, all cross-platform code from the original `pfetch` was removed: no BSD, no macOS, no other distros (the Fedora logo is hardcoded), and only RPM + Flatpak package counting.
> If you need portability across distros/OSes, use the [original pfetch](https://github.com/dylanaraps/pfetch).

## Why

The original `pfetch` invokes `rpm -qa`, `lsb_release`, `uname`, `hostname`, and `sed`, taking over 1 second per run on Fedora.

Even the shell version of `pfetch-fast` spent most of its ~7 ms starting `bash` (`/bin/sh`) and the `sqlite3` CLI on every run. The C implementation eliminates subprocess spawning completely and queries RPM's `Name` covering index (`Name_key_idx`) instead of scanning the full `Packages` table:

Measured on Fedora 45 (2787 RPM packages, 3 Flatpaks), 50 runs:

| implementation | 50 runs | per run |
|---|---|---|
| `pfetch-fast` (`main` shell script) | 381.58 ms | 7.63 ms |
| `pfetch-fast.sh` (improved shell script) | 287.40 ms | 5.75 ms |
| **`pfetch-fast` (C binary)** | **72.83 ms** | **1.46 ms** |

## What's improved

- **Plain C99 implementation (`pfetch-fast.c`):**
  - Uses `uname(2)` and `sysinfo(2)` syscalls directly instead of spawning external commands.
  - Queries `/var/lib/rpm/rpmdb.sqlite` (or `/usr/lib/sysimage/rpm/rpmdb.sqlite`) via `dlopen("libsqlite3.so.0")` — **no `sqlite-devel` header package required to compile**.
  - Scans `SELECT count(*) FROM Name` (`Name_key_idx`) instead of `Packages` (~95x faster inside SQLite), with fallback to `Packages` and `rpm -qa`.
  - Counts system and user Flatpak apps directly via `opendir`/`fstatat` (no `flatpak list` subprocess).
  - Supports `PF_INFO`, `PF_COL1`, `PF_COL2`, and `NO_COLOR`.
  - Buffers the entire output and prints in one `fwrite`.
- **Improved POSIX shell fallback (`pfetch-fast.sh`):**
  - Dynamic row alignment (no blank gaps if `host` or `pkgs` is empty).
  - Cleaner DMI placeholder filtering (`None`, `Undefined`, `Not Specified`, `INVALID`, etc.).
  - Faster `Name` index query + zero-subprocess Flatpak counting.

## Build and install (C binary)

Only `gcc` (or `clang`) and `make` are needed. `sqlite-libs` (`libsqlite3.so.0`) is already present on Fedora as a DNF dependency.

```sh
make
make install            # installs to ~/.local/bin/pfetch-fast
```

Or install system-wide:

```sh
sudo make install PREFIX=/usr/local
```

## Shell fallback (no compilation)

If you prefer the zero-build shell script (requires `sqlite3` CLI for speed via `sudo dnf install sqlite`):

```sh
chmod +x pfetch-fast.sh
./pfetch-fast.sh
```

## Configuration

The C binary honors these environment variables:

- `PF_INFO` — space-separated fields to show (default: `"ascii title os host kernel uptime pkgs memory"`). Also supports `shell` and `de`/`wm`.
- `PF_COL1` — primary ANSI color index `0`–`7` (default: `4`, blue).
- `PF_COL2` — secondary ANSI color index `0`–`7` (default: `5`, magenta).
- `NO_COLOR` — set to disable ANSI colors.

Example:

```sh
PF_INFO="ascii title os host kernel uptime pkgs shell de memory" pfetch-fast
```

## License and credits

Based on [pfetch](https://github.com/dylanaraps/pfetch) by Dylan Araps, MIT License. See [LICENSE](LICENSE).
