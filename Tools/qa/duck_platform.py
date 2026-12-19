"""Host paths shared by the Duck QA runners."""
import os
from pathlib import Path


class Toolchain:
    def __init__(self, windows=os.name == "nt", env=os.environ):
        self.windows = windows
        self.target = "Win64" if windows else "Linux"
        self.stage = "Windows" if windows else "Linux"
        home = Path.home()
        root = home / ("Epic Games/UE_5.9" if windows else "UnrealEngine/5.9.0")
        self.engine = Path(env.get("UE_ROOT", root)) / "Engine"
        blender = (Path(env.get("ProgramFiles", "C:/Program Files")) / "Blender Foundation/Blender 5.2/blender.exe"
                   if windows else home / ".local/bin/blender")
        self.blender = Path(env.get("BLENDER_BIN", blender))
        batch = self.engine / "Build/BatchFiles"
        self.build = batch / ("Build.bat" if windows else "Linux/Build.sh")
        self.uat = batch / ("RunUAT.bat" if windows else "RunUAT.sh")
        self.editor = self.engine / "Binaries" / self.target / ("UnrealEditor.exe" if windows else "UnrealEditor")
        self.game = Path("stage") / self.stage / "Duck/Binaries" / self.target / ("Duck.exe" if windows else "Duck")

    def build_args(self, project, output):
        args = [self.build, "DuckEditor", self.target, "Development", f"-Project={project}", "-WaitMutex"]
        if self.windows:
            args.extend([f"-Log={output / 'ubt.log'}", f"-UBARootDir={output.parent / 'UBA'}"])
        return args


HOST = Toolchain()
