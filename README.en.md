[简体中文](README.md) · **English**

# Shape Key System for Monster Hunter: World / Iceborne

Give your modded character the same blinks, mouth movements, and gaze as your hunter. Shape Key System maps the game's facial movements to shape keys in a compatible model. You can also adjust a single key by hand and watch the result in a separate face mirror.

**Version 1.3.0** · [Download the plugin](https://github.com/moon135246/ShapeKeySystem-World/releases/download/v1.3.0/ShapeKeySystem-World-v1.3.0.zip) · [Release notes and checksum](https://github.com/moon135246/ShapeKeySystem-World/releases/latest) · [User guide](发布/User-Guide.en.md)

[Install and open](#1-install-and-open-the-plugin) · [Try a blink](#2-try-a-blink) · [FAQ](#4-frequently-asked-questions) · [Mod authors](#for-mod-authors) · [Release history](#release-history)

**New in 1.3.0 · Character profiles** Save separate TXT files, share strengths or current mesh settings, and import individual profiles. The plugin backs up and migrates legacy settings on first launch. The 19 named profiles start at 80% mouth and 50% lip corners. If any old strength differs from 100%, the entire set of six stays intact. **Reset all gains** affects only the current profile. [Panel controls and rollback](发布/User-Guide.en.md#save-and-share-a-character-profile) · [Offline validation](docs/VALIDATION.md)

**Share your preferred slider scale with AVM** Choose a scale in **Expression → Advanced → Range** or **Shape keys → More → Preferred scale** in a compatible version of Armor Variant Manager (AVM). When AVM shows **Synced with SKS**, either panel updates the other. The current weight stays the same. [How to use it](发布/User-Guide.en.md#share-a-scale-with-avm)

**Extended shape key range** Sliders default to 0–1. When a MOD3 initial value or typed weight falls outside the selected range, only that slider widens temporarily. Custom limits set by the author still apply. Choose **Expression → Advanced → Range** to keep −1 to 2 or −10 to 10 across sliders. Group strength, rules and animations also accept negative values and values above 1. The first manual edit outside 0–1 shows a notice once per game session. If a wider eye still has a gap at full closure, automatic blinks can extend up to 1.5. Other automatic expressions keep their existing limits. Existing models work without re-export. [Preview and save](发布/User-Guide.en.md#extended-shape-key-range)

**Adaptive expression correction** Automatic expressions adapt to the face in each outfit. Blinks and smiles are evaluated together to reduce clipping around the eyelids. The plugin also checks the lips, teeth and brows. NPCs and other hunters keep their own expressions while sharing reusable geometry data. [Settings and limitations](发布/User-Guide.en.md#adaptive-expression-correction)

**DX11 and DX12** One package supports both. The plugin follows the game's renderer setting. Restart the game after changing the DirectX 12 option. Keep your existing models and presets. [Test coverage and log entries (Chinese)](docs/VALIDATION.md#114--dx11)

**Switch to English** Open the panel and click **English** next to the globe in the title bar. If World Plugin Hub manages the language, use the Hub switch. The panel and mirror follow the Hub, and the plugin remembers your standalone preference separately. Older Hub versions keep the button on the plugin page.

**MHW DLSS compatibility** Version 1.1.4 fixed repeated `1414` errors that could delay shape keys for actors in the same scene after the upscaler started. With MHW DLSS 0.40.0, the initial wait can still take about two minutes. [Test coverage (Chinese)](docs/VALIDATION.md)

**Mesh flicker** Version 1.1.3 fixed a case where meshes flickered or a face briefly turned black while World Makeover updated an expression. Existing models work without re-exporting. [In-game tests and offline comparisons (Chinese)](docs/VALIDATION.md)

**Editable starting weights** The plugin respects the model author's starting values. Even if Armor Variant Manager sets a key to 1, you can move it to 0 or a fractional value on the **Expression** tab. Set a new value in Armor Variant Manager to give it control again.

**Vertex buffer compatibility** If an older version keeps showing **Retry** for a piece of gear and the log says `unsupported vertex heap`, update to 1.3.0. You can use the same mod across GPUs. [Tested configurations (Chinese)](docs/VALIDATION.md)

**Separate face models** Outfits with their own faces, such as Claire or Ryu, can carry shape keys in the face MOD3. The panel lists **Face** and **Head** separately. The plugin calibrates each eye independently. [Model requirements](#separate-face-models)

**Expression strength** Under **Expression → Advanced**, adjust blinking, brows, eye opening and squinting, gaze, mouth shapes, and lip corners separately. For example, raise **Mouth** to make speech more pronounced without changing the smile. [Adjust and save strengths](发布/User-Guide.en.md#adjust-expression-strength)

**Endfield** The extended ARKit profile recognizes models with dedicated vowel keys. Offline mapping tests passed. The final appearance of a finished mod still needs in-game verification. [Test coverage (Chinese)](docs/VALIDATION.md)

**Mizuki** With the original key names, the plugin can match 41 bindings. Blinks, smiling eyes, brows, four gaze directions, and five vowel shapes follow the game. You can preview the tongue key or bind it to a motion. [Profile details](发布/User-Guide.en.md#profiles-and-control-files)

**Linked keys** Relative keys with the same name on one actor's outfit share a row. Move the master slider to adjust the face, eyes, and shadow together, or expand the row to edit one mesh. [Linking and saving keys](发布/User-Guide.en.md#link-keys-with-the-same-name) · [Preset format (Chinese)](sdk/组合编辑.md#同名键合并)

Use **Sculpt** to choose an actor, search by original name, Chinese translation, or alias, and try a few values. Use **Key groups** to combine them. Other tabs let you set conditions, edit animations, map drivers, connect facial tracking, and manage presets. See the [preset examples and editor reference](sdk/组合编辑.md) and [plugin API guide](sdk/接入说明.md), both in Chinese.

**Requirements** Windows x64, the Steam edition of Monster Hunter: World / Iceborne 15.23.00 (build 421810), and Stracker's Loader with its prerequisites.

> **You need a compatible appearance mod.** Version 1.3.0 reads MHWKEYS v1 models. For normals that change with expressions, the author needs to supply a [MHWKEYS v2 model with dynamic normals (Chinese)](docs/MHWKEYS.md). Both the game and the mirror use that data. Appearance mods, the Blender add-on, the face capture bridge, and sample recordings are separate downloads.

<p align="center">
  <img src="docs/images/panel-en.png" width="62%" alt="English Expression tab in the Hub with eyeBlinkLeft selected">
  <img src="docs/images/mirror-en.png" width="35%" alt="Face mirror showing the hunter from the front in Free mode">
</p>

<p align="center"><sub>The panel shows the Direwolf sample with ARKit 52. The mirror shows the Thermae set in a separate preview with automatic expressions enabled.</sub></p>

## For players

### 1. Install and open the plugin

1. Install Stracker's Loader and its prerequisites for your game version. The plugin detects the renderer automatically.
2. Close the game. Extract **ShapeKeySystem-World-v1.3.0.zip** and merge its `nativePC` folder into the folder containing `MonsterHunterWorld.exe`. Check that you now have `nativePC/plugins/WorldShapeKeys.dll`.
3. Follow the appearance mod author's instructions and equip the required pieces. Watch the face in the save selection preview or after entering a base. With a built-in profile, automatic expressions usually work without opening the panel or saving anything.

| Setup | Open or close the panel |
| --- | --- |
| Standalone | Press **PgDn** (Page Down) with the game in focus. The panel tries **Ctrl+F11** first if OptiScaler uses PgDn. Check the `UI standalone` entry in `runtime.log` for the active shortcut. |
| [World Plugin Hub](https://github.com/moon135246/WorldPluginHub) | Press **Home** or **F9**, then select **Shape Key System**. If you changed the Hub shortcut, use your assigned key. |

The Hub is optional. When connected, it handles the shortcut and the plugin stops listening for PgDn and F8. Choose the versioned plugin ZIP for installation. GitHub's **Source code** downloads are for building the plugin.

### 2. Try a blink

The plugin calibrates eyelid movement to your hunter's eye shape. Watch a natural blink at 100% before adjusting [blink strength](发布/User-Guide.en.md#blink-strength).

1. Check the outfit, mesh, and set ID under **Gear**. The profile selector is labeled **Profile** or **Rig**, depending on the layout. If the profile looks wrong, click **Auto detect** or choose the profile yourself.
2. Click **Face mirror** and select **Face**. Left-drag to rotate, right-drag to pan, scroll to zoom, and double-click to reset. Try **Torso** or **Full** for a wider view. The up arrow at the top right hides the tools.
3. On **Expression**, click the eyes in the drawing. For Shinano, search for `eye_close_L` or `左眼`, select the left-eye closure key, and drag its slider to the right. Watch the character's left eye. With the ARKit 52 example above, use `eyeBlinkLeft`.
4. Click **Follow** to return control to the previous driver. Click the eyes again to clear the filter. To keep a custom binding or manual value, use **Advanced → Save**.

### 3. Edit more than one key

- With permission from its authors, the plugin includes the [Chinese key-name dictionary from the RE project](THIRD_PARTY_NOTICES.md). You can use it without REFramework. The [name display selector](发布/User-Guide.en.md#interface-language) works independently of the interface language.
- In **Sculpt → Actor**, choose **My hunter**, a teammate, or an NPC. Each entry shows the actor's name, gear with shape keys, and key count. Hover over an entry to see its ID and instance details.
- Adjust a few keys in **Sculpt**, click **Add trial keys**, and edit them under **Key groups**. Preview the result, then save it in **Presets**. You can also load [example presets](sdk/examples/).
- **Capture** needs an external input source. See the [setup instructions (Chinese)](sdk/组合编辑.md#面捕自动匹配).

![The Actor list on the Sculpt tab with Pub Resource Manager selected and 489 keys for each actor](docs/images/roles-en.png)

This sample roster shows your hunter and five NPCs wearing the Thermae set. Selecting **Pub Resource Manager** changes whose keys you edit. The mirror still shows your hunter.

### 4. Frequently asked questions

**Why is the panel open but the key list empty?**

Check that you installed the variant the author marked as supporting shape keys. Look for an extra `nativePC` folder inside `nativePC`. Check which MOD3 the game actually loads, whether another mod overwrote it, whether you equipped the piece containing the face, and whether the mesh is visible. In the Thermae example, the face is on the `Fox_2_Face` mesh in the arms model.

**Why do I see 501 entries, 489 keys, and only 42 bindings for the Thermae set?**

The 501 entries include 12 group headings. **Actor** counts the remaining 489 keys. The Shinano profile can drive 42 of them automatically. Authors can reserve others for manual previews or specific motions. Counts vary by model.

**Does it work for teammates and NPCs?**

Yes. Each hunter in the scene can have independent expressions on your client. When World Makeover equips an NPC with a compatible outfit, the plugin reads the native face of each regular NPC and cutscene actor separately. They can share an ID, or wear the same outfit as the hunter, and still have different expressions. Unsupported rigs stay neutral. **Expression** and the mirror use your hunter. Other tools let you select an actor for a local preview. Other players do not see your edits.

**What does Mixed mean in Free mode?**

The mirror renders each visible mesh separately. **Mixed** means that some meshes need a generic material. **Generic** means that all of them do. You can rotate and zoom in either case. The mirror approximates some dynamic effects, so check the main game view for the final appearance.

**How do I upgrade or uninstall?**

Close the game, back up settings, profiles and presets, then replace the DLL and bundled documents. Packages omit personal settings. Keep `profiles.txt` when upgrading from 1.2.4. After migration, keep the original, its backup and the `profiles/` directory together. See [migration and rollback](发布/User-Guide.en.md#automatic-migration-and-rollback) and [linked keys](发布/User-Guide.en.md#link-keys-with-the-same-name).

To disable the plugin, move `nativePC/plugins/WorldShapeKeys.dll` out of the game folder. You can keep the settings directory as a separate backup. See the [user guide](发布/User-Guide.en.md) for configuration, mirror controls, and troubleshooting.

## For mod authors

> **Keep the base expression.** Export a smile key at 0.3 and it stays at 0.3 when the face is relaxed. A half-strength smile brings it to 0.65. If the model already stores the base weights, you can keep the existing export. [How base weights combine with expressions (Chinese)](docs/MHWKEYS.md#基础捏脸与自动表情)

- Prepare a MOD3 v237 with MHWKEYS v1 or v2. Check the final mesh order, vertex counts, indices, and key names. The plugin supports relative and absolute keys, masks, and sparse vertex offsets. [Model format and validation (Chinese)](docs/MHWKEYS.md)
- Test a single key in game, then pick a profile and check both eyes, mouth shapes, and gaze. The 19 built-in profiles include Endfield, Mizuki, Shinano, Airi, Manuka, Maya, ARKit 52, and MMD. See [profiles and control files](发布/User-Guide.en.md#profiles-and-control-files) for the full list and examples of time- and motion-based control.
- The appearance mod and plugin can update independently. In your mod description, list the outfit, required pieces, recommended profile, and [latest release](https://github.com/moon135246/ShapeKeySystem-World/releases/latest). Leave players' personal settings intact.

## Separate face models

A face MOD3 can carry MHWKEYS directly for your hunter or a teammate. The panel shows **Face model**, the actual file name, and the mesh. Keys on the face appear under **Face**, while helmet keys appear under **Head**. Both can be active together. A helmet redirected to the face slot by HelmFace appears only once.

For a dedicated face, the plugin calibrates each eye using the distance between the eyelids at rest. Keep the original face path, for example `nativePC/pl/f_face/face004/mod/f_face004.mod3`. Regular hunters still use their character creation data for calibration.

The game continues to skin stock faces without shape keys. The plugin can read their expressions to drive other pieces. The mirror can only preview models available locally. The mod author handles hair, seams, and skin weights on a replacement face. [Test coverage (Chinese)](docs/VALIDATION.md)

## Release history

| Version | Date | Changes |
| --- | --- | --- |
| **1.3.0** | 2027-01-02 | Save and share individual profiles, migrate previous settings and reset all six strengths. New mouth and lip corner defaults. |
| **1.2.4** | 2027-01-01 | Share the preferred slider scale with compatible versions of AVM. |
| **1.2.3** | 2027-01-01 | Added extended weights, temporary slider expansion and extra blink travel for enlarged eyes. |
| **1.2.2** | 2026-12-28 | Added adaptive expression correction, reduced repeated work in crowded scenes and restored shape keys on affected World Makeover fallback models. |
| **1.2.1** | 2026-12-28 | Improved texture loading, shadows and highlights in the mirror. Reduced stalls when reopening the panel and repeated work on idle faces. |
| **1.2.0** | 2026-12-27 | Improved outfit changes around NPCs, vertex memory use, and mirror previews for complex gear. Improved compatibility with SharpPluginLoader and OptiScaler. |
| **1.1.4** | 2026-12-26 | Added DX11, Chinese and English interfaces, and Hub language sync. Improved MHW DLSS startup compatibility and fixed repeated `1414` errors. |
| **1.1.3** | 2026-12-24 | Fixed mesh flicker and brief black faces during World Makeover expression updates. |
| **1.1.2** | 2026-12-24 | Fixed weights snapping back when switching between the panel and Armor Variant Manager, and flicker when pieces without shape keys refreshed. |
| **1.1.1** | 2026-12-22 | Fixed gear getting stuck on **Retry** on some GPUs and the mirror stalling on empty placeholder meshes. Improved failure messages and reduced log noise. |
| **1.1.0** | 2026-12-21 | Added separate face models, regional strengths, and Endfield. Improved key matching and recovery after cutscenes. Reduced the cost of plugin queries. |
| **1.0.9** | 2026-12-21 | Fixed DX12 device detection with MHWSS and a save selection window read during shutdown. |
| **1.0.8** | 2026-12-20 | Added Mizuki and linked keys with matching names. Improved mirror readings for Mizuki and Shinano. |
| **1.0.7** | 2026-12-20 | Added eye calibration, blink strength, left and right peak readings, and support for helmets redirected to the face slot. |
| **1.0.6** | 2026-12-19 | Preserved base weights during automatic expressions, accounted for existing upward gaze, and showed the actual key values in the panel and mirror. |
| **1.0.5** | 2026-12-16 | Kept NPC weights when swapping pieces without keys. Made `npc002` and `npc2` equivalent. Exposed gear control status to plugins when face input is unavailable. |
| **1.0.4** | 2026-12-16 | Added tabs, Chinese key names, an actor list, combined presets, face capture, plugin APIs, and dynamic normals. Fixed large outfits losing expressions on return to save selection. |
| **1.0.3** | 2026-12-15 | Fixed Free mode falling back for the entire model after an outfit change. Expanded native material and texture support and added material status labels. |
| **1.0.2** | 2026-12-14 | Restored expressions on some cutscene NPCs after outfit changes. Diagnostics now distinguish regular NPCs and cutscene actors with the same ID. |
| **1.0.1** | 2026-12-14 | Adjusted automatic upward gaze for 16 profiles while keeping independent control of each eye and the full manual preview range. |
| **1.0.0** | 2026-12-13 | First public release with automatic expressions, individual key previews, profiles, a separate mirror, multiple actors, and optional Hub integration. The standalone shortcut changed to **PgDn** the same day. |

[Full changelog (Chinese)](CHANGELOG.md)

## Credits

Thanks to the [Dimcirui / ShapeKeySystem](https://github.com/Dimcirui/ShapeKeySystem) team for the RE Engine profile references and to [ArmorVariantManager](https://github.com/Monkeysama/ArmorVariantManager) for the full-body preview design. The World edition runs on MT Framework. Related projects include [Armor Variant Manager for World](https://github.com/moon135246/ArmorVariantManager-World) and [World Plugin Hub](https://github.com/moon135246/WorldPluginHub).

## Development and support

- [Build and package](docs/BUILD.md) · [Code overview](docs/ARCHITECTURE.md) · [Test coverage](docs/VALIDATION.md) (Chinese) · [Per-file SHA-256 checksums](发布/SHA256.txt)
- When [reporting an issue](https://github.com/moon135246/ShapeKeySystem-World/issues), include the game and plugin versions, outfit ID, mesh name, and steps to reproduce. Redact local paths, character names, and account details from logs.
- **明月别枝(moon)** licenses the original code and documentation under [GPL-3.0-only](LICENSE). See [license details](LICENSE_STATUS.md) and [third-party notices](THIRD_PARTY_NOTICES.md) for artwork, compatibility data, and dependencies.
