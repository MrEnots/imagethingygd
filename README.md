# GD Art Importer
A standalone Geode mod project for Windows x64, Geode 6.1.0 / Geometry Dash 2.2091. It does not require BetterEdit or Python.

## Build (source package; this is not an installable .geode yet)
Install the official Geode CLI, LLVM/Clang and Ninja, plus Visual Studio Build Tools, then install Geode SDK v6.1.0 using the Geode CLI. Verify GEODE_SDK points at that SDK. In the project folder run `geode build --ninja`. The project includes a Windows GitHub Actions build; in a private GitHub repo, run the "Build Windows mod" workflow and download its artifact.

Copy only the compiled enots.gdartimporter.geode into GD's geode/mods folder, then restart the game. Do not rename the source zip to .geode.

## Using the compiled mod
- Save your level and open the editor.
- Click Import Art.
- Select a PNG, JPEG, BMP, GIF, or TIFF; WebP depends on installed Windows codecs.
- Confirm the object count. It calls the editor's native paste function, not the clipboard.
- Change object budget, image resolution, width, group, or layer in the Geode settings for GD Art Importer.
- Try a test level first; the GD hooks and object rendering require in-game validation.

## Optimization
Compares a best-first adaptive rectangular partition with multiple quantized region merging strategies in both orientations. Chooses lowest RGB/alpha error, then fewest objects on a tie. Uses independently scaled object 3092 with HSV and static color channel 1010. This is heuristic, not proof of a global optimum. Transparent pixels are thresholded; only the first frame of animated images is decoded. Windows WIC handles image decoding locally. No internet accesses, uploads, save-file editing, or clipboard dependencies at runtime.

## Status
The independent optimizer and Windows image decoder can be tested without Geode. The actual mod DLL could not be compiled in the current session because the SDK and CLI are not installed and GitHub DNS is unavailable to the terminal. Build before attempting installation; the native editor hook remains unverified in the real game.
