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

## Import Animation (MP4)

- Click **Import Animation** beside Import Art in the level editor and select an MP4. Windows Media Foundation decodes video frames locally; audio is not imported. Harmless decoder media-type notifications are accepted if the RGB format and dimensions are unchanged.
- Configure Animation FPS, frame limit, detail, shapes per frame, total art budget, error and search effort in Geode settings. Defaults: 8 FPS, up to 60 frames (7.5 seconds), 96-pixel working detail, 100 shapes per frame.
- After selecting the MP4, the worker searches in the background. The Import Animation button is disabled during processing; an in-editor progress label shows decoding and optimization, and Cancel requests cancellation between frames. Stay in the original editor; a native GD popup shows a confirmation with object/group/trigger counts, duration, retained and moved parts, and estimated error. No level changes happen before confirmation.
- A temporally aware solver retains previous shapes when they still fit, translates similar shapes without changing their dimensions/color, and adds new shapes only as necessary. Common visibility intervals and identical quantized movement schedules share group IDs and triggers. Unique artwork and native GD triggers are placed in one selection; unused group IDs are allocated automatically.
- The single ordinary Spawn trigger begins the animation in classic/normal mode. Spawn delays schedule frame changes; alpha triggers hide/show parts, Move triggers translate retained parts, and another Move trigger locks the entire art group to the camera. The final frame disappears when the clip ends.
- Move all generated objects/triggers together to your desired start position. The artwork is approximately 8 blocks ahead of the start trigger; adjust the selection placement and width for your camera. Before the start trigger is reached, future-frame decorations may overlap in the editor or gameplay preview. In a separate test level, play from before the start trigger. Speed portals should not alter the time-based schedule.
- The native trigger properties and camera lock need in-game validation. Video output is an approximation, not exact motion tracking. The animation total object limit (art plus triggers) is configurable up to 1,250,000, with up to 375,000 unique decorations, 1,800 shapes per frame, 6,000 sampled frames, 512-pixel working detail, and 120 FPS. Large imports can consume considerable RAM, take time, and lag or crash the editor. Save and use a test level. The real GD group limit remains 9,999; complex clips can still exhaust it.

## v1.3 animation and visual changes
- The ordinary Spawn trigger starts a sequential chain with relative delays; the delay sum is the clip duration divided by the playback-speed setting. The camera follows for that duration, and a tiny no-touch static marker makes the normal-mode level extend far enough to play the clip.
- Animation width is separate from still art (default 18 blocks). Change playback speed (%) independently of the sampling FPS. At 100% the intended duration matches the source sample duration; in-game speed/time-warp mods may still alter gameplay timing.
- Movement reuse is now off by default for fidelity. Exact stationary shapes are still retained; changed sections are redrawn instead of relying on potentially drifting translations. Enable experimental movement reuse if desired. Automatic art budget uses the selected frame and shape limits; the total-object and real group limits still apply.
- Search decorative object catalog scans the installed game's actual object catalog on first use. It classifies static single-sprite decorative objects, samples their silhouettes, rejects dark/two-color/soft-blended or unreliable sprites, and deduplicates equivalent contours. The geometry solver can use compatible silhouettes with holes or irregular boundaries, not just circles/rectangles. Only the user-installed game's object IDs and numerical masks are used; no game textures are bundled. The former black triangle remains excluded.
- The catalog is experimental and can make first-time scanning and optimization slower. The reported error is a solver estimate; exact live-game rendering and timing still need verification.

## Optimization
The solver uses connected-region geometry estimates, residual-weighted randomized search, local refinement, overlapping paint layers, visible-pixel color refitting, and hidden-object pruning. It selects useful shapes based on RGB/alpha error reduction, not a pixel grid. Transparent coverage is restricted to thresholded opaque pixels. It can stop early when the target error is met. This is a heuristic, not a guaranteed global optimum. It checks the expected runtime sprite mapping for ellipses and falls back to rectangles if unavailable. Triangle object 1747 is disabled after a live test revealed black rendering artifacts. Only the first frame of animated images is decoded.

## Build and tests
Install the official Geode CLI, LLVM/Clang, Ninja and Visual Studio Build Tools, then install Geode SDK v6.1.0 using the CLI. Set GEODE_SDK and run geode build --ninja, or use the included Windows GitHub Actions workflow. The independent tests in tests/vector.cpp exercise geometry, transparency, object budget, early stopping and serialization. Animation tests in tests/animation.cpp simulate frame lifetimes and positions and validate the trigger format. tests/windows_video.cpp checks timestamp sampling and RGB orientation on a one-second red-over-blue test MP4. They do not test the live Geometry Dash rendering or trigger playback.

## v1.4 chroma mattes and vertex gradients
- Mask colored glitch regions: opt in for mostly grayscale videos. Pixels whose RGB channel spread exceeds Mask color threshold (default 20) become transparent; crossed short gaps are closed using Mask gap closing (% of width). This leaves open space for your own background/masking effects, without drawing the colored texture. It is a heuristic matte, not semantic hair segmentation: monochrome holes and fine edges may need adjustment. No external conversion is necessary.
- Native vertex gradients (experimental): requires a blank level. Smooth opaque grayscale regions with a meaningful horizontal or vertical slope may use native four-vertex gradient triggers (2903), shared invisible vertex markers, a shared 16-level grayscale palette (channels 900-915), reusable gradient IDs, and native timed updates/disable commands. Regions intersecting the matte are not eligible. A cost heuristic skips the mesh if its projected overhead is excessive. Gray shading gradients are supported, not arbitrary polygon meshes or multicolor gradients yet. The fit can miss irregular or textured regions, so object reduction varies. Disabled by default until actual live-game rendering is confirmed.
- Strict matte preservation also applies to reused shapes, even when the previous frame is within the aggregate error tolerance.
- Independent tests cover chroma masking, newly transparent pixels, fitted quads, shared vertices and gradient command serialization. Native gradient direction, alpha blending, rendering, and camera following still require a game playtest.

v1.4.1 also removes compact black and white checker cells whose boundaries touch the chroma matte, reducing residual checker fragments. Default gap closing is 14%; reduce it if normal grayscale details disappear.
