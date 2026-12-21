from pathlib import Path
import os
import subprocess
import tempfile

here = Path(__file__).resolve().parent
source = (here.parents[1] / "src/app/CanadaDrive.h").read_text(encoding="utf-8")
start = source.index("struct CanadaDrive {")
end = source.index("\n};", start) + 3
with tempfile.TemporaryDirectory() as folder:
    temp = Path(folder)
    (temp / "drive.h").write_text(
        "namespace OASIS::VehicleLab {\n" + source[start:end] + "\n}\n", encoding="utf-8")
    exe = temp / "test-radio"
    subprocess.run([os.getenv("CXX", "g++"), "-std=c++20", "-Wall", "-Wextra",
                    "-I", folder, str(here / "test_controls.cpp"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
