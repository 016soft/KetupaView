# Optional VS Code setup

> For a first-time Linux workstation setup, see
> [Linux system-library development](../linux-development.md). Its
> `linux-system-debug` preset uses system libraries and needs no vcpkg.
> The `linux-debug` preset described below is the legacy controlled-prefix
> path, not the recommended Linux developer experience.



The repository intentionally ignores `.vscode/`. Keep the selected configure
preset and debugger settings local to your checkout; do not put Qt DLL locations,
compiler paths, or generated build paths in tracked files.

1. Install the CMake Tools and C/C++ extensions.
2. Set the platform SDK variables in [`../development.md`](../development.md).
3. Select `windows-debug` or `linux-debug` with **CMake: Select Configure
   Preset**. To make the selection deterministic on every VS Code start, add
   these ignored, machine-local workspace settings (use the matching preset):

   ```json
   {
     "cmake.useCMakePresets": "always",
     "cmake.configurePreset": "windows-debug",
     "cmake.buildPreset": "windows-debug"
   }
   ```

4. Configure, then select the `ketupaview` launch target. Use **CMake: Debug** /
   **CMake: Launch**, or a `launch.json` entry that resolves the program from
   CMake Tools' active launch target. Do not hard-code the executable path.

Example Windows `launch.json` entry:

```json
{
  "name": "KetupaView (CMake target)",
  "type": "cppvsdbg",
  "request": "launch",
  "program": "${command:cmake.launchTargetPath}",
  "args": [],
  "cwd": "${workspaceFolder}"
}
```

For Linux, use `"type": "cppdbg"` and configure `"MIMode": "gdb"` instead.
Build the selected target before launching, or use CMake Tools' **CMake: Debug**
command, which builds the active target as needed.

Keep any platform- or machine-specific launch configuration local under the
ignored `.vscode/` directory.
