from pathlib import Path
import runpy

Import("env")
Import("pio_lib_builder")

library = Path(pio_lib_builder.path)
build = Path(env.subst("$BUILD_DIR")) / "adminportal"
runpy.run_path(str(library / "tools" / "embed_assets.py"))["embed_portal_assets"](library, build)
env.Append(CPPPATH=[str(build)])
