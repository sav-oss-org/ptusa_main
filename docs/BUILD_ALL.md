# Building All Presets

[Версия на русском](BUILD_ALL_RU.md)

The repository provides two scripts that build every `CMake`
preset (named parameter set) available on the current machine:

+ `misc/bi_all.sh` - a `GNU bash` script; the presets are built in
  parallel;
+ `misc/bi_all.cmake` - a script-mode script (`cmake -P`); the
  presets are built one after another.

Both scripts discover the configure presets and the build presets,
pair them, and run `misc/bi.cmake` for every pair; `misc/bi.cmake`
configures, builds and installs the project for one pair.

## Script overview

| Feature | `misc/bi_all.sh` | `misc/bi_all.cmake` |
| --- | --- | --- |
| Interpreter | `GNU bash` | `CMake`, script mode |
| Preset execution | parallel | sequential |
| Preset selection | terminal prompt | `SELECT` and the selection file |
| Preset filter | none | `CFG_FILTER` |
| Listing only | none | `LIST_ONLY=true` |

+ On a `Windows` machine `misc/bi_all.sh` builds the `Linux`
  presets through `WSL` (when `WSL` is installed);
  `misc/bi_all.cmake` skips them by the `hostSystemName`
  condition.
+ `CFG_FILTER` is a regular expression matched against the
  configure preset name.
+ On failure `misc/bi_all.sh` leaves the failure in the output of
  the failing preset and keeps the exit code; `misc/bi_all.cmake`
  ends with an error listing the failed configure presets.

## How presets are discovered

+ The presets are read from `CMakePresets.json` and, when the file
  exists, from `CMakeUserPresets.json`. The script
  `misc/configure_plcnext_presets.cmake` generates
  `CMakeUserPresets.json` for the `PLCnext` `SDK` (the `PLCnext`
  section of the [readme](../readme.md)); both scripts discover the
  generated presets automatically.
+ A preset whose `condition` does not accept the current machine is
  skipped; for example, `linux-default` requires `hostSystemName`
  equal to `Linux`. Conditions are also checked along the
  `inherits` chains.
+ A preset marked `hidden` is skipped.
+ Every configure preset is paired with the build preset that
  references it, by the preset name or through the `configurePreset`
  field. A configure preset without a build preset is skipped with
  a note.

## Selecting presets

Both scripts keep the selection in the `.bi_all_presets` file at the
repository root: configure preset names, one per line; lines starting
with `#` and blank lines are ignored. The file is listed in
`.gitignore` and never committed.

`misc/bi_all.sh` run from a terminal prints the discovered presets
and asks which ones to build:

+ a preset number from the list builds that preset; several numbers
  are separated by spaces or commas;
+ `a` builds all presets;
+ `q` quits without building anything;
+ empty input (Enter) repeats the saved selection, or builds all
  presets when no selection is saved.

The confirmed selection is written to `.bi_all_presets`; the next run
repeats it with Enter.

Run outside a terminal (for example from another script),
`misc/bi_all.sh` does not ask: the saved selection is used when the
file exists and all presets are built otherwise; the selection file is
not rewritten in this mode.

`misc/bi_all.cmake` runs in `CMake` script mode, which cannot read
terminal input, so it never prompts:

+ when `.bi_all_presets` exists, the saved selection is built; names
  that no longer exist among the presets are skipped with a note;
+ `SELECT:string="name1,name2"` builds the listed configure presets
  and writes them to `.bi_all_presets`; an unknown name ends the
  script with an error;
+ `CFG_FILTER` narrows the chosen list with a regular expression;
+ the selection file can also be edited by hand.

`LIST_ONLY=1 ./misc/bi_all.sh` and
`cmake -D LIST_ONLY=true -P ./misc/bi_all.cmake` print the selection
state and exit without building.

## Running `misc/bi_all.sh`

Run the script from the repository root:

```bash
./misc/bi_all.sh
```

Requirements:

+ `GNU bash`: the script uses arrays and other `bash` features and
  does not work under `/bin/sh`;
+ `cmake` in `PATH`;
+ `WSL` on a `Windows` machine for the `Linux` presets; without
  `WSL` only the presets of the native machine are built.

The preset list is printed and the selection is asked before building
([see above](#selecting-presets)); outside a terminal the rule
described there applies.

The output of every preset is prefixed with the preset number and
label and colorized by the script `misc/colorize.sh`. At the end,
the build time per configuration and the total time are printed.

A failing preset does not stop the other presets and does not
change the exit code of the script; the failure is visible in the
output section of the failing preset. The script itself exits with
an error only when no buildable preset was found.

## Running `misc/bi_all.cmake`

Run the script from the repository root:

```bash
cmake -P ./misc/bi_all.cmake
```

The options are passed with `-D` before `-P`:

+ `LIST_ONLY=true` - print the discovered presets and pairs
  without building anything;
+ `CFG_FILTER:string=<regular expression>` - build only the
  configure presets whose name matches the regular expression.

Example - build only the `Visual Studio` presets for `Windows`:

```bash
cmake -D CFG_FILTER:string="^windows-VS" -P ./misc/bi_all.cmake
```

The preset selection comes from the saved selection file or from the
`SELECT` and `CFG_FILTER` options ([see
above](#selecting-presets)); script mode cannot ask questions.

The pairs run one after another: `execute_process()` has no
parallel option (checked against `CMake 4.4`). At the end, the
build time per configuration and the total time are printed; when
a preset failed, the script exits with an error listing the failed
configure presets.

`misc/bi_all.cmake` needs any `CMake` on the machine: `GNU bash`
and `Python` are not required.

## What `misc/bi.cmake` does

For one preset pair, `misc/bi.cmake`:

1. configures the project with `cmake --preset <CFG_NAME>`;
2. builds the `libptusa_main` and `ptusa_main` targets with
   `--parallel 8`; `PLCnext` presets (the name contains `AXCF`)
   also build the `PtusaPLCnextEngineer` target;
3. installs the project with
   `cmake --build --preset <BUILD_NAME> --target install`.

Every stage prints its own time, and the script prints the total
time.

## Where the build results land

Every configure preset has its own build directory (`binaryDir` in
`CMakePresets.json`) inside `bin/build/`. The binaries are placed
in the `Release` or `Debug` subdirectory of the build directory,
depending on the build configuration. Example: the binaries of the
`windows-VS2026-default` preset are placed in
`bin/build/windows-VS2026-default/Release/`.

## Building a single preset

`misc/bi_all.sh` and `misc/bi_all.cmake` wrap `misc/bi.cmake`; one
pair can be built directly:

```bash
cmake -D CFG_NAME:string="windows-VS2026-default" \
    -D BUILD_NAME:string="build-windows-VS2026-release" \
    -P ./misc/bi.cmake
```

## Relationship with CI

Both scripts are local build tools. The `CI` workflows (`workflow`)
in `.github/workflows/` do not use these scripts: every workflow
configures and builds its own presets directly with `cmake`.
