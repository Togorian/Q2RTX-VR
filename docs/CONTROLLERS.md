# Controller guide

The default is controller input, right-handed, with the **Togorian** layout. Open **Options → VR Controller Settings** to choose handedness and the Togorian, Quest-style or Custom layout. Your dominant hand is the hand selected there; the off-hand is the other one. Saved settings can differ from these defaults.

The tables use **primary** and **secondary** for the two face buttons. On a Touch-profile controller, these are X/Y on the left and A/B on the right. Index-profile controllers use A/B on both hands. With the appropriate runtime mapping, PS VR2 uses Square/Triangle on the left and Cross/Circle on the right. Follow the physical hand and role shown by the game if your runtime uses different labels. A layout cannot make a runtime-reserved system button available.

## Default bindings

| Action | Togorian, right-handed | Togorian, left-handed |
|---|---|---|
| Move / turn | Left stick / right stick | Right stick / left stick |
| Fire / respawn | Right trigger | Left trigger |
| Jump | Right primary | Right primary |
| Crouch | Left grip | Right grip |
| Teleport hold/release | Left trigger | Right trigger |
| Use | Left primary | Right secondary |
| Weapon / item selector | Right grip | Left grip |
| Recentre | Right stick click | Left stick click |
| Menu / back shortcut | Right secondary | Left secondary |
| Additional menu shortcut during films | Left secondary | Left secondary |
| Interruption resume | Left secondary | Right secondary |
| Walk / run toggle | Left stick click | Right stick click |
| Mission / inventory / closed cycle during play | Left secondary, fresh presses | Left secondary, fresh presses |

In both Togorian layouts, successive presses of left secondary show the mission helper, show inventory, then close the overlay. During films, that button instead provides the additional menu shortcut.

In the left-handed layout, left secondary also serves as Menu/Back: it goes back inside menus, but cycles the overlays during play. Use an available hardware Menu button to open a menu in that case. The right-handed layout has a separate right-secondary Menu/Back shortcut. Hardware Menu is separate from the editable action bindings.

Quest-style keeps movement, turning, firing, teleporting, the selector, recentring, resume and walk/run in the same dominant/off-hand roles. It moves Jump to dominant secondary, Crouch to dominant primary, Items to off-hand grip, inventory to off-hand primary and the mission helper to off-hand secondary. Use, the face-button Menu shortcuts and the overlay cycle are unbound in this preset; use an available hardware Menu button.

In menus, either stick navigates and either primary confirms. Available hardware Menu buttons depend on the runtime; the right Meta/system button remains reserved.

## Change your bindings

Only **Custom** unlocks the action rows:

1. Choose a preset and select **Apply to Custom settings** to copy it.
2. Select **Custom** and edit the action rows.
3. Choose **Apply** to save.

Cancel/Back discards pending binding and handedness edits. Haptics changes apply immediately and are saved across presets. The game checks conflicting assignments for both handednesses.

## Keyboard controls

These are the default keys; your saved bindings may differ.

| Key | Action |
|---|---|
| Home | Recentre view |
| End | Switch between controllers and keyboard/mouse, after play has started |
| Pause key on the keyboard | Start from **Preparing play**, or request resume from a hold |
| F2 / F3 | Open Save / Load |
| F6 / F9 | Quicksave / quickload |

To rebind Home or End, open **Options → Action Key Bindings** and choose **Recentre view** or **Switch controllers / keyboard and mouse**. Enter chooses a key; Backspace clears its binding. The recentre binding also works in menus and cutscenes without skipping the film. Text fields, console typing and key capture retain their normal input.

With no controllers, start a game from the menu using the keyboard, press the **Pause key on the keyboard** at **Preparing play**, then press End once play has started. The input-mode choice is remembered at the next launch. Startup preserves your saved keys; the optional reset configuration runs only when you explicitly request it.

## Comfort and interruptions

Fresh settings and **Reset to Defaults** select smooth turning at **360 degrees/second** and a **teleport-only vignette**. Snap turning and movement/turn vignette remain available. Ordinary startup retains your saved preferences.

In controller mode, lowering your headset far enough from its calibrated height triggers room-scale crouching. Recentring uses your current physical height as the new reference and restores normal character-height view, unless you are holding Crouch, which keeps the crouched-height view. Recentre again after changing between seated and standing play. Your character still needs headroom to stand.

