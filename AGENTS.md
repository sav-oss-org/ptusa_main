# Project agent instructions

Instructions for every AI agent working in this repository (Zed,
Copilot, Codex, Cursor and friends). This file is the single
source of truth: add and change rules here, not in tool-specific
files. The human-facing contribution process lives in
`docs/CONTRIBUTING.md`.

## Essential first step: initialize submodules

The build fails without the third-party submodules under `deps/`.
Run immediately after cloning:

```bash
git submodule update --init --recursive
```

## Project overview

**ptusa_main** is an industrial automation C++ project for
process control systems (APCS). CMake builds it, Google Test
covers unit tests, Google Benchmark covers performance, and the
control logic is implemented in Lua 5.1 scripts. Targets: Linux
(GCC), Windows (Visual Studio) and PLCnext cross builds.

Main directories: `PAC/` (controller code), `common/` (shared
utilities), `test/` (unit tests and benchmarks), `deps/`
(submodules), `docs/` (documentation),
`demo_projects/T1-PLCnext-Demo/` (demo project).

## Build

Do not cancel build and test commands early; set generous
minimum timeouts, the actual times are much faster:

- build commands: 10+ minutes (actual: ~3 minutes);
- test commands: 5+ minutes (actual: ~7 seconds);
- performance benchmarks: 3+ minutes (actual: ~2 seconds).

Standard CLI process:

```bash
git submodule update --init --recursive
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build . -j$(nproc)
```

Targets: `ptusa_main` (executable), `libptusa_main` (static
library), `main_test` (unit tests) and `main_performance_test`
(benchmarks). `CMakePresets.json` carries the per-platform and
per-controller presets. On Windows, open the root directory as a
CMake project in Visual Studio 2019+ (CMake tools required) or
use Qt Creator.

## Testing

Run tests from the `build/` directory so relative paths resolve
inside the build tree; do not start the test binary from the
repository root.

```bash
cd build
ctest -C Release
```

Filtered subset: `ctest -R project_manager -C Release`. Expected
result: all tests pass except the known network-related failures
(three cases in offline environments); duration ~7 seconds.

The registered benchmark runs as a CTest case when the demo
tests are enabled (e.g. `SKIP_DEMO=OFF`):

```bash
cd build
ctest -R save-speed-benchmark -C Release
```

New tests live in `test/`, follow the `*_tests.cpp` and
`*_tests.h` naming and use Google Test patterns.

## Demo application

```bash
cd build
./ptusa_main \
    --path ../demo_projects/T1-PLCnext-Demo/ \
    --sys_path ../demo_projects/T1-PLCnext-Demo/sys/ \
    --debug \
    ../demo_projects/T1-PLCnext-Demo/main.plua
```

The application starts and loads the Lua control scripts;
network timeout warnings are expected for the offline demo.
`./ptusa_main --help` prints the command reference.

## Memory check

