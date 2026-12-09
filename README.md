# Vector2

A small C++17 wxWidgets desktop app displaying linked shapes. Drag a node with the left mouse button to move it; its links follow automatically.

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

## GitHub

The included GitHub Actions workflow builds on Windows and Ubuntu for pushes, pull requests, and manual runs. To publish this folder, create an empty GitHub repository, then initialize Git locally, commit the files, add the repository as `origin`, and push your branch. Do not commit the generated `build`, `.vs`, or `vcpkg_installed` directories.
