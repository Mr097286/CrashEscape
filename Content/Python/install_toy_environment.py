import runpy,unreal
from pathlib import Path
p=Path(unreal.Paths.project_dir()).resolve()/'Content/Python'
runpy.run_path(str(p/'import_toy_environment.py'))
runpy.run_path(str(p/'place_toy_environment.py'))
