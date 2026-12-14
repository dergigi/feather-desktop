"""Finish macdeployqt's work for transitive Homebrew libraries and helpers."""
import os
from pathlib import Path
import shutil
import subprocess
import sys

contents = Path(sys.argv[1]).resolve() / "Contents"
libs = contents / "Frameworks"
brew = Path(sys.argv[2])
roots = [brew / "lib", *(brew / "opt").glob("*/lib")]


def macho(p):
    if p.is_symlink() or not p.is_file():
        return False
    with p.open("rb") as f:
        return f.read(4).hex() in {"cffaedfe", "cafebabe", "cafebabf"}


queue = [p for p in contents.rglob("*") if macho(p)]
while queue:
    binary = queue.pop()
    lines = subprocess.check_output(["otool", "-L", str(binary)], text=True).splitlines()
    edits = []
    for line in lines:
        if not line.startswith("\t"):
            continue
        name = line.strip().split(" (compatibility version")[0]
        if name.startswith(("/usr/lib/", "/System/", "@loader_path/", "@executable_path/")):
            continue
        if name.startswith("@rpath/"):
            relative = name.removeprefix("@rpath/")
        elif name.startswith(str(brew) + "/"):
            relative = (name.split("/lib/")[-1] if ".framework/" in name else Path(name).name)
        else:
            raise RuntimeError(f"Unknown dependency of {binary}: {name}")
        target = libs / relative
        if target == binary or (target.exists() and target.samefile(binary)):
            continue
        if not target.is_file():
            candidates = [Path(name), *(root / relative for root in roots)]
            source = next((p for p in candidates if p.is_file()), None)
            if not source:
                raise RuntimeError(f"Missing library for {binary}: {name}")
            if ".framework/" in relative:
                bundle = Path(relative).parts[0]
                root = next(r for r in roots if (r / relative).is_file())
                shutil.copytree(root / bundle, libs / bundle, symlinks=True,
                                ignore=shutil.ignore_patterns("Headers", "Modules", "*.prl", "*.dSYM"))
                queue.extend(p for p in (libs / bundle).rglob("*") if macho(p))
            else:
                shutil.copyfile(source, target)
                target.chmod(0o755)
                queue.append(target)
        edits.extend(["-change", name, "@loader_path/" + os.path.relpath(target, binary.parent)])
    if edits:
        binary.chmod(0o755)
        subprocess.run(["install_name_tool", *edits, str(binary)], check=True)