Configure with `-DMEMORY_CHECK=ON` to register the
`main_test_memcheck` CTest case; it runs `main_test` under
Valgrind memcheck and fails when Valgrind reports definite
leaks. Known findings (issue #1524) are hidden by the baseline
`valgrind.supp` in the repository root; remove entries as the
fixes land.

```bash
cd build
ctest -R main_test_memcheck -C Release
```

A direct Valgrind run from the build directory needs
`--smc-check=all`, because the tests patch executable code
through `subhook`:

```bash
cd build
valgrind --tool=memcheck --smc-check=all --leak-check=full \
    --suppressions="$(git rev-parse --show-toplevel)/valgrind.supp" \
    ./Release/main_test
```

Snap-packaged Valgrind wrappers may swallow `--error-exitcode`,
so check the `ERROR SUMMARY` line when a local memcheck run
unexpectedly passes.

## Cross-compilation (PLCnext)

The project supports Phoenix Contact PLCnext controllers:
install the vendor C++ toolchain for the target controller, then
configure CMake with the matching toolchain file and a preset
from `CMakePresets.json`.

## Troubleshooting

- `No such file or directory` inside `deps/`: run
  `git submodule update --init --recursive`.
- CMake configuration fails: check that CMake is 3.31 or newer.
- Linking errors: delete the build directory and rebuild.
- Network-related test failures and demo network timeouts are
  expected offline behavior.

## Code style

- Limit line length to 80 characters in source files (code,
  comments and documentation) when possible, including proposed
  changes. Commit messages follow the 50-character subject and
  72-character body rule.
- Write comments as complete sentences and end them with a
  period.
- C++: prefer C++20 features available on the oldest CI
  toolchain (GCC 11.4, PLCnext SDK 2024 LTS) and `auto` for
  type inference, use RAII and the standard library over custom
  implementations, follow existing naming conventions.
- Initialization: prefer brace initialization for new variables
  and class members (`bool error_logged{ false };`),
  value-initialize pointers with braces, keep `auto x = expr;`
  when the value is the result of an expression, and apply the
  rule to touched code without reformatting untouched lines.
- CMake: keep the 3.31 minimum version, modern practices and
  cross-platform compatibility; document custom functions and
  macros.
- Lua: keep Lua 5.1 compatibility; document complex automation
  sequences.
- Follow `docs/style.md` for the detailed project style.

## Prose for GitHub web text

Issue bodies, pull request bodies, issue comments and review
replies are read in the GitHub web interface, which soft-wraps
text to the reader's window. Write them as flowing paragraphs:
one source line per paragraph or list item, with no manual line
breaks inside a paragraph. GitHub renders a single newline in a
comment as a real line break, so hard-wrapped prose stays
broken as a narrow staircase on every screen. Keep hard wrapping
only inside code blocks and in commit messages.

## Pull request rules

- Keep each pull request focused on one concrete change; put
  follow-up ideas into separate pull requests.
- Do not mix unrelated refactoring, formatting, test
  infrastructure, dependency updates and behavior changes
  unless they are required for the same result.
- Use concise pull request titles; highlight technical words
  with Markdown backticks when useful, for example
  ``Removes `DNS` reverse lookup from `TCP` logging``.
- Follow `docs/CONTRIBUTING.md` for the contribution process.

## AI commit attribution

Any commit whose substantive content was produced with AI
assistance must carry provenance trailers in the final paragraph
of the commit message (no blank line between them). This applies
regardless of who runs `git commit` — the agent or the human
committing agent-produced changes:

```text
Co-authored-by: <agent-name> <agent-noreply-email>
AI-assisted: <agent-name> (model: <model-name>, <execution-mode>)
```

- `<agent-name>` and `<agent-noreply-email>` identify the
  assistant that produced the change: its display name and
  GitHub noreply e-mail, taken from that agent. Never credit an
  unrelated assistant and never reuse another agent's identity.
- `<model-name>` is the model reported by the agent at commit
  time, verbatim (e.g.
  `qwen3.8-flash-next-unsloth-ud-iq4_xs`). Do not invent or
  normalize it.
- `<execution-mode>` documents where the model runs: `local` for
  local models, the hosted provider otherwise.
- For commits produced by the Zed agent running a local model,
  the trailers are:

  ```text
  Co-authored-by: Zed AI Agent <253101093+zed-agent@users.noreply.github.com>
  AI-assisted: Zed agent (model: <model-name>, local)
  ```

- Human-only commits need no trailers.
- Trailer lines are identifiers, not prose: never line-wrap or
  reflow them, even when they exceed the usual 72-character
  body limit (this overrides any wrapping rules).

Issues and pull requests created by the agent, and comments and
review replies the agent posts on GitHub, start their body with:
`🤖 Generated with AI assistance`.

## Response links

When an agent reply mentions a GitHub pull request, issue,
review thread, comment, commit, or CI run, render the reference
as a Markdown link with the full URL so the reader can click
through directly.
