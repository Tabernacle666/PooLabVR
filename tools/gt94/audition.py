"""Run the actual GT94 drive and sound, with no DirectX or headset dependency."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
import os
import sys

here = Path(__file__).resolve().parent
app = here.parents[1] / "src/app"
source = (app / "CanadaDrive.h").read_text(encoding="utf-8")
start = source.index("struct CanadaDrive {")
end = source.index("\n};", start) + 3
with TemporaryDirectory() as directory:
    temp = Path(directory)
    (temp / "drive.h").write_text(
        "namespace OASIS::VehicleLab {\n" + source[start:end] + "\n}\n", encoding="utf-8")
    binary = temp / "listen"
    run([os.getenv("CXX", "g++"), "-std=c++20", "-Wall", "-Wextra", "-O2", "-I", str(temp),
         str(here / "listen.cpp"), str(app / "VehicleEngineDsp.cpp"), "-o", str(binary)], check=True)
    run([str(binary), *sys.argv[1:]], check=True)
