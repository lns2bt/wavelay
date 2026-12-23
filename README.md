# Wavelay

Live sound, drawn as light over whatever is on your screen, fullscreen video included. Made for a projector showing the Earth from the space station, or northern lights, while music plays.

![Wavelay's aurora over a photo from the ISS](docs/aurora.jpg)

Wavelay is an overlay for [Omarchy](https://omarchy.org) and other Hyprland desktops. It listens to what your computer is playing, never to the microphone, and sits on the layer above every window. Clicks and keys go straight through it to the video below. When the sound stops it fades away, and uses no CPU until there is sound again.

## Fourteen pictures, five palettes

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
| `8` | Eclipse | A total eclipse: the corona is the spectrum, and kicks run out through its streamers |
| `9` | Galaxy | A spiral of thousands of stars around a core that glows with the bass |
| `0` | Meteors | Every hit in the music sends a shooting star, and most of the video stays free |
| `Shift+1` | Black hole | A disc of glowing sound around a hole that bends its light into an arch; the bass burns at the inner edge |
| `Shift+2` | Saturn | A planet whose rings are the spectrum, and turn like a record with what they have just played |
| `Shift+3` | Nebula | Clouds of gas that breathe with the music, where every hit lights a new star |
| `Shift+4` | Warp | A flight through the stars, and the bass is the engine |

![Eclipse, galaxy, meteors, black hole, Saturn, nebula and warp](docs/space.jpg)

One picture turns into the next in a front of light: a wind from the side, a ring out of the middle, embers, or rays rising from below.

![Horizon turning into Orbit](docs/transition.jpg)

### The song and the time

What's playing stands at the foot of the screen, title and artist, with a hair of light under it for how far the song is. When the song changes, the old title scatters into grains of light and the new one gathers out of them. In a corner are the time and the moon in tonight's phase, as seen from the northern half of the Earth.

![Northern lights in an album's colors, with the song, the clock and the moon](docs/song.jpg)

In edit mode, drag the song, or the clock with the moon, to wherever you want them. They keep their place on the screen when the picture moves.

With *Pulse colors* the palette wanders through the letters and deepens on the beat. *Swell on the beat* goes further: the words grow and glow with the music. *Pulse progress* is for the line under the title alone: what has been played of the song trembles with its sound. They share an opacity, a size, and how dark it gets behind them, so they can be read over the brightest clouds.

The title comes from any music player that speaks MPRIS, such as Spotifast, Spotify, or VLC. Browsers are left out on purpose, as they'd show the name of the video instead of the song.

### Auto

Press `A`, and Wavelay changes the picture by itself every so many seconds, waiting for the next beat if you like. Pick which pictures take part, whether they come in order or at random, and whether the colors change along.

### Colors of your own

The palettes are northern lights, sunrise, your Omarchy theme (live), rainbow, and album cover, which takes the colors of each song from its cover. Press `N` to make your own from the colors that are showing: five colors from bass to treble, each picked by eye or typed in as `#RRGGBB`. Make as many as you like. It's all light, so a dark color glows rather than darkens.

![Making a palette](docs/colors.jpg)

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

Drag the picture to move it, and its edges or corners to resize it. It snaps to the edges and the middle of the screen. Scroll over it to change the opacity: at 100 % the shapes cover the video completely.

Every number can be typed in too. Click it or press `Tab`, type, and press `Enter`; the up and down keys step through it, and `Esc` leaves it as it was.

| Key in edit mode | |
| --- | --- |
| `1` to `0`, `Shift+1` to `Shift+4` | Choose the picture |
| `A` | Change the picture by itself |
| `C` | Next palette |
| `N` `E` | Make a palette, edit your own |
| `T` `L` | Show or hide the song's title, its progress |
| `K` `O` | Show or hide the clock, the moon |
| `P` `B` | Let their colors pulse, let them swell on the beat |
| `Z` | Let the progress line move with the music |
| `Tab` | Type in numbers |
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
wavelay style next        # or a name: aurora, bars, line, wave, spectrogram, horizon, orbit, eclipse, galaxy, meteors, blackhole, saturn, nebula, warp
wavelay palette sunrise   # also: cover, or the name of one of your own
wavelay title 40          # the song's title at 40 % opacity; also: on, off
wavelay title-size 150    # half as large again
wavelay title-shade 70    # darker behind title and clock
wavelay title-place 50 95 # in percent from the left and the top; also: clock-place
wavelay pulse off         # also: on; the same for: beat, progress, progress-pulse, clock, moon
wavelay auto 45           # change every 45 seconds; also: on, off
wavelay opacity -10
wavelay screen
wavelay quit
wavelay --help
```

`wavelay --demo` draws a made-up tune, to try it in silence.

## Good to know

- It follows the default output. If a program plays to another one, Wavelay doesn't hear it.
- It needs a Wayland compositor with layer-shell and a GPU with OpenGL. A 2015 Intel HD 520 draws a picture filling a 1080p screen at about 60 frames per second beside a browser; very large pictures are drawn a little smaller and scaled up.
- It only goes online for the album cover palette, and only while that is chosen or can come up in the auto mode, or edit mode is open: it then loads the cover from the address the music player gives, and keeps nothing but the colors.
- Settings are in `~/.config/wavelay/wavelay.conf`.
- The interface is in English and German, following Omarchy's language.

## Develop

C++ and Qt Quick, with one fragment shader per picture in `shaders/`. `bin/build` builds, `bin/test` runs the tests without a display. To add a picture, write its shader and start it with `place()` and `gone()` as the others do, and add its name in `src/backend.cpp`, `src/Stage.qml` and `src/ControlPanel.qml`.

## License

MIT, see [LICENSE](LICENSE). The photos behind the screenshots are by NASA (iss064e055946, iss052e004998, iss042e037793, iss040e111370).
