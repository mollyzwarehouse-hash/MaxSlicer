# MaxSlicer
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

On first launch, MaxSlice searches common install locations, the system `PATH`, and the project tools folder for PrusaSlicer. If it is not found, the app offers automatic setup. The official Windows release is downloaded, checked against its published SHA-256 digest, and extracted under `tools\PrusaSlicer`. Internet access is needed for this setup.

## Requirements

- Windows 10 or Windows 11
- Visual Studio 2022 or newer with **Desktop development with C++**, including MSVC, the Windows SDK, and CMake tools
- CMake 3.24 or newer
- Git for Windows
- Internet access on the first CMake configure so the pinned UI and 3MF dependencies can be fetched
- Internet access on first launch if PrusaSlicer is not already installed
- A Direct3D 11 compatible graphics adapter for the desktop application
