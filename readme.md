# ptusa_main #

[![Open Hub Project Status](
    https://www.openhub.net/p/ptusa_main/widgets/project_thin_badge.gif)](
        https://www.openhub.net/p/ptusa_main/)
[![GitHub Actions CI](
    https://github.com/sav-oss-org/ptusa_main/actions/workflows/cmake.yml/badge.svg)](
        https://github.com/sav-oss-org/ptusa_main/actions/workflows/cmake.yml)
[![codecov](
    https://codecov.io/gh/sav-oss-org/ptusa_main/branch/master/graph/badge.svg?token=G1BK5054IJ)](
        https://codecov.io/gh/sav-oss-org/ptusa_main)

[![Downloads](
    https://img.shields.io/github/downloads/sav-oss-org/ptusa_main/total.svg)](
        https://github.com/sav-oss-org/ptusa_main/releases/)

A [Russian version of this readme](docs/ru/readme.md) is also available.

Program **``ptusa_main``** directly controls technological process.

## Content ##

1. [General system architecture](#general-system-architecture)
2. [Common description](#common-description)
3. [How to build the project](#how-to-build-the-project )
4. [Using PLCnext Technology C++ Toolchain in
Windows](#using-plcnext-technology-c-toolchain-in-windows)
5. [How to run a project](#how-to-run-a-project)
6. [Documentation](#documentation)

## General system architecture ##

General system architecture of the automated process control system (**APCS**)
is shown below:

![System architecture](./docs/readme_images/system_architecture_en.png)

## Common description ##

Controller logic implemented by Lua-script. At runtime, control is passed
through special Lua functions that are responsible for the various stages of
the control program.

+ The general schema of controller program work (in
[Drakon](https://drakonhub.com) diagram language, made with
[Mermaid](https://mermaid.js.org/)):

![Control program](./docs/drakon_diagram/images/control_program_en.svg)

+ Execution of the technological process:

``` mermaid
%%{ init: {'theme': 'neutral'} }%%

flowchart TD
    A([<b>2 Process execution</b>]) --- B[/<p style='width:150px'> For each unit\]
    B --- C[[3 Execution of the unit <br/> procedure]]
    C --- D[\<p style='width:150px'> Next unit/]
    D --- E([End])

```

``` mermaid
%%{ init: {'theme': 'neutral'} }%%

flowchart TD
    A([<b>3 Execution <br/> of the unit procedure</b>]) --- B[/<p style='width:150px'> For each operation\]
    B --- C[[<p style='width:150px'>4 Execution <br/> of the operation]]
    C --- D[\<p style='width:150px'> Next operation/]
    D --- E([End])

```

![Operation execution](./docs/drakon_diagram/images/operation_en.svg)

``` mermaid
%%{ init: {'theme': 'neutral'} }%%

flowchart TD
    A([<b>5 Execution of the steps</b>]) --- A1[[6 Execution of the <br/> main step]]
    A1 --- B[/<p style='width:150px'> For each extra step\]
    B --- C[[6 Execution of the step]]
    C --- D[\<p style='width:150px'> Next extra step/]
    D --- E([End])

```

``` mermaid
%%{ init: {'theme': 'neutral'} }%%

flowchart TD
    A([<b>6 Execution of the step</b>]) --- B[/<p style='width:150px'> For each step\]
    B --- C[[7 Execution of the action]]
    C --- D[\<p style='width:150px'> Next action/]
    D --- E([End])

```

``` mermaid
%%{ init: {'theme': 'neutral'} }%%

flowchart TD
    A([<b>7 Execution of the action</b>]) --- B(<p style='width:150px'>Action logic)
    B --- E([End])

```

+ When operation is turned on (off) happens next:

![Setting mode](./docs/readme_images/tech_object__set_mode_en.png)

+ During the execution of command happens next:

![Execution of command](./docs/readme_images/tech_object__exec_cmd_en.png)

## How to build the project ##

You could clone repository by next command:
`git clone --recurse-submodules
https://github.com/sav-oss-org/ptusa_main.git`

or, if you are cloned without initializing and updating submodules, try next:
`git submodule update --init --recursive`

### win ###

Requirements:

+ Qt Creator

You could open file CMakeLists.txt cloned repository in Qt.

Or clone repository in Qt:
    New -> Import Project -> Git Clone
    specify the repository link and check the box Recursive

+ Microsoft Visual Studio Community 2026

The `windows-VS2026-default` (Release) and `windows-VS2026-debug` configure
presets from `CMakePresets.json` use the `Visual Studio 18 2026` generator.

Before starting the project, you need to make sure that you have installed C++
CMake tools for Windows.
C++ CMake tools for Windows are installed using:

`Visual Studio Installer -> Development of classic applications in C++ -> C++
CMake tools for Windows`

Detailed installation information can be obtained in the [CMake projects
in Visual Studio documentation](
    https://docs.microsoft.com/en-us/cpp/build/cmake-projects-in-visual-studio?view=msvc-160).
The CMake version required for the build is 3.31 and above.

You should open (in Visual Studio) root directory. This you get a CMake based
project.
If an error occurs after startup, then you should clear the CMake cache
`Project -> Delete cache and perform reconfiguration`.

### Linux ###

Requirements:

+ CMake 3.31 and above, Ninja;
+ GCC with C++20 support;
+ unixODBC development files (`sql.h`) for the `LuaSQL` ODBC driver, for
  example `sudo apt-get install unixodbc-dev` on Debian and Ubuntu. Without
  them the build fails with `sql.h: No such file or directory`.

Configure and build the project with the presets from `CMakePresets.json`:

```bash
cmake --preset linux-default
cmake --build --preset build-linux-Release
```

The binaries are placed in `bin/build/linux-default/Release/`. The
`linux-debug` and `build-linux-Debug` presets give the Debug build.

Any IDE with CMake support (for example, Eclipse IDE or Qt Creator) can open
the root directory as a CMake project.

### Running tests ###

The unit tests are built as the `main_test` target. Run them with CTest from
the build directory, so that relative paths resolve inside the build tree:

```bash
cd bin/build/linux-default
ctest -C Release
```

A subset of tests is selected with a filter, for example
`ctest -C Release -R params_manager`. The `T1-PLCnext-Demo_valgrind` test
needs Valgrind installed. The testing approach is described in
[Testing Strategy](docs/test/readme.md).

## Using PLCnext Technology C++ Toolchain in Windows ##

To configure CMake for SDKs installed on the current machine, run from the
repository root (`plcncli` must be on `PATH`):

```shell
cmake -P misc/configure_plcnext_presets.cmake
cmake --list-presets
```

The script runs `plcncli get sdks` and generates `CMakeUserPresets.json` using
the reported SDK paths and target versions. Select a **Local AXCF...** preset
in Visual Studio, or use the configure/build commands printed by the script.
On Windows it also discovers `make.exe` inside each SDK; on Linux it uses Ninja.
Each SDK target gets a separate build directory. Run the script again after
installing, moving or removing SDKs. It replaces its own generated presets and
preserves other user presets. The local file is ignored by Git; shared
`CMakePresets.json` is not modified. If an SDK is inaccessible or the CLI fails,
the existing local file is preserved.

Download the latest versions from the Phoenix Contact
[website](https://www.phoenixcontact.com/products) (for example, from the **AXC
F 2152** area) ```PLCnext Technology C++ toolchain for Windows```(current is
2023.0 LTS) and ```sdk for Windows 64 bit``` (current is 2022.0.4 LTS), in the
section Downloads->Software $-$ <http://www.phoenixcontact.com/qr/2404267/softw>.

Navigate to the folder where downloads are located (typical path
`%userprofile%/Downloads`), unzip the archive
(`SDK_2021.9_Windows_AXC_F_2152.tar.xz.zip`).

### Installing (updating) the SDK ###

Navigate to the folder where downloads are previously unzipped, Call the CLI in
the console using the following command:

```ps
plcncli.exe install sdk –d [installation path] –p [path to archive file]
```

>If you install several SDKs, Phoenix Contact recommends to use the "target
name/firmware version" folder structure.

Also your installation path must match with path in CMake.

E.g.:

```ps
plcncli.exe install sdk -d C:\CLI\sdks\AXCF2152\2022_0\ -p pxc-glibc-x86_64-mingw32-axcf2152-image-mingw-cortexa9t2hf-neon-axcf2152-toolchain-2022.0.tar.xz
```

>The SDK is specified to the controller. The full list of controllers can be
found on the PHOENIX CONTACT International site ([Home > Products > PLCs and
I/O systems > PLCnext Control > Product list PLCnext Technology
components](https://www.phoenixcontact.com/online/portal/pi?1dmy&urile=wcm%3apath%3a/pien/web/main/products/list_pages/PLCnext_technology_components_P-21-14-01/f77f0eb0-2a70-40c3-8679-7df2450e26db)).

## How to run a project ##

To run demo project you should use this command line:

### windows ###

+ After building and deploying *`windows-VS2026-default`* cmake-configuration:

```cmd
    bin\install\windows-VS2026-default\Release\ptusa_main.exe ^
    --path demo_projects/T1-PLCnext-Demo/ ^
    --sys_path demo_projects/T1-PLCnext-Demo/sys/ ^
    --debug ^
    demo_projects/T1-PLCnext-Demo/main.plua
```

+ Launching a project in Microsoft Visual Studio Community 2026: `Select a
launch item -> ptusa_main.exe`.

### Linux ###

+ After building and deploying (`cmake --install bin/build/linux-default`)
*`linux-default`* cmake-configuration:

```bash
bin/install/linux-default/Release/ptusa_main \
    --path demo_projects/T1-PLCnext-Demo/ \
    --sys_path demo_projects/T1-PLCnext-Demo/sys/ \
    --debug \
    demo_projects/T1-PLCnext-Demo/main.plua
```

## Documentation ##

### Device Documentation ###

Documentation for supported devices can be found in the
[docs/devices](docs/devices/) directory.

Currently documented devices:

+ [TM311](docs/devices/TM311.md) - Endress+Hauser TM311 IO-Link Temperature
  Sensor (Technical Documentation)
+ [TM311 User Guide](docs/devices/TM311_user_guide.md) - User Guide for APCS
  Engineers (in Russian)

### Other Documentation ###

+ [Testing Strategy](docs/test/readme.md) - Information about testing approach
+ [Code Style Guide](docs/style.md) - Coding standards and conventions
+ [Contributing Guide](docs/CONTRIBUTING.md) - How to contribute to the project
+ [Release Process](docs/RELEASE_PROCESS.md) - How CI builds releases
+ [Build All Presets](docs/BUILD_ALL.md) - How to build every preset
  available on a machine with `misc/bi_all.sh` and `misc/bi_all.cmake`
