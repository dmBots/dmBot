"""打包脚本（离线可用：setuptools 59+，无需联网装构建后端）。

Linux/macOS wheel 是 `py3-none-any`；Windows 包使用 `py3-none-win_amd64`，
仍为纯 ctypes，但 wheel 内附带 dmc.dll / dmcan.dll / libusb-1.0.dll。
"""

import re
from pathlib import Path

from setuptools import find_packages, setup

ROOT = Path(__file__).resolve().parent
DEFS = (ROOT / "dmc" / "dmc_def.py").read_text(encoding="utf-8")


def _part(name: str) -> str:
    match = re.search(rf"^{name} = (\d+)$", DEFS, re.MULTILINE)
    if match is None:
        raise SystemExit(f"cannot parse {name} from dmc/dmc_def.py")
    return match.group(1)


VERSION = f"{_part('DMC_VERSION_MAJOR')}.{_part('DMC_VERSION_MINOR')}.{_part('DMC_VERSION_PATCH')}"

README = ROOT / "README.md"
LONG_DESCRIPTION = README.read_text(encoding="utf-8") if README.is_file() else ""

setup(
    name="dmc_sdk",
    version=VERSION,
    description="Damiao motor control SDK (Python binding over the libdmc C ABI)",
    long_description=LONG_DESCRIPTION,
    long_description_content_type="text/markdown",
    author="DM",
    license="MIT",
    license_files=["LICENSE", "LICENSE-THIRD-PARTY.md"],
    python_requires=">=3.8",
    packages=find_packages(include=["dmc", "dmc.*"]),
    # 允许用户把 libdmc.so 直接拷进 dmc/lib/（一般建议用 DMC_LIBRARY_PATH）
    package_data={"dmc": ["lib/*"]},
    include_package_data=True,
    zip_safe=False,
    classifiers=[
        "Programming Language :: Python :: 3",
        "Operating System :: POSIX :: Linux",
        "Operating System :: Microsoft :: Windows",
        "Operating System :: MacOS",
    ],
)
