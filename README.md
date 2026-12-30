# macOS EQ · Intel / Ventura

A system-wide stereo equalizer for music playback on Intel Macs. Control eight peaking filters from a Korg nanoKONTROL2 and monitor playback in eight Terminal views. The audio engine runs independently of the display.

## Requirements

- macOS Ventura on Intel, Apple Command Line Tools and Terminal.
- BlackHole 2ch or Intel Homebrew for automatic driver installation.
- Focusrite Scarlett 2i2, stereo output and Korg nanoKONTROL2 in CC mode.

## Installation

Clone or extract this project as `~/macOS-EQ`. Keep this directory in place. From Terminal run `cd ~/macOS-EQ && ./install`. Homebrew installs BlackHole 2ch if absent. Approve its installer, then log out or reboot if requested. Run `eq --probe` to check Core Audio and MIDI. Use `~/.local/bin/eq` if your shell lacks that directory in PATH.

## Playback

Select the Scarlett as normal output before first use. Set the nanoKONTROL2 to factory CC mode with momentary buttons. External LED mode allows feedback (M lit means muted). Start with low monitor volume. Run `eq` and allow input access for BlackHole if macOS asks. Use system default playback in music apps. The private aggregate uses the Scarlett clock, BlackHole drift correction and 48 kHz initially. Device rate and buffer changes can persist. Hardware direct monitoring is independent.

TRACK < and > cycle through Classic, Vintage Hi-Fi, Spectrum, Studio, Minimal, Analog, Compact and Master. The view is saved independently of presets. At startup eq requests 80 × 24 once. If Terminal ignores the resize request, set 80 × 24 manually. Compact fits in 57 × 6. Analog and Master use damped RMS meters referenced to −18 dBFS, not calibrated hardware VU meters. Classic, Vintage Hi-Fi, Spectrum and Master use FFT.

Master shows RMS and sample peaks in dBFS and crest factor (peak minus RMS) in dB over six frames (~300 ms). Headroom measures the distance from the higher peak to 0 dBFS. Negative values indicate overages. CORR measures stereo correlation (−1 opposite, +1 identical polarity) and BAL shows relative channel energy. Silence has no correlation reading.

Use H for help, Q to detach, `eq` to reconnect, Ctrl+C or `eq --stop` to restore output and suspend automatic startup until the next login. Manual startup overrides suspension. To change buffers, stop and run `eq --buffer 256` (64, 128, 256, 512 or 1024), then `eq`. Changing the system output pauses routing. Stop and reopen to resume. If recovery fails, select Scarlett manually in Sound.

The plot shows filter response before preamp. CLIP holds for two seconds after a sample reaches full scale. No limiter or intersample peak detection. Factory presets start at a fixed −6 dB. Use + and - to adjust it. The maximum combined gain is a display estimate only. Yellow warns of possible overload. CLIP reports actual sample peaks. At 0 dB preamp, Flat is unity. Bypass always uses unity. Presets store the eight bands and manual preamp. REC replaces Custom.

## Development

Build with `make` using Apple Command Line Tools. Run `make check` for offline tests. Use `./tests 1` through `./tests 4` for synthetic bypass, EQ, FFT with screen layout, and intensive CC changes. The process smoke test requires an unused profile with no visible devices.

## Removal

Uninstall with `~/macOS-EQ/uninstall`. This keeps BlackHole and settings in `~/Library/Application Support/macOS EQ`. Remove the project and settings directories separately if no longer needed.

## License

[MIT](LICENSE) applies to the macOS EQ source code and documentation. BlackHole is installed separately and retains its own license.
