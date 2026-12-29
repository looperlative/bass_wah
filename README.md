# Looperlative Bass Wah

![Bass Wah pedal](modgui/screenshot-bass-wah.png)

An LV2 wah for bass on the LoopPad / MOD device. A pedal sweeps it, your playing
sweeps it, or both. It keeps the bottom end.

| | |
|---|---|
| URI | `http://looperlative.com/plugins/bass_wah` |
| Bundle | `bass_wah.lv2` |
| Audio | 2 in, 2 out, both sides sweep together |
| Added latency | none |
| License | GPL-3.0 |

For a mono bass, connect both inputs.

## Controls

| Port | Range | Default | |
|---|---|---|---|
| Position | 0 - 100 % | 20 | The wah pedal. 0 is heel, 150 Hz; 100 is toe, 1.6 kHz |
| Auto | -100 - 100 % | 60 | How far each note sweeps it, from Position towards the end. Negative sweeps down |
| Sense | 0 - 100 % | 50 | How far soft notes open it. Lower follows your touch more |
| Decay | 50 - 2000 ms | 400 | How long each sweep takes to close, also while the note rings on |
| Peak | 0 - 100 % | 50 | How sharp and vocal it is |
| Lows | 0 - 100 % | 80 | How much bottom stays. 100 keeps it all, 0 is a guitar wah |
| Mix | 0 - 100 % | 100 | Clean bass to wah |
| Level | -20 - 12 dB | 0 | Output level while on |

* **Pedal wah:** Auto 0, and assign Position to an expression pedal (MIDI learn).
* **Auto-wah:** leave Position low and Auto up. Set Decay to the
  tempo: short for fast lines, long for slow ones.
* **From CV:** in mod-ui, assign Position to a CV plugin's output, for example an
  LFO with Auto at 0. This has not been tried on the device yet.

## How it works

The wah is a sum of the bandpass and lowpass outputs of one filter, so the low
end and the wah are never out of phase and there is no notch between them. Every
note starts a sweep of its own, which closes over Decay. The level of the bass
does not matter: notes are compared to the loudest recent ones. See `bass_wah.c`.

## Ports

| idx | symbol | |
|---|---|---|
| 0 | `enabled` | `lv2:enabled`, driven by the bypass switch |
| 1-8 | `position`, `auto`, `sense`, `decay`, `peak`, `lows`, `mix`, `level` | the controls above |
| 9-10 | `in_l`, `in_r` | audio in |
| 11-12 | `out_l`, `out_r` | audio out |

## Building

```sh
make                 # native bundle in bass_wah.lv2/
make test            # offline checks at 44.1, 48 and 96 kHz
make verify          # lilv check of the native bundle
make images          # regenerate the modgui screenshot and thumbnail

./build-mod.sh                      # cross-build for the device, tarball
./build-mod.sh --deploy root@HOST   # ...and install into /data/mod/lv2
```

`build-mod.sh` uses the LoopPad_Unified rootfs toolchain (`LOOPPAD_ROOT`, default
`~/Sources/LoopPad_Unified`). After deploying, restart mod-host before mod-ui:

```sh
ssh root@HOST '/etc/init.d/S65modhost restart && /etc/init.d/S66modui restart'
```

## Building without the LoopPad system tree

`build-mod.sh` makes the version that runs on the LoopPad. It needs the LoopPad
system's own build tree, which is not public. To build for an ordinary Linux
computer you only need a C/C++ compiler and the LV2 headers (`lv2-dev` on Debian
and Ubuntu):

```sh
make
```

## License

Copyright (C) 2026 Robert Amstadt

This program is free software: you can redistribute it and/or modify it under
the terms of version 3 of the GNU General Public License, as published by the
Free Software Foundation. It comes with NO WARRANTY. See [LICENSE](LICENSE).

On the device the pedal uses the footswitch picture that ships with
[MOD Audio's mod-ui](https://github.com/mod-audio/mod-ui). It is not part of
this repository.
