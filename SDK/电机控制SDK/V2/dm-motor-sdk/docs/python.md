# Python 绑定：设计约定与维护手册

> 面向维护者。使用者看 [`python/README.md`](../python/README.md) 就够。

## 1. 为什么是 C ABI + ctypes，而不是 pybind11

| 方案 | wheel 标签 | 每加一个 Python 版本 | 与 C++ ABI 的关系 | 结论 |
| --- | --- | --- | --- | --- |
| pybind11 直接绑 C++ 类 | `cp39-cp39-manylinux…` | 要重编一个 wheel | 强耦合：编译器/STL/`_GLIBCXX_USE_CXX11_ABI` 变一下就崩 | 只适合"只有一个 Python 版本、一台机器" |
| **C ABI + ctypes** | `py3-none-any` | **不用动** | 解耦：只依赖 C 结构体布局 | 本文方案 |
| cffi / Cython | 同样要编译 | 要重编 | 同 pybind11 | 无优势 |

关键事实：本仓库的公共 C++ 接口（`std::string` / `std::function` / 虚类 /
`std::vector` 配置）**没有稳定 ABI**，同一份 `.a` 换编译器就可能链接失败。
所以要跨语言，必须先有一层 C ABI；有了它，Python 只是"读取头文件的映射"。

顺带的好处：以后要加 C#（P/Invoke）或 Rust（FFI），复用同一个 `libdmc`，
不需要为每种语言再包一次 C++。

## 2. 分层

```
业务代码 (Python)
    │  dmc_system.py   —— 配置翻译 / 异常翻译 / 命令糖
    ▼
dmc_def.py            —— ctypes 结构体与函数原型（dmc.h 的逐字段镜像）
    ▼
libdmc.so / dmc.dll   —— C ABI，include/dmc_c/dmc.h
    ▼
libdmc_*.a / dmc_*.lib (C++17) —— app / driver / transport
    ▼
libdmcan.so / dmcan.dll | SocketCAN（仅 Linux）
```

**硬规则：协议与调度只在 C++ 侧实现一次。** Python 里出现位运算、帧拼装、
模式事务，就说明分层破了。

## 3. ABI 规则（改头文件前先读）

1. **只允许在结构体尾部追加字段**。已有字段的顺序、类型、含义不得改动。
   追加后必须同步 `python/dmc/dmc_def.py` 的 `_fields_`，否则 `dmc_abi_check()` 会在
   目标机器上直接报错（这是设计意图：宁可启动失败，也不要读到错位数据）。
2. **句柄不透明**：`dmc_system_t` 的内部布局只出现在 `src/c/dmc_api.cpp`。
3. **返回值约定**：`int32_t` 返回 `dmc_error_code_t`，`0` 才表示成功；同时把
   `status->code` 写成同一个值、`status->message` 写成英文可读原因。
   `failed_code()` 保证两者不打架。
4. **字符串**：入参 `const char*` 调用期复制；出参指针由库持有，
   句柄销毁后失效（目前只有 `dmc_system_motor_name`）。
5. **不把 C++ 异常漏到边界**：每个入口都用 `try/catch(...)` 收口成
   `DMC_ERR_INTERNAL`。
6. **枚举数值是 ABI**：`dmc_api.cpp` 顶部有一整组 `static_assert`，
   把 C 枚举钉在 C++ 枚举上；改任何一侧都会编译失败。

## 4. 加一个新接口的步骤

以"读总线状态"为例：

1. `include/dmc_c/dmc.h`：加声明 + 必要的新结构体（**尾部追加**语义）；
2. `src/c/dmc_api.cpp`：实现；入口先 `checked()`（要求已 `initialize()`）或
   `checked_any()`（生命周期类），再转调 `MotorSystem`；返回 `finish(...)`；
3. 如果是新枚举，在 `dmc_api.cpp` 顶部补 `static_assert`；
4. `python/dmc/dmc_def.py`：加结构体字段与 `argtypes/restype`；
5. `python/dmc/dmc_system.py`：加薄封装方法（只做类型转换与异常翻译）；
6. `tests/test_c_api.c` 加一条 C 侧用例；`python/tests/test_offline.py` 加一条
   无硬件用例；
7. 若尺寸变了：`dmc_abi_check()` 的参数列表要一起扩（这是一次 ABI 变更，
   绑定与库必须同批发布）。

## 5. 版本与配套

版本唯一真源是 `include/dmc/version.h`：

- CMake 在 configure 阶段解析它得到 `project(VERSION)`；
- `libdmc` 的 soname 用 major（当前 `libdmc.so.2`）；
- Python 的 `dmc_sdk` 版本由 `python/dmc/__init__.py` 的 `__version__` 提供，
  `python/tests/test_offline.py::test_python_version_matches_header` 会拿它和
  `version.h` 比对，漂移就测试失败；
- 配套矩阵（README 里也要有）：`dmc_sdk 2.0.x` ↔ `libdmc 2.0.x` ↔ `libdmcan 2.1.0`
  ↔ 模块固件 V2.0.0（构建标识见 dmcan 文档）。

## 6. 打包

Linux/macOS 下 `python/` 用 `pip wheel . --no-build-isolation --no-deps`
生成 `dmc_sdk-<ver>-py3-none-any.whl`；Windows 打包脚本生成
`dmc_sdk-<ver>-py3-none-win_amd64.whl`，wheel 内包含 `dmc.dll`、`dmcan.dll`、
`libusb-1.0.dll`。

`scripts/package_sdk.sh` 会：
1. 构建 C++ 与 `libdmc`；
2. 跑 C++ `ctest`；
3. 构建 wheel；
4. 把 wheel 放进二进制包的 `share/python/`，并把 `lib/libdmc.so` 一起交付。

Python 离线测试需要单独执行：

```bash
DMC_LIBRARY_PATH=<prefix>/lib/libdmc.so python3 -m unittest discover -s python/tests
```

Linux wheel 不含原生库，所以是 `py3-none-any`；Windows wheel 因为内置 DLL，
使用平台标签 `py3-none-win_amd64`。
