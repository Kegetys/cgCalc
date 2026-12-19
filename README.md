# cgCalc

An RPN calculator for graphics programmers, for Windows, Linux and Android.

<img src="docs/screenshot-desktop.png" height="360" alt="cgCalc theme, vector page"> <img src="docs/screenshot-windows-dark.png" height="360" alt="Windows theme, dark mode"> <img src="docs/screenshot-voyager12.png" height="360" alt="Voyager 12 theme">

- Unlimited RPN stack, unlimited undo / redo, LASTx, and a way to take an old X back from the undo history.
- Named memory from the keyboard: `1.5=width` stores, `=width` recalls; stored values are shown above the stack.
- Vectors: vec2 / vec3 / vec4 from stack items (scalars or smaller vectors, like float4(v, 1)), split,
  per-component math with scalar broadcast (HLSL style), dot, cross, length, normalize, distance, lerp,
  smoothstep, reflect, project, angle, saturate, min, max, floor, frac and .x/.y/.z/.w. Vectors can be typed
  from the keyboard: `(1, 2, 3)`.
- IEEE float modes: f8 (E4M3), f16, bf16, f32 and f64. Every value is rounded to the format (round to nearest
  even, with subnormals), so + - x / and square root give the same bits as the hardware. Overflow, underflow
  and invalid operations are explained in the status line. Optional GPU-style rounding of every step.
- Int / hex / bin views of 64-bit two's complement integers, or of the raw bits of a float
  (bin splits sign | exponent | mantissa). Bit functions: AND, OR, XOR, NOT, shifts, byte swap, popcount,
  leading zeros, align. Type a bit pattern in hex to see its float value.
- Editing of the number being typed with a cursor, and digits that roll up / down with a click (or flip bits).
- Holding a function or operator key keeps its arguments on the stack under the result.
- Copy and paste of single values, vectors (also "float3(1, 2, 3)") and the whole stack.
- Full keyboard control; F1 shows the key reference, and every key has a tooltip.
- Layouts that follow the window shape: portrait, landscape, half and display only.
- Over 20 themes, a theme editor and theme randomizer (on desktop).
- Android version also with mouse + keyboard support for DeX / desktop android.
- Lightweight with no bloated UI libraries.

Web site: https://www.kegetys.fi/cgCalc

Manual (PDF): https://www.kegetys.fi/cgCalc/cgCalc-manual.pdf

Releases: https://github.com/Kegetys/cgCalc/releases

## Changes in 1.1

- Named memory: `1.575=width` stores 1.575 as `width`, `=width` pushes it to stack from memory. The stored values
  are listed above the stack and clicking will also recall it. Storing 0 deletes a value, hold `m` to show memory.
  The memory is saved with the stack, reset (holding C) clears memory.
- Android memory: STO / RCL in `.` and `pi` buttons: hold button down to change digit buttons to pre-name registers.
- Vectors typed from the keyboard: `(1, 2.5, -3)`.
- `-` with the cursor inside the number being typed or edited changes its sign instead of subtracting.
- Android: `Paste theme` in Settings takes a theme from a desktop cgCalc.ini ([Theme] section copied to the
  clipboard) and keeps it as a `Custom` theme.
- Windows 11: the window title bar takes the theme's top background color (theme setting).
- smoothstep on the 2nd vector page.
- Fixed UI after Windows wakeup.
- Slight theme tweaks.

## Building

The version is set in `src/version.h` (`CGCALC_VERSION_MAJOR` / `MINOR`). The Windows resources, the Linux packages,
Android and the release script read it from there; only `src/win32/cgCalc.manifest` has its own copy.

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
| `docs/` | The screenshots in this file. |

## Tests

- `tools/test/engine/*.cpp`: console tests of the engine. Build one with `tools\test\engine\build.bat t`
  (in a VS developer prompt) and read what it prints.
- `tools/test/shot.ps1` and `tools/test/linux/xshot.cpp` start cgCalc, send it input and save a screenshot.
  `baseline.ps1` takes a fixed set of shots, and `compare.ps1` compares two sets pixel by pixel.

## License

See [LICENSE](LICENSE).
