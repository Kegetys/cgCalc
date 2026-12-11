# cgCalc

An RPN calculator for graphics programmers, for Windows, Linux and Android.

<img src="docs/screenshot-desktop.png" height="480" alt="cgCalc on Windows, vector page">

- Vectors: vec2, vec3 and vec4 as single stack items. The vector functions are dot, cross, normalize, length,
  distance, lerp, reflect, project and angle. Math works per component, and scalars broadcast as in HLSL / GLSL.
- IEEE float modes: f8 (E4M3), f16, bf16, f32 and f64. Every value is rounded to the format, with round to
  nearest even and subnormals. Basic operations give the same bits as the hardware. An optional mode rounds
  every step, as on a GPU.
- 64-bit integer math, bit operations, and hex / binary views of integers and of float bit patterns.
- Unlimited stack and undo / redo. Copy and paste use code formats: `0xFF`, `0b101`, `(1, 2, 3)`, `float3(1, 2, 3)`.
- The layout follows the window shape (portrait, landscape, half, display only). There are over 20 themes and a theme editor.

Web site:  ·  Releases: https://github.com/Kegetys/cgCalc/releases

## Building

The version is set in `src/version.h` (`CGCALC_VERSION_NUM`). Android reads it from there too. The Windows
VERSIONINFO in `src/win32/cgCalc.rc` is updated by hand.

### Windows

Visual Studio 2022 (v143, C++17). Open `cgCalc.sln` and build **Release | x64**, or:
```
msbuild cgCalc.sln -p:Configuration=Release -p:Platform=x64
```
The output is `bin\Release\cgCalc.exe`: a single exe with the CRT linked statically and no dependencies
beyond Windows 10.

### Linux

X11 (on Wayland through XWayland), drawn with Cairo + Pango. It needs CMake 3.16+, g++ and pkg-config:
```
sudo apt install cmake g++ pkg-config libcairo2-dev libpango1.0-dev libx11-dev libxext-dev
cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux -j
build/linux/cgCalc
```
`cmake --install build/linux --prefix ~/.local` installs the program, `cgcalc.desktop` and the icons.

Packages: `tools/linux/package.sh` builds a `.deb` and an `.rpm` into `build/pkg/`. It builds them in a Docker
container on Ubuntu 22.04, so they also install on newer distributions (Debian 12+, Ubuntu 22.04+, Mint 21+,
Fedora, openSUSE). Without Docker, `cpack --config build/linux/CPackConfig.cmake` packages the local build,
but only for that distribution version and newer.

### Android

`android/` is a Gradle project (AGP 8.13, Kotlin 2.2, Jetpack Compose, NDK 30, CMake 3.22+, JDK 17+; Android 9+).
Use Android Studio, or the JDK that ships with it:
```
cd android
gradlew assembleRelease
```
The release APK is signed with the debug key (`app/build/outputs/apk/release/app-release.apk`).

### All at once

`tools/build-release.ps1` builds every version and puts them in `../releases/draft/`: the Windows zip (exe +
`readme.txt`), the `.deb`, the `.rpm` and the `.apk`. The Linux packages need WSL with Docker.
`-SkipWindows`, `-SkipLinux` and `-SkipAndroid` leave a platform out.

## Source layout

| Path | |
|---|---|
| `src/Calc.*` | The engine: stack, values, all operations, float rounding, formatting, undo. Portable C++17. |
| `src/Settings.*` | Settings, themes and the ini format. Portable. |
| `src/model/` | The shared UI model: commands, keypad rows, keyboard mapping, display state. |
| `src/desktop/` | The desktop view shared by Windows and Linux: layouts and drawing through a `Painter` interface. |
| `src/win32/` | Windows: Direct2D / DirectWrite, window, settings dialog. Only this folder includes `windows.h`. |
| `src/linux/` | Linux: Xlib, Cairo + Pango, its own popups and settings window. No toolkit. |
| `android/` | Android: the JNI bridge to the model and the Compose UI. |
| `tools/test/` | Engine console tests and screenshot tools. |
| `tools/makeicon.ps1` | Draws the app icon for every platform. |
| `docs/` | The screenshot in this file. |

## Tests

- `tools/test/engine/*.cpp`: console tests of the engine. Build one with `tools\test\engine\build.bat t`
  (in a VS developer prompt) and read what it prints.
- `tools/test/shot.ps1` and `tools/test/linux/xshot.cpp` start cgCalc, send it input and save a screenshot.
  `baseline.ps1` takes a fixed set of shots, and `compare.ps1` compares two sets pixel by pixel.

## License

See [LICENSE](LICENSE).
