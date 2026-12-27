<p align=center><img src="docs/images/banner.png" alt="The Amazing Spider-Man 2 Quest VR" width="100%"></p>

<p align=center>
  <img alt="Experimental: 1.0.4" src="https://img.shields.io/badge/experimental-1.0.4-c8102e?style=for-the-badge">
  <img alt="Meta Quest 3, 3S, 2, Pro" src="https://img.shields.io/badge/Meta%20Quest-3%20%C2%B7%203S%20%C2%B7%202%20%C2%B7%20Pro-1c3faa?style=for-the-badge">
  <img alt="Standalone" src="https://img.shields.io/badge/standalone-no%20PC%20needed-0a1340?style=for-the-badge">
  <br>
  <img alt="Version" src="https://img.shields.io/badge/version-1.0.4-c8102e?style=flat-square">
  <img alt="Built on TASM2 Revived" src="https://img.shields.io/badge/built%20on-TASM2%20Revived-1c3faa?style=flat-square">
  <img alt="OpenXR" src="https://img.shields.io/badge/OpenXR-1.0-0a1340?style=flat-square">
  <img alt="License: GPL-3.0-or-later" src="https://img.shields.io/badge/license-GPL--3.0--or--later-555?style=flat-square">
</p>

<p align=center><b>1.0.4 is the newest version, and an experimental one: 1.0.1's many new things, with a few quick fixes.<br>Coming from 1.0.0 or 1.0.1, install the small update APK by hand once; from 1.0.3 on the launcher does it. If you want the calmer version, <a href="../../releases/tag/v1.0.0">1.0.0</a> stays up. Feedback, logs and videos are welcome.</b></p>

<p align=center><b>Swing through Manhattan with your own hands. Look down and see his body. Fight with your own fists.</b><br>
<sub>Unofficial fan port · standalone on Meta Quest · free, open source, logs welcome</sub></p>

<table align=center>
<tr>
<td align=center width="25%"><h3>🕸️</h3><b>Swing with your hands</b><br><sub>Shoot a web from your wrist, feel it catch, and let your momentum carry you. Yank it to zip, climb it hand over hand, let go to fly.</sub></td>
<td align=center width="25%"><h3>👊</h3><b>Fight with your fists</b><br><sub>The grip is always a fist. Jabs, hooks and uppercuts land on whoever you throw them at. Web them with an open hand.</sub></td>
<td align=center width="25%"><h3>🥽</h3><b>Be Spider-Man</b><br><sub>First person from his eyes, his whole body yours by IK, in any suit. Or third person around you. Switch live.</sub></td>
<td align=center width="25%"><h3>✋</h3><b>Hands that touch</b><br><sub>Palms rest on walls and ledges, fingers curl over edges, his shadow is yours, head included.</sub></td>
</tr>
<tr>
<td align=center><h3>🎬</h3><b>Cutscenes around you</b><br><sub>The story's own cameras in stereo 3D all round you. Look anywhere, lean in. Or a big screen.</sub></td>
<td align=center><h3>📳</h3><b>Feel everything</b><br><sub>The web's snap, catch and tug, landings, blows, walls, and the game's explosions shaking your hands.</sub></td>
<td align=center><h3>📱</h3><b>Your phone</b><br><sub>A real 3D phone behind your hip: the game's menu on its glass, your own music with shuffle, a camera, and more.</sub></td>
<td align=center><h3>⚙️</h3><b>A launcher and a VR menu</b><br><sub><!--n-->251<!--/n--> options, the same in both, most live. What's new, logs, hints and an updater built in.</sub></td>
</tr>
</table>

