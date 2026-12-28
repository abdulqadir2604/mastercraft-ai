# MASTERCRAFT AI — Architecture Overview (Phase 0)

## Modular Layering
- `core/common/`: Cross-cutting primitives (`Logger`, `AppConfig`, `Uuid`, `Result<T>`). Zero audio/UI dependencies.
- `core/audio/`: Audio file import, playback transport, real-time buffer management (Phase 1).
- `core/dsp/`: Objective DSP measurements (ITU-R BS.1770 / EBU R128, 4x true peak, FFT, dynamics, stereo) (Phase 2).
- `core/native-processors/`: Built-in 64-bit fallback mastering processors (Phase 3).
- `core/plugin-host/`: VST3 scanning, 3-tier parameter mapping, and out-of-process sandboxing boundary (Phase 3).
- `core/mastering-graph/`: Processing chain, PDC latency compensation, snapshots, undo/redo (Phase 4).
- `core/ai-orchestrator/`: `IAiProvider`, Gemini adapter, schema validation, approval gates (Phase 5–6).
- `apps/desktop/`: `MASTERCRAFT Studio` JUCE desktop application shell.
- `apps/companion-vst3/`: DAW-side companion VST3 plugin (Phase 11).

## Threading Rules
The real-time audio callback must never perform network calls, SQLite queries, blocking file I/O, plugin scanning, or unbounded allocations.
