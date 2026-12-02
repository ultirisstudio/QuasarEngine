# Contributing to QuasarEngine

Read the [README](README.md) first to build the project and run the tests.

## Workflow

1. Pick an issue from the project board, or open one before starting a large change.
2. Create a branch from an up-to-date `master`.
3. Open a pull request and fill in the template. Link the issue with `Closes #N`.
4. The pull request is squash merged once the checks pass and the review is done.

Everything in the repository is written in English: code, comments, commit messages, issues and pull requests.

## Before you push

Every pull request must pass these checks. Run them locally first:

| Check | Command |
|---|---|
| Build | `cmake --build --preset <preset>` |
| Unit tests | `ctest --preset <preset>` |
| Formatting | `clang-format --dry-run --Werror <file>` |
| Static analysis | `run-clang-tidy -p build/<preset> '/(engine\|sandbox\|editor\|tests)/src/'` |
| Documentation | `doxygen docs/Doxyfile` |

Warnings are treated as errors. The CI builds on Windows with MSVC and on Linux with GCC and Clang, in Debug and
Release, so code that builds on your machine can still fail on another compiler.

## Sanitizers

The sanitizers add checks to a program while it runs. The program stops with a report on the first memory error,
undefined behavior or data race, and lists the memory leaks when it exits. The CI runs the unit tests with them.

| Preset | Checks |
|---|---|
| `windows-asan` | Memory errors |
| `linux-gcc-asan`, `linux-clang-asan` | Memory errors, memory leaks and undefined behavior |
| `linux-gcc-tsan`, `linux-clang-tsan` | Data races and undefined behavior |

To check the sandbox or the editor, build one of these presets and run the program as usual. For example, on Linux:

```sh
cmake --preset linux-clang-asan
cmake --build --preset linux-clang-asan
ctest --preset linux-clang-asan
build/linux-clang-asan/bin/Debug/QuasarSandbox
```

On Windows, use the `windows-asan` preset the same way, or select it in Visual Studio. The programs are in
`build/windows-asan/bin/Debug`. When a check fails under the Visual Studio debugger, it stops on the faulty line.

To judge a change of the rendering, the sandbox captures the same reference views every time: a day, a sunset, a night,
a closed room lit by lamps, and three views of Sponza when a Sponza model is in the `models` folder of the sandbox
resources. Run `QuasarSandbox --reference-views <folder>`, or use "Capture" in the "Scene" panel. It saves one PNG per
view into the folder, and the command line version closes the sandbox when it is done. A pull request that changes the
rendering shows these views before and after the change.

On Linux, if a program stops at startup with an error about memory mappings, run `sudo sysctl vm.mmap_rnd_bits=28`.

## Code style

The formatting is defined in `.clang-format`. Use clang-format 18, like the CI (`pip install clang-format==18.1.8`),
and format the files you change with `clang-format -i <file>` or with format on save in your editor.

- All engine code is in the `Quasar` namespace.
- Types and functions use PascalCase. Members start with `m_`, static members with `s_`.
- Public headers go in `engine/include/quasar/`, source files in `engine/src/`, in the folder of their area (see
  below). Include engine headers with `#include <quasar/...>`, and private headers of `engine/src/` with their folder,
  for example `#include <renderer/api/GraphicsContextFactory.h>`.
- Only the code of `platform/<api>` may use a graphics API, such as OpenGL, glad or the ImGui renderer backend of
  that API. The rest of the engine uses the interfaces of the `renderer/api` folder, so that another API can be added
  without changing it.
- New engine files must be added to `target_sources` in `engine/CMakeLists.txt`.
- Errors are reported with `std::optional` or `bool`, and a `QUASAR_ENGINE_ERROR` message. Do not throw exceptions.

The engine is split in folders, with the same names in `engine/include/quasar/` and `engine/src/`:

| Folder | Content |
|---|---|
| `asset` | The asset handles, the registry of the assets of a project, the material files, the models and the asset manager |
| `core` | The application, its layers and its window, the entry point, and the base macros and types |
| `events` | The events and their dispatcher |
| `imgui` | The ImGui layer, its theme, and the widgets that show the performance and change the graphics settings |
| `input` | The keyboard, the mouse and the gamepads, with their codes and the `Input` functions |
| `io` | Files, paths and the folders of the application |
| `localization` | The translated texts and their layout |
| `log` | The engine and application loggers |
| `platform` | The code of each graphics API, in `platform/<api>`, such as `platform/opengl` |
| `renderer` | The Renderer, the cameras, the colors, the images and the frame profiler |
| `renderer/api` | The interfaces that do not depend on a graphics API, such as `GraphicsContext`, `Shader` and `Texture2D` |
| `renderer/effects` | The fullscreen passes, the ambient occlusion and the post-processing, such as the bloom and the tone mapping |
| `renderer/lighting` | The lights, the shadows and the environments that light a scene |
| `renderer/material` | The materials, their pipelines and the textures that they read |
| `renderer/mesh` | The meshes and the primitive shapes |
| `scene` | The scenes, their entities and components, and the SceneRenderer that draws them |
| `time` | Timers and the duration of a frame |

