# Wavelay

Live sound, drawn as light over whatever is on your screen, fullscreen video included. Made for a projector showing the Earth from the space station, or northern lights, while music plays.

![Wavelay's aurora over a photo from the ISS](docs/aurora.jpg)

Wavelay is an overlay for [Omarchy](https://omarchy.org) and other Hyprland desktops. It listens to what your computer is playing, never to the microphone, and sits on the layer above every window. Clicks and keys go straight through it to the video below. When the sound stops it fades away, and uses no CPU until there is sound again.

## Seven pictures, five palettes

![Horizon, line, bars, wave, spectrogram and orbit](docs/styles.jpg)

| Key | Picture | |
| --- | --- | --- |
| `1` | Aurora | Curtains of northern lights, bass in the middle, left and right channel to the sides |
| `2` | Bars | The spectrum as glass bars on still water, with falling peaks |
| `3` | Line | One glowing line from bass to treble, trailed by its own past |
| `4` | Wave | The sound wave itself, as a ribbon of silk between both channels |
| `5` | Spectrogram | The last ten seconds flowing by, lit like a relief |
| `6` | Horizon | The past few seconds as mountain ranges |
| `7` | Orbit | A sunrise over the curve of the Earth in a wide picture, a whole planet in a square one |

The palettes are northern lights, sunrise, your Omarchy theme (live), white, and rainbow.

## Install

On Arch or Omarchy:

```sh
sudo pacman -S --needed base-devel cmake git qt6-base qt6-declarative qt6-shadertools qt6-svg qt6-wayland layer-shell-qt libpipewire
git clone https://github.com/lns2bt/wavelay
cd wavelay
bin/build
cmake --install build --prefix ~/.local
```

Wavelay is then in the app launcher. For a key that starts it and opens its settings, add this to `~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + ALT + V", "Wavelay", "wavelay")
```

To uninstall, run `xargs rm < build/install_manifest.txt`.

## Use

The first start opens in edit mode. Starting Wavelay again, or pressing the key above, switches edit mode on and off.

![Edit mode, with the frame and the settings](docs/edit.jpg)

Drag the picture to move it, and its edges or corners to resize it. It snaps to the edges and the middle of the screen. Scroll over it to change the opacity.

| Key in edit mode | |
| --- | --- |
| `1` to `7` | Choose the picture |
| `C` | Next palette |
| `+` `-` | Opacity |
| `D` | Darken the video behind the picture |
| Arrows | Move |
| `Shift` + arrows | Resize |
| `F` | Fill the screen, and back |
| `M` | Next screen |
| `R` | Reset |
| `?` | Show the shortcuts |
| `Esc` or `Return` | Done |
| `Q` | Quit |

If the picture runs ahead of the music, as it can with Bluetooth or AirPlay speakers, raise **Sound delay** until it's on the beat.

A running overlay also takes commands, for scripts and key bindings:

```sh
wavelay style next        # or a name: aurora, bars, line, wave, spectrogram, horizon, orbit
wavelay palette sunrise
wavelay opacity -10
wavelay screen
wavelay quit
wavelay --help
```

`wavelay --demo` draws a made-up tune, to try it in silence.

## Good to know

- It follows the default output. If a program plays to another one, Wavelay doesn't hear it.
- It needs a Wayland compositor with layer-shell and a GPU with OpenGL. On a 2015 Intel HD 520 at 1080p, a picture filling the screen takes 2 to 8 ms per frame.
- Settings are in `~/.config/wavelay/wavelay.conf`.
- The interface is in English and German, following Omarchy's language.

## Develop

C++ and Qt Quick, with one fragment shader per picture in `shaders/`. `bin/build` builds, `bin/test` runs the tests without a display. To add a picture, write its shader and add its name in `src/backend.cpp`, `src/Stage.qml` and `src/ControlPanel.qml`.

## License

MIT, see [LICENSE](LICENSE). The photos behind the screenshots are by NASA (iss064e055946, iss052e004998, iss042e037793, iss040e111370).
