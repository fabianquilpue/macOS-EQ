# macOS EQ

A system-wide stereo equalizer for Intel Macs running macOS Ventura. Control eight bands with a Korg nanoKONTROL2 and monitor playback in Terminal.

## Install

Select your speakers or audio interface in System Settings → Sound. Set the nanoKONTROL2 to CC mode by holding **SET** and **CYCLE** while connecting USB.

Install [BlackHole 2ch](https://existential.audio/blackhole/) or let the installer use Homebrew. Download the [Intel installer](https://github.com/fabianquilpue/macOS-EQ/raw/refs/heads/main/dist/Install%20macOS%20EQ.command) to Downloads and run it from Terminal.

```sh
zsh ~/Downloads/"Install macOS EQ.command"
```

Alternatively, build from source with Apple's Command Line Tools.

```sh
git clone https://github.com/fabianquilpue/macOS-EQ.git
cd macOS-EQ
./install
```

Keep the source folder in place if you built from source.

## Use

Run `eq` or `~/.local/bin/eq`.

- Faders adjust gain. Knobs adjust Q. S solos a band, M toggles it and R resets its gain.
- REW / FF cycle presets, including **Cinema** for clearer dialogue and fuller bass. REC overwrites Custom.
- TRACK changes views. STOP bypasses the EQ. PLAY restores it.
- MARKER < / > adjusts stereo balance by 10% per press. SET centers it. Balance is independent of presets.
- Use `+` / `-` for preamp and `H` for help.

Press `Q` to leave audio running. Run `eq` to reconnect. Press Ctrl+C or run `eq --stop` to restore the output.

To uninstall, run `~/Applications/macOS\ EQ/uninstall` or `./uninstall` from the source folder.

[MIT License](LICENSE)
