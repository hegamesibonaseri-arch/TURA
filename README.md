# Tura

Generative MIDI plugin (VST3 & Standalone): chord progressions + keys/pads, bass and guitar/arp parts,
styled by JSON profiles, humanised, and draggable or exportable straight into your DAW as a `.mid` file.

## Layout
- `CMakeLists.txt`             JUCE 8 project (fetches JUCE, bakes `Styles/*.json` into the plugin)
- `Source/Engine/`             StyleLibrary (baked + user `Documents/Tura/Styles` JSON loader) + Generator
- `Source/PluginProcessor.*`   lock-free clip swap, built-in preview synth, host-synced & standalone playback, MIDI export
- `Source/PluginEditor.*`      Black & Gold GUI: glowing chord lane & piano-roll, playhead cursor, mute toggles, per-part drag chips, seed history
- `Styles/*.json`              8 built-in factory styles baked into the plugin
- `Schema/style.schema.json`   JSON Schema rules every style file must follow
- `.github/workflows/build.yml` GitHub cloud build (Windows VST3 artifact)

## Custom User Styles (No Rebuild Needed)
On first load, Tura automatically creates `Documents/Tura/Styles/`.
Drop any `.json` file following `Schema/style.schema.json` into that folder and reload the plugin:
- Using a new `"id"` adds a brand-new style to the Style dropdown.
- Using an existing `"id"` overrides that built-in style with your custom version.

## Build locally (Windows, Visual Studio)
    cmake -B build -A x64
    cmake --build build --config Release
Outputs:
- VST3: `build/Tura_artefacts/Release/VST3/Tura.vst3`
- Standalone: `build/Tura_artefacts/Release/Standalone/Tura.exe`

## Rename
Change `COMPANY_NAME`, `PLUGIN_MANUFACTURER_CODE`, and `PLUGIN_CODE` in `CMakeLists.txt`.
