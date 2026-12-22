"""One glTF import that really finishes before it returns, any number per editor process.

InterchangeManager.import_asset + wait_until_all_tasks_done(True) (the old way in import_character.py and
import_residents.py) brings in the first .glb of a process only: True CANCELS the tasks still queued, and from the
second import on the task is still queued when the wait runs, so it comes back empty. Here: AssetTools'
import_asset_tasks with an AssetImportTask (synchronous, automated) and the pipelines as an
InterchangePipelineStackOverride; if that class is missing, import_asset and a wait that does not cancel.
"""
import unreal

GLTF = "/Interchange/Pipelines/DefaultGLTFPipeline.DefaultGLTFPipeline"


def import_glb(glb, dest, pipelines):
    """glb into the /Game folder dest with GLTF's pipeline then each of pipelines (object paths). -> method used."""
    paths = [GLTF] + list(pipelines)
    if hasattr(unreal, "InterchangePipelineStackOverride"):
        over = unreal.InterchangePipelineStackOverride()
        for p in paths:
            over.add_pipeline(unreal.load_asset(p))   # an object (5.8's AddPipeline converts no path)
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", glb)
        task.set_editor_property("destination_path", dest)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", False)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("options", over)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        return "task"
    params = unreal.ImportAssetParameters()
    params.is_automated = True
    for p in paths:
        params.override_pipelines.append(unreal.SoftObjectPath(p))
    mgr = unreal.InterchangeManager.get_interchange_manager_scripted()
    mgr.import_asset(dest, unreal.InterchangeManager.create_source_data(glb), params)
    mgr.wait_until_all_tasks_done(False)
    return "wait"
