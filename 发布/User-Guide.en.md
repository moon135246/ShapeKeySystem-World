[简体中文](使用说明.md) · **English**

# Shape Key System for World · User guide

[English README](../README.en.md) · [Latest release](https://github.com/moon135246/ShapeKeySystem-World/releases/latest) · [Changelog (Chinese)](../CHANGELOG.md)

[Language](#interface-language) · [Tabs](#choose-a-tab) · [Blink strength](#blink-strength) · [Key controls](#find-and-adjust-shape-keys) · [Mirror](#face-mirror) · [Profiles](#profiles-and-control-files) · [Troubleshooting](#settings-troubleshooting-and-rollback)

## First launch

1. Check that you have the Steam edition of Monster Hunter: World / Iceborne 15.23.00 (421810). Install the matching version of Stracker's Loader and its prerequisites. Shape Key System 1.2.4 follows the game's DX11 or DX12 setting. Restart the game after changing it.
2. Close the game. Extract [ShapeKeySystem-World-v1.2.4.zip](https://github.com/moon135246/ShapeKeySystem-World/releases/download/v1.2.4/ShapeKeySystem-World-v1.2.4.zip) and merge `nativePC` into the folder containing `MonsterHunterWorld.exe`. The plugin should be at `nativePC/plugins/WorldShapeKeys.dll`. The adjacent `WorldShapeKeys/` folder includes the changelog and licenses.
3. Install and equip an outfit or face mod with MHWKEYS v1 or v2. Follow the mod author's instructions for required pieces. The built-in profiles can follow expressions automatically without a configuration file.
4. **Standalone** users can press **PgDn** (Page Down) with the game in focus to open or close the panel. **World Plugin Hub** users can open the Hub and select **Shape Key System**. In Chinese, look for 形态键系统 or the compact label 形态. The default Hub shortcuts are usually **Home / F9**. Hub 0.3.1 used **F10**. Your Hub settings take precedence. Once connected, the plugin stops listening for PgDn and F8.

**Using OptiScaler** If OptiScaler is loaded and uses PgDn, the standalone panel tries **Ctrl+F11**, **Ctrl+F6**, **Ctrl+F5**, then **Ctrl+F3**. The title bar and log show the active shortcut. If you disabled the OptiScaler menu or freed up PgDn, keep using PgDn. Hub controls stay the same.

> **Upgrading** Close the game and merge the new files into the existing installation. Keep your settings, presets, and appearance mods. MHWKEYS v1 models still work. Dynamic normals require a v2 model with target normals supplied by the author. If you used F8 in an early standalone version, switch to PgDn. The Hub entry stays the same.

### Using an upscaler

Check which renderer your upscaler requires. The plugin package does not include an upscaler, and you can use shape keys without one.

- **MHW DLSS 0.40.0** was tested with DX12. Shape Key System waits for the upscaler's startup checks. This can take about two minutes on some systems. If `check-length code=1414` keeps appearing in the log, check that you installed 1.2.4.
- **MHWSS 1.0.2** users seeing repeated `different render device` messages in an older Shape Key System log should update Shape Key System to 1.0.9 or later.
- If the keys still do not move, include the game version, GPU model, upscaler version, and the current `WorldShapeKeys/runtime.log` in your report. See [test coverage (Chinese)](../docs/VALIDATION.md).

## Interface language

**Standalone** Open the panel and click the globe labeled **English** in the title bar. Click **中文** to switch back. The button shows the language you can switch to. The main panel, tool tabs, and face mirror change together. The plugin saves your standalone preference in `ui.ini`.

**World Plugin Hub** If your Hub supports language sync, use its language switch. The plugin hides its own button and appears in the directory as **Shape Key System** or **形态键系统**. Older Hub versions and sessions where language sync fails keep the plugin's button visible. Changing the Hub language leaves your standalone preference intact.

**Key names** The name selector next to the key list, labeled **中文 ⇄** in Chinese mode, controls how key names appear. In English, **Auto** shows a custom alias when available and otherwise uses the model's original name. **Original** always shows the original name. **Both** shows the original alongside any translation or alias. Switching the interface language preserves your search, selection, unsaved drafts, and text input.

## Separate face models

Some outfits, including Claire and Ryu, have a dedicated face model. If the face MOD3 contains MHWKEYS, look for **Face** on the **Expression** tab. Helmet keys still appear under **Head**. A helmet redirected to the face slot by HelmFace appears only once. The plugin calibrates each eye from the eyelid gap at rest.

The plugin can still read expressions from an original face without shape keys and use them to drive other pieces. The mirror can only preview models available on your machine. Authors can refer to the [model format](../docs/MHWKEYS.md) and [test coverage](../docs/VALIDATION.md), both in Chinese.

## Choose a tab

For automatic expressions, start with the defaults. Since 1.0.4, the tabs across the top give you direct access to the editing tools.

| Goal | Where to start |
| --- | --- |
| Adjust a key or watch it follow the game | Move the slider in **Expression**. Click **Follow** to release manual control. |
| Try several keys on one character | Choose **Sculpt → Actor**, adjust the keys, and click **Add trial keys**. |
| Switch a group of expressions or outfit options | In **Key groups**, define options, mutually exclusive choices, and transitions. Click **Preview**. |
| Trigger changes under specific conditions | Open **Rules**. |
| Record a track | Open **Animation**. |
| Map a signal to a key | Open **Drivers**. |
| Use external facial tracking | Match the model on **Capture** and provide an external input source. |
| Keep or share a combination | In **Presets**, save or export the draft and apply it by actor or gear. |

Tool tabs store combined presets separately from the profiles saved with **Expression → Advanced → Save**. For groups, conditions, tracking inputs, author presets, and examples, see the [combined preset guide (Chinese)](../sdk/组合编辑.md). External plugins can use the [native API (Chinese)](../sdk/接入说明.md).

## Adjust expression strength

Open **Expression → Advanced**. In the strength dropdown, choose **Brows**, **Eye opening** (including squints), **Gaze**, **Mouth**, or **Lip corners**, then move the slider. Each ranges from **0% to 200%**. **Blink** ranges from **50% to 450%**. Actors using the same profile share its strengths.

In this development build, the 19 named profiles start at **80% Mouth** and **50% Lip corners**. Blink, brows, eye opening and gaze start at 100%. Mixed and custom profiles still start at 100% for all six controls. The published 1.2.4 build defaults to 100% for all six.

- **Default** or **Custom** next to the filename shows which settings are in use. When upgrading from the previous development build, profiles on Default switch to 80% / 50%. Custom or imported 70% / 50% values stay intact. Editing any strength stores all six together, including values you set to 100%.
- **Reset** restores only the selected strength. **Reset all gains** restores all six defaults for the current profile. Bindings, manual weights, motion cues, presets and other profiles stay intact. Preview the changes, then click **Save** to keep them.

Reduce **Mouth** for smaller jaw and vowel movements. Reduce **Lip corners** for subtler smiles and frowns. Fine eyelid movements still depend on how far the eyes close. The upward gaze limit still applies.

These controls scale the automatic expression signals. Custom rules that read those signals receive the adjusted values. Independent manual weights, absolute values supplied by other plugins, and facial tracking inputs keep their original values. Setting a strength to 0% preserves the author's base weights.

**Returning to 1.0.9** Restore a compatible backup. This older build cannot read split profiles or version 5 files. See [automatic migration and rollback](#automatic-migration-and-rollback).

## Adaptive expression correction

**1.2.3 · Two-way blink correction** If the exported rest shape or a fixed sculpt widens the eye and several eyelid samples still show a gap at 1, the primary automatic blink gains a little extra travel near closure, up to **1.5**. The two sides are measured independently. A shared key stops when the first side reaches its limit. Smiles, partial blinks and squints count towards closure. Above 1 the mirror reports the actual primary blink weight.

Setting blink strength below 100% disables the extra travel. A slight gap may remain when samples are unreliable, a corner has already closed or the model has custom limits. Automatic correction leaves manual edits, presets and external overrides intact and never triggers the manual range notice. Use **Follow** to resume automatic correction.

Adaptive expression correction is on by default starting in 1.2.2. After an outfit or face edit, the plugin checks how far each eye can close. When a blink, smiling eyes, a partial blink or a squint move the same eyelid, the plugin scales their automatic contributions together to preserve the mix. If an edit shortens the eyelid’s travel, the plugin eases the motion near closure, even when a smile closes the eye on its own. On unedited eyes, the plugin only reduces excess overlap caused by two or more automatic movements. A single blink keeps its original strength. If one key closes both eyes, they share a single limit.

Both built-in profiles and custom bindings use the movement of the mesh. A cheek or lower-lid raise participates only if it brings the eyelids closer together. When two independent blink keys share one squint key, the plugin measures the remaining travel on each side before adjusting the shared weight.

Your hunter, other hunters, NPCs dressed by World Makeover and cinematic actors each use their own facial signals, model defaults and active fixed sculpt presets. The correction switches apply to everyone. Other actors do not inherit your hunter’s manual edits, even in identical outfits. All adjustments are local to your client. NPCs without a compatible face or usable signal never borrow the hunter’s expression.

If lips overlap, teeth push through a lip, or brows sink into the face, the plugin can ease lip pressure, lip rolls, chin raise or brow movement. It allows teeth to show through an open mouth. It adjusts only automatic contributions and preserves the authored face, manual weights and keys controlled by another plugin. Each check needs compatible keys and identifiable geometry. You may still see clipping, especially if it is present at rest.

If the mesh retains the empty `---Avatar Blink Fix---` separator after export, the plugin keeps the blink strength from your profile without applying a second eyelid limit. Other meshes and the lip, tooth and brow checks are unaffected.

To compare results, add either line to `nativePC/plugins/WorldShapeKeys/control.txt` using UTF-8 without a BOM. Keep your other settings. Both switches apply globally. Set a switch to `1` to enable it again. Remove these lines before going back to an older build.

- `blink_correction 0` disables eyelid correction.
- `contact_correction 0` disables lip, tooth and brow correction.

## Blink strength

The plugin measures the upper and lower eyelids of each eye separately. For supported native faces, it recalibrates after you change the eye shape. This helps prevent partially closed eyes at rest and shallow blinks. Your character and save data need no changes. Gaze still follows eyeball rotation, with the same upward limit.

1. Under **Expression → Advanced**, select **Blink**. At **100%** the plugin uses the calibrated signal as measured.
2. If a gap remains when the eyes close, try **125% to 150%** first. Increase gradually while watching the eyelids. If a blink animation mod already exaggerates the movement, you can reduce the value to **50%**.
3. Changes apply immediately. Click **Reset** for 100% or **Save** to keep your value for the next launch.

If a replacement helmet uses an incompatible skeleton or character creation data, the plugin keeps the original measurement method. NPCs and Felynes retain their own calibration. World Makeover may substitute a teammate's character settings only during calculation. When the plugin cannot confirm the source of a face, it keeps the original measurement and avoids applying your hunter's eye shape.

- **Above 100%**, the plugin scales only the portion of each native closure signal above 0.2. Output stops at 1. The 450% ceiling allows for very shallow blinks, but it can turn intentional half-blinks into full closures. Percentages do not correspond directly to animation mod multipliers.
- **Peak L / R** shows the highest adjusted automatic closure signal for each eye in the past second. The key list shows actual weights. Profile formulas, base weights, and manual overrides can make the two readings differ. For multi-mesh faces, inspect the mesh that moves the eyelid.
- **Saving** applies the setting to teammates and NPCs using the same profile. Unsaved changes affect only your hunter. Mixed profiles and unrecognized custom profiles keep separate settings. Manual weights, external overrides, and blink signals explicitly calibrated in `control.txt` keep their values.

You can strengthen blinks without an extra animation pack. Some helmet mods still rely on MHWI-HelmFace or another prerequisite to replace the hunter's original face. Shape Key System recognizes helmets redirected to the face slot. It leaves hiding the original face to the appearance mod and its prerequisites.

## Link keys with the same name

By default, relative keys with the same name on one actor's outfit share a row across pieces and meshes. For example, a pupil-size key marked **×3** can control the face, eyeballs, and shadow together. The count tells you how many entries share the name. A child marked **No delta** can receive a weight even though the model supplies no vertex or normal changes for that copy.

- The master slider adjusts all linked entries within their individual ranges. Click the arrow, double-click the master row, or press **Space** to expand it. Moving a child slider pins that entry independently, even at zero.
- Click **Follow** on a child to rejoin the group. On the master row, **Follow** clears the master value and keeps pinned entries. Each mesh can have a different base weight or automatic binding. If all entries are pinned, release at least one child before using the master slider.
- On **Sculpt**, clear **Link same names** to see individual meshes. Trial edits apply to the selected actor. Returning to **Expression** releases them.
- Legacy files need format version 4 or later to store linked totals. Existing per-mesh overrides remain pinned. Before returning to 1.0.7, restore a compatible backup and move presets containing `@set` out of the presets folder.

## Share a scale with AVM

With a compatible version of Armor Variant Manager (AVM), open **Shape keys → More** and look for **Preferred scale · Synced with SKS**. Select **Normal** (0–1), **Wide** (−1 to 2) or **Full** (−10 to 10) there or in **Expression → Advanced → Range** in Shape Key System. Both panels use the same choice. Shape Key System saves it in `ui.ini` for your next session.

For example, choose Normal and enter 1.75 on a key that supports extended weights. That slider temporarily uses Wide. Other keys still open on Normal. If you change the preference while dragging a slider, that slider switches after release. Your weights and presets stay intact.

If AVM shows **Waiting for SKS**, wait for the panel to finish loading. Older versions can still use their own slider settings. AVM is optional. If you see a warning about unsaved UI settings, check whether another program edited `ui.ini` during play. Back up any edits before restarting.

## Extended shape key range

1. In **Expression**, select a relative key with a 0–1 range, click the number above the slider, type a value and press Enter. In **Sculpt**, type the value and click **Set**. Try -0.1 or 1.1 first. Negative values reverse the displacement from the reference key. A weight of 1.5 applies 150% of that displacement.
2. Sliders default to **Normal** (0–1). Entering 1.5 or −0.5 temporarily widens just that slider to −1 through 2. Entering −3 widens it to −10 through 10. Guide marks indicate 0 and 1. Values outside 0–1 appear in orange. To set a shared scale for expression, sculpt and group strength sliders, open **Expression → Advanced → Range** and select **Normal**, **Wide** or **Full**. The panel saves this preference in `ui.ini`. Changing it preserves all weights and keeps outlying values visible.
3. Save manual weights in **Expression → Advanced → Save**. In **Sculpt**, use **Add trial keys**, preview the draft and save your preset. Click **Follow** to release manual control.

4. **Key groups**, **Rules** and **Animation** accept extended weights. Use the slider or number on the right in **Key groups** to set the strength for a trial or a new group. Zero preserves the underlying expression, 1 reaches the target, and a negative strength moves in the opposite direction. Group strength and key weights can amplify each other. Check the result in the face mirror.

The first manual edit outside 0–1 shows a notice once per game session. Dragging back into range before release, loading a model, restoring its initial weight or playing a saved preset leaves the notice available. Large weights can cause clipping, inverted faces or shading artifacts.

When loading a model or selecting a key, the panel keeps the chosen scale if the current weight fits. On Normal, 1.75 and −0.75 temporarily use Wide for that key, while 3.25 uses Full. A custom limit of −5 to 5 still applies on Full. Keys covering only part of 0–1 retain their own scale. For relative keys marked 0–1 that store an outlying rest weight, the plugin reads that weight within −10 to 10 and clamps larger magnitudes at the endpoints.

Existing models work without re-export. Only [automatic blinks](#adaptive-expression-correction) can gain extra travel. Other automatic expressions, authored rest weights, custom limits, fixed keys and absolute times keep their original behavior. A linked row uses the combined range. Expand it to adjust an individual 0–1 key when the linked range differs.

Before downgrading, switch **Range** back to **Normal** so older builds can read your UI settings. Move personal presets with unsupported directives (`group+`, `key+`, `track+` or `map+`) out of the preset folder. Remove `extended_range` from `control.txt` if the older build lacks support. Older plugins may clamp saved profile weights to the model range.

## Find and adjust shape keys

On **Expression** or **Sculpt**, use the [name selector](#interface-language) to choose how names appear. Search by original name, translation, or alias. Hover over a key to see its original name. If a translation is missing, the original stays visible.

![English Expression tab showing Gear, the Eyes filter, a selected shape key, and the weight slider](../docs/images/panel-en.png)

1. Check **Gear** for the outfit, mesh material, and set ID. Hover over a long name to read it in full. The plugin identifies the mesh that actually carries the keys, which may be in an arms or body file.
2. Click **Auto detect** to match a built-in profile. For mixed gear or overlapping key names, check the profile and match count. Choose a different profile if necessary. Selecting one reapplies bindings to matching keys.
3. Click the face drawing or the **Brows**, **Eyes**, **Cheeks**, and **Mouth** buttons to filter the list. Click the active region again to show all regions. Search works alongside this filter. **Clear** removes only the search text.
4. Select a key and drag its weight slider. This temporarily takes control of the key. Click **Follow** to remove the override and restore its previous driver. **Moving the slider to 0 still counts as manual control.**

**Starting values** Since 1.0.6, automatic expressions start from the weights stored in the model. If the base smile is 0.3, a relaxed face should show 0.3. When a preset or another plugin takes control, the slider shows the resulting weight.

**Sharing control with Armor Variant Manager** Since 1.1.2, you can move a relative key from 1 to 0 or a fractional value in **Expression**, even if Armor Variant Manager set it to 1. The manager may report a conflict. Set a new value there or click **Follow** in **Expression** to hand it back. To return to the model's starting weight, release the key in both plugins. Any automatic binding still follows the face.

**Why the counts differ** On the Thermae sample (`pl106_0000`), **Expression** lists 501 entries for `Fox_2_Face`, including 12 group headings. **Actor** shows 489 keys. The Shinano profile matches 42 of them. Other models have different counts.

## Face mirror

<img src="../docs/images/mirror-en.png" width="330" alt="Face mirror in Free mode with Face selected, scene lighting, and automatic expressions">

Click **Face mirror** and choose **Face**, **Torso**, or **Full**. The mirror camera is independent of the game camera.

- **Fullscreen** Opening the Hub or standalone panel may temporarily put the game in a window. Hiding the panel also hides the mirror so the game can return to fullscreen. Reopening the panel restores the mirror in the same position with the same camera settings.
- **Borderless and windowed modes** The mirror can stay open while you play with the panel hidden.

For Mizuki and Shinano, the mirror estimates closure for each eye from blink, smiling-eye, half-closed, and lower-lid movements. It estimates jaw opening from five vowel shapes. These readings range from 0 to 1 and describe the combined movement. For a single manual adjustment, use the key value in the main panel.

| Goal | Control |
| --- | --- |
| View a profile or the back of the model | Left-drag, or click **Left** or **Right**. |
| Pan | Right-drag. |
| Zoom | Scroll the mouse wheel. |
| Reset the camera | Double-click with the left mouse button. |
| Hide the tools | Click the up arrow just left of **×**. |
| Restore the tools or move the window | Click the folded corner at the top right to expand it. Drag the corner to move the window. |
| End the preview | Click **×** or **Close mirror** in the main panel. |

Hiding and restoring the tools preserves the view, zoom, and render settings. After you close the mirror completely and reopen it, the toolbar starts expanded.

### Rendering modes

**Free** tries to use locally available models, materials, textures, and compatible shaders. **Scene** and **Studio** indicate the current lighting. The renderer handles each visible mesh separately.

| Status | What it means |
| --- | --- |
| **Mixed** | Some meshes use generic materials. |
| **Generic** | All visible meshes use generic materials. |
| **Approx.** | The mirror approximates a material because of custom skinning, scene-specific inputs, or missing textures. |
| **Fallback** | Free rendering itself is unavailable, so the mirror uses Classic. |

**Classic** uses the built-in preview renderer. Missing assets, transparency, effects, and lighting can all change the preview. Check the main game view for the final appearance.

In Free mode, the mirror uses the scene lights it can access to estimate shadows. It softens the brightest highlights on your hunter so you can see detail in pale fabrics and hair. Exposure in the main game view stays the same. Dynamic face compositing, reflections, refraction, snow, wind on vegetation, and water ripples may look different. The `native` count in the mirror log tells you how many meshes use native shader pairs. It cannot tell you whether the two views match visually.

Reopening the panel keeps unchanged gear loaded. If you replace a model with a file that has the same name, size and modification time, use **Scan** on the **Rules** tab to force a reload. The preview may pause briefly during the scan.

Automatic expressions work with the mirror closed. You do not need a separate shader installation for the mirror. The plugin package excludes game models, textures, and shader packs.

## Save and share a character profile

These steps apply to development builds with **Export profile** and **Import profile**. The published 1.2.4 build still uses one `profiles.txt`.

1. Open **Expression → Advanced** and check the filename at the bottom, such as `profiles/shinano.txt` or `profiles/mizuki.txt`. Click **Save** after editing or resetting a strength. Files are created as needed.
2. Click **Export profile**. Under file type, choose **Strengths only** (default) or include the bindings, pins, absolute time and tongue cues of verified meshes on the current outfit. Both options include the six actual percentages, even when using defaults. Choose a new name outside the settings folder. Send only this TXT file.
3. Equip the intended outfit and check its profile ID. Click **Import profile** and select the TXT. Choosing **Strengths only** under file type keeps your existing mesh settings even when the file contains bindings. All six strengths are replaced, including values of 100%.
4. Review the old and new values. A full import replaces settings on matched meshes and clears entries missing from the file. If any model or mesh cannot be verified, the full import stops. Cancel or confirm to preview. Click **Save** to keep the changes. This also saves other pending panel edits.

Actors using the same profile share its six strengths. Mixed and custom outfits use separate `@mixed.txt` and `@custom.txt` files and share strengths only. Linked totals, global mode, unassigned legacy records, UI preferences and combined presets stay local. To install manually, close the game and place the file under its exact ID in `WorldShapeKeys/profiles/` only if that file is absent. Use the panel to import into an existing profile. Keep the file contents and checksum line intact.

If **Select a profile** appears in the profile list, multiple profiles match the same mesh. Choose one manually, check its pinned values and click **Save**. You can still transfer strengths alone. Full imports, full exports and edits to the affected mesh are blocked until you choose a profile.

### Automatic migration and rollback

- The first time the plugin reads a version 1–5 `profiles.txt`, it keeps the original and verifies a byte-for-byte copy called `profiles.txt.before-split.bak`. Existing role files take precedence. Keep `profiles/_migration.log` for the conflict report and to prevent old settings from returning after a reset.
- Each profile is checked separately on upgrade. Missing strengths in `profiles.txt` count as 100%. The same test applies to older `Role 1` files. If any strength differs from 100%, all six stay as they were. For example, a profile with only blink set to 150% keeps both mouth and lip corners at 100%. Older files cannot distinguish untouched settings from six values manually restored to 100%. Both receive the new defaults. To keep all six at 100%, set mouth and lip corners to 100% and save, or import the original `Role 1` file through the panel. Explicit imports keep the exact values as custom settings.
- Loading an old role file leaves it intact. Before its first rewrite, the plugin verifies a copy named `<id>.txt.role1-<checksum>.bak` alongside it. To return to the earlier development build, close the game, back up your current settings, then restore the old DLL and matching pre-upgrade `profiles/` directory. That build cannot read `Role 2` files.
- After an interrupted write, keep `profiles/_pending`. Check free space, file locks and permissions, then restart to resume. If loading fails, the plugin blocks saves. Copy the whole settings folder and `runtime.log` before restarting. Close the game before repairing files. Avoid blank replacements. If an older build modified the original, back up both sets separately.
- To return to the published 1.2.4 build, close the game and back up the entire `profiles/` directory, the original and its backup. Restore the previous DLL and its original `profiles.txt`. If the original changed, copy the migration backup to `profiles.txt`. Older builds see only pre-upgrade settings. To return to this build, restore the new directory with its matching original and backup.

## Advanced settings and saving

<img src="../docs/images/advanced-en.png" width="690" alt="Development build, offline panel with lip corner defaults, Reset all gains and Save">

Select a key, open **Advanced**, and choose a movement under **Native signal**. Before clicking **Recalibrate**, let the character settle into a neutral expression with eyes open and mouth closed. Special actions such as sticking out the tongue need their own motion triggers.

- **Save** stores the profile choice, bindings, manual weights, absolute key time, and configured motion triggers. For a temporary preview, click **Follow** before saving to avoid keeping the override. If you edit during a save, check the message and save again.
- **Themes** save automatically. The panel starts in Light and the mirror in Dark. You can change them separately without saving a profile.
- **Diagnostics** is read-only. Click **Settings** to return to the save controls. In a small panel, scroll or use **Tab** to reach other controls.

## Other hunters and NPCs

Hunters wearing the same outfit can use their own native faces on your client. The manual sliders on **Expression**, preview time, and mirror apply to your hunter. On the tool tabs, use **Actor** to try changes on a teammate, NPC, or cutscene actor. Numbers distinguish duplicate names. Select the target again if the actor leaves or the game reloads their gear. These edits stay on your client.

When World Makeover equips an NPC with a compatible outfit, first check that the piece containing the face has loaded and the mesh is visible. The plugin reads that NPC's native face and matches a profile to the loaded model. Reverting the outfit releases the corresponding driver.

The plugin supports some humanoid and Felyne rigs. Mapping a Felyne face to a humanoid model is approximate. NPCs without usable facial joints stay neutral. Combined presets and other plugins can still control clothing or body keys if the plugin can identify and draw those meshes independently. When a single mesh combines the face and clothing, the plugin disables that type of control for the mesh.

Since 1.0.5, `npc002` and `npc2` both match NPC 2 in a combined preset. A regular NPC and a cutscene actor with that ID remain separate instances. Swapping a waist piece without keys leaves a combination on the arms active. If you replace the arms piece containing keys, check the target again.

**Which actor should I select in a cutscene?** Open **Advanced → Diagnostics** and click **Next**. In the cutscene titled *命运的遭遇* in Chinese, the regular Handler appears as **NPC 002** and the Handler by the ship's window as **Scene 002**. For the window shot, choose **Scene 002** and check its bindings and latest draw. Both actors and a hunter in the same outfit follow their own native faces. This scene was tested with World Makeover 1.0.2 and the Thermae set.

| Diagnostic status | What to check |
| --- | --- |
| **Native update** or **Holding** | The plugin has a pose. Values may stay constant while an actor is still, far away, or the game has paused pose updates. |
| **Loading** or **Waiting for face** | Wait for the outfit or area change to finish, then check whether the relevant piece is ready. |
| **Waiting for draw** | Move closer, bring the mesh into view, and check that Armor Variant Manager is showing it. |
| **No shape keys** or **Variant cache changed** | Check the active MOD3 and mesh. Reapply the outfit after an update. |
| **Unsupported rig** | The skeleton lacks enough facial information. The expression stays neutral. Each actor uses only its own face data. |

## Profiles and control files

The 19 built-in profiles group models by compatible key names. One profile can support several characters.

| Profile | Profile | Profile |
| --- | --- | --- |
| Shinano (信浓) | Airi (愛莉) | ARKit 52 |
| Chocolat / Plum / Lime | EKU | Kaguya (かぐや) |
| Karin (カリン) | Kipfel | Mafuyu (真冬) |
| Manuka / Kumaly / Rindo / Selestia | Maya (舞夜) | Milltina |
| MMD | Moko | nitco (ニトコ) |
| Repi | sairou (犀楼) | Mizuki (瑞希) |
| Endfield (终末地) | | |

**Endfield** For an ARKit-compatible model, automatic detection recommends the extended Endfield profile only if at least two of `ef_E`, `ef_I`, and `ef_U` match. Models with standard ARKit keys alone keep the ARKit profile. The dedicated vowel shapes leave room for smiles, frowns, and nose wrinkles. The automatic profile skips `ef_O` and additional `ef_Eye` expressions while keeping manual settings and the author's base values. Endfield characters with only MMD key names can use MMD.

**Name matching** The plugin handles common variations in capitalization, spaces, hyphens, underscores, some prefixes, and suffixes such as `_LOD0`. Automatic selection usually needs at least two matches the profile can drive. Synonyms and keys for different levels of detail may not all need to be active at once. If no profile fits, assign native signals to the keys you need.

Keep the original case when two channels differ only by capitalization. For example, Mizuki uses `Anger` and `anger` for different parts of the face.

**Mizuki** The original face key list can match 41 bindings. Forty follow expressions. You can preview the tongue key or bind it to a motion. Each eye has independent weights for blinking, smiling, half-closure, and lower-lid lift. If both upward gaze keys exist, the plugin drives only `up_____瞳_上`. It uses `瞳_上` when the first key is missing.

- If you saved MMD for this outfit, click **Auto detect** or select **Mizuki** manually. Check the result, then use **Advanced → Save**.
- Keep the original spelling and case when making a mod. `Anger_____怒__L` controls the left brow and `anger_____怒__L` controls the left eyelid. If you remove or rename keys, the panel shows the actual number of matches.

### Automatic upward gaze

Since 1.0.6, the soft limit of about 0.42 includes the model's base weight for looking up. If the author set a value at or above that limit, the plugin preserves it and adds no further upward movement. Small upward movements pass through unchanged. As the gaze rises, the movement gradually slows. Your hunter, teammates, and supported NPCs each use their own native gaze.

- Seventeen profiles bind upward pupil movement. Examples include Shinano's `eye_look_up`, Airi's `eye_up`, and Kaguya's `Iris_up_L` and `Iris_up_R`. The MMD key `上` raises the brows.
- In **Advanced**, bind a custom key to **Look up**, or use **Look up (L)** and **Look up (R)** separately. Manual previews start with the model's range. Click **Follow** to see automatic movement again.
- If you explicitly set an input range for an upward gaze signal with `signal` in `control.txt`, the plugin maps that signal linearly over your chosen range.

### Control file

**Optional author test.** Create `nativePC/plugins/WorldShapeKeys/control.txt` as UTF-8 without a byte order mark (BOM). In **Expression → Advanced**, set **Driver mode** to **Use original settings** and click **Follow** to release any manual override on the key you want to test.

This example closes and reopens the left eye in a repeating three-second loop.

```text
mode play
duration 3
frame 0 0 eye_close_L
frame 1 1 eye_close_L
frame 1.2 0 eye_close_L
frame 3 0 eye_close_L
```

| Command | Effect |
| --- | --- |
| `mode auto` | Follow native expressions. This is the default without a file. |
| `mode manual` and `weight 0.5 eye_close_L` | Write these on separate lines to hold the named key at a fixed weight. |
| `mode play`, `duration seconds`, `frame seconds weight key_name` | Loop in seconds. Each track interpolates linearly. Times must be unique within each key's track. |
| `mode motion` and `motion motion_id frame_number weight key_name` | Use the game's current motion ID and frame number. |
| `time 13` | Set the time for absolute keys. An explicit `time 0` also works. |
| `mode off` | Disable the driver. |

Use the original key names stored in the model. For absolute keys, playback advances at 24 frames per second in loop mode. Motion mode reads the native frame. A manual time in the panel takes priority. If no time is set, the plugin can use the time stored in the model.

To restore automatic expressions, replace the example with a single line containing `mode auto`, or close the game, move the test `control.txt` out of the folder, and restart.

## Settings, troubleshooting, and rollback

All paths in this table are relative to `nativePC/plugins/WorldShapeKeys/`. There is no need to create empty files in advance.

| Path | Contents |
| --- | --- |
| `profiles/<id>.txt` | Per-character settings in the development build |
| `profiles/_shared.txt` | Mode, linked totals, mesh selections and local compatibility records |
| `profiles.txt` | Original file for first-run migration and rollback |
| `ui.ini` | Panel and mirror themes, key name display, standalone language and weight slider range |
| `control.txt` | Optional control script |
| `presets/` | Personal combined presets |
| `user/names/` | Custom Chinese translations for key names |
| `runtime.log` | Log for the current session. Copy the relevant lines before restarting. |

**A mesh flickers or the face briefly turns black.** Check that you installed 1.2.4. If you can reproduce the issue, record the scene and motion, and save `nativePC/plugins/WorldShapeKeys/runtime.log` before the next launch. The `wmpBusyReuses` counter tracks how often the plugin reused a confirmed expression. It cannot tell you how many frames flickered.

**Expressions stop updating after outfit changes.** Keep the current runtime.log. When several characters share a scene, the plugin reserves space for your hunter. If a piece is still waiting, check `local_keys`, `local_denied` and `pool_waiting`. If you use SharpPluginLoader and keep seeing `check-length code=1414`, include the startup `near_pool` entry and plugin versions in your report.

**The panel keeps showing Retry or 0/0.** Check the installed build and look for `DX11 game swap` or `DX12 game queue` in the log to identify the active renderer. For `unsupported vertex heap` on older versions, update to 1.2.4. The plugin reads the actual vertex buffer type. You can leave the GPU settings and exported model unchanged. If retries continue, note the part and reason shown in the panel, save the current `runtime.log`, and say whether this happened at save selection, while trying on gear, or after entering a base.

**The panel will not open.** Look for `World ShapeKeySystem 1.2.4` in the log. If there is no log, check the loader, DLL location, and folder permissions. If you see `registered world.shapekeys`, open the panel through the Hub. For standalone use, check the latest `UI standalone` entry with a shortcut, such as `UI standalone Ctrl+F11 (OptiScaler)`.

**The panel opens but the face does not move.** Check the renderer, equipped mod, driver mode, and manual overrides in that order. Then open [Diagnostics](#other-hunters-and-npcs).

**Updating or rolling back.** Close the game and back up the old DLL, settings, presets, and translations. The ZIP leaves personal settings intact. To restore defaults, move the settings files out of the folder while the game is closed. To roll back, restore the previous DLL and its matching settings backup. **Keep the rest of `nativePC` and `plugins` intact.** Other mods share these folders.
