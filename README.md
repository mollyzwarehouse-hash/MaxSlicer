<<<<<<< HEAD
# MaxSlice Native

**A native Windows slicer and printer manager for the original QIDI X-MAX.**

MaxSlice Native brings model preparation, PrusaSlicer-based slicing, G-code preview, and QIDI printer file transfer into one desktop application. It is built with C++20, Dear ImGui, and Direct3D 11. The desktop application does not require Python, Qt, or a web renderer.

> **Printer compatibility:** The generated printer profile targets the original QIDI X-MAX. It is not a profile for the X-MAX 3 or other QIDI models.

## What it can do

### Prepare models

- Import STL, OBJ, and 3MF models
- Import multiple models and arrange them on the 300 x 250 mm build plate
- Move, rotate, scale, duplicate, hide, and remove objects
- Center models on the bed, drop them to the bed, or place a selected face onto it
- Create random-rotation copies or orient copies for packing on the bed
- Check model placement against the 300 x 250 x 300 mm build volume before slicing

### Configure and slice

- Choose starting presets for PLA, PETG, ABS, ASA, TPU, PC, and ASA-CF
- Select draft, standard, or fine quality and 0.2, 0.4, 0.6, or 0.8 mm nozzle sizes
- Adjust layer height, infill, walls, speeds, supports, brim, temperatures, cooling, and Z offset
- Optionally tune temperature and flow for overhang and bridge features
- Generate G-code with a QIDI X-MAX Original profile through the PrusaSlicer command-line interface
- Keep the app responsive while slicing runs in the background
- Save the combined model, generated profile, and slicer log beside the output G-code

### Review the toolpath

- View generated G-code as a 3D toolpath and inspect it by layer
- Play through layers or isolate the current layer
- Adjust feature visibility, color, opacity, bead thickness, and section cuts
- Color the preview by commanded nozzle temperature when temperature data is present
- Save and reopen `.maxslice` projects

After a successful slice, the **G-code nodes** editor groups the actual output into layer and feature sections. Select a section to inspect or edit its commands, then apply edits to the sliced file. The editor preserves the source order and untouched file contents. Dragging nodes changes only their visual layout. Sections over 1 MiB are visible but read-only in the editor.

### Connect to a QIDI printer

- Discover compatible printers on the local network
- Check printer status and browse files exposed by the printer
- Upload G-code from the PC and start printing after upload completes
- Start a print from a file already on the printer
- Save a local copy or delete selected printer files

The legacy printer interface does not provide authentication or encryption. Use printer discovery and file operations only on a trusted local network. Printer commands are source-verified against QIDI's X-MAX client definitions, but have not been verified on physical printer firmware.

## Quick start

1. Install the requirements listed below.
2. Run `build.bat`. It configures the project, builds the app and core tests, runs the tests, then launches MaxSlice.
3. Import one or more STL, OBJ, or 3MF models.
4. Arrange the models and check that they fit within the build volume.
5. Choose the material, quality, nozzle, and other print settings.
6. Select **Slice plate**, choose where to save the G-code, and wait for slicing to finish.
7. Review the toolpath preview. Open **G-code nodes** to inspect or edit feature sections after a successful slice.
8. Connect to the printer to upload and start a print, or transfer the G-code using another method.

On first launch, MaxSlice searches common install locations, the system `PATH`, and the project tools folder for PrusaSlicer. If it is not found, the app automatically starts setup. The official Windows release is downloaded, checked against its published SHA-256 digest, and extracted under `tools\PrusaSlicer`. Internet access is needed for this setup.

## Requirements

- Windows 10 or Windows 11
- Visual Studio 2022 or newer with **Desktop development with C++**, including MSVC, the Windows SDK, and CMake tools
- CMake 3.24 or newer
- Git for Windows
- Internet access on the first CMake configure so the pinned UI and 3MF dependencies can be fetched
- Internet access on first launch if PrusaSlicer is not already installed
- A Direct3D 11 compatible graphics adapter for the desktop application

## Build

The recommended Windows build uses the included script:

```powershell
.\build.bat
```

The script selects an available Visual Studio generator, configures a 64-bit build, builds the Release app and core tests, runs the tests, and launches the app. If CMake cannot detect a Visual Studio generator, run it from a Visual Studio Developer PowerShell or Command Prompt.

To start the app again after building:

