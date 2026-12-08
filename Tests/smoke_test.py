# Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.
"""
Model Constructor smoke test. Runs in the Unreal Editor with the Python Editor Script Plugin enabled.

Output Log, Cmd box:
    py "<plugin>/Tests/smoke_test.py" "C:/Path/To/Model.udatasmith"

It imports the file twice into /Game/MCSmokeTest, once per translucent mode, runs the passes again,
assesses each model, clears the masked copies, then removes both models. Use a small model: the file
is imported twice. Save your work first, because the run opens and closes levels.
Each check prints PASS or FAIL, and the last line is the total.
"""

import os
import sys

import unreal

DESTINATION = "/Game/MCSmokeTest"
TEMPLATE = "Datasmith Model"

lib = unreal.MCLibrary
checks = []


def check(name, passed, detail=""):
    checks.append(bool(passed))
    line = "{} {}".format("PASS" if passed else "FAIL", name)
    if detail and not passed:
        line += ": {}".format(detail)
    (unreal.log if passed else unreal.log_error)("[MC smoke] " + line)
    return bool(passed)


def make_settings(source, name, mode):
    settings = unreal.new_object(unreal.MCSettings)
    lib.apply_template(TEMPLATE, settings)
    settings.set_editor_property("source_file", unreal.FilePath(file_path=source))
    settings.set_editor_property("destination_folder", unreal.DirectoryPath(path=DESTINATION))
    settings.set_editor_property("use_custom_name", True)
    settings.set_editor_property("model_name", name)
    settings.set_editor_property("translucent_handling", mode)
    settings.set_editor_property("create_level_beside_model", True)
    # The assessment and the copy cleanup read the model in its level.
    settings.set_editor_property("after_run", unreal.MCAfterRun.OPEN_MODEL_LEVEL)
    settings.set_editor_property("save_after_import", True)
    return settings


def changed_total(result):
    return sum(stage.changed for stage in result.stages)


def find_entry(scene_path):
    for entry in lib.find_scenes(False):
        if entry.scene_path == scene_path:
            return entry
    return None


def run_model(source, name, mode):
    label = "[{}] ".format(name)
    settings = make_settings(source, name, mode)

    result = lib.import_model(settings)
    if not check(label + "import", result.succeeded, result.error):
        return
    scene = result.scene_path
    unreal.log("[MC smoke] {}imported to {} in {:.0f} s, {} warnings".format(label, result.folder, result.total_seconds, len(result.warnings)))

    entry = find_entry(scene)
    check(label + "listed in find_scenes", entry is not None)
    if entry:
        check(label + "has an import id", bool(entry.import_id))
        check(label + "translucent mode recorded", bool(entry.translucent_mode), "empty")

    again = lib.run_passes(result.folder, settings)
    check(label + "second pass run succeeds", again.succeeded, again.error)
    check(label + "second pass run changes nothing", changed_total(again) == 0, "{} changes".format(changed_total(again)))

    assessment = lib.assess_model(scene, False)
    check(label + "assessment", assessment.succeeded, assessment.error)

    if mode == unreal.MCTranslucentHandling.DITHER:
        made = again.counters.get("MaskedCopiesMade", 0)
        reused = again.counters.get("MaskedCopiesReused", 0)
        failed = again.counters.get("MaskedCopiesFailed", 0)
        check(label + "second run reuses every masked copy", made == 0 and failed == 0, "{} made, {} failed".format(made, failed))

        deleted, error = lib.remove_unused_masked_copies(scene)
        if reused > 0:
            check(label + "copy cleanup refuses while the copies are in use", deleted == 0 and bool(error), "{} deleted".format(deleted))

        settings.set_editor_property("translucent_handling", unreal.MCTranslucentHandling.KEEP_TRANSLUCENT)
        switched = lib.run_passes(result.folder, settings)
        check(label + "pass run back to true translucency", switched.succeeded, switched.error)
        deleted, error = lib.remove_unused_masked_copies(scene)
        check(label + "copy cleanup deletes the copies", (deleted > 0 or reused == 0) and not error, "{} of {} deleted. {}".format(deleted, reused, error))

    plan = lib.plan_remove_model(scene)
    if check(label + "remove plan has no blockers", plan.can_remove, "; ".join(plan.blockers)):
        removal = lib.remove_model(scene, plan.fingerprint)
        check(label + "remove", removal.succeeded, removal.error)
        check(label + "folder removed", removal.folder_removed)
        check(label + "gone from find_scenes", find_entry(scene) is None)


def main():
    source = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("MC_SMOKE_SOURCE", "")
    if not source or not os.path.isfile(source):
        unreal.log_error("[MC smoke] Pass the path of a .udatasmith file, or set MC_SMOKE_SOURCE.")
        return

    check("built-in template listed", TEMPLATE in lib.get_template_names())
    run_model(source, "MCSmokeTrue", unreal.MCTranslucentHandling.KEEP_TRANSLUCENT)
    run_model(source, "MCSmokeMasked", unreal.MCTranslucentHandling.DITHER)

    passed = sum(checks)
    summary = "[MC smoke] {} of {} checks passed".format(passed, len(checks))
    (unreal.log if passed == len(checks) else unreal.log_error)(summary)


main()
