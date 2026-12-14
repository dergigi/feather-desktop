"""Collect transitive MinGW dependencies without bundling Windows system DLLs."""
from pathlib import Path
import shutil
import sys
import pefile

prefix = Path(sys.executable).parent
dlls = {p.name.lower(): p for p in prefix.glob("*.dll")}
app = Path("stage/bin")
queue = list(app.rglob("*.dll")) + list(app.glob("*.exe"))
while queue:
    with pefile.PE(str(queue.pop()), fast_load=True) as binary:
        binary.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]])
        for dep in getattr(binary, "DIRECTORY_ENTRY_IMPORT", []):
            path = dlls.pop(dep.dll.decode().lower(), None)
            if path:
                queue.append(Path(shutil.copy2(path, app)))