When a switch to keyboard/mouse completes, it releases room-scale crouching and recentres the view. Physical headset height no longer triggers crouch in that mode; use the keyboard crouch control. Recentring in keyboard/mouse mode also resets the view height.

If one controller becomes unavailable, the other hand's available buttons and stick can still work. Returning controls normally need to be released before they can act again. A short timing interruption can recover automatically once fresh, neutral input returns.

After removing the headset or losing focus, put it back on or restore focus, let tracking settle and release held controls. Then use the displayed resume action or the **Pause key on the keyboard**. Resume still waits for valid tracking. An ended session requires restarting the game; Pause cannot recover it.

Controller mode follows the headset runtime's focus, so changing desktop-window focus does not by itself determine whether controller play continues. Keyboard/mouse mode follows desktop focus. Both modes render in the headset. Fresh, valid aiming data may remain usable for up to 200 ms after full tracking is lost; stale or invalid data is refused.

### If firing stops

Move clear of the obstruction. Firing can resume while the same valid Fire control stays held, once the muzzle and aim are safe again. This also handles some short input-timing gaps, but waits for fresh valid aim before firing. Normal delays between shots and weapon recovery still apply; the chaingun, hyperblaster and railgun can take up to about two seconds to be ready.

If firing does not resume, release the trigger fully and press it again. Held-fire continuation does not cross a manual pause, menu, headset removal, focus loss, invalid input or a weapon change. Interrupted hand-grenade and BFG charge cycles also require release and another press. See [known limitations](KNOWN-ISSUES.md).

### Quit after an unrecoverable stop

In controller mode, a quit gesture is available only in the terminal **quit-only** mode used after an unrecoverable tracking-space change. It is not a normal-play shortcut and does not resume the game.

Release all buttons, triggers and grips, and centre both sticks. Then hold both face buttons (primary and secondary) on your configured dominant hand together for at least **1.2 seconds**, leaving the other controls released. Keep the headset active and tracked. If that hand cannot provide both buttons, the other hand can be used when both of its buttons are available.

The gesture needs a working, focused headset session and fresh controller input. It is unavailable after the session has ended or failed. If it does not work, close the game window on the desktop, restart and load a saved game. Unsaved progress is not recovered.

## Aiming mark

Open **Options → VR Crosshair Settings** to choose **Cross** or **Circle** and preview the mark. Cross has arm thickness, length and spread controls. Circle has its own radius setting and shares thickness and red/green/blue colour; arm spread is unavailable for a complete ring. Switching shapes retains their separate size settings.

RGB taps change one unit. Holding a keyboard direction or controller stick gradually accelerates colour changes; dragging the slider with the mouse sets its value directly. The aiming point and surface occlusion remain unchanged. Preferences are saved; **Reset to Defaults** restores Cross and the original white mark. The stock flat-screen crosshair selection remains separate.

## Controller profiles

The tested headset/runtime combinations are listed in [requirements](REQUIREMENTS.md). The active OpenXR runtime chooses the controller profile; a headset name does not guarantee a particular button mapping. The table below describes implemented bindings, not a record of headset testing. **Valve Index controller bindings are implemented but have not been physically playtested.**

| Runtime profile | Available application bindings |
|---|---|
| Oculus Touch (`/interaction_profiles/oculus/touch_controller`) | Aim/grip pose, triggers, grips, sticks/clicks, X/Y left and A/B right; left Menu only. Right Meta remains reserved by the runtime. |
| Valve Index (`/interaction_profiles/valve/index_controller`) | Aim/grip pose, triggers, grips, sticks/clicks and A/B on both hands. The application does not bind the system button; use the configured face-button Menu route. |
| HP mixed reality (`/interaction_profiles/hp/mixed_reality_controller`) | When the runtime advertises the HP extension: aim/grip pose, triggers, grips, sticks/clicks, X/Y left and A/B right, Menu on both hands. |
| Khronos simple (`/interaction_profiles/khr/simple_controller`) | Limited fallback: aim/grip pose, Select as primary/confirm, and Menu on either hand. Haptics is optional. No analogue trigger, squeeze, stick, stick click or secondary button is invented. |

The simple profile cannot provide full controller movement, weapon controls or stick menu navigation. Use keyboard/mouse for those controls and the keyboard Pause key when the assigned resume button is absent. The start panel identifies a missing supported profile or a limited simple profile separately for each hand. A missing hand does not disable the other hand.

See [troubleshooting](TROUBLESHOOTING.md) for recovery steps and [known limitations](KNOWN-ISSUES.md) for remaining issues.
