# Simutrans Copilot instructions

## Project shape

Simutrans is a cross-platform C++14 transportation simulator. Most gameplay and
simulation code is in `src/simutrans`; platform code is selected separately for
SDL2, SDL3, Windows GDI, headless/posix, macOS, and Android. The main executable
is assembled from the shared core plus one platform backend. `src/makeobj` is a
pak-object compiler that reuses descriptor/image/IO code from the core, while
`src/nettool` is a small network utility that reuses network and utility code.

The important subsystem boundaries are:

- `dataobj`, `world`, `ground`, `obj`, `vehicle`, `player`, and `builder`
  implement the simulation model and game rules.
- `descriptor/reader` loads pak data at runtime; `descriptor/writer` is primarily
  shared by makeobj.
- `gui` contains windows and the component-oriented GUI; `display`, `sys`,
  `sound`, and `music` provide platform-facing rendering, system, audio, and
  music layers.
- `network` implements the protocol/server/client paths. Protocol changes must
  preserve packet serialization and are covered separately by the Python wire
  tests.
- `script` embeds the Squirrel VM and exposes the script API. `tests` is a
  Squirrel scenario suite that exercises production script APIs and simulation
  behavior.

Source lists are explicit. When adding a C++ source file, update the relevant
`cmake/SimutransSourceList.cmake`, `Simutrans-Main.vcxitems`, and Make-based
source list when required by the selected build path; do not assume directory
scanning will discover it. Backend-specific files are selected in
`CMakeLists.txt` and the corresponding Make/MSVC configuration.

## Build commands

The project has three supported build systems. Do not mix generated output into
the source tree.

### Make/autoconf (Unix and MSYS2)

```sh
autoconf
./configure
make -j4
```

On macOS, use `autoreconf -ivf` instead of `autoconf`; the executable is
normally placed under `build/default`. CI uses Clang and sanitizer flags by
appending them to `config.default`, then runs `make -j$(nproc)`. Configure
options and feature flags are documented in `config.template`.

### CMake