**The Amazing Spider-Man 2** (Gameloft, 2014, Android) as a native VR game for Meta Quest. It is built on
**[RedMemories' TASM2 Revived](https://github.com/RedMemories/TheAmazingSpiderman2Revived)**, which brings the game back
on modern Android: its runtime runs the game's original code (recompiled ahead of time, with a JIT behind it), with
RedMemories' fixes and HD textures. This port wraps that runtime: every frame of the game runs inside an OpenXR frame,
is drawn for both eyes, and is seen from Spider-Man's own head, with his body following yours. The VR layer carries over
the work of the same author's other Quest ports (Spider-Man 2 GameCube, Silent Hill 3, Ratchet & Clank, Jak and
Daxter). Everyone is credited in [Credits](#credits).

> [!NOTE]
> **One APK, nothing else to download.** The release APK is made from RedMemories' TASM2 Revived release (v1.12) and
> carries it whole, the game's data included (about 1.5 GB), with the VR port added. This repository holds only the
> port's own code: building it needs your own copy of that TASM2 Revived APK, see [docs/BUILDING.md](docs/BUILDING.md).

> [!IMPORTANT]
> **Status: <!--v-->1.0.4<!--/v-->.** It is made on a **Quest 3** (up to 1.0.3 it was played there; the one fix of
> 1.0.4 has been checked on a PC only). On the 3S, 2 and Pro it should run, but nothing has been tested there. If something looks or feels off, a log helps most
> ([Reporting a problem](#reporting-a-problem)).

<table>
<tr>
<td width="50%"><img src="docs/images/swing-hands.jpg" alt="First person: his gloves, the web line and a hint"></td>
<td width="50%"><img src="docs/images/web-swing.jpg" alt="Swinging between towers"></td>
</tr>
<tr>
<td><img src="docs/images/fight.jpg" alt="A fist landing in a rooftop fight"></td>
<td><img src="docs/images/cutscene-3d.jpg" alt="A cutscene around you in 3D"></td>
</tr>
<tr>
<td><img src="docs/images/hand-shadow.jpg" alt="His hand on a wall, with its shadow"></td>
<td><img src="docs/images/rooftop.jpg" alt="Both hands over the city on a rooftop"></td>
</tr>
<tr>
<td><img src="docs/images/vr-menu.jpg" alt="The VR menu in the headset"></td>
<td><img src="docs/images/launcher.jpg" alt="The launcher"></td>
</tr>
</table>
<p align=center><sub>Captured on a Quest 3 with Meta's own recorder (0.6.3; one eye's view, so it looks flat here).</sub></p>

## Contents

[Install and play](#install-and-play) · [Features](#features) · [What's new](#whats-new-in-104) ·
[Planned](#planned) · [Known issues](#known-issues-and-planned-fixes) · [Controls](#controls) · [Options](#options) · [Reporting a problem](#reporting-a-problem) ·
[Troubleshooting](#troubleshooting) · [Building](#building) · [Credits](#credits) · [License](#license)

Guides: [docs/PLAYERS.md](docs/PLAYERS.md) (the player's guide) · [docs/CONTROLS.md](docs/CONTROLS.md) ·
[docs/OPTIONS.md](docs/OPTIONS.md) · [docs/HINTS.md](docs/HINTS.md) · [docs/CHANGELOG.md](docs/CHANGELOG.md) ·
[docs/BUILDING.md](docs/BUILDING.md) · [docs/RELEASE.md](docs/RELEASE.md)

## Install and play

You need a **Meta Quest 3, 3S, 2 or Pro** in developer mode, and a way to sideload: [SideQuest](https://sidequestvr.com)
or `adb` from a PC. About 3.5 GB free on the headset (the APK, and the game's data unpacked once on the first start).

1. Download `TASM2QuestVR-X.Y.Z.apk` from the [Releases](../../releases) page (about 1.5 GB). The small
   `TASM2QuestVR-X.Y.Z-update.apk` beside it is only for a headset that already has this port installed.
2. Install it: drag it onto SideQuest, or `adb install -r TASM2QuestVR-X.Y.Z.apk`. It installs beside RedMemories'
   TASM2 Revived (another package name), never over it.
3. On the headset, open **TASM2 Quest VR** from the library (Unknown sources). The launcher opens as a panel.
4. Press **Play in VR** and put the headset on. The first start unpacks the game's data (a minute or two); after
   that a short setup asks how you play (standing or seated, your reach, your main hand) and shows the controls. The
   menus are on a big curved screen: point with either controller and pull the trigger.

**Updating from 1.0.0 or 1.0.1**: install the small `-update.apk` from the [Releases](../../releases) page by hand this once: the launcher of
those versions finds the update but cannot download it.

**Updating** (from 1.0.3 on): the launcher looks for a newer release itself (Play page, Updates), takes the small update APK and installs
it over this one; your saves and options stay. No need to uninstall first. If you ever do: every save slot is
copied to **Download/TASM2 Quest VR** by itself, and after a fresh install **Find my saves** (Play page, Game saves)
puts your slots back.

## Features

Each VR feature has an off switch or a choice in the options; the defaults are the best for a Quest 3.

### Seeing the game in VR
- **Stereo 3D from the game's own renderer**: each eye gets its own true view of the city, depth, far plane and sky
  exactly the game's. The game's drawing is recorded once and sent to the graphics chip **for both eyes at once**
  (multiview); whatever cannot be drawn so is replayed for the right eye (checked pixel by pixel against a real GLES
  driver on a PC).
- **First person from his own eyes**: the game itself draws the city from Spider-Man's head, looking where you look;
  culling is done from your eyes with a view fitted to the headset, and the game's dynamic occlusion is off in VR, so
  nothing de-renders where you look. **Third person** keeps the game's camera behind him, around your head. Switch
  live in the VR menu; a **big screen** mode shows the game flat in front of you.
- **The world's detail** kept whole for a headset's view: bigger streaming pools (no holes in the city), detail and
  view distance far, no motion or radial blur in 3D (it smeared differently in each eye), no FOV reduction.
- **The HUD** on a pane that follows your gaze lazily; the **minimap** near objectives (default), on your wrist, or
  always; the game's markers sitting on what they mark; the game's button prompts show Quest Touch controls.
- **Never black**: the menus, loading and waits are on a big curved screen in a calm place all round you.

### His body is yours
- **Full-body IK on his own skeleton** (read from the game's table of his 84 joints) in any suit: his arms reach your
  controllers, forearms twist with your wrists, fingers curl as yours; standing he turns with you and his feet stay
  planted; crouch or lean and his hips, back and knees follow. Running, swinging, crawling and kicking keep the game's
  own animation, blended in and out. In the air his trunk stays upright under your view.
- **Looking down works**: his head, mask and lens are out of your eyes, the suit is closed at the neck, and what comes
  close to your eyes fades out softly. **His whole shadow, head included**, falls on the city.
- **Body shown**: the whole body (default), or only the arms, the hands, the torso, the legs, or pairs of them.
- **Hands that touch the world**, Half-Life: Alyx style: his palms stop at walls, floors and ledges, fingers bend
  against what they press and curl over edges.
- A **Neck camera** option for a calmer, seated-style first person.

### Swinging and moving
- **Physics swinging**, the default: pull a trigger with that hand open and a web **flies from your wrist** to
  where you point. It sticks to the building it hits, and your hand closes around it. Shooting never makes you jump.
  In the air the web carries you at once; on your feet, **pull that hand toward you** to take off.
- **Momentum does the swinging**: your weight on a rope that only pulls. Hold on and you fall into the arc, through
  the bottom and up the other side; let go and you keep your speed. Near the street you skim over it.
- **Web zip**: yank a web hard and it throws you to where it sticks. **Zip where you look**: hold the trigger, squeeze
  that hand's grip too, look where you want to go, and yank.
- **Climb walls with your hands**: put a palm on a wall, grip, and pull yourself up, hand over hand; fling yourself off,
  run along walls, clamber over the ledge at the top.
- **Grab the web with either hand**: close your other hand round it and climb hand over hand, or hold a web in each.
- **A Swinging page of options**: swing style (Physics, or **The game's own**, where a trigger jumps and swings
  at once), webs that attach to **Buildings only** (default) or **Anywhere**, web zips, weight, speed, steering, flips.
- **Webs in both eyes**: a three-thread strand from the shooter under each wrist, hidden behind what is in front of it.
  Your hand makes the web-shooting pose, then closes around the web once it catches.
- **Steer** by pointing the web hand the way to go (or the left stick). **Web lift**: yank hard straight down on a web
  that holds nearly overhead and the game's own web pull shoots you up.
- **A jumps**; the game's own A prompts still get A.
- **Flips in the air**: hold A and flick the stick: front, back, **side flips** and a **twirl** on the
  diagonals; keep A held and flick again to chain them. The whole view follows the flip, so it stays one picture.
- **Move where you look** (first person), smooth or snap turning.

### Fighting
- **The grip alone is always a fist.** Throw it: jabs, hooks and uppercuts all count, each landing as your fist stops,
  on the enemy you throw it at; a hard one hits harder in your hand. Quick one-twos count.
- **Web shots**: in a fight, tap a trigger with that hand open: each tap webs whoever you point at, as fast as you tap.
- **Dodge** with a quick lean or duck, **counter** with an open palm pushed out when Spidey-sense flashes, or Y.
- **Finishers** with a punch while the game's finisher prompt shows; mash prompts by punching fast.
- **Spider-Sense**: click the left stick and the game slows down for five seconds, with its own Spider-Sense sound and a
  tingle in both hands. Click again to end it early and keep what is left. Or use it with a hand held at your temple.
- **Nothing by accident**: no gesture fires while you swing, fall or climb; no hints and no phone in a fight; in the
  game's combat states a trigger never jumps or swings. Every pad button still works.

### Cutscenes
- **Around you in 3D** (default): the story's own cameras rendered in stereo all round you, your head free to look and
  lean, each camera cut taking you with it; or **on a screen** fixed in the room. Point at Skip and pull the trigger.

### Menus, the phone and the VR menu
- **Every menu comes up in front of you**, level, where you look, with the world dimmed behind it; point and pull, or
  poke it with a finger.
- **A real phone behind your hip**: reach back and hold the grip and a 3D phone comes out in that hand. Its apps:
  **Game** (the game's own menu, on its glass: map, skills, suits), **Music** (your own songs, shuffle that plays each
  once before any repeats, repeat, volume; it plays on with the phone away), **Status**, **Camera**, **Controls**,
  **Hints**, **Settings**, the **VR menu** and the **Map** (the city, crimes and your place, dragged with a finger). Tap it with the other hand's finger; let go to put it away.
- **The VR menu** (hold the Menu button for a second): every launcher option, live where it can be, with an
  "All controls" and a "Hints" page. **Both sticks clicked** recentre the view, and nothing else.

### Haptics
- The web: its snap as it leaves, the thump as it catches, the tug as it goes taut, its pull (strongest at the bottom of
  the arc), a jerk when you zip, a tick when a web is in reach of your free hand, the snap of letting go.
- Jumps, landings (a tap for a hop, a hard shake for a long fall), walls, flips, the wind of a dive, dodges, punches
  and the moment they land, the blows you take, Spidey-sense, footsteps, menus.
- **Sound-driven**: the game's explosions and crashes, heard through its own audio, shake your hands in play and in
  cutscenes. Each group has its own switch and a strength slider.

### The city
- Raise an open hand to people in front of you and they greet you; when one waves, touch their raised hand for a high
  five.

### Comfort
- Snap turns with a blink, a comfort vignette (off by default), the horizon kept level in third person and cutscenes,
  world scale, recentre on both sticks, left-handed mode. the Quest menu pauses the game where it is, and
  Meta's screen recording no longer freezes it.

### Performance
- 72 Hz by default (80, 90, 120 Hz in options), **Application SpaceWarp** on Auto (the headset makes every other
  frame only while the game's are late, with the head's own motion in the vectors), fixed foveated rendering High and
  dynamic, CPU and GPU at Boost, the sun's shadow map drawn once for both eyes, sharpening.
- **Resolution** 120% of what the headset asks for by default (60% to 200%), changed live in the VR menu.
- **Anti-aliasing finished on the chip**, foveation that reaches the 3D city, each eye drawn only as wide as it sees, and
  **Faster game code**: the game's slowest menu searches answered by the port. Each is checked as it runs, steps back to
  the safe way by itself if a headset will not take it, and says so in the log.
- The game's own graphics profile from the options: shadows, people's shadows, detail and view distance, crowds and
  traffic (Light by default: the processor is the limit in VR), particles.

### Logs, crashes and updates
- A VR log every run (the last run and the three before), a crash catcher for native and Java crashes, and the headset's
  own GPU/CPU counters every 10 seconds. The launcher copies everything to
  **Download/TASM2 Quest VR/TASM2 Quest VR - logs.txt**.
- A stall watchdog writes the game thread's stack to the log if it ever hangs.
- **Save slots and backups**: each slot has its own story and suits; the launcher backs them up, restores them, undoes a
  restore, and keeps copies in Downloads that survive an uninstall.
- **An updater**: the launcher asks this repository's latest release for its APK (the small update one when the game's
  data is already there), checks its size, GitHub's SHA-256 digest, the package and the signer, and installs it.
- **Eye test** (Support): one eye's picture in both, or the game's own picture, to pin down any 3D fault.

## What's new in 1.0.4

- **Your web sounds when you shoot it, and only then.** A pull on it, for a zip or on somebody, is felt but silent.

## What's new in 1.0.3

- **The menu screens stand still.** The loading, title, menu and pause screens and the VR menu keep their one place; both sticks clicked together
  bring them to where you look.
- **You hear your web as you pull the trigger, and once.**
- **Your body and hands stay with you in fast swings**, and your hands no longer stop short of your controllers in a run or a hard punch.
- **No stray web from your other hand**, and **the launcher downloads updates itself** from this version on.

## What's new in 1.0.1

- **Play as 45 characters**, each with their own hands, body and moves: Batman with a grapple gun and his cape held in both hands to glide,
  the Flash with super speed and a slowed world, the Green Goblin on his glider, Venom, Miles, Captain America, Doctor Strange and many
  more. Or mix your own powers for anybody.
- **Real VR combat**: your fist lands where it touches the enemy. Signs show what to block, dodge, wrap or finish, with the button beside
  them until you know the move. Bosses answer your hands too.
- **Web anybody**: pull them in, swing them round, throw them, tie them up.
- **A mask you wear** (off until you choose it): look out through your suit's own mask, pull it off at the chin, put it back on.
- **A clearer picture** on every Quest, cleaner edges in motion, lit windows at night, and any time of day.
- **Your momentum is yours**: zips and drops carry into your next web. Glide with your arms, climb the web you hang from.
- **On your phone**: the city map, crime alerts, achievements, characters. The map is on your wrist too: turn your palm up.
- **Save slots**, saves that survive an uninstall, and your progress brought in from TASM2 Revived 1.12.
- **Steadier**: no black picture for good, no feature switched off for good after a crash, safer saves and options.

All 105 new things: [docs/release-notes/1.0.1.md](docs/release-notes/1.0.1.md) · every version: [docs/CHANGELOG.md](docs/CHANGELOG.md).

## Planned

All of this is planned, and some of it is already partly built. It will come in later releases.

| Planned | What it will be |
| --- | --- |
| **Living streets** | People crossing at the crosswalks with the game's traffic lights, cars braking for them, walk signs, and street lamps that glow at night |
| **More characters** | Goku and Iron Man are nearly there; more costumes after them, with traits of their own such as wall running and parkour |
| **Crew** | Any character at your side or against you, with orders to follow, guard or hold |
| **A home** | A loft to rest, eat and patch yourself up in, with a workbench and your trophies |
| **City work** | Emergency calls, a patrol in chapters, and a trial over the skyline |
| **Call for backup** | Playing together: a call from your phone that others can see and join |
| **First-person cutscenes** | The live 3D scenes from his own eyes, and marks that show where your hands aim |
| **Smaller things** | Doctor Strange's cape as real cloth, people who cheer a hero and scream at a monster, experience points for enemies beaten with the new moves, more speed in busy streets |

## Known issues and planned fixes

| What you may notice | Planned |
| --- | --- |
| The game runs on one processor core, as it did on phones, so very busy streets can still drop frames. | More performance work; meanwhile see [Troubleshooting](#troubleshooting). |
| In fights a thin white strand was seen to flash for a moment. One cause is closed; the log now names it if it comes back. | Please send the log if you see it. |
| Doctor Strange's cape is still stiff: a lifted leg can go through it. | It becomes real cloth, as Batman's is. |
| Enemies beaten with the new moves count for the fight and the combo, but may give no experience points. | Being looked at. |
| Tested only on the Quest 3 so far. | Reports from the 3S, 2 and Pro are welcome. |

Found something else? See [Reporting a problem](#reporting-a-problem).

## Controls

| | |
| --- | --- |
| **Move / turn** | Left stick / right stick (smooth, or snap in the options) |
| **Jump** | A |
| **Shoot a web** | Pull a trigger with that hand open, where you point |
| **Swing** | Keep the trigger held: in the air the web carries you. From the street, pull that hand toward you. Let go to fly on |
| **Web zip** | Yank a web that holds, hard |
| **Zip where you look** | Hold the trigger (your web), squeeze that hand's grip too, look, and yank |
| **Climb a web** | Close your other hand round the web and pull, hand over hand |
| **Climb a wall** | Palm on the wall, grip, and pull yourself up, hand over hand |
| **Web lift** | Yank hard straight down on a web that holds overhead |
| **Flip** | In the air: hold A and flick the stick (front, back, side, twirl) |
| **Punch** | Grip (always a fist) and throw it, or X |
| **Web shot (in a fight)** | Pull a trigger with that hand open, or B |
| **Dodge / counter** | Lean or duck quickly, push an open palm out, or Y |
| **Spider-Sense** | Click the left stick, short |
| **Phone** | Reach behind your hip and hold the grip; tap it with the other hand; let go to put it away |
| **Skip a cutscene** | Point at the lower right: the Skip button comes back; pull the trigger on it, or tap Menu |
| **Pause / VR menu** | Tap Menu / hold Menu for a second |
| **Recentre** | Click both sticks together |

With Swing style on The game's own, a trigger jumps (tap) and swings (hold) instead. Every input, gesture and menu control: [docs/CONTROLS.md](docs/CONTROLS.md). The hints the headset shows:
[docs/HINTS.md](docs/HINTS.md).

## Options

<!--n-->251<!--/n--> options on eight pages, the same in the launcher and the headset's VR menu: **View** (camera, cutscenes, phone, HUD,
minimap, big screen), **Controls** (turning, motion combat, dodges, punch speed, Spider-Sense, left-handed), **Swinging** (swing style, where
webs attach, web zips, momentum, steering, flips),
**Hands and haptics** (hands touch the world, each vibration group), **Comfort** (vignette, snap blink, hints),
**Performance** (resolution, refresh rate, foveation, CPU/GPU, SpaceWarp, sharpening), **Game** (RedMemories' anti-
aliasing, motion blur, HD textures, suit webs, and the game's own shadows, detail, crowds and effects), **Support** (eye
test, logs). Each one, its choices, default and what it does: [docs/OPTIONS.md](docs/OPTIONS.md) (generated from the
app's own list).

## Reporting a problem

Logs are what fixes things. After playing (or after a crash):

1. Open the launcher: **Logs** shows the last run and the runs before it. With **Logs in your Downloads** on (the
   default), everything is already in **Download/TASM2 Quest VR/TASM2 Quest VR - logs.txt** on the headset, and each
   crash in its own "TASM2 Quest VR - crash <date>.txt". In the headset: VR menu, Support, Save the logs.
2. Copy the file to a PC (USB cable, the headset's Files app, or SideQuest's file browser).
3. Open a [**headset report**](../../issues/new?template=headset-report.yml): your headset, the version, what you
   did, what happened (or that it worked), and the logs file. A video from Meta's recorder helps a lot.

## Troubleshooting

- **The app is not in the library**: look under Unknown sources.
- **First start is slow**: the game's data is unpacked once (about a minute or two).
- **A black or frozen view in 3D**: VR menu, Performance, Draw both eyes at once Off, and say in your
  report whether that fixed it.
- **Something looks wrong in 3D**: try Support, Eye test (one eye's picture in both, then the game's own), and say in
  your report which looks right. Set it back to Off to play.
- **Low frame rate**: Performance, Resolution 100% or lower; Game, Crowds and traffic Light; keep SpaceWarp on Auto.
- **Quest Games Optimizer**: optional: if you already use Quest Games Optimizer (QGO, a third-party app), setting its CPU and GPU levels to the maximum for TASM2 Quest VR can help on busy streets. It is not needed and not made by us; the game runs without it.
- **Shadows cost frame rate in the sun**: Game, Shadow quality, Smooth (or The game's own).
- **You want subtitles**: View, Subtitles On.
- **Sick in swings**: Comfort vignette on, Neck camera (View, First-person body), or third person.
- **You prefer the old swinging**: Swinging, Swing style, The game's own.
- **No songs in the phone's Music app**: put them in the headset's Music folder, in a folder named "TASM2 Quest VR", and
  press Allow in the app the first time.
- **Gestures firing by accident or missed**: Controls, Punch speed needed (higher or lower), or Motion combat off
  (the pad's buttons always work).
- **The updater says no release**: the launcher looks at this repository's latest release only; sideload by hand.

## Building

Windows, Python 3, JDK 17, the Android SDK and NDK 29, apktool, the OpenXR loader for Android, and **your own copy of
RedMemories' TASM2 Revived v1.12 APK**: `python -I tools/build.py` makes `dist/TASM2QuestVR-<VERSION>.apk` in one pass
(decode, rename the package, patch the manifest, compile the Java and the native wrapper, add the runtime and the
game's data, sign, verify). PC tests: `python -I tools/test_<name>.py`. Everything, step by step:
[docs/BUILDING.md](docs/BUILDING.md).

### How it works
- `src/native/core`: our `libtasm2.so` is a **wrapper**: its `JNI_OnLoad` opens RedMemories' runtime (shipped renamed
  as `libtasmr.so`), patches its GL/EGL imports to the port's GL layer, calls the runtime's own `JNI_OnLoad`, then
  takes over the game's frame (`GL2JNILib.step`) so each game frame runs inside an OpenXR frame. Guest hooks go through
  the runtime's own hook API at AOT function entries only (`tools/hook_check.py` refuses any other at build time).
- `src/native/gl`: the GL layer: virtual FBO 0, record-and-replay stereo, per-eye projections, scene-sized targets,
  the HUD routed to its own panel, post effects quieted in 3D.
- `src/native/vr`: the frame, camera, full-body IK, hands, gestures, swinging, flips, cutscenes, minimap, phone, menus,
  haptics, SpaceWarp vectors, settings. `src/native/xr`: the OpenXR session (Quest 3 proven, from the same author's
  Silent Hill 3 port). `src/native/audio`: the sound-driven haptics.
- `src/java/.../vr`: the launcher, the options (one list for the launcher and the headset), the in-game VR menu, the
  logs export, the crash report, the updater.
- `tests/` + `tools/test_*.py`: PC tests of the math and logic (camera, body, IK, motion, warp, web, minimap, scene
  size, touch, civilians, cutscenes, and the GL layer against a real GLES driver).

## Credits

- **[SpidyVR](https://github.com/IlyaMez/SpidyVR)** (GPL-3.0) by IlyaMez: the model for the physics swinging (the rope that only pulls, the yank, climbing, skimming the street).
- **[RedMemories](https://github.com/RedMemories/TheAmazingSpiderman2Revived)**: TASM2 Revived, the runtime that runs
  the game's original code on modern Android, with their fixes and HD textures. Without it there would be no VR
  version. Their runtime (`libtasmr.so`, `libtasm2aot.so`, the guest image) ships in the APK as in their release, used
  with credit; it includes [dynarmic](https://github.com/lioncash/dynarmic) (0BSD) and
  [oaknut](https://github.com/merryhime/oaknut) (MIT).
- **Gameloft**: The Amazing Spider-Man 2 (2014), the game. Spider-Man and all related characters are Marvel's.
- **[tasm2_nx](https://github.com/boraeskicioglu/tasm2_nx)** by Bora Eskicioğlu / BESK Entertainment: notes on the
  game's controller and touch input (MIT).
- **[Batman: Arkham Knight VR](https://github.com/andyalpa/Batman-Arkham-Knight-VR)** (Filippo Tarpini and
  contributors): a reference for the VR design: camera, combat, comfort.
- **The Khronos Group**: the OpenXR loader (Apache-2.0).
- **[moistman42069](https://github.com/moistman42069)**: the VR port, with the VR layers of the same author's
  [Spider-Man 2](https://github.com/moistman42069/SpiderMan2-Quest-VR),
  [Silent Hill 3](https://github.com/moistman42069/SilentHill3-Quest-VR),
  [Ratchet & Clank](https://github.com/moistman42069/RatchetAndClank-Quest-VR) and
  [Jak and Daxter](https://github.com/moistman42069/JakAndDaxter-Quest-VR) Quest VR ports.
- **@jasariisari (Discord)**, the creator of the fork of this VR mod: built a fork on version 1.0.0, added a lot to it, and gave this project its source and character packs. The ideas (more
  characters to play as, their powers, gliding and more) are in 1.0.1, written anew for it. Thank you!
- **The extra characters' models**, each one changed for this game (put on Spider-Man's skeleton, new skin weights, fewer
  triangles, smaller pictures):
  - [Spider-Gwen – Across the Spider-Verse](https://sketchfab.com/3d-models/spider-gwen-across-the-spider-verse-297c91b697f7428ea634ab454a598219) by Kabiidev, CC BY 4.0
  - [Spiderman](https://sketchfab.com/3d-models/spiderman-53a321fad8e34d199005c0aa389c0c72) by daihao008, CC BY 4.0
  - [Spiderman no way home](https://sketchfab.com/3d-models/spiderman-no-way-home-4e33ff9ba0404d3abf60cc3e069b4dcd) by gavrielbaryshnikov, CC BY 4.0
  - [Spiderman black and golden suit](https://sketchfab.com/3d-models/spiderman-black-and-golden-suit-cde60bfa234a4c1ea3469aacc3227e41) by Ahad4940, CC BY 4.0
  - [Symbiote Spiderman - Tobey Maguire](https://sketchfab.com/3d-models/symbiote-spiderman-tobey-maguire-b95e7b8f860748089b7784525a3e340a) by DEV STUDIOS 3D, CC BY 4.0
  - [Spiderman Multiverse (Textured) (Rigged)](https://sketchfab.com/3d-models/spiderman-multiverse-textured-rigged-9f5e4a9caa7a49fe831bd4777b09ab07) by CAPTAAINR, CC BY 4.0
  - [Spiderman 2099 Spiderman Across The Spider Verse](https://sketchfab.com/3d-models/spiderman-2099-spiderman-across-the-spider-verse-ebf113dae46f406388204bc283a40206) by CVRxEarth, CC BY 4.0
  - [spiderman miles morales](https://sketchfab.com/3d-models/spiderman-miles-morales-30b16113def24e18a4378cd5d7bdba45) by eduardochelito, CC BY 4.0
  - [Miles Morales](https://sketchfab.com/3d-models/miles-morales-1914c0450fab4ba784e4f14460c7d876) by danmars, CC BY-NC 4.0 (never for anything sold)
  - Venom: his model comes from Ultimate Spider-Man (2005), Activision and Marvel; it is theirs.
- Testers and everyone who sends logs.

The full notices: [assets/third_party_notices.txt](assets/third_party_notices.txt) and
[assets/credits.txt](assets/credits.txt) (both shown in the launcher's About page).

## License

The port's own code (everything in `src/`, `tests/`, `tools/` and `scripts/`) is under the **GNU General Public License
v3.0 or later** ([LICENSE](LICENSE)); its sources carry `SPDX-License-Identifier: GPL-3.0-or-later`. It grants no rights
in the game, its data or RedMemories' runtime, which keep their owners' terms ([NOTICE](NOTICE)).

---

*The Amazing Spider-Man 2 Quest VR is an unofficial, free fan project. It is not affiliated with or endorsed by
Gameloft, Marvel, Sony Pictures, Meta or RedMemories. The Amazing Spider-Man 2 is © Gameloft; Spider-Man and all
related characters are trademarks of Marvel. The app's icon and the screenshots show the game's own art and are used to
identify it. Nothing here is sold.*
