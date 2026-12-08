<p align="center">
  <img src="Resources/Icon128.png" width="96" alt="Model Constructor icon">
</p>

<h1 align="center">Model Constructor</h1>

<p align="center">
  Datasmith import and model preparation tools for Unreal Engine, for BIM and Twin Sync workflows.
</p>

<p align="center">
  <img alt="Version 1.2.0" src="https://img.shields.io/badge/version-1.2.0-2f6fde">
  <img alt="Unreal Engine 5.4 to 5.8" src="https://img.shields.io/badge/Unreal%20Engine-5.4%20to%205.8-313131">
  <img alt="License Apache 2.0" src="https://img.shields.io/badge/license-Apache%202.0-2f6fde">
  <img alt="Editor plugin" src="https://img.shields.io/badge/type-editor%20plugin-5a5a5a">
  <img alt="Windows" src="https://img.shields.io/badge/platform-Windows-0078d4">
</p>

---

Model Constructor imports a Datasmith file into its own folder and level, prepares it for Nanite, and lets you re-import or remove it later. It is built for building and infrastructure models exported to Datasmith from BIM and design tools, including scenes from Twin Sync Studio, where one model can hold thousands of meshes.

Imported models don't need this plugin. You can share, package or ship them without it.

![The Model Manager page: models grouped under coloured category headings on the left; on the right the selected model's level, template, translucent choice, source file and instancing verdict, a note that its source file is newer than the import, and the Re-import, Assess and Remove buttons](Docs/Images/page-overview.png)

## Contents

- [What it does](#what-it-does)
- [Requirements](#requirements)
- [Install](#install)
- [Quick start](#quick-start)
- [Templates](#templates)
- [What an import does](#what-an-import-does)
- [Nanite and glass](#nanite-and-glass)
- [Import times](#import-times)
- [Re-import and remove](#re-import-and-remove)
- [Twin Sync models](#twin-sync-models)
- [Python and Blueprint](#python-and-blueprint)
- [Documentation](#documentation)
- [Limitations](#limitations)
- [Support](#support)
- [License](#license)

## What it does

| | |
|---|---|
| **One folder and level per model** | Each import gets its own content folder and level, so models stay separate and can be streamed into a persistent level |
| **Nanite ready** | Turns on Nanite for every mesh and sets the build settings in one pass, with no Dataprep recipe to maintain |
| **Templates** | Four built-in templates cover common cases. Duplicate one to make your own, and commit it so your team imports the same way |
| **Collision** | One box per mesh for light models, or collision on the real surface for walkthroughs and measuring |
| **Materials and textures** | Caps texture size, keeps glass translucent or gives it a dithered masked copy that Nanite can draw, and marks materials for Nanite and for instanced meshes so packaged builds show them |
| **Large models** | Works in batches and waits for each one, so memory stays steady on models with tens of thousands of actors |
| **Model Manager** | Lists every model under your own categories, with its source file, template and level, flags a source file that is newer than the import, and assesses how much of a model could be instanced |
| **Re-import and remove** | Replace a model with a fresh import at the same paths, or delete it and only the assets its import made |
| **Results you can check** | Every stage reports what changed, what was already correct and how long it took, with warnings for anything worth a look |

## Requirements

| | |
|---|---|
| Unreal Engine | 5.4 to 5.8 |
| Platform | Windows |
| Engine plugins | Datasmith Content and Datasmith Importer. Model Constructor turns them on for you |
| Compiler | The plugin ships as source and is built for your engine version on first use. Install Visual Studio 2022 with the **Game development with C++** workload. Blueprint-only projects work too: the editor offers to build the plugin when you open the project |

## Install

Model Constructor works as a project plugin or as an engine plugin. Use one or the other, not both: two copies of the same plugin conflict.

### As a project plugin

Best for one project, or a team that shares the project in source control.

1. Close the editor.
2. Put the plugin in your project's `Plugins` folder:

   ```
   git clone https://github.com/Geomappit/ModelConstructor.git Plugins/ModelConstructor
   ```

   Or download the release zip and extract it so that `Plugins/ModelConstructor/ModelConstructor.uplugin` exists.
3. Open the `.uproject`. When the editor says modules are missing or were built with a different engine version, choose **Yes** to build them. In a C++ project you can build from your IDE instead.
4. Open the tool from the **Model Constructor** toolbar button, or **Tools > Model Constructor**.

### As an engine plugin

Best when you want the tool in every project on one engine install. An engine installed from the Epic Games Launcher does not build source plugins in its own folder, so build the plugin once per engine version, then copy the result in:

1. Build a packaged copy, replacing the engine and folder paths with your own:

   ```
   "C:\Program Files\Epic Games\UE_5.6\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin -Plugin="C:\Path\To\ModelConstructor\ModelConstructor.uplugin" -Package="C:\Temp\ModelConstructor_5.6" -TargetPlatforms=Win64
   ```

2. Copy the contents of `C:\Temp\ModelConstructor_5.6` to `C:\Program Files\Epic Games\UE_5.6\Engine\Plugins\Marketplace\ModelConstructor`.
3. In each project that should use it, open **Edit > Plugins**, find **Model Constructor**, tick **Enabled** and restart the editor.

Repeat for each engine version you use. With an engine built from source, you can put the plugin straight into `Engine/Plugins` and build the engine as usual.

The tool has four pages:

| Page | What it is for |
|---|---|
| Model Manager | Find a model, see where it came from, open its level, re-import it or remove it |
| Import | Choose a template, a file and a folder, then import |
| Settings | View, duplicate and edit templates, and the General options |
| Guide | How each page works, what every setting means, and examples |

## Quick start

1. Open the **Import** page and choose a template. If you're not sure, start with **Datasmith Model**. The line under it says what the template does.
2. Pick the `.udatasmith` file under **Source file**, and the folder for your models under **Destination**, for example `/Game/Models`.
3. Check the line above the **Import** button. It shows the folder the model will go into, or why it can't import yet.
4. Press **Import**. A progress window shows each stage and has a Cancel button.
5. When it's done, the results table lists what each stage did, with any warnings under it. Find the model later in **Model Manager**.

![The Import page after an import: the template, source file, destination and translucent choice at the top, then the results table listing each stage with what changed and how long it took](Docs/Images/page-import.png)

## Templates

A template holds the import, Nanite, collision, texture and material settings, and can also set the destination folder.

| Template | Use it for | Collision | Schedule materials |
|---|---|---|---|
| **Datasmith Model** | Design review, flythroughs, stills, clicking objects for details | One box per mesh | Not handled |
| **Datasmith Model with Collision** | Walkthroughs and measuring against the real surface | Real surface | Not handled |
| **Twin Sync Model** | Construction schedule playback | One box per mesh | Keep animating, opacity outputs connected |
| **Twin Sync Model with Collision** | Schedule playback with walkthroughs or measuring | Real surface, plus CPU access | Keep animating, opacity outputs connected |

Translucent materials are not part of a template. **Translucent** on the Import page and in the Re-import section chooses how glass is drawn:

| Choice | Glass | Nanite |
|---|---|---|
| **True translucency** (default) | Stays a translucent material | Off on meshes that use a translucent material, on for the rest |
| **Masked (dithered, on Nanite)** | Drawn with a masked, dithered copy of the material | On for every mesh |

- Built-in templates can't be changed. Select one on the **Settings** page and press **Duplicate** to make your own.
- Project templates are text files in `Config/ModelConstructor/Templates`. Commit that folder so everyone on the project imports the same way.
- Each model records the settings it was imported with, so a re-import can use them again.

![The Settings page: the template list on the left with the built-in and project templates, and a project template's Nanite, collision and material settings on the right with the collision choices open](Docs/Images/page-settings.png)

<details>
<summary><b>Default settings shared by all four templates</b></summary>

| Setting | Default | Why |
|---|---|---|
| Nanite | On | Draws dense building geometry quickly |
| Position Precision | 5 (about 0.3 mm) | A fixed step keeps neighbouring elements lined up |
| Preserve Area | On | Thin parts such as railings and mullions don't vanish at a distance |
| Fallback Percent Triangles | 0.2 | Size of the simple mesh used for ray tracing, platforms without Nanite and complex collision |
| Recompute Normals and Tangents | Off | Keeps the hard and soft edges from the design tool |
| Remove Degenerates | On | Drops zero-area triangles |
| Generate Lightmap UVs | Off | Only needed for baked lighting, and slows the import |
| Max Texture Size | 2048 | Textures with a larger source are capped |
| Virtual Texture Streaming | Off | Helps only with many large textures |
| Set Used With Nanite | On | Packaged builds draw the materials on Nanite meshes |
| Complex Collision Triangle Limit | 1,500,000 | Larger meshes get no collision and are listed |
| Navigation Triangle Limit | 150,000 | Larger meshes are left out of navigation |

Every setting is explained on the Guide page and in [the user guide](Docs/UserGuide.md).

</details>

## What an import does

| Stage | What happens |
|---|---|
| Prepare | Checks the file, disk space and memory, and offers to save open changes |
| Level | Creates `L_<Folder>` in the model folder |
| Import | Runs the Datasmith import into the model folder |
| Finish import builds | Waits for the import's builds and frees memory |
| Meshes | Collision, Nanite and build settings, then one rebuild per mesh, in batches |
| Texture | Caps texture size and sets virtual texture streaming, in batches |
| Material | Makes masked copies of translucent materials when Masked is chosen, sets the Nanite flag and matches sampler types, in batches |
| Finish pass builds | Waits for the last builds and says what it waited on, such as distance fields or shaders |
| Report | Counts assets and actors and adds warnings |
| Save | Saves the model folder in batches, then the scene and level |

Every pass checks before it changes anything, so running the passes again reports everything as already correct.

## Nanite and glass

Nanite draws opaque and masked materials only, so glass needs a decision. **Translucent** on the Import page, and in the Re-import section, makes it per model. The choice is recorded with the model and shown in its Model Manager details.

| | True translucency (default) | Masked (dithered, on Nanite) |
|---|---|---|
| Glass meshes | Left off Nanite and drawn in full by the engine | On Nanite with every other mesh |
| Materials | Not changed | Each translucent material and instance gets a masked copy, `<Material>_Dithered`, set as its Nanite Override Material. The original stays translucent |
| Look | Real glass | Dithered: grainy up close, settles at a distance |
| Use it when | Glass should look like glass. Right for most models | The model has a lot of glass geometry and frame rate matters more than clean glass |

The two captures below are the same model in the editor's Nanite overview. The small views show what Nanite draws.

| True translucency | Masked |
|---|---|
| ![A building in the Nanite overview with True translucency: the glass is clear in the main view and absent from the small Nanite views, which show only the frame and floors](Docs/Images/nanite-true-translucency.jpg) | ![The same building with Masked: the glass is dithered in the main view and appears as speckled panels in the small Nanite views](Docs/Images/nanite-masked.jpg) |
| The glass is missing from the Nanite views, because those meshes are off Nanite | The glass shows in the Nanite views as dithered panels |

To switch a model, re-import it with the other choice. After a switch back to True translucency, **More > Remove unused masked copies...** in Model Manager deletes the `_Dithered` copies that are no longer drawn. The report counts the masked copies each run made, reused and could not make.

## Import times

Import time depends on model size, mesh complexity and the template. As a guide, a medium-sized building takes 5 to 15 minutes the first time. Complex collision makes it longer.

- **Most of the time goes on meshes.** Building Nanite data and distance fields for the largest meshes takes the longest. Textures and materials are usually quick.
- **The second import of the same file is much faster.** The engine keeps built mesh, texture and shader data in its derived data cache, so a file it has seen before with the same settings mostly loads from there. A model that took 15 minutes the first time can take 3 or 4 the next. Changing a template setting that affects meshes makes the next import build from scratch again.
- **Large sites:** export in parts, for example one file per building or floor. Each part gets its own folder and level, and a persistent level can stream them together. If memory runs short, lower **Mesh Batch Size** under General.

## Re-import and remove

**Re-import** replaces a model with a fresh import of its source, in the same folder, with the same name and the level at the same path. Levels that stream the model level keep working. Actors you added to the model level yourself are lost, so keep your own actors in a separate level.

**Remove** deletes the model's folder and only the assets its import made. It refuses if anything else is in the folder or if anything outside it uses the model, and it lists every package before anything is deleted.

Both work on models imported with Model Constructor into their own level. A Datasmith scene imported another way can be adopted from **More > Adopt into Model Constructor...**, which lets it take a category and be removed here. Re-import stays unavailable for it.

![The Re-import section under the model details: source file, settings, the translucent choice and the line that names the folder to be replaced](Docs/Images/section-reimport.png)

![The More menu on a scene under Other imports, with Adopt into Model Constructor selected](Docs/Images/menu-adopt.png)

## Twin Sync models

The Twin Sync templates are for models from [Twin Sync Studio](https://graphl.tech/twin-sync-studio/) that play a construction schedule:

- Materials that call the schedule animation function keep showing and hiding elements as the schedule plays.
- When the schedule function has an Opacity Mask output, its Opacity output is connected to the material's Opacity and its Opacity Mask output to the material's Opacity Mask. The material then works as translucent and as masked with a dither, and no separate dither node is added. A function without an Opacity Mask output gets a dither node when Translucent is set to Masked.
- The report names the schedule plugin and its version, and says whether its function has the Opacity Mask output.
- The report includes an instancing assessment: how many actors repeat a mesh, and whether exporting with instancing on is worth it. Model Constructor does not instance actors itself.
- If schedule materials are found but the schedule actor did not come in, the report says so. That usually means the schedule plugin is not enabled in the project.

## Python and Blueprint

`UMCLibrary` exposes the same functions as the tool: import, apply and save templates, re-import, run the passes again, find models, adopt them, clear unused masked copies, and remove them. Re-import and remove need the fingerprint from their plan, so a script always reviews the change before it runs.

```python
import unreal

lib = unreal.MCLibrary
print(lib.get_template_names())
lib.apply_template("Datasmith Model", None)  # None: the Import page settings
```

The [user guide](Docs/UserGuide.md#python-and-blueprint) lists every function, with a re-import example. `Tests/smoke_test.py` runs an import, a second pass run, an assessment and a remove for both translucent choices on a file you give it.

## Documentation

- **Guide page:** inside the tool. How each page works, what every setting means, and examples.
- **[User guide](Docs/UserGuide.md):** the same detail as a document.
- **[Changelog](CHANGELOG.md):** what changed in each release.

![The Guide page inside the tool: a contents list on the left and the quick start and page descriptions on the right](Docs/Images/page-guide.png)

## Limitations

- Supports Unreal Engine 5.4 to 5.8 on Windows only. Mac and Linux have not been tested, so the plugin does not build on them.
- Editor only. Nothing from the plugin is needed or included in a packaged build.
- Imports `.udatasmith` files. Export from your design tool to Datasmith first.
- Files over about 1.9 GB are refused before the import starts. Export large sites in parts.
- Re-import and remove work only on models imported by Model Constructor into their own level.

## Support

Report problems or ask questions on the [issues page](https://github.com/Geomappit/ModelConstructor/issues). It helps to include:

- The engine version
- The results table from the run, or a screenshot of it
- The last lines of the Output Log, filtered to `LogModelConstructor`

Please open an issue to discuss a change before sending a pull request.

## License

Model Constructor is released under the [Apache License 2.0](LICENSE). See [NOTICE](NOTICE) for attribution.

You may use, change and redistribute it, including in commercial products and bundled with other plugins. When you redistribute it, keep the `LICENSE` and `NOTICE` files in the `ModelConstructor` folder, and mark any files you change.

The licence covers the source code and documentation. It does not grant rights to the GeoMappit or Model Constructor names and logos. Twin Sync Studio is a product of Graphl Technologies; its name and logo belong to their owner and are used only to show compatibility. Unreal Engine and Datasmith are trademarks of Epic Games, Inc. Model Constructor is not affiliated with or endorsed by Epic Games or Graphl Technologies.

---

<p align="center">
  Made by <a href="https://geomappit.com/">GeoMappit</a>
</p>