Configure in a separate build directory. CMake defaults to
`RelWithDebInfo` for non-MSVC builds and selects the first available backend
(SDL3, SDL2, GDI on Windows, or `none`). Backend and optional feature choices
are cache options in `cmake/SimutransBackend.cmake` and
`cmake/SimutransCompileOptions.cmake`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j4
```

For MSVC, configure with the Visual Studio generator and the vcpkg toolchain,
then build a configuration:

```sh
cmake -S . -B build -G "Visual Studio 16 2019" -A x64 \
  -DCMAKE_TOOLCHAIN_FILE=<vcpkg-root>/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```

Build the main executable explicitly when using CMake:

```sh
cmake --build build --target simutrans
```

The CMake build also has `makeobj` and `nettool` targets under their respective
subdirectories; build them with `cmake --build build --target makeobj` or
`cmake --build build --target nettool` when changing those tools. CMake writes
revision/configuration artifacts as part of configuration or the build; keep
those generated files and build directories out of commits.

### Visual Studio/MSBuild

`Simutrans.sln` and the project files provide the native Windows build. The
main shared project is consumed by the SDL2, SDL3, GDI, and Server variants.
Select the desired project/configuration in Visual Studio, or use MSBuild, for
example:

```powershell
msbuild .\Simutrans-GDI.vcxproj /m /p:Configuration=Release /p:Platform=Win32
```

There is no standalone formatter, lint target, or unit-test framework for the
C++ code in the repository. Compiler
warnings are the normal static-quality check; CMake can enable
`-DSIMUTRANS_WARNINGS_AS_ERRORS=ON`.

## Tests

CI’s primary test path is Linux-only and requires a built executable, pak64,
language files, and the scenario setup described in
`.github/workflows/run-tests.yml`. From the repository root, the suite runner
is:

```sh
bash tools/run-automated-tests.sh
```

The runner starts Simutrans with `tests` linked as the `automated-tests`
scenario and watches for `Tests completed successfully.` or a scenario error.
The Squirrel scenario runs the functions listed in `tests/all_tests.nut` as one
suite; there is no command-line selector for one Squirrel function. For a
focused script change, temporarily narrow that list locally or add a
regression to the relevant test file, but keep the committed suite complete.
The CI setup downloads pak64 and language files, links the scenario into the
runtime work directory, and runs with AddressSanitizer and UndefinedBehaviorSanitizer.

The network protocol regression suite is independent and can be run in full:

```sh
python3 -m unittest discover -v -s tools/nwc_protocol_test -t .
```

Run one Python protocol test with its unittest node:

```sh
python3 -m unittest tools.nwc_protocol_test.test_auth_player.AuthPlayerTest.test_null_slot
```

Protocol tests start a headless server and assert exact wire behavior; preserve
the packet layouts and use these tests when changing `src/simutrans/network`.
For CI-equivalent native testing, use AddressSanitizer and UndefinedBehaviorSanitizer
as shown in `run-tests.yml`; do not treat a plain executable run without pakset
and language data as an equivalent scenario test.

## C++ conventions

Read and follow [documentation/coding_styles.txt](../documentation/coding_styles.txt)
during development. It is the project’s coding standard even where older code
is inconsistent:

- Use the project fixed-width types (`sint8`/`sint16`/`sint32`/`sint64`,
  `uint8`/`uint16`/`uint32`, and `image_id`) when value width or signedness
  matters. Prefer bounds-checked project containers and validate indices.
- Prefer `const`, references where they make ownership clear, private members,
  minimal class interfaces, forward declarations, and `get_`/`set_`/`is_`
  method names. New class names conventionally end in `_t`; template classes
  end in `_tpl`; GUI window classes use `_gui_t` or the newer `gui_` prefix.
- Avoid unnecessary casts, macros, `void *`, public/protected data, and new
  global state. Initialize every member in every constructor.
- Use braces for every compound statement. The established style uses no space
  between `if`/`for`/`while` and `(`, spaces after commas, and return types on
  the line before function definitions.
- Put class/method API documentation in headers and explain non-obvious
  algorithms or invariants near their implementation. Keep new code compatible
  with the project’s C++14 baseline unless the Steam-specific C++17 path is
  explicitly involved.

Simutrans uses many historical German identifiers in the simulation core.
Preserve established names and terminology in touched areas rather than
renaming broadly. Keep platform-independent behavior in shared code and put
backend differences in the existing `sys`, `display`, `sound`, or `music`
selection paths.

The build is not directory-scanning based. New source files must be added to
every applicable explicit source list: CMake's
`cmake/SimutransSourceList.cmake`, the shared MSVC
`Simutrans-Main.vcxitems`, and the Make-based list/configuration when that
build path is supported. Backend selection differs by build system: CMake
prefers SDL3, then SDL2, then Windows GDI, then the headless `none` backend;
Make selects `BACKEND` and `OSTYPE` in `config.default`; MSVC uses the
solution's backend projects. Do not put backend-specific behavior in the
shared simulation code.

## Project memory

This file is the memory for this project. The repository memory tool is not
available here (it fails with "repository was not found"), so record durable
rules and non-obvious facts in this section instead. Keep entries short, check
them against the code, and do not add secrets or personal data.

- Never bump version numbers (for example `SIM_SAVE_MINOR` or
  `SIM_SERVER_MINOR` in `src/simutrans/simversion.h`).
- `env_t::rdwr()` (`settings.xml`) is read in order and gated by the savegame
  version, so new fields there would need a version bump. Persist new client
  settings without appending fields to it.
- Only the rail vehicle classes call `convoi_t::set_next_stop_index()`
  (`src/simutrans/vehicle/rail_vehicle.cc`). The `brake_speed_soll` stop
  braking in `convoi_t::calc_acceleration()` therefore never applies to road,
  water, or air convoys.

## Data, scripts, and generated files

Paksets and language files are runtime data, not built into the executable.
Use `tools/get_pak.sh`/`tools/get_pak.ps1` and the language-file helpers when a
manual scenario run needs them. Do not commit generated build directories,
downloaded paksets, logs, or generated revision/configuration output.

Squirrel scenario tests use the API exposed from `src/simutrans/script/api`.
Keep test helpers and expected-script-error declarations aligned with the
runner’s error classification in `tools/run-automated-tests.sh`; an expected
error must occur exactly as declared. Python protocol tests are black-box
tests, so prefer asserting the public packet/server behavior over reaching into
implementation details.

The repository README also states that the GitHub mirror is not the upstream
development channel and directs contributors to the Simutrans forums for
patches and bug reports; preserve that project workflow when preparing changes.