## Static analysis

clang-tidy 18 reads the code without running it and reports bugs and risky code, such as a use after `std::move`, an
empty `std::optional` that is read, or a name that does not follow the code style. The checks are listed in
`.clang-tidy`, and `tests/.clang-tidy` changes a few of them for the tests. Every report is an error.

On Linux, configure a preset, then run `run-clang-tidy` from the repository root (see the table above). In Visual
Studio, use Analyze > Run Code Analysis.

In a pull request, the CI only checks the source files that the changes affect: the changed files and the files that
include a changed file. To check the same files before pushing, pass the list of
`.github/scripts/affected_translation_units.py --build build/linux-clang-debug --base origin/master` to `run-clang-tidy`.

When a report is wrong for one line, explain why in a comment, then silence it for that line only:

```cpp
// The only application, reached from anywhere with Application::Get()
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
Application* s_Instance = nullptr;
```

## Tests

Tests use [doctest](https://github.com/doctest/doctest) and live in `tests/src/`, one file per class, in the folder of
the engine area that they test, for example `tests/src/core/UUIDTests.cpp` or
`tests/src/renderer/lighting/OpenGLEnvironmentTests.cpp`. The tests that need an OpenGL context start with `OpenGL`,
and the tests of the OpenGL classes themselves are in `tests/src/platform/opengl/`. The tests of the editor are in
`tests/src/editor/`. New files are found automatically after the next CMake configure.

Each `TEST_CASE` becomes its own CTest test, so its name must not contain a comma or `*`. Write it as a short
sentence: `TEST_CASE("A default UUID is invalid")`.

### What to test

Test what the code does, not more and not less:

- Check results and behavior: return values, state, the events sent, the order of the calls. A test fails only when
  the behavior changes.
- Do not check values that can change without breaking anything: titles, names and sizes of windows and
  applications, file names of resources, the text of `ToString()` and of log messages, and default settings such as
  dead zones. Set them in the test, read them from the code, or compare two of them, for example
  `event.ToString() == event.GetName()` or `WindowSpecification{}.Width`. A test must fail only when something can go
  wrong for the user, never because a name was changed.
- Do not read the text of log messages to check something else. Check the level of the messages instead, with
  `TestHelpers::HasLogAtLeast()`: "no error was logged", "a warning was logged". When writing a message is the job of
  the tested code, as for `ScopedTimer`, check only the data it must contain, such as a name or a duration, not its
  wording.
- Do not test the standard library or the third-party libraries, for example that a `std::shared_ptr` counts its
  references.
- The same behavior is tested on Windows and Linux. A test is limited to one platform only for code that only exists
  on that platform, or when it needs a tool that only exists there, such as the options of the Mesa driver on Linux.

Each test runs in its own process, and the test presets run 4 of them at a time, as many as the CI runners have cores.
Add `-j <count>` to run more of them at a time, for example `ctest --preset <preset> -j 16` on a computer with 16 cores.

The tests create hidden windows with SDL, and send them input by putting SDL events in the queue, as the system does.
On Linux, they use the X11 driver of SDL, which supports the ImGui windows that leave the main window, so they need an
X server. On a computer without a desktop, run them with
`xvfb-run -a -s "-screen 0 1280x1024x24 -noreset" ctest --preset <preset>`, from the `xvfb` package. Without
`-noreset`, the server resets each time its last window closes, and the windows of the tests that run at the same time
cannot connect while it resets.
Tests that need an OpenGL context create their windows with `TestHelpers::CreateWindowWithContext()` or
`TestHelpers::CreateApplicationWithContext()`, and use the installed driver. The CI installs the Mesa software driver,
because its runners have no GPU. The window of the editor and the ImGui windows that a test moves outside the main window
can appear on the screen for a moment.

### Test helpers

The helpers shared by the tests are in `tests/src/helpers/`, and are included with their folder, for example
`#include "helpers/NullWindow.h"`:

| Header | Content |
|---|---|
| `LogHelpers.h` | `ScopedLog`, which starts and stops the loggers for one test, and `HasLogAtLeast()` |
| `GamepadEvents.h` | `UpdateGamepads()`, which reads the gamepads once and records their events, and the expected events to compare them with |
| `NullWindow.h` | Hidden windows and applications, with or without an OpenGL context, and functions that send them SDL events. The applications read no gamepads |
| `TestLayers.h` | `ClosingLayer`, which closes the application after a number of frames |
| `TemporaryFiles.h` | `TemporaryFolder`, `TemporaryFile` and `ScopedCurrentDirectory`, removed or put back at the end of the test |
| `ScopedEnvironmentVariable.h` | Changes an environment variable during a test (Linux only) |
| `MathHelpers.h` | `IsNear()` for floats and vectors, with a tolerance |
| `ModelFiles.h` | `WriteQuadsGltf()`, a small glTF file with two quads, two materials and a texture inside the file |
| `RenderHelpers.h` | The colors read from a framebuffer or the window, `CreateShader()` from GLSL text, `CreatePanorama()` and `CreateHorizonEnvironment()` |
| `ImageFiles.h` | Writes small image files, such as TGA, for the tests that load images |
| `HeadlessImGui.h` | An ImGui context without a window, which draws frames, types, presses keys, clicks and keeps the text copied to the clipboard |
| `EditorLocale.h` | `UseEditorLocale()`, which loads the texts of the editor in a known language |
| `FakeFileDialog.h` | A file dialog backend that records its requests, for the tests of the folder pickers |

### Coverage

The coverage tells which code the unit tests run: the lines, the functions, and the conditions, where each part of a
condition such as `a && b` must be seen both true and false. It shows where tests are missing, not whether the tests
are good: a line can run in a test that checks nothing about it.

The "Measure the test coverage" job of the Documentation workflow measures it on Linux with GCC 14, for the code of
`engine/` and `editor/`. GCC 14 measures the conditions of the source code, while the branches that GCC counts also
include the ones that the compiler adds, such as the initialization of a `static` variable, so the badge shows the
conditions. The summary of each run shows the three percentages, and the detailed report, line by line, is
in the `coverage` artifact of the run. The report of `master` is published at
https://ultirisstudio.github.io/QuasarEngine/coverage/, next to the badges of the README.

The entry points of the programs, `engine/src/core/EntryPoint.cpp` and `editor/src/editor.cpp`, are not measured: only
the programs run them, never the tests. A line of a template counts as run when one of its instances runs it, so an
instance that only the sandbox uses does not lower the coverage of the engine. The conditions of
`QUASAR_ENGINE_ASSERT` are not measured either, because a test cannot make an assertion fail, nor the ones that GCC
puts on a closing brace, which come from the cleanup that it adds and not from the code.

To measure it locally on Linux, install GCC 14 (`sudo apt install g++-14`) and [gcovr](https://gcovr.com)
(`pipx install gcovr`), then run from the
repository root. The `ninja` and first `find` commands remove the files left by a source file that was moved or deleted,
because gcovr fails on them:

```sh
cmake --preset linux-gcc-coverage
cmake --build --preset linux-gcc-coverage
ninja -C build/linux-gcc-coverage -t cleandead
find build/linux-gcc-coverage -name '*.gcno' -exec sh -c 'for file; do [ -e "${file%.gcno}.o" ] || rm "$file"; done' sh {} +
find build/linux-gcc-coverage -name '*.gcda' -delete
xvfb-run -a -s "-screen 0 1280x1024x24 -noreset" ctest --preset linux-gcc-coverage
mkdir -p build/coverage && gcovr --html-nested build/coverage/index.html --print-summary
```

The counters add up from one run of the tests to the next, so the `find` command removes those of the previous run.
The settings of gcovr, such as the folders that are measured, are in `gcovr.cfg`. Code that only builds on Windows is
never run on Linux, so it shows as not covered.

## Documentation

The API reference is generated by Doxygen from the headers in `engine/include`. Every public element must be
documented, or the "Check documentation" job fails.

```cpp
/// \file
/// \brief Functions to read a whole file from the disk.
/// \author Kurogenshi
/// \date 2026-10-19

/// @brief Reads a whole binary file, byte for byte.
/// @param path Path of the file to read.
/// @return The bytes of the file, or no value if it cannot be read.
std::optional<std::vector<std::byte>> ReadBinaryFile(const std::filesystem::path& path);
```

- Each header starts with a `\file` comment.
- Each class, function, alias and macro has a `///` comment just before it.
- Fill in every `@param` and `@return`, or leave them out. An empty tag shows an empty section on the site.
- A line without `///` ends the comment, so separate paragraphs with an empty `///` line.
- Put code between backticks, for example `` `#ifdef` ``. Otherwise Doxygen can read it as a command.
- A macro defined differently per platform or build type is documented once with `/// \def NAME`, placed before the
  `#ifdef`.
- Private members and `.cpp` files use normal `//` comments.

To check the documentation locally, install Doxygen 1.18.0 and run from the repository root (the `build` folder
must exist):

```sh
git submodule update --init external/doxygen-awesome-css
doxygen docs/Doxyfile
```

It must print nothing. The site is generated in `build/docs/html/index.html`.
