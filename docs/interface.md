# Interface

How PARAMA looks, moves and behaves on a phone and on a monitor.

**Status:** the toolkit, both shells, the lock screen, wallpapers and the [apps](#apps) run
in a window on a PC ([how to run it](building.md#see-the-start-screen-on-a-pc)). Nothing
here runs on PARAMA itself yet, and what the apps show is sample data
([status.md](status.md#the-interface-on-a-pc)).

## Look

- Windows Phone 8 in spirit: live tiles, large light type, black, content before
  decoration. Original icons and an openly licensed font (Sofia Sans). Nothing
  copied from Microsoft: no icons, fonts, sounds, names or screens.
- One accent colour, violet `#6D45E6` by default, taken from the boot screen. The
  square logo is the Start button.
- A tile's look says what state its app is in:

| Tile | Meaning |
|---|---|
| filled with the accent | normal |
| white | something new |
| outlined | the app has stopped; tap to open it again |

- No shadows or blur. See-through surfaces are allowed only where they show the
  wallpaper. This keeps drawing affordable without a graphics driver.

## Getting around

On a phone, each of these can be done by touch gesture, and all but one by button.

| To | Button | Gesture |
|---|---|---|
| go back | Back | swipe in from either side edge |
| go to Start | the square logo | swipe up from the bottom |
| see open apps | hold Back | swipe up from the bottom and rest there |
| see every app | All apps | swipe left on Start |
| quick settings and notifications | — | pull down from the status bar |

- The three buttons sit along the bottom. Settings can put them away; a thin bar then
  shows where to swipe up from.
- A swipe from the edge is Back only when it moves inward. Any other drag there
  belongs to the app, and a swipe let go early does nothing.
- On the side of the phone, the power button turns the screen off and locks it. The
  volume buttons change what is playing, and the ringer when nothing is.

## Start screen

- **Live tiles.** A tile can have two faces and turn between them. Tiles take turns;
  they never all move at once.
- **Sizes.** Small (1×1), medium (2×2), wide (4×2) and large (4×4) on a grid four
  columns wide.
- **Moving and resizing.** Press and hold to edit. The held tile lifts and follows
  the finger, and the others make room. A corner button changes its size and
  another unpins it. No two tiles ever overlap and none is lost.
- **Tiles are data.** An app hands over a small, bounded description. It cannot run
  code in the Start screen or draw outside its tile, and it can sleep while its tile
  shows.

## App list

- Swipe left from Start for every app, in alphabetical order under letter headings.
- Tap a letter to jump to another. Type to search.
- Press and hold an app to pin it to Start. Seeing its details and uninstalling it come
  with app installation.
- Android apps are marked as such.

## Motion

Motion shows where things come from and go to. It never makes anyone wait.

- Pages turn in around their edge, tiles tilt towards the finger, and an app opens
  from its tile.
- Movement that follows a finger tracks it exactly, and on release carries on at the
  finger's speed. Any animation can be interrupted by the next touch.
- Everything is timed by the clock, not by counting frames, so a slow frame is
  skipped instead of slowing the animation down.
- The target is 60 frames a second on the test phone. Measure it; do not assume it.
- **Reduce motion** turns page turns, tile flips and the moving wallpaper off, and
  nothing is lost: every change still happens, just without travel.

## Live wallpaper

- Drawn scenes that follow the time of day, behind Start and the lock screen, shifting
  slightly as you scroll. There are four: hills, a sea, northern lights and a city in
  the rain.
- It runs at a low frame rate, and stops when the screen is off, when an app covers
  it, in battery saver and under reduce motion. The screen and battery parts wait for a real
  phone.
- Wallpapers will be chosen in Settings, from built-in scenes or a still picture. A downloadable
  wallpaper would be an ordinary app with no permissions, drawing to one surface.

## Phone and desktop

- **One compositor, two shells.** The compositor owns the display, input routing and
  focus. `start` and `desktop` are ordinary clients with no special kernel rights,
  and either can restart without closing apps.
- **One app, one process, one adaptive layout.** Switching between phone and desktop
  mode resizes an app. It never restarts it or opens a second copy.
- Touch, pointer and keyboard all work in both. Text can be enlarged, everything has
  a name a screen reader can use, and nothing depends on colour alone.

## Toolkit

- A small C++23 toolkit of our own, shared by both shells and every app, drawing on
  the CPU. FreeType provides letter shapes. HarfBuzz will be added for Hindi and
  other scripts that need shaping.
- Other libraries stay out of the toolkit. SDL opens the preview window on a PC and
  never ships in PARAMA.

## Apps

Only show controls that work against a real service. The PC preview is the exception:
it has stand-ins, listed in [status.md](status.md#the-interface-on-a-pc), and Phone,
Messages and Camera say so on screen. On PARAMA an app ships when its service is real.

The first apps are the six in [milestones.md](milestones.md) (M12): Settings, Files,
Notes, Clock, Calculator and Photos. These follow them:

| App | What it does | What it must keep to |
|---|---|---|
| Phone | dials, rings, keeps recent calls | real calls wait for M16 |
| Messages | conversations by number | real texts wait for M16 |
| Calendar | month view and events | |
| Camera | takes a picture, which appears in Photos | the camera is used only while the viewfinder is on screen |
| Music | plays files | goes on with the screen off; stops when the app is closed or removed |
| Videos | plays files | pauses when it is not seen |

- Like every app, these start with no access. Phone and Messages show a contact's name
  only when allowed to read contacts; otherwise they show the number.
- Until calls are reliable, PARAMA cannot be anyone's only phone, and nothing may
  suggest that an emergency call would work (M16).

Notifications, a terminal, a task monitor and screenshots come after these.

[SLOPOS](https://github.com/palaashatri/rust-slopos) is a separate project (owner
decision, 2026-12-23). It is not PARAMA's desktop, and PARAMA takes no themes, icons,
toolkit or apps from it.
