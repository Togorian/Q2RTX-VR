# Release notes

[VERSION](../VERSION) defines the product version. The packaged `RELEASE-MANIFEST.json` identifies the delivered files; `BUILD-RECORD.json` inside corresponding source records their build inputs and product identities.

## 0.8.5

This update improves controller firing recovery, adds live aiming-mark customisation and restores VR teleport effects when jumping.

### Controller firing

Firing can resume after a muzzle obstruction clears or some short input-timing gaps while the same valid Fire control stays held. Resumption waits for fresh safe aim and the weapon's normal recovery. Normal shot intervals are preserved, including the super shotgun's delay between volleys.

Recovery does not cover every interruption. If a weapon stops firing and does not resume, move clear, fully release the trigger and press it again. Held fire does not carry across manual pause, menus, headset removal, focus loss, invalid input or weapon changes. Interrupted hand-grenade and BFG charge cycles still require release and another press. The chaingun, hyperblaster and railgun can take up to about 2 seconds to become ready while their normal wind-down runs.

### Aiming-mark customisation

Open **Options → VR Crosshair Settings** to choose **Cross** or **Circle** and adjust thickness and separate red, green and blue colour values. Cross has independent arm length and spread; Circle has its own radius. Switching shapes preserves their separate size settings. Near and far previews update immediately, and the aiming mark uses the settings when play resumes. No restart is required. Settings are saved with your preferences; Reset to Defaults restores Cross and the original white mark.

RGB taps change one unit for precise adjustment; holding a keyboard direction or controller stick gradually accelerates, while mouse dragging remains available. The previews show rounded arms and rings on representative flat surfaces. Distance, surface angle and scene lighting can affect the appearance in play. The stock flat-screen crosshair setting remains separate and locked during VR.

### Other improvements

- The keyboard console accepts `gamemap <map>` and `give all` during a controller-only interruption when the game window and headset remain focused, head tracking is fresh and the local single-player state is ready. These commands do not resume gameplay or rearm controls. Headset/focus loss, stale head tracking and level transitions still prevent them; a new map may require the normal Preparing play/resume step.
- VR-controller teleports retain their sound and particles when performed during a jump or fall. Each effect still follows its separate setting.
- Routine controller-loss and interruption hold/ready notices remain in the console and log without appearing as temporary messages over gameplay. The headset's tracking and resume instructions remain visible. Optional firing diagnostics are off by default.
- Clearer controller and recovery documentation covers room-scale crouching, recentring, keyboard controls and the emergency quit gesture. Incompatible-save messages now explain the problem without development labels. Save formats are unchanged.

After headset removal or focus loss, return, let tracking settle, release held controls and use the displayed resume action or the **Pause key on the keyboard**. Supported headset routes are unchanged; see [requirements](REQUIREMENTS.md) and [known limitations](KNOWN-ISSUES.md). See [installation and updates](INSTALLING.md) to preserve settings and saves.

## 0.8.4

This release corrects valid blocked-movement fallback and jumping from an overlapping collision boundary, including encounters with enemies near a shore. Holding jump while a map teleporter's movement timer is still active no longer causes a false vertical movement safety stop. The release also removes the short publication-counter limit during a long stay in one level and refreshes visual history when a new authenticated gameplay update follows a long delivery gap. Movement bounds, collision checks, publication freshness and input ownership remain enforced.

An emitted tracked shot now keeps its remaining weapon recovery when firing authority is interrupted. Once the muzzle is clear and aim is valid, fully release the trigger, then press it again. After an interruption, the chaingun, hyperblaster and railgun can take up to about 2 seconds to become ready while their normal wind-down runs.

When the game refuses VR during startup before the session begins, the error message now directs you to `startup-status.txt` to identify the problem before relaunching. During play, internal safety stops explain why the game stopped and advise restarting and loading a save. That explanation takes precedence over headset-loss advice if the runtime subsequently exits. New Game is available after the campaign's ending film or victory picture.

The current implementation provides OpenXR stereo and compatible Quad Views rendering, tracked controllers, room-scale movement, physical crouch, teleport, controller menus and a desktop mirror. Each hand's available actions and tracking are handled independently. Missing or limited controller profiles are shown on the start panel. Focus loss and headset removal use deliberate resume; transient input holds can recover after fresh neutral frames.

Quad Views was a central design goal for this path-traced VR adaptation. It renders a focus view and a peripheral view for each eye, with fixed or eye-tracked foveation. Eye-tracked Quad Views implements dynamic foveated rendering (DFR). Denoising, temporal history and focus-to-periphery transitions were refined to support a more consistent image. Hardware, runtime and settings determine feature availability, performance and image quality; see [requirements](REQUIREMENTS.md).

Clean/reset defaults select controllers, right-handed with Togorian's preferred bindings, smooth turning at 360 degrees/second and teleport-only vignette. Optional 45-degree snap turning and movement/turn vignette remain available. Immutable defaults load before the player's saved preferences, including compatible older partial configuration overlays. Ordinary startup does not reset saved bindings. Artificial walk bob and landing dip are omitted from the VR eye offset while stance and kick are retained.

Movement can continue safely away from an obstructed tracked muzzle, including near the dead Makron. Weapon display/firing remains suppressed while obstructed. Save handling validates complete staged slots, retains backups and reports actual manual/autosave outcomes.

Graphics settings that require unsupported restarts are locked in VR. Vsync remains usable; the mirror is windowed. Renderer history and resource maintenance operate independently of diagnostic capture code. External networking, downloads, demos and recording are disabled while engine-local single-player transitions remain available.

Minimising the desktop window in keyboard-and-mouse mode keeps the paused headset view responding to head movement while tracking remains available. Gameplay stays paused until focus is restored and the player deliberately resumes. Headset tracking and runtime rendering safeguards remain enforced.

The native Windows launcher checks required files, supplies the runtime's startup arguments and records startup diagnostics. Build, shader and packaging recipes are included in corresponding source. See [known limitations](KNOWN-ISSUES.md), [controllers](CONTROLLERS.md), [installation](INSTALLING.md) and [provenance](../PROVENANCE.md).

Togorian came to the project with very limited prior game-programming experience: a few hobbyist Quake II tweaks in 2000. Togorian directed the project and tested successive builds in headsets; Codex implemented and revised original VR code and tools, ChatGPT supported ideas and planning, and Claude provided separate audits. See the [development story](../README.md#made-with-ai) and the role and licensing qualifications in [provenance](../PROVENANCE.md).
