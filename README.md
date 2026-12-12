# Vector2

Vector2 is an early C++17/wxWidgets vector drawing application inspired by Vector for the Psion. This first milestone supports step-by-step line drawing on an A4 page (1:1, millimetres). It saves and opens its own SVG subset; arbitrary SVG files are not yet supported.

The application icon is derived from `vector.gif`: `assets/vector.ico` provides Windows executable and window icons, and `assets/vector.xpm` provides the window icon on other platforms. Both are embedded at build time.

## Using the application

- Click to set a line's start point, move the mouse to preview, and click to set its end. Continue drawing more lines in the same way. Press Escape to cancel an unfinished line.
- The red cross marks the last confirmed point. It stays in drawing coordinates as the view changes. Drawing outside the page is allowed, but SVG viewers may clip it at the page edge.
- Grid and endpoint snapping are enabled by default; use **Snap** to toggle both. Grid spacing is 5 mm. Nearby existing line endpoints take priority.
- **View > Show grid** displays dots along every fifth row and column; those rows and columns show every grid point. Dot size follows their on-screen spacing, within DPI-aware limits. Grid visibility is independent of snapping and extends outside the page. At low zoom, points are thinned to avoid crowding; snap spacing remains 5 mm. The grid is a view aid and is not saved in SVG drawings.
- Use **View** (V) to navigate without drawing; left-drag pans in this mode. Select **Line** (L) to draw again. Switching modes cancels an unfinished line.
- Use the mouse wheel to scroll vertically, Shift+wheel to scroll horizontally, and Ctrl+wheel or the toolbar to zoom. You can also use the scrollbars, or middle-drag to pan in either mode. **Fit page** returns to the page. Zoom does not alter drawing geometry.
- Use New, Open, Save and Save As for SVG files, and Undo/Redo for completed lines. The application asks before discarding unsaved changes.

SVG files with content outside the supported subset are rejected rather than silently discarded. Page settings, additional drawing tools, shapes, symbols and connectors are planned for later milestones.

## Build on Windows with Visual Studio and vcpkg

Install Visual Studio 2022 or newer with the **Desktop development with C++** workload, CMake 3.21 or newer, Git, and [vcpkg](https://learn.microsoft.com/en-us/vcpkg/get_started/get-started?pivots=shell-powershell). Bootstrap vcpkg as described in its installation guide. From PowerShell, set `VCPKG_ROOT` to the root of your vcpkg checkout, then run:

```powershell
$env:VCPKG_ROOT = 'C:\path\to\vcpkg'
cmake -S . -B build -A x64 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake"
cmake --build build --config Release
.\build\Release\vector2.exe
```

The vcpkg manifest installs wxWidgets and its dependencies on the first configure. It pins the dependency registry baseline for repeatable builds; this initial build may take some time. Use a vcpkg checkout with access to the pinned baseline. Alternatively, configure the CMake project in Visual Studio with the vcpkg toolchain file set in your local CMake configuration.

## Build on Ubuntu

```sh
sudo apt-get update
sudo apt-get install -y cmake g++ libwxgtk3.2-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/vector2
```

The app needs a graphical desktop session to run. Other platforms can use an installed wxWidgets package or vcpkg with an appropriate compiler and toolchain.

## Tests

Run `ctest --test-dir build -C Release --output-on-failure` after building. For single-configuration generators, omit `-C Release`.

## GitHub

The included GitHub Actions workflow builds on Windows and Ubuntu for pushes, pull requests, and manual runs.
To publish this folder, create an empty GitHub repository, then initialize Git locally,
commit the files, add the repository as `origin`, and push your branch.
Do not commit the generated `build`, `.vs`, or `vcpkg_installed` directories.
