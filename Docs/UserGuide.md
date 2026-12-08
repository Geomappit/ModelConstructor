# Model Constructor user guide

Model Constructor 1.2.0, an editor plugin for Unreal Engine 5.4 to 5.8. It imports a Datasmith file into its own content folder and level, prepares it for Nanite, and lets you re-import or remove it later. For an overview, see the [README](../README.md).

Imported models do not depend on this plugin. You can disable or remove it and the models still open and package.

## Setup

1. Copy the `ModelConstructor` folder into your project's `Plugins` folder.
2. Make sure the Datasmith Content and Datasmith Importer plugins can be enabled. Model Constructor enables them for you.
3. Open the project and choose **Yes** when the editor offers to build the missing modules, or build from your IDE. This needs Visual Studio 2022 with the C++ workload, and works in Blueprint-only projects too.
4. Open the tool from the toolbar button **Model Constructor**, or from **Tools > Model Constructor**.

To use it in every project on one engine install instead, install it as an engine plugin. The [README](../README.md#as-an-engine-plugin) has the steps. Keep only one copy: a project copy and an engine copy of the same plugin conflict.

The tool has four pages, left to right:

| Page | What it is for |
|---|---|
| Model Manager | Find a model, see where it came from, open its level, re-import it or remove it |
| Import | Choose a template, a file and a folder, then import |
| Settings | View, duplicate and edit templates, and the General options |
| Guide | How each page works, what every setting means, examples, and links |

## Templates

A template holds the settings that decide how a model is processed: import options, Nanite, collision, textures and materials. It can also set the destination folder. Every import uses a template exactly as it is saved on the Settings page.

| Template | Collision | Schedule materials | CPU access |
|---|---|---|---|
| Datasmith Model | Simple Box: one box per mesh | Not handled | Off |
| Datasmith Model with Collision | Complex: traces hit the real surface | Not handled | Off |
| Twin Sync Model | Simple Box: one box per mesh | Keep animating, opacity outputs connected | Off |
| Twin Sync Model with Collision | Complex: traces hit the real surface | Keep animating, opacity outputs connected | On |

The Twin Sync templates are for models from [Twin Sync Studio](https://graphl.tech/twin-sync-studio/) that play a construction schedule.

- Built-in templates can't be changed. Select one on the Settings page and press **Duplicate** to make your own.
- Changes are kept on a copy until you press **Save changes**. **Revert** goes back to the saved version. You're asked before leaving a template with unsaved changes.
- Each setting has a short description beside it. Hover over the name or the description for more.
- Tick **Destination** on a project template to make it import into a set folder.
- Project templates are text files in `Config/ModelConstructor/Templates`. Commit them to share with your team, or copy them to another project and choose **More > Reload templates**.
- Each model records the settings and template it was imported with. Model Manager shows the template, and re-import can reuse the settings.

### General

**General**, at the top of the Settings list, is not a template. It holds the options that apply to every import, whichever template you choose: what happens when the model folder already exists, whether each model gets its own level, what happens when the run finishes, saving, and batch sizes. These are saved per user, per project.

| Setting | Default | Notes |
|---|---|---|
| Create Level Beside Model | On | Each model gets `L_<Folder>` in its folder. Needed for re-import |
| When The Run Finishes | Return to previous level | Or Open the model level |
| Save After Import | On | Remove and re-import need a saved import |
| Mesh Batch Size | 128 | Lower it if memory runs short |
| Texture and Material Batch Size | 32 | Lower them if memory runs short |

### Collision

- **Simple Box** is the lightest. Traces hit a box around each mesh, not its surface, and no triangle collision is built.
- **Complex** uses the mesh surface. With Nanite on, that is the fallback mesh, so **Fallback Percent Triangles** sets how detailed the collision is. Meshes over **Complex Collision Triangle Limit** (default 1,500,000) get no collision and are listed. Meshes over **Navigation Triangle Limit** (default 150,000) are left out of navigation.
- Traces against complex collision do not need CPU access. CPU access is for runtime code that reads mesh vertices, and it adds memory to every mesh.
- On schedule models, hidden elements still have their collision unless your schedule code turns it off.

![The Settings page, with the template list and the selected template's settings](Images/page-settings.png)

## Import a model

1. **Template:** choose one. The line under it says what it does. **Edit...** opens it on the Settings page.
2. **Source file:** pick a `.udatasmith` file.
3. **Destination:** the content folder that holds your models, for example `/Game/Models`.
4. **Model name:** ticked by default and filled in from the file you pick. Change it to name the model yourself. Untick it, or leave it empty, to use the file name. The folder uses the name with spaces and symbols replaced by underscores.
5. **Translucent:** how glass is drawn. See [Translucent materials](#translucent-materials). The choice is kept for the next import and is not part of the template.
6. Check the line above the **Import** button. It shows the folder the import will create, or why it can't run.
7. Press **Import**. A progress window shows each stage, and you can cancel it.

When the import finishes, the stage table shows what each stage did and the warnings box under it lists anything worth checking. Collision Mode None is a choice, so the meshes it affects are only counted in the Output Log, not listed as warnings.

![The Import page after an import, with the results table for each stage](Images/page-import.png)

### What the import does

| Stage | What happens |
|---|---|
| Prepare | Checks the file, disk space and memory, and offers to save open changes |
| Level | Creates `L_<Folder>` in the model folder |
| Import | Runs the Datasmith import into the model folder |
| Finish import builds | Waits for the import's builds, clears its undo history and frees memory. The detail says what it waited on, such as distance fields |
| Meshes | One pass per mesh: collision, Nanite and build settings, then one rebuild in batches |
| Texture | Caps texture size and sets virtual texture streaming, in batches |
| Material | Connects the schedule function's opacity outputs, makes masked copies of translucent materials when Masked is chosen, sets the Nanite and instanced mesh flags and matches sampler types to the textures, in batches |
| Finish pass builds | Waits for the last mesh, texture, distance field, mesh card and shader builds, and says how long each took |
| Report | Counts assets and actors and adds warnings |
| Save | Saves the model folder in batches, then the scene, then the level once |

Every pass checks before it changes anything, so running the passes again reports everything as already OK.

### Large models

The run is built not to hold too much in memory at once:

- Meshes rebuild in batches, by count and by triangle total, and each batch finishes before the next starts. Very large meshes build on their own.
- Textures and materials change in batches and wait for their builds.
- The model's actors are taken out of the renderer, physics and navigation while the passes run, and put back once. Viewports stop redrawing in real time during the run.
- Packages save in batches, and each batch is written to the Output Log, so a log shows where a save stopped.
- Before importing, the tool refuses a `.udatasmith` over about 1.9 GB (Datasmith cannot load a scene description that large) and warns from 1 GB, or when disk space or memory looks short.

Batch sizes are under **General** on the Settings page. Lower them if memory runs short.

If the editor closes during a run, the Import page shows which run and stage it was on the next time you open the tool.

### Schedule animation

Schedule Animation Support only acts when a material calls the schedule animation function. Those materials keep showing and hiding elements as the schedule plays. When such materials are found, the report warns if the schedule actor did not come in, which usually means the schedule plugin is not enabled in the project.

**Connect Schedule Opacity Outputs** acts when the schedule function has an Opacity Mask output. Its Opacity output is connected to the material's Opacity and its Opacity Mask output to the material's Opacity Mask, where those inputs are free. The material then works as a translucent material and as a masked, dithered one, and no separate dither node is added. A material whose Opacity Mask is already driven by something else is left alone and listed. The report names the schedule plugin, its version and whether its function has the output.

A schedule function without an Opacity Mask output gets a dither node on its Opacity output when **Translucent** is set to Masked.

### Instancing assessment

**Assess Instancing** adds a read-only assessment to the report, and **Assess instancing...** in Model Manager runs it for any model. It groups mesh components that share a mesh, materials, tags, shadow and collision settings, and reports how many could be instanced, how many actors that would leave, and a verdict against **Instancing Worthwhile Percent**. Components already instanced, merged into clusters by the export, moved by the schedule, or holding their own vertex colours are not candidates. It also counts meshes that mix opaque and translucent parts. Nothing in the model is changed: to act on it, export with instancing on.

### Textures and materials

- **Max Texture Size** caps only textures whose source is larger. 0 turns the cap off.
- **Virtual Texture Streaming** is off by default. It helps when a model has many large textures, such as 4K to 8K or UDIM sets, and does little for typical building models with a few textures at 2048 or less. A virtual texture needs a virtual sampler in every material that uses it, so the pass switches textures and the samplers in the model's own materials together. Textures that a material outside the model folder also uses are left as they are and listed. The project needs virtual textures turned on.
- **Set Used With Instanced Static Meshes** marks the model's materials that an instanced actor uses, so packaged builds draw them. Parent materials outside the folder are listed instead.
- **Set Used With Nanite** marks the model's materials so packaged builds draw them on Nanite meshes. Parent materials outside the folder are not changed; the report lists any that are missing the flag.

### Translucent materials

Nanite draws opaque and masked materials only. **Translucent** on the Import page and in the Re-import section chooses what happens to glass and other translucent materials. It is recorded with the model.

| Choice | What the import does | Use it when |
|---|---|---|
| **True translucency** (default) | Leaves every mesh that uses a translucent material off Nanite, so the engine draws it in full as glass. Every other mesh uses Nanite. Materials are not changed. | Glass should look like glass. Right for most models. |
| **Masked (dithered, on Nanite)** | Keeps every mesh on Nanite. Each translucent material and instance gets a masked copy named `<Material>_Dithered` beside it, set as its Nanite Override Material. The original stays translucent. | The model has a lot of glass geometry, or glass shares meshes with large opaque parts, and frame rate matters more than clean glass. |

- With true translucency, a mesh that mixes glass and opaque parts is off Nanite as a whole. The report counts those meshes.
- A masked copy of an instance is a child of that instance, so it follows later changes to the instance's values.
- A parent material outside the model folder is never edited. Its instances get a masked copy only when the parent has a masked Nanite Override Material; the copy is made from that override with the instance's values. Otherwise the report lists the instance.
- Masked copies are part of the model: Remove deletes them, and a re-import makes them again. Copies left from an earlier run with the other choice are not used. They can stay, or **More > Remove unused masked copies...** in Model Manager deletes them.
- With Masked, the report has a line such as `Masked copies: 12 made, 0 reused from an earlier run, 0 failed.` A failed copy is also listed as a warning.
- A model converted in place by version 1.1.0 or earlier keeps its masked materials until it is re-imported.

The same model in the editor's Nanite overview. With True translucency the glass is missing from the small Nanite views, because those meshes are off Nanite. With Masked it shows there as dithered panels.

| True translucency | Masked |
|---|---|
| ![True translucency in the Nanite overview: clear glass in the main view, no glass in the Nanite views](Images/nanite-true-translucency.jpg) | ![Masked in the Nanite overview: dithered glass in the main view and in the Nanite views](Images/nanite-masked.jpg) |

### Import times

Most of the time goes on building meshes: Nanite data, then distance fields and mesh cards for Lumen. The results table shows how long each stage took, and the Finish builds rows say what they waited on.

The engine keeps built data in its derived data cache. Importing a file it has seen before, with the same settings, is much faster because most builds load from the cache. Changing a template setting that affects meshes means the next import builds them again. To time a first import, point the editor at an empty cache folder with **Global Local DDC Path** in Editor Preferences.

## Model Manager

Lists every Datasmith scene in the project, with its name, the date it was last imported and its category. The list is read again each time the page opens. Tick **Include models in plugins** to also list scenes in project and marketplace content plugins. Select a scene to see its level, scene asset, template, translucent choice, source file and times. **Translucent** is the choice made at the last import or re-import; a later `RunPasses` call from a script does not change it.

- **Category** is a label of your own, set in the details. Pick an existing one or type a new name. The list groups models under a heading per category, each with its own colour; click a heading to fold it.
- **Source check:** each refresh compares the source file's date with the import. An orange icon in the list and a note in the details say when the source is newer, so the model should be re-imported, or when the file has moved.

| Button | What it does |
|---|---|
| Re-import... | Opens the re-import section under the details |
| Assess instancing... | Reports how much of the model could be instanced. Opens its level if needed and changes nothing |
| Show in Content Browser | Opens the model folder |
| Show source file | Opens the folder that holds the source file in the system file browser. Off when the source was not recorded or its folder is gone |
| Remove... | Deletes the model. See below |
| More > Copy scene path, Copy source path | Copies the scene asset's object path, or the file it was imported from |
| More > Rename... | Changes the name shown for the model. No asset or folder is renamed |
| More > Save import settings as template... | Makes a project template from the model's recorded settings and opens it on the Settings page |
| More > Remove unused masked copies... | Deletes the `_Dithered` copies of a model that is now in True translucency, and takes them off the materials they were made for. Opens the model level if needed. Refuses while a translucent mesh of the model is on Nanite |
| More > Adopt into Model Constructor... | For a scene under Other imports. See below |
| Open level | Opens the selected level that uses the model |

Datasmith scenes that were not imported with Model Constructor are listed under **Other imports**, at the bottom of the list with a near-black label. The group starts folded; click its heading to open it. These models can be viewed and assessed, but not re-imported, removed or given a category here.

![The More menu on a scene under Other imports, with Adopt into Model Constructor selected](Images/menu-adopt.png)

**Adopt** records one of them as a model. It writes an import id, the folder and the source file on the scene asset and saves it. Nothing else is changed or moved.

- The model folder is the folder the scene asset is in. Adopt refuses when that is a content root, the import destination folder, or holds another Datasmith scene.
- The model can then be given a category, renamed and removed. Remove deletes only the assets the Datasmith scene lists, and still refuses if the folder holds anything else or if a level outside the folder uses the model.
- Re-import stays unavailable, because the tool did not create the model's level. To get it, remove the model and import the file with Model Constructor.

![The Model Manager page, with the model list grouped by category, the selected model's details and a note that its source file is newer than the import](Images/page-overview.png)

## Re-import a model

Re-import replaces a model with a fresh import of its source, in the same folder, under the same name, with its level at the same path.

1. Select the model in Model Manager and press **Re-import...**. The re-import section opens under the details.
2. **Source file:** defaults to the recorded file. Pick another file if it moved.
3. **Settings:** by default the settings recorded at the last import. You can choose a template instead. The line under it says what they do. The General settings always come from your current ones.
4. **Translucent:** starts on the choice the model was last imported with. Change it to switch the model between true translucency and masked glass.
5. Check the line above **Re-import...** in the section: it names the folder that will be replaced, or why it can't run. Press it. The window shows what will be deleted. Press **Re-import** in the window to go ahead, or **Cancel**.

![The Re-import section, with the source file, settings and translucent choice](Images/section-reimport.png)

To change one setting for a re-import, use **More > Save import settings as template...**, change it on the Settings page, then choose that template under Settings.

The run then:

1. Closes the open level if it is the model level or streams it, and opens a blank level.
2. Removes the old version: unloads it, deletes its files, and updates the asset registry.
3. Checks the editor is ready: nothing of the old version is loaded, listed in the asset registry or still on disk. The import does not start until this passes.
4. Imports as normal into the same folder and level path, and keeps the model's name and id.
5. Finishes as set in **When The Run Finishes**.

Levels that stream the model level keep working, because the level comes back at the same path. Actors you added to the model level yourself are lost. Models imported into an existing level cannot be re-imported; remove them and import again.

## Remove a model

Remove deletes a model's folder and the assets its import created. It is built to never touch anything else.

- It only works on models imported with Model Constructor, with saving on.
- It deletes only assets that the import recorded. If anything else is in the folder, it refuses and lists those assets.
- It refuses if anything outside the folder uses the model, and lists those uses.
- The confirmation window shows the folder, the disk path, the asset count by type, the files and size on disk, and every package that will be deleted. Nothing is deleted until you press **Remove** in the window.
- It checks the folder again just before deleting. If anything changed after you reviewed it, nothing is deleted.
- If the open level is part of the model or streams it, it is closed and a blank level opens.
- Files are deleted from disk without loading the model first, which is fast on large models. With source control on, the engine delete is used and the files are marked for delete; that loads the model first and is slower.
- Files that are not assets are left in place, and so is their folder.

Deleted files cannot be restored from the editor.

## Python and Blueprint

`UMCLibrary` exposes the same functions: `ImportModel`, `GetTemplateNames`, `ApplyTemplate`, `SaveTemplate`, `ReimportModel`, `PlanReimportModel`, `GetRecordedSettings`, `RunPasses`, `ResolveModelFolder`, `FindScenes`, `OpenLevel`, `SetModelDisplayName`, `SetModelCategory`, `AssessModel`, `AdoptModel`, `RemoveUnusedMaskedCopies`, `PlanRemoveModel` and `RemoveModel`. `RemoveModel` and `ReimportModel` need the fingerprint from their plan, so a script always reviews the change before it runs.

`ImportModel(None)` imports with the Import page's saved settings as they are. The Import page itself applies the chosen template first. `after_run` takes `RETURN_TO_PREVIOUS` or `OPEN_MODEL_LEVEL`.

```python
import unreal
lib = unreal.MCLibrary
print(lib.get_template_names())
lib.apply_template("Twin Sync Model", None)  # None: the Import page settings
```

```python
import unreal
lib = unreal.MCLibrary
scene = "/Game/Models/MyModel/MyModel/MyModel.MyModel"
plan = lib.plan_reimport_model(scene)
print(plan.can_remove, plan.blockers, plan.notes, len(plan.packages))
if plan.can_remove:
    # None: the template settings recorded at the last import, with the current General settings.
    result = lib.reimport_model(scene, plan.fingerprint, None)
    print(result.succeeded, result.error)
```

### Smoke test

`Tests/smoke_test.py` checks an install from end to end. It needs the Python Editor Script Plugin. In the Output Log, with the box set to Cmd:

```
py "<plugin folder>/Tests/smoke_test.py" "C:/Path/To/Model.udatasmith"
```

It imports the file twice into `/Game/MCSmokeTest`, once per translucent choice. For each it runs the passes again and expects no changes, assesses the model, and removes it. For the Masked import it also checks that the copy cleanup refuses while the copies are in use, then switches the model to True translucency and deletes them. Each check logs PASS or FAIL, and the last line is the total. Use a small model, and save your work first, because the run opens and closes levels.
