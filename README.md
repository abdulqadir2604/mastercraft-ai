# MASTERCRAFT AI

AI-Assisted Professional Audio Mastering System (Open-Source GPLv3 Edition).

> **Core Principle:** DSP measures. Plugins process. Gemini reasons. Validation enforces boundaries. The user retains authority.

## Status
- **Current Phase:** Phase 0 — Project Foundation
- **Architecture Baseline:** v3.1 (C++20, JUCE, VST3, CMake, SQLite, GoogleTest)

## Building (Linux)
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## License
Licensed under the GNU General Public License v3.0 (GPLv3). See `LICENSES/` for third-party dependency notices (JUCE, Steinberg VST3 SDK, GoogleTest, nlohmann/json, SQLite, libcurl).
