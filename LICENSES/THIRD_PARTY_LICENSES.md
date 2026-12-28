# Third-Party Licenses & Compliance Notes

MASTERCRAFT AI is distributed as open-source software under **GPLv3** during initial development.

| Dependency | License | Usage | Notes |
|---|---|---|---|
| **JUCE** | GPLv3 / Commercial | Desktop UI, audio I/O, VST3 hosting | Used under GPLv3; commercial distribution requires a JUCE commercial license |
| **Steinberg VST3 SDK** (bundled in JUCE) | GPLv3 / Proprietary | VST3 plugin hosting & companion VST3 | Used under GPLv3; proprietary distribution requires Steinberg VST3 SDK license agreement |
| **GoogleTest** | BSD-3-Clause | Unit and integration testing | Permissive |
| **nlohmann/json** | MIT | JSON serialization & AI schema handling | Permissive |
| **SQLite3** | Public Domain | Project metadata & plugin catalog DB | Public Domain |
| **libcurl** | curl license (MIT-like) | Native HTTPS client for Gemini API | Permissive |
