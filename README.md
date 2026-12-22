# NEON ALLEY RUMBLE

A small original 2D side-scrolling beat-'em-up for the Nintendo DS, written in C with
[libnds](https://github.com/devkitPro/libnds) / devkitARM. One stage, five enemy waves, a boss,
a title screen, a win screen and a lose screen. Built to run on real hardware (DS / DS Lite with
an R4 flash card) and in melonDS or DeSmuME.

No Marvel characters, names or assets are used. All characters, sprites, fonts, sound effects
and music are original and made in code.

## Download the ROM

**Direct download:** [beatemup.nds](https://github.com/Harrystud11/ds-beatemup/releases/latest/download/beatemup.nds)

Or open the [Releases page](https://github.com/Harrystud11/ds-beatemup/releases) and download
`beatemup.nds` from the latest release. (The Actions tab also has the file as a build artifact.)

## Put it on an R4 card (DS Lite)

1. Take the microSD card out of the R4 card and put it in a card reader (or connect the R4 by USB).
2. Copy `beatemup.nds` onto the card. The root folder or any games folder works, for example
   `/_rpg/` (Wood R4) or `/games/`.
3. Put the microSD card back into the R4 card, then the R4 card into the DS Lite.
4. Turn on the DS Lite. The R4 menu opens. Find `beatemup.nds` in the file list and press **A**
   to run it.

The ROM is tested in melonDS; if the R4 kernel is very old and refuses the file, try a newer
Wood R4 kernel or the R4i firmware for your card.

## Controls

| Input | Action |
| --- | --- |
| D-pad | Move (left/right and up/down on the street) |
| A | Attack. Tap three times: jab, cross, roundhouse kick. Jax turns to the nearest enemy. |
| B | Jump. Press A in the air for a jump kick. |
| R | Special (spinning shockwave) when the cyan SPECIAL meter is full |
| START | Pause / resume (START on the title or result screen) |

The touch screen shows your status (health, SPECIAL meter, score, wave, enemies left, time) and
a full set of touch buttons: a D-pad, A, B, R and START. Tap anywhere to start from the title
screen.

## The game

You play **Jax Mercer**, a street fighter in a red jacket and gold gloves. The Chrome Syndicate
has taken over Neon Alley. Fight through five waves of **Rust Rats** and **Sluggers**, then beat
**Baron Vex**, the boss of the Syndicate, to save the alley.

- Each wave fills the screen with enemies. Beat them all and the "GO" arrow tells you to walk on.
- Every cleared wave gives +20 health.
- Landing hits charges the SPECIAL meter. When it is full, press R for a spinning shockwave that
  hits every enemy around you.
- Score comes from knockouts, wave clears and a speed bonus for beating the stage fast.
- Run out of health and you get the KNOCKED OUT screen: press A to try again or START for the
  title screen.

## Music and sound

The game has an original 80s arcade soundtrack: chiptune square, triangle and noise channels
with echo, a gated snare and a driving bass line. It was written from scratch for this game.

- **Title theme** (100 BPM): slow synth theme on the title screen.
- **Stage theme** (150 BPM): driving fight music during the waves. It starts again when you
  press A to retry or start a new game.
- **Boss theme** (168 BPM): faster, heavier music when Baron Vex walks in.
- Short jingles for wave clear, boss entrance, win and lose.

The music plays on its own sound channel, so the sound effects never stop it. On the pause
screen (START) the music goes quiet and picks up where it left off when you resume. The win
and lose screens play their jingle, then stay silent until the next game.

## Build from source

You need devkitARM with devkitPro (libnds). With devkitPro installed:

```sh
make
```

This produces `beatemup.nds`. The build regenerates `source/sfx_data.c` and
`source/music_data.c` (with their headers) from `tools/gen_sfx.py` and `tools/gen_music.py`
with `python3` if those files are missing. They are not stored in the repository because they
are large (the music alone is about 620 KB of PCM data).
The GitHub Actions workflow in `.github/workflows/build.yml` does the same build in the
`devkitpro/devkitarm` container, uploads `beatemup.nds` as an artifact and attaches it to the
latest release on every push to `main`.

Source layout:

- `source/main.c` - game logic, waves, combat, HUD and all screens
- `source/gfx.c`, `source/font.c` - software drawing primitives and the 5x7 pixel font
- `source/sprites.c`, `source/sprites_enemies.c` - pixel-art sprites (32x32 ASCII art + palettes)
- `source/sfx_data.c` - 8-bit PCM sound effects (generated at build time)
- `source/music_data.c` - 80s arcade music loops: title, stage and boss (generated at build time)
- `tools/gen_sfx.py` - generates the sound effect data (`source/sfx_data.c` and `source/sfx.h`)
- `tools/gen_music.py` - composes and generates the music loops (`source/music_data.c` and
  `source/music.h`) from oscillators and note lists

## Credits

Original homebrew, made with libnds and devkitARM. Characters, art, text, sound effects and
music: original work for this project.
