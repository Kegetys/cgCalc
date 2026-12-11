cgCalc - an RPN calculator for graphics programmers
===================================================

cgCalc is a small, fast-starting RPN (reverse Polish notation) calculator for Windows, Linux and Android,
made for 3D graphics programmers. Besides the usual math it does vectors (vec2/3/4, dot, cross, normalize, ...),
emulates the IEEE float formats used on GPUs (f8, f16, bf16, f32, f64) and shows 64-bit integers and float
bits in int, hex and bin.

Web site: https://www.kegetys.fi/cgCalc
GitHub:   https://github.com/Kegetys/cgCalc

Prompted by Keijo 'Kegetys' Ruotsalainen.


Installing
----------

Windows (10 and 11, x64)
  Unzip and run cgCalc.exe. There is nothing to install: it is a single exe.
  Settings, the stack and the modes are saved to cgCalc.ini next to the exe, or to
  %APPDATA%\cgCalc\cgCalc.ini if that folder is not writable. To uninstall, delete the exe and the ini.

Linux (x86-64, X11 or Wayland through XWayland)
  Debian 12+, Ubuntu 22.04+, Mint 21+:   sudo apt install ./cgcalc_<version>_amd64.deb
  Fedora:                                sudo dnf install ./cgcalc-<version>-1.x86_64.rpm
  openSUSE:                              sudo zypper install ./cgcalc-<version>-1.x86_64.rpm
  cgCalc is then in the application menu. Settings are saved to ~/.config/cgCalc/cgCalc.ini.

Android (9 and newer)
  Copy the .apk to the phone and open it. Android asks to allow installing apps from that source
  (the file manager or browser) once. cgCalc is not in the Play Store.


Features
--------

- RPN with an unlimited stack, unlimited undo / redo, LASTx, and a way to take an old X back from the undo history.
- Vectors: vec2 / vec3 / vec4 from stack items (scalars or smaller vectors, like float4(v, 1)), split,
  per-component math with scalar broadcast (HLSL style), dot, cross, length, normalize, distance, lerp,
  reflect, project, angle, saturate, min, max, floor, frac and .x/.y/.z/.w.
- IEEE float modes: f8 (E4M3), f16, bf16, f32 and f64. Every value is rounded to the format (round to nearest
  even, with subnormals), so + - x / and square root give the same bits as the hardware. Overflow, underflow
  and invalid operations are explained in the status line. Optional GPU-style rounding of every step.
- Int / hex / bin views of 64-bit two's complement integers, or of the raw bits of a float
  (bin splits sign | exponent | mantissa). Bit functions: AND, OR, XOR, NOT, shifts, byte swap, popcount,
  leading zeros, align. Type a bit pattern in hex to see its float value.
- Degrees or radians; exact results for common angles (sin 30 = 0.5, cos 90 = 0).
- Editing of the number being typed with a cursor, and digits that roll up / down with a click.
- Holding a function key keeps its arguments on the stack under the result.
- Copy and paste of single values, vectors (also "float3(1, 2, 3)") and the whole stack.
- Full keyboard control; F1 shows the key reference, and every key has a tooltip.
- Layouts that follow the window shape: portrait, landscape, half and display only.
- Themes: presets (also ones that follow the system light / dark mode), a theme editor, random themes,
  adjustable effects and rounding.

