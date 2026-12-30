# Skeuomorphic Space Panner FREE 1.2.0

A free stereo audio effect by Giuseppe “Gettone” Ambrosino (gett1), developed in C++ with JUCE.

The XY pad controls stereo balance and tone; use the mouse wheel to adjust depth. ADV adds Rotation (±45°), Spread (0–100%) and four directional early-reflection nodes. Five environments, XML presets and a built-in help button support creative mixing and sound design.

- [User manual (Italian)](docs/Manual.pdf)
- [What's new](CHANGELOG_1.2.0.md)
- [Official download page](https://gett1.gumroad.com/l/SkeuomorphicPannerunpluginVST3)

| Platform | Formats | Installation |
|---|---|---|
| Windows x64 | VST3 | [Windows guide](docs/Installazione_Windows.pdf) |
| macOS 12+ (Apple Silicon and Intel) | VST3, AU, Standalone | [macOS guide](docs/Installazione_macOS.pdf) |

## Release status
The source code is FREE 1.2.0 (based on RC8). Download delivery and the stable update manifest are managed separately; the update checker is not advanced until the matching distribution files are available. The redesigned external manual is included here; previously validated binaries contain the earlier embedded quick guide.

## Build
Public build artwork remains neutral, as in previous public source versions. The distributed plug-in uses the original artwork. Build with JUCE 8.0.16-security, CMake, MSVC x64 (Windows) and Xcode/Clang (macOS). See [Windows build](windows/Windows/Build-Windows.ps1) (script filename: `Build-Windows.ps1`) and [NSIS packaging](windows/Windows/NSIS/BUILD.md), or [macOS build instructions](macos/README_MACOS_IT.md). Use PowerShell 7 for the Windows loader verification. The Windows setup and macOS PKGs are not signed for distribution; macOS bundles are ad-hoc signed and not notarized. 

Native builds and automated VST3 validation were completed on Windows x64, macOS arm64 and macOS x86_64; macOS AU validation also passed. Manual DAW testing of the exact final binaries is not yet documented. Preserve backups when upgrading. Legacy DSP states are retained; platform-specific plug-in identities are not interchangeable.

Code: [AGPL v3](LICENSE). JUCE and Pixelify Sans are subject to their own licenses.
