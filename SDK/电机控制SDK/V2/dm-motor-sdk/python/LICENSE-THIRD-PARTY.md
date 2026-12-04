# Third-Party Notices

`dm-motor-sdk` includes or depends on the following third-party components.
This file is informational; the applicable terms are those of the component
owner. If you redistribute a package built from this repository, keep this file
with the package.

## 0. Project code

The project's own code is licensed under the MIT License; see `LICENSE`.
The MIT license does **not** apply to the third-party components below,
including `libdmcan` and `libusb-1.0`.

## 1. libdmcan (Damiao USB-to-CANFD module SDK)

- Component: `libdmcan` 2.1.0
- Files: `third_party/dmcan/include/dmcan/*.h`,
  `third_party/dmcan/lib/linux/**/libdmcan.so`,
  `third_party/dmcan/lib/windows/msvc/dmcan.dll`,
  `third_party/dmcan/lib/windows/msvc/dmcan.lib`
- Owner: Dm Robotics (Damiao)
- Terms: provided as part of the Damiao USB-to-CANFD module SDK. Redistribution
  is permitted only together with Damiao hardware and under the terms supplied
  with that SDK. This repository does not contain a separate open-source license
  text for `libdmcan`; obtain the authoritative terms from Dm Robotics.

## 2. libusb-1.0

- Component: `libusb-1.0` (runtime `libusb-1.0.so.0`)
- License: GNU Lesser General Public License, version 2.1 or later (LGPL-2.1+)
- Project: <https://github.com/libusb/libusb>
- Usage: `libdmcan.so` on Linux dynamically links `libusb-1.0.so.0`; the target
  system provides it (for example, Ubuntu/Debian package `libusb-1.0-0`).
  The Windows MSVC package bundles the unmodified `libusb-1.0.dll` next to
  `dmcan.dll`/`dmc.dll` because Windows has no system libusb.
- LGPL compliance: libusb is used as an unmodified shared library. If you
  redistribute a package that bundles libusb, you must also comply with the
  LGPL, including providing the corresponding source and license text.

## 3. GCC runtime libraries

- Components: `libstdc++.so.6`, `libgcc_s.so.1`
- License: GNU GPL v3 with the GCC Runtime Library Exception
- Usage: dynamically linked by the Linux C++ libraries and executables. The
  delivery packages do not bundle these libraries; the target system provides
  them. Windows MSVC builds use the MSVC runtime instead, supplied by the
  VC++ 2015-2022 Redistributable and not bundled here.

## 4. Python

- `dmc_sdk` is pure Python + ctypes and has no third-party runtime dependency.
- `setuptools` / `wheel` are build-time tools only and are not redistributed.

## 5. System / platform libraries

- Linux SocketCAN: part of the Linux kernel / libc, no separate redistribution.
- `libc`, `libm`, `libpthread`: provided by the target system.
- Windows WinUSB/libusb-compatible driver: supplied by the device/driver
  installation, not by this repository.

---

If you are unsure whether your redistribution complies with these terms,
contact Dm Robotics before shipping.
