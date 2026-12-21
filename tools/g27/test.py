"""Exercise the actual CanadaDrive equations without DirectX, OpenXR or a wheel."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
import os

here = Path(__file__).resolve().parent
source = (here.parents[1] / "src/app/CanadaDrive.h").read_text(encoding="utf-8")
start = source.index("struct CanadaDrive {")
end = source.index("\n};", start) + 3
with TemporaryDirectory() as directory:
    temp = Path(directory)
    (temp / "drive.h").write_text(
        "namespace OASIS::VehicleLab {\n" + source[start:end] + "\n}\n", encoding="utf-8")
    binary = temp / "g27-test"
    run([os.getenv("CXX", "g++"), "-std=c++20", "-Wall", "-Wextra", "-DG27_TEST_DRIVE",
         "-I", str(temp), str(here / "test.cpp"), "-o", str(binary)], check=True)
    run([str(binary)], check=True)