```powershell
.\run.bat
```

The executable is normally located at `build\Release\MaxSlice.exe`.

The portable core tests can also be built on non-Windows platforms. The Win32 and Direct3D 11 desktop application is Windows-only.

## Basic controls

- Select an object in the Objects pane to edit its transform
- Use the XYZ controls to nudge position, rotation, or scale
- Right-click a model to view mesh properties
- Use **Auto arrange** to arrange visible models on the bed
- Choose **Put on face**, then click a face in the viewport to place it on the bed
- Use the build plate context menu to open plate and preview settings
- Drag with the configured camera button to orbit
- Hold Shift while dragging to pan
- Use the mouse wheel to zoom
- Use **Frame object** to center the selected object and fit it to the viewport

Camera mouse bindings can be changed in build plate settings. The viewport supports close inspection down to 0.05 mm camera distance.

## Printer profile notes

The generated profile is a conservative starting point for the original single-extruder QIDI X-MAX. It includes the 300 x 250 x 300 mm build envelope, a front-left origin, 1.75 mm filament, Marlin-flavoured G-code, selected nozzle size, temperatures, retraction, cooling, and print settings.

The profile's motion limits are for print-time estimates only. They are not emitted as firmware commands. The start G-code includes a single QIDI-style purge pass positioned slightly inward from the build plate edge. Check the resulting G-code and compare it with a known-good profile for your printer before printing. Temperature and retraction values are starting points, not guarantees for a modified machine.

Use a wear-resistant nozzle for carbon-fibre-filled filament. Check the actual hotend and bed temperature limits of your printer before using high-temperature or filled materials. A first-layer test is recommended after changing printer settings.

## Known limitations

- The 3MF importer currently reads the first directly embedded mesh object. Component-only assemblies and build-item transform hierarchies are not expanded.
- The toolpath preview retains up to 1.5 million segments. Full-file statistics and bounds are still computed, and the app warns when the preview limit is reached.
- The G-code feature editor is available only for G-code produced by a successful MaxSlice slicing job. Loading an external G-code file does not enable it.
- The feature editor allows direct G-code edits. It does not validate commands against printer firmware, so review edits before printing.
- Printer network operations have not been validated against physical printer firmware.

## Tests

The portable core test suite covers mesh import, model bounds and arrangement, profile generation, project save and load, G-code parsing, feature indexing, source-preserving G-code edits, and related core behavior.

Run the tests with:

```powershell
ctest --test-dir build -C Release --output-on-failure
```

## Project structure

```text
MaxSliceNative/
  CMakeLists.txt
  build.bat
  run.bat
  assets/
  config/
  src/
    app/
    core/
    renderer/
  tests/
```

## Technologies and dependencies

- C++20 and CMake
- Dear ImGui 1.93.1 for the user interface
- ImGuizmo 1.83 for viewport transforms
- Direct3D 11 for Windows rendering
- miniz 3.1.2 and tinyxml2 11.0.0 for 3MF import
- PrusaSlicer CLI for G-code generation
- QIDI X-MAX Original machine definitions as a reference for the printer profile

CMake fetches the pinned Dear ImGui, ImGuizmo, miniz, and tinyxml2 sources during the first Windows configure. Their source is not bundled in the project archive.

## Troubleshooting graphics startup

MaxSlice uses Direct3D 11 and attempts a software adapter fallback if hardware device creation fails. The startup error dialog reports the failing initialization stage and HRESULT. For additional details, run `dxdiag` and check the Display tab for the graphics adapter and supported feature levels. Install a current driver from the graphics adapter or PC manufacturer, then try again.

## References

