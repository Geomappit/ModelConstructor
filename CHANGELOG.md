# Changelog

Notable changes to Model Constructor, newest first. Version numbers follow [Semantic Versioning](https://semver.org/).

## 1.2.0 - 2026-12-08

- **Translucent materials** are now a choice on the Import page and in the Re-import section, recorded with the model. It replaces the template option Convert Translucent To Masked With Dither.
  - **True translucency** (default): glass stays translucent. Meshes that use a translucent material are left off Nanite so the engine draws them in full; every other mesh uses Nanite.
  - **Masked (dithered, on Nanite)**: every mesh uses Nanite. Each translucent material and instance gets a masked copy named `<Material>_Dithered`, set as its Nanite Override Material. The original is no longer changed to Masked, so it still draws as glass on anything off Nanite.
- **Instances keep their own values:** a translucent instance gets its own masked copy, so glass with its own opacity no longer draws with its parent's value on Nanite. Parent materials outside the model folder are still never edited.
- **Report:** states the choice and how many meshes it affected. Meshes off Nanite by choice are a note, not a warning. A parent outside the folder is checked through its Nanite Override Material, which removes two false warnings on Twin Sync models. The assessment no longer says translucent parts show the default material.
- **Panels:** the bars between panels stop before a panel is hidden. Wrapped text widens again after a page has been narrow. Single-line labels end in an ellipsis when they do not fit.
- **Model Manager:** a **Show source file** button opens the source file's folder in the system file browser. Scenes that were not imported with Model Constructor are grouped under **Other imports**, which starts folded. The button row wraps on a narrow panel.
- **Model name** is ticked by default and filled in from the file you pick. An empty name uses the file name instead of stopping the import.
- **Assessment:** the translucent geometry section gives triangle counts for the model and for its fully translucent meshes.
- **Remove and Re-import** accept a `<Material>_Dithered` copy made by a later pass run, for example `UMCLibrary.RunPasses` with Masked on an existing model. Before, the copy was reported as not created by the import and blocked both.
- **Masked copies in the report:** with Masked, the report has a line with how many copies the run made, reused from an earlier run and could not make.
- **Model Manager details** show the translucent choice the model was last imported with.
- **More > Remove unused masked copies...** deletes the `_Dithered` copies of a model that is now in True translucency and takes them off the materials they were made for. It refuses while a translucent mesh of the model is on Nanite.
- **More > Adopt into Model Constructor...** records a scene from Other imports as a model, so it can be given a category and removed. Re-import stays unavailable for it.
- `UMCLibrary` adds `RemoveUnusedMaskedCopies` and `AdoptModel`, and `FMCSceneEntry` adds `TranslucentMode`.
- **Smoke test:** `Tests/smoke_test.py` runs an import, a second pass run, an assessment and a remove for both translucent choices.
- **Unreal Engine 5.7 and 5.8:** the plugin builds again. Nanite settings are read and written through the engine's accessors, and Preserve Area sets the Shape Preservation option that replaced it in 5.7. Turning it off keeps a Voxelize choice made on the mesh.
- `UMCSettings` replaces `bConvertTranslucentToMaskedWithDither` with `TranslucentHandling`, so scripts that set the old property need the new one.
- Saved settings and models recorded with the old option are read as Masked when it was on, and True translucency otherwise.

Rebuild the plugin after updating: this version changes settings and adds source files. A model converted in place by an earlier version keeps its masked materials until it is re-imported.

## 1.1.0 - 2026-12-05

- **Schedule opacity outputs:** when the schedule function has an Opacity Mask output, its Opacity and Opacity Mask outputs are connected to the material, so one material works as translucent and as masked with a dither. No dither node is added behind such a function.
- **Twin Sync templates** now leave Convert Translucent To Masked With Dither off, because the function supplies the dither. The option remains for other templates and for older schedule functions.
- **Schedule plugin check:** the report and the Settings page name the enabled schedule plugin, its version and whether its function has the Opacity Mask output.
- **Instancing assessment:** a read-only report of how many actors repeat a mesh, how many actors instancing would leave, and which meshes mix opaque and translucent parts. Runs in the import report and from **Assess instancing...** in Model Manager. Nothing in the model is changed.
- **Instanced materials:** materials used by instanced actors are marked Used With Instanced Static Meshes, and the instanced actor tag is counted in the report.
- **Model Manager:** the list refreshes whenever the page opens, shows Name, Updated and Category, and groups models under coloured category headings. An icon marks a model whose source file is newer than its import.
- **Settings page:** each description sits under its setting's name and wraps with the panel, and General has its own coloured card.
- `UMCLibrary` adds `AssessModel` and `SetModelCategory`.

Rebuild the plugin after updating: this version adds settings and source files.

## 1.0.0 - 2026-10-27

First public release. Supports Unreal Engine 5.4 to 5.8 on Windows, as a project plugin or an engine plugin.

- **Import page:** import a `.udatasmith` file into its own content folder and level with a chosen template. A progress window shows each stage, and the results table lists what changed, what was already correct and how long each stage took.
- **Templates:** four built-in templates, Datasmith Model, Datasmith Model with Collision, Twin Sync Model and Twin Sync Model with Collision. Duplicate one to make a project template, saved in `Config/ModelConstructor/Templates` so a team can share it.
- **Nanite and mesh build settings** applied in batches, with a triangle budget per batch so memory stays steady on large models.
- **Collision:** one box per mesh, or complex collision on the real surface, with limits for very large meshes and for navigation.
- **Textures and materials:** texture size cap, optional virtual texture streaming, translucent materials converted to a dithered mask, and materials marked for use with Nanite.
- **Twin Sync models:** materials that drive schedule animation keep animating, and the report warns when the schedule actor is missing.
- **Model Manager:** lists every Datasmith scene in the project with its folder, level, source file and template, and notes when the source file has changed or moved.
- **Re-import and remove:** replace a model at the same paths, or delete only the assets its import made, after a plan that lists every affected package.
- **Guide page** inside the tool, and a [user guide](Docs/UserGuide.md).
- **Python and Blueprint** access through `UMCLibrary`.
