# Tura

Generative MIDI plugin (VST3 & Standalone): chord progressions + keys/pads, bass and guitar/arp parts,
styled by JSON profiles, humanised, and draggable or exportable straight into your DAW as a `.mid` file.

## Layout
- `CMakeLists.txt`             JUCE 8 project (fetches JUCE, bakes `Styles/*.json` into the plugin)
- `Source/Engine/`             StyleLibrary (validated JSON loader) + Generator (progression, parts, humaniser)
- `Source/PluginProcessor.*`   lock-free clip swap, host-synced MIDI output with active-note tracking, MIDI export
- `Source/PluginEditor.*`      Black & Gold GUI: dropdowns, knobs, glowing chord lane & piano-roll, playhead cursor, mute toggles, drag handle, `.mid` save dialog
- `Styles/*.json`              one file per style (add a file = add a style)
- `Schema/style.schema.json`   JSON Schema rules every style file must follow
- `.github/workflows/build.yml` GitHub cloud build + `pluginval` validation (Windows VST3 artifact)

## Build locally (Windows, Visual Studio 2022)
    cmake -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release
Outputs:
- VST3: `build/Tura_artefacts/Release/VST3/Tura.vst3`
- Standalone: `build/Tura_artefacts/Release/Standalone/Tura.exe`

## Rename
Change `COMPANY_NAME`, `PLUGIN_MANUFACTURER_CODE`, and `PLUGIN_CODE` in `CMakeLists.txt`.
