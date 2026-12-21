# Linux development setup

A Debug build with your distribution's libraries, the tests, and debugging in
VS Code. Install the dependencies first, as in
[build from source](../build-from-source.md#linux). The full build reference
(prefix mode, Windows, agent builds) is [building](building.md).

## Debug build and tests

```sh
cmake --preset linux-system-debug
cmake --build --preset linux-system-debug
ctest --preset linux-system-debug
./build/ide/linux-system-debug/ketupaview
```

The build stages the KDE image-format plugins next to the executable and uses
the system libraries at run time; it needs no vcpkg and no environment
variables. [Testing](testing.md) describes the test suites.

## Your own Qt SDK

If the distribution's Qt is older than 6.11, use the official Qt 6.12 SDK
(with Image Formats and Multimedia) through an ignored `CMakeUserPresets.json`
in the project root:

```json
{
  "version": 3,
  "configurePresets": [
    {
      "name": "linux-sdk-debug",
      "inherits": "linux-system-debug",
      "cacheVariables": {
        "CMAKE_PREFIX_PATH": "$penv{HOME}/Qt/6.12.0/gcc_64"
      }
    }
  ],
  "buildPresets": [
    {"name": "linux-sdk-debug", "configurePreset": "linux-sdk-debug"}
  ],
  "testPresets": [
    {"name": "linux-sdk-debug", "configurePreset": "linux-sdk-debug",
     "output": {"outputOnFailure": true}}
  ]
}
```

It builds into `build/ide/linux-sdk-debug`. Keep one Qt per build directory.

## VS Code / Code - OSS

Extensions:

- **CMake Tools** (`ms-vscode.cmake-tools`)
- **CodeLLDB** (`vadimcn.vscode-lldb`) for debugging. Code - OSS, Arch's
  packaged editor, cannot use Microsoft's `cppdbg` adapter ("Couldn't find a
  debug adapter descriptor for debug type 'cppdbg'").
- Optional: **clangd** (`llvm-vs-code-extensions.vscode-clangd`)

Open the repository root, choose the configure preset `linux-system-debug`
(or `linux-sdk-debug`), then the matching build preset.

Optional `.vscode/settings.json` (ignored by Git), so **CMake: Debug** uses
CodeLLDB too:

```json
{
  "cmake.useCMakePresets": "always",
  "cmake.configurePreset": "linux-system-debug",
  "cmake.buildPreset": "linux-system-debug",
  "cmake.buildBeforeRun": true,
  "cmake.debugConfig": {
    "type": "lldb",
    "request": "launch",
    "stopOnEntry": false
  }
}
```

Optional `.vscode/launch.json` for **F5**:

```json
{
  "version": "0.2.0",
  "configurations": [
    {
      "name": "KetupaView (Linux CodeLLDB)",
      "type": "lldb",
      "request": "launch",
      "program": "${command:cmake.launchTargetPath}",
      "cwd": "${workspaceFolder}",
      "args": []
    }
  ]
}
```

To force native Wayland, add `"env": {"QT_QPA_PLATFORM": "wayland"}` to the
configuration.

If a user preset does not appear, check it with `cmake --list-presets=all` and
run **Developer: Reload Window**.

## Troubleshooting

| Problem | Fix |
| --- | --- |
| `libqtiff.so` not found | The selected Qt lacks Qt Image Formats |
| `WebP`, `LibRaw` or `OpenJPEG` not found | Install the distribution's development package; this build never downloads them |
| No platform plugin at run time (own SDK) | `bin/qmake -query QT_INSTALL_PLUGINS` of that SDK must contain `platforms/libqwayland.so` or `libqxcb.so` |
| Odd errors after changing Qt or preset type | Use a new build directory; never switch an existing one between Qt versions or between `linux-system-*` and `linux-debug` |

A working Arch build says nothing about the release packages: the AppImages
and the Flatpak are built and tested by CI ([releasing](releasing.md)).