- [PrusaSlicer](https://www.prusa3d.com/page/prusaslicer-424/)
- [QIDI X-MAX Original machine definition](https://github.com/QIDITECH/Qidi-Print/blob/main/resources/definitions/x-max.def.json)
- [QIDI shared printer definition](https://github.com/QIDITECH/Qidi-Print/blob/main/resources/definitions/qidi.def.json)
- [Dear ImGui](https://github.com/ocornut/imgui)
- [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo)
- [miniz](https://github.com/richgel999/miniz)
- [tinyxml2](https://github.com/leethomason/tinyxml2)

The QIDI bed mesh is derived from Qidi-Print's X-MAX mesh. Its license notice is included at `assets/Qidi-Print-LICENSE.txt`.
=======
# MaxSlice Native

**A native Windows slicer and printer manager for the original QIDI X-MAX.**

MaxSlice Native brings model preparation, PrusaSlicer-based slicing, G-code preview, and QIDI printer file transfer into one desktop application. It is built with C++20, Dear ImGui, and Direct3D 11. The desktop application does not require Python, Qt, or a web renderer.

> **Printer compatibility:** The generated printer profile targets the original QIDI X-MAX. It is not a profile for the X-MAX 3 or other QIDI models.

## What it can do

### Prepare models

- Import STL, OBJ, and 3MF models
- Import multiple models and arrange them on the 300 x 250 mm build plate
- Move, rotate, scale, duplicate, hide, and remove objects
- Center models on the bed, drop them to the bed, or place a selected face onto it
- Create random-rotation copies or orient copies for packing on the bed
- Check model placement against the 300 x 250 x 300 mm build volume before slicing

### Configure and slice

- Choose starting presets for PLA, PETG, ABS, ASA, TPU, PC, and ASA-CF
- Select draft, standard, or fine quality and 0.2, 0.4, 0.6, or 0.8 mm nozzle sizes
- Adjust layer height, infill, walls, speeds, supports, brim, temperatures, cooling, and Z offset
- Optionally tune temperature and flow for overhang and bridge features
- Generate G-code with a QIDI X-MAX Original profile through the PrusaSlicer command-line interface
- Keep the app responsive while slicing runs in the background
- Save the combined model, generated profile, and slicer log beside the output G-code

### Review the toolpath

- View generated G-code as a 3D toolpath and inspect it by layer
- Play through layers or isolate the current layer
- Adjust feature visibility, color, opacity, bead thickness, and section cuts
- Color the preview by commanded nozzle temperature when temperature data is present
- Save and reopen `.maxslice` projects

After a successful slice, the **G-code nodes** editor groups the actual output into layer and feature sections. Select a section to inspect or edit its commands, then apply edits to the sliced file. The editor preserves the source order and untouched file contents. Dragging nodes changes only their visual layout. Sections over 1 MiB are visible but read-only in the editor.

### Connect to a QIDI printer

- Discover compatible printers on the local network
- Check printer status and browse files exposed by the printer
- Upload G-code from the PC and start printing after upload completes
- Start a print from a file already on the printer
- Save a local copy or delete selected printer files

The legacy printer interface does not provide authentication or encryption. Use printer discovery and file operations only on a trusted local network. Printer commands are source-verified against QIDI's X-MAX client definitions, but have not been verified on physical printer firmware.

## Quick start

1. Install the requirements listed below.
2. Run `build.bat`. It configures the project, builds the app and core tests, runs the tests, then launches MaxSlice.
3. Import one or more STL, OBJ, or 3MF models.
4. Arrange the models and check that they fit within the build volume.
5. Choose the material, quality, nozzle, and other print settings.
6. Select **Slice plate**, choose where to save the G-code, and wait for slicing to finish.
7. Review the toolpath preview. Open **G-code nodes** to inspect or edit feature sections after a successful slice.
8. Connect to the printer to upload and start a print, or transfer the G-code using another method.

On first launch, MaxSlice searches common install locations, the system `PATH`, and the project tools folder for PrusaSlicer. If it is not found, the app automatically starts setup. The official Windows release is downloaded, checked against its published SHA-256 digest, and extracted under `tools\PrusaSlicer`. Internet access is needed for this setup.

## Requirements

- Windows 10 or Windows 11
- Visual Studio 2022 or newer with **Desktop development with C++**, including MSVC, the Windows SDK, and CMake tools
- CMake 3.24 or newer
- Git for Windows
- Internet access on the first CMake configure so the pinned UI and 3MF dependencies can be fetched
- Internet access on first launch if PrusaSlicer is not already installed
- A Direct3D 11 compatible graphics adapter for the desktop application

## Build

The recommended Windows build uses the included script:

```powershell
.\build.bat
```

The script selects an available Visual Studio generator, configures a 64-bit build, builds the Release app and core tests, runs the tests, and launches the app. If CMake cannot detect a Visual Studio generator, run it from a Visual Studio Developer PowerShell or Command Prompt.

To start the app again after building:

```powershell
.\run.bat
```

The executable is normally located at `build\Release\MaxSlice.exe`.

The portable core tests can also be built on non-Windows platforms. The Win32 and Direct3D 11 desktop application is Windows-only.

## Basic controls

- Select an object in the Objects pane to edit its transform
- Use the XYZ controls to nudge position, rotation, or scale
- Right-click a model to view mesh properties
- Use **Auto arrange** to arrange visible models on the bed
- Choose **Put on face**, then click a face in the viewport to place it on the bed
- Use the build plate context menu to open plate and preview settings
- Drag with the configured camera button to orbit
- Hold Shift while dragging to pan
- Use the mouse wheel to zoom
- Use **Frame object** to center the selected object and fit it to the viewport

Camera mouse bindings can be changed in build plate settings. The viewport supports close inspection down to 0.05 mm camera distance.

## Printer profile notes

The generated profile is a conservative starting point for the original single-extruder QIDI X-MAX. It includes the 300 x 250 x 300 mm build envelope, a front-left origin, 1.75 mm filament, Marlin-flavoured G-code, selected nozzle size, temperatures, retraction, cooling, and print settings.

The profile's motion limits are for print-time estimates only. They are not emitted as firmware commands. The start G-code includes a single QIDI-style purge pass positioned slightly inward from the build plate edge. Check the resulting G-code and compare it with a known-good profile for your printer before printing. Temperature and retraction values are starting points, not guarantees for a modified machine.

Use a wear-resistant nozzle for carbon-fibre-filled filament. Check the actual hotend and bed temperature limits of your printer before using high-temperature or filled materials. A first-layer test is recommended after changing printer settings.

## Known limitations

- The 3MF importer currently reads the first directly embedded mesh object. Component-only assemblies and build-item transform hierarchies are not expanded.
- The toolpath preview retains up to 1.5 million segments. Full-file statistics and bounds are still computed, and the app warns when the preview limit is reached.
- The G-code feature editor is available only for G-code produced by a successful MaxSlice slicing job. Loading an external G-code file does not enable it.
- The feature editor allows direct G-code edits. It does not validate commands against printer firmware, so review edits before printing.
- Printer network operations have not been validated against physical printer firmware.

## Tests

The portable core test suite covers mesh import, model bounds and arrangement, profile generation, project save and load, G-code parsing, feature indexing, source-preserving G-code edits, and related core behavior.

Run the tests with:

```powershell
ctest --test-dir build -C Release --output-on-failure
```

## Project structure

```text
MaxSliceNative/
  CMakeLists.txt
  build.bat
  run.bat
  assets/
  config/
  src/
    app/
    core/
    renderer/
  tests/
```

## Technologies and dependencies

- C++20 and CMake
- Dear ImGui 1.93.1 for the user interface
- ImGuizmo 1.83 for viewport transforms
- Direct3D 11 for Windows rendering
- miniz 3.1.2 and tinyxml2 11.0.0 for 3MF import
- PrusaSlicer CLI for G-code generation
- QIDI X-MAX Original machine definitions as a reference for the printer profile

CMake fetches the pinned Dear ImGui, ImGuizmo, miniz, and tinyxml2 sources during the first Windows configure. Their source is not bundled in the project archive.

## Troubleshooting graphics startup

MaxSlice uses Direct3D 11 and attempts a software adapter fallback if hardware device creation fails. The startup error dialog reports the failing initialization stage and HRESULT. For additional details, run `dxdiag` and check the Display tab for the graphics adapter and supported feature levels. Install a current driver from the graphics adapter or PC manufacturer, then try again.

## References

- [PrusaSlicer](https://www.prusa3d.com/page/prusaslicer-424/)
- [QIDI X-MAX Original machine definition](https://github.com/QIDITECH/Qidi-Print/blob/main/resources/definitions/x-max.def.json)
- [QIDI shared printer definition](https://github.com/QIDITECH/Qidi-Print/blob/main/resources/definitions/qidi.def.json)
- [Dear ImGui](https://github.com/ocornut/imgui)
- [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo)
- [miniz](https://github.com/richgel999/miniz)
- [tinyxml2](https://github.com/leethomason/tinyxml2)

The QIDI bed mesh is derived from Qidi-Print's X-MAX mesh. Its license notice is included at `assets/Qidi-Print-LICENSE.txt`.
>>>>>>> 58a48b0a855ebad94a532cac6aed7a603e13548f
