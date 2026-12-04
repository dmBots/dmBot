dm-motor-sdk 2.0.0
==================

Layered Damiao motor control SDK (application -> driver -> transport).

This is a BINARY package: no compiler is needed. Run programs from bin/.
Do not run cmake and do not look for a build/ directory.

Package layout
--------------

  bin/                     dev_info, transport_check, C++ demos
  include/dmc/             C++ public headers (app/driver/transport/core)
  include/dmc_c/dmc.h      stable C ABI (Python/C#/Rust)
  include/dmcan/           Damiao module SDK headers
  lib/                     static libs, libdmc.so, libdmcan.so, CMake config
  share/python/            dmc_sdk Python package + wheel
  share/doc/dm-motor-sdk/  README, quickstart, protocol, python, troubleshooting
  share/dm-motor-sdk/      udev rules and CAN setup script
  LICENSE                  MIT License (project code only)
  THIRD_PARTY_NOTICES.md   libdmcan / libusb / GCC runtime notices

Quick check
-----------

  ./bin/dev_info --backend dmcan
  ./bin/transport_check --backend dmcan --sn <SN> --channel-mask 0x1
  ./bin/velocity_tracking --check

First motion (dmcan, zero target)
---------------------------------

  ./bin/velocity_tracking \
    --backend dmcan --sn <SN> --channel 0 \
    --motor DM4310:0x01:0x11 \
    --mode vel --target 0 --duration 2

SocketCAN:

  ./share/dm-motor-sdk/scripts/setup_can.sh can0 1000000 5000000
  ./bin/velocity_tracking --backend socketcan --interface can0 \
    --motor DM4310:0x01:0x11 --mode vel --target 0 --duration 2

Integration
-----------

C++:

  find_package(dmc 2.0 REQUIRED)
  target_link_libraries(my_app PRIVATE dmc::app)

C ABI / Python:

  include/dmc_c/dmc.h + lib/libdmc.so
  pip install share/python/dmc_sdk-2.0.0-py3-none-any.whl
  export DMC_LIBRARY_PATH=<prefix>/lib/libdmc.so

Notes
-----

- Default motor ID in examples: can_id=0x01, master_id=0x11.
  Override with --motor TYPE:CAN:MASTER if your motor uses another MST_ID.
- dmcan runtime needs libusb-1.0.so.0 (system package).
- Demo source is in examples/; the demo package is dm-motor-public.
- See share/doc/dm-motor-sdk/quickstart.md for details.
