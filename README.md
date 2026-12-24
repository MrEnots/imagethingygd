# GD Art Importer
A standalone Geode mod for Windows x64, Geode 6.1.0 / Geometry Dash 2.2091. No BetterEdit or Python required.

## Install
Download the Windows build artifact from a successful GitHub Actions run. Extract it and put the compiled enots.gdartimporter.geode file in GD's geode/mods folder. Restart GD. Do not rename the source zip to .geode.

## Use
- Save your level and open the editor.
- Click Import Art and choose a PNG, JPEG, BMP, GIF or TIFF. WebP depends on installed Windows codecs.
- The optimizer searches an arrangement of overlapping, independently rotated and stretched rectangles and ellipses.
- Confirm the shape count and estimated error. Shapes are placed near your editor camera using the native editor paste function.
- In Geode settings, adjust object limit, search effort, working image detail, error target, width, group and layer. Higher search effort can take longer. Lower target error prioritizes fidelity. The object limit is a ceiling, not a quota.
- Try a separate test level first. Large imports can take time, and the game hook and rendered object appearance still need in-game validation.

## Optimization
The solver uses connected-region geometry estimates, residual-weighted randomized search, local refinement, overlapping paint layers, visible-pixel color refitting, and hidden-object pruning. It selects useful shapes based on RGB/alpha error reduction, not a pixel grid. Transparent coverage is restricted to thresholded opaque pixels. It can stop early when the target error is met. This is a heuristic, not a guaranteed global optimum. It checks the expected runtime sprite mapping for ellipses and falls back to rectangles if unavailable. Triangle object 1747 is disabled after a live test revealed black rendering artifacts. Only the first frame of animated images is decoded.

## Build and tests
Install the official Geode CLI, LLVM/Clang, Ninja and Visual Studio Build Tools, then install Geode SDK v6.1.0 using the CLI. Set GEODE_SDK and run geode build --ninja, or use the included Windows GitHub Actions workflow. The independent tests in tests/vector.cpp exercise geometry, transparency, object budget, early stopping and serialization. They do not test the live Geometry Dash rendering.
