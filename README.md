# Bella

![A bottlenose dolphin glides over a sunlit sandy reef, its pale flank catching the light, with the pod list Pip, Finn, Wren and Mara along the top](screenshots/final_s1.png)

| Looking up at the surface | A mackerel school |
|:---:|:---:|
| ![The dolphin seen from below, swimming up toward the rippling, sunlit underside of the surface](screenshots/final_s3.png) | ![A school of mackerel streams past the dolphin over rippled sand, with small fish around them](screenshots/final_s5.png) |

| The pod together | The wreck |
|:---:|:---:|
| ![The reunited pod swims together through a kelp forest, the family names ticked off along the top](screenshots/final_s6.png) | ![The dolphin and another dolphin swim past a sunken wreck, with a shoal of pollack drifting above the hull](screenshots/final_s9.png) |

A bottlenose dolphin searching a Cornish-style cove for its scattered pod. Part of **Modern Game Studio**: small,
bare-metal-style 3D games for the Raspberry Pi 5. Written in C with no SDL and no engine: EGL +
OpenGL ES 3.1 on the Pi's V3D, through GBM onto DRM/KMS, rendered at 960x540 and upscaled to the display by the
hardware, with input read raw from evdev and all sound synthesised at run time.

Like Hedgerow, Bella ships baked texture and font assets (about 14 MB) and uses the richer GPU renderer
(painted texture layers with normal and detail maps, god rays, caustics, a reflective sea surface and bloom).
Every mesh, including the articulated dolphins and the fish, and the whole cove are built in code at start-up or each frame.

## About
Your pod is scattered across the cove: listen for their whistles and find Pip, Finn, Wren and Mara. Whistle (X or Y)
and the nearest missing family member answers with its own call; click with sonar (A) to light up what is around you.
Dolphins breathe air, so watch the air meter and swim up to the surface to breathe; a full breath lasts a little over
a minute underwater, and dashing uses air faster. Run out and the dolphin rises to the surface by itself. Along the way
you swim with the fish of the British coast (mackerel, herring, pollack), through kelp forest and past a wreck, a sea
stack and the cliffs. Swim fast up through the surface to breach and leap. When all four are found, the pod is
together again. With no controller connected it plays itself (demo autopilot).

## Controls
| | |
|---|---|
| Left stick | swim: left/right turns, up/down pitches (`SW_INVERT=1` to invert pitch) |
| Right stick | look around the camera |
| RT or LB | swim faster |
| B | dash (uses air faster) |
| A | sonar click |
| X / Y | whistle; a missing family member answers |
| RB | switch between near and far camera |
| Start | mute / unmute (`MGS_VOLUME=0..4`, `MGS_MUTE=1`) |
| Back / Guide | quit |

## Build (on the Pi 5, Raspberry Pi OS Lite)
    sudo apt install build-essential python3 libgbm-dev libegl-dev libgles-dev libdrm-dev zlib1g-dev
    make            # -> bin/bella (finds ../assets/ next to the binary, whatever the working directory)
    make size       # binary, asset and source footprint

The baked `assets/swell.pak` (painted texture layers, zlib) and `assets/font.bin`
(a 1024x1024 glyph atlas) are committed. `make assets` regenerates them with `tools/genassets.py` (numpy + Pillow) and
`tools/genfont.py` (needs the Crimson Text TTFs, SIL Open Font License; expected in `/usr/share/fonts/truetype/sand-box/google/Crimson Text/`).

## Run
    tools/play.sh bella     # takes the screen on tty7, returns to tty1 on quit
    bin/bella --headless --seconds 3 --shot shots/bella.ppm --shot-frame 120   # off-screen test, needs no display

A game must own the screen (be DRM master), so it can't draw from an SSH pty while another program holds the display.
`play.sh` switches to tty7 for it; Zen Station on tty1 keeps running and comes back when the game quits.
Frame pacing is capped at 30 fps (`SW_FPS=0` to run uncapped, `SW_FPS=60` for 60). Other knobs: `MGS_RES=WxH`
(default 960x540), `SW_NOHUD=1`, `SW_SCENE=1..9` (fixed screenshot scenes).

## Layout
    engine/    gl.[ch] EGL/GLES/GBM/DRM + atomic page flips + plane-scaler upscale; input.[ch] evdev; audio.[ch] synth voices
               over PipeWire (libpulse-simple, dlopen) or ALSA; the rest is shared Modern Game Studio engine code
    src/       swell.c main loop and screenshot scenes; sw_world.c cove, seabed, kelp, wreck, cliffs; sw_creatures.c dolphins, fish;
               sw_game.c swimming, breathing, the lost pod, fish schools, camera; sw_render.c / sw_frame.c GPU passes; sw_sound.c soundscape
    shaders/   GLSL ES 3.10, embedded into src/sw_shaders.h by tools/embed.py
    tools/     genassets.py, genfont.py, embed.py, play.sh, run-on-vt.sh
    assets/    swell.pak, font.bin (prebaked)

On the Pi 5 it holds about 30 fps. The stripped binary is about 220 KB.
