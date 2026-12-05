# Tura

Generative MIDI plugin (VST3 & Standalone): chord progressions + keys/pads, bass and guitar/arp parts,
styled by JSON profiles, humanised, and draggable or exportable straight into your DAW as a `.mid` file.

## Layout
- `CMakeLists.txt`             JUCE 8 project (fetches JUCE, bakes `Styles/*.json` into the plugin)
- `Source/Engine/`             StyleLibrary (baked + user `Documents/Tura/Styles` JSON loader) + Generator + `ClipSnapshot`
- `Source/PluginProcessor.*`   lock-free clip handoff, built-in preview synth, host-synced & standalone playback, MIDI export
- `Source/PluginEditor.*`      Black & Gold GUI: glowing chord lane & piano-roll, playhead cursor, mute toggles, per-part drag chips, seed history
- `Styles/*.json`              8 built-in factory styles baked into the plugin
- `Schema/style.schema.json`   JSON Schema rules every style file must follow
- `Tests/`                     unit tests for the generator, style loader and clip handoff
- `Scripts/validate_styles.py` checks every style file against the schema (also runs in CI)
- `.github/workflows/build.yml` CI: schema check, Windows VST3 build, unit tests, pluginval

## Custom User Styles (No Rebuild Needed)
On first load, Tura automatically creates `Documents/Tura/Styles/`.
Drop any `.json` file following `Schema/style.schema.json` into that folder and reload the plugin:
- Using a new `"id"` adds a brand-new style to the Style dropdown.
- Using an existing `"id"` overrides that built-in style with your custom version.

### When a style file is rejected
Styles are validated before use, so a broken file can no longer turn into a silent, empty clip.
If anything is wrong (unknown field, unparseable roman numeral, out-of-range event, unknown mode,
a style with no enabled part, …) the style is skipped and you get:
- a warning strip in the plugin window - click it for the full list, and
- `Documents/Tura/Tura-style-errors.log` containing the same details.

To check your files without opening the plugin:

    python -m pip install jsonschema
    python Scripts/validate_styles.py                      # all of Styles/
    python Scripts/validate_styles.py ~/Documents/Tura/Styles/my_style.json

## Build locally (Windows, Visual Studio)
    cmake -B build -A x64
    cmake --build build --config Release

Outputs:
- VST3: `build/Tura_artefacts/Release/VST3/Tura.vst3`
- Standalone: `build/Tura_artefacts/Release/Standalone/Tura.exe`

## Unit tests
The tests link only `juce_core`, so they build and run without a DAW, audio device or display server
(and they don't need the plugin target at all):

    cmake -B build-tests -DTURA_BUILD_PLUGIN=OFF -DTURA_BUILD_TESTS=ON
    cmake --build build-tests --config Release
    ctest --test-dir build-tests -C Release --output-on-failure

Covered: roman-numeral parsing (every documented suffix, accidentals, rejected input), generator
determinism and clip invariants, style-file validation (valid/invalid/typo cases), and the
message-thread/audio-thread clip handoff under stress. On Windows, drop
`-DTURA_BUILD_PLUGIN=OFF` to build the plugin and the tests in one go.

## Rename
Change `COMPANY_NAME`, `PLUGIN_MANUFACTURER_CODE`, and `PLUGIN_CODE` in `CMakeLists.txt`.
