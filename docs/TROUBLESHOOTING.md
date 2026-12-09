# Troubleshooting

## Headset or runtime not found

Make sure the headset is connected and its normal OpenXR software is running. Select the matching route in [requirements](REQUIREMENTS.md) before starting **Q2RTX VR.exe**. The application does not install or select a runtime for you. Read `startup-status.txt` and the versioned game log under `home/baseq2/logs/` for the reported failure.

## Interrupted or ended session

After losing focus or removing the headset, return to the application, let tracking settle, release held controls and press the **Pause key on the keyboard** or use the displayed resume action. See the [controller guide](CONTROLLERS.md) for bindings. A short stale-input hold can recover automatically after fresh neutral frames; this differs from deliberate resume after focus/headset loss. If the OpenXR session has ended or the graphics device has failed, close and restart the application. Unsaved progress may be lost.

## Console commands during a controller interruption

With the game window focused and the keyboard console open, `gamemap <map>` and `give all` can work during a controller-only interruption if the headset remains focused and freshly tracked. Switching to keyboard/mouse is not required for those commands. They do not clear the gameplay pause or rearm held controls. After changing maps, use the normal Preparing play/resume step if shown. Headset or focus loss, stale head tracking and a level transition still prevent the commands until the game is ready.

## Missing controller actions

The start panel identifies a missing supported profile or limited simple profile separately for each hand. Check controller connection and tracking in the active runtime. A missing hand does not disable the other hand's available actions. The simple profile provides only limited confirm/menu controls; it cannot supply full locomotion or weapon controls. Use keyboard/mouse when required controls or the resume binding are absent. **Pause** resumes from a hold and starts play from the **Preparing play** panel. **End** switches controllers / keyboard and mouse only after play has started. With no controllers, start a game from the menu using the keyboard, then press End. That input-mode choice is remembered at the next launch; saved key bindings can differ. Runtime-reserved system buttons are unavailable to the game.

## Low video memory or slow rendering

At low frame rates or under heavy rendering load, VR controller inputs can become unreliable and the weapon can disappear. This is an observed association, not a confirmed cause. Controls may recover when the workload falls, but recovery is not guaranteed. This symptom is separate from missing controller bindings and the dead-Makron muzzle obstruction described elsewhere on this page.

If possible, switch to keyboard/mouse: **End** does this by default, although saved bindings can differ. Save normally if possible, lower **Pending scale %** in **VR Graphics Settings**, then restart to apply it. If controls are unusable, close and relaunch the application, lower render scale from the main menu before starting or loading the campaign, then fully restart again before loading the campaign so the new scale takes effect. Closing can lose unsaved progress.

Lower render scale reduces application rendering resolution and memory demand; the default is 100%. Alternatively, reduce the external runtime's render quality/resolution or Quad Views rendering resolution through your own runtime software. Close other graphics-heavy applications if needed. An allocation/device failure may require restarting the game; reducing resolution does not guarantee recovery of an ended session.

## Locked settings, fullscreen and mirror size

Settings requiring unsupported renderer restarts are locked during VR. Vsync remains safe to change. Fullscreen is unsupported: VR uses a windowed desktop mirror. The mirror must have at least **320 × 240 pixels of client area and drawable area**. This is a mirror-window requirement, not a minimum resolution for the whole monitor or headset. Borders and display scaling can affect the usable area. Enlarge the window if it is too small. If VR continues after a mirror failure, restart the application to restore the mirror.

## Level loading pauses the headset

Level loading can pause headset updates while the map and graphics resources load. Wait for it to finish before continuing.

## Weapon disappears near the dead Makron

The tracked muzzle can be obstructed by the body, which hides the weapon and blocks firing. Walk clear of the body; movement remains available when its independent safety checks pass. Do not force firing through the obstruction.

## Tracked firing stops

Firing can resume after a muzzle obstruction clears or some short input-timing gaps while the same valid Fire control remains held. It waits for fresh safe aim and the weapon's normal recovery. If firing does not resume, move clear, fully release the trigger and press it again. Other controls still need their normal release/rearm sequence. Held-fire continuation does not carry fire across manual pause, focus loss, headset removal, menus, invalid input or weapon changes. Interrupted hand-grenade and BFG charge cycles also require release and another press. The chaingun, hyperblaster and railgun can take up to about 2 seconds to become ready while their normal wind-down runs.

Optional firing diagnostics are off by default and are not saved in your preferences. For a diagnostic session, enter `b2_fire_recovery_trace 1` in the console before reproducing the problem. `B2_FIRE_ENGINE` and `B2_FIRE_GAME` lines in `home/baseq2/logs/console0.8.5.log` record firing-state transitions and their reasons. Each module emits at most 255 detail lines and one limit marker. These records describe the input observed by the game, not physical finger positions. `b2_fire_recovery_trace 0` disables them again; a normal restart returns to the default. Normal console logging, errors and necessary recovery instructions remain available.

## Keeping settings and saves during updates

Close the game and preserve the previous complete folder for rollback. For an update, keep your existing `home` and replace every file the new package ships under `home/baseq2`: `default-vr.cfg`, the other five supplied `.cfg` files, `shader_vkpt/` and `pics/`. Preserve `q2config.cfg`, the save folder, logs and player-authored startup files. Merge any personal additions to `autoexec.cfg` into its updated template rather than discarding them. The package never supplies a player `q2config.cfg`. Follow [installation and save recovery](INSTALLING.md), and keep earlier saves with the build that created them.

## Appearance settings during VR

The stock crosshair type, fonts, console background and player appearance are fixed during VR. Player Setup remains available for handedness, aiming point and view controls; its model and skin selectors are greyed. The VR 3D aiming mark is independent of the stock crosshair type. Use **Options → VR Crosshair Settings** to choose Cross or Circle and change its thickness and red/green/blue colour, with near and far previews. Cross has arm length and spread controls; Circle has its own radius setting, with arm spread unavailable. RGB taps change one unit, while a held keyboard direction or controller stick accelerates for faster changes. These settings are saved automatically with your other preferences; Reset to Defaults restores Cross and the original white mark. The preview illustrates shape and colour; surface angle, distance and scene lighting affect its appearance in play.

Your player model and skin can appear in ray-traced reflections. To change them, close the game and edit the existing line in `home/baseq2/q2config.cfg`, for example `seta skin "male/grunt"`. The value is `model/skin`; use an appearance present in your game data. The next startup applies that saved choice. Keep a backup and do not edit the file while the game is running. In-game appearance editing is deferred with multiplayer.
