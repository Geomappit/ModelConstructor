# Changelog

Notable changes to Model Constructor, newest first. Version numbers follow [Semantic Versioning](https://semver.org/).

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
