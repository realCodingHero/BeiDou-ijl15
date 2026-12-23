# Adaptive map viewport, login presentation and status bar

> 2026-09-17 更新：[所有地图统一人物大小](uniform-world-scale.md)。以下为此前实现记录；普通地图保留高度填充的旧规则已取消。

The configured render size defines the framebuffer. The bounded world view
can be smaller on finite maps, with independent HUD coordinates; window
scaling then scales the finished frame. Increasing the resolution does not
add terrain or make old map canvases taller.

## Bounded world viewport and backgrounds

At render heights above 720, WorldViewport bounds the visible world to the VR
rectangle resolved by native CMapLoadable::RestoreViewRange. That retains the
engine's linked-map and foothold fallback; missing explicit VR is not treated
as an infinite scene. An eight-pixel inset hides candidate cut edges identified
by the asset audit. Inner extents are rounded down to even integers so an
integer camera center cannot escape a half-pixel edge on odd-sized maps.

Framing is scoped by the native resolved bounds, independently of output size:

- Audited short landscape maps (even inner height <=540, aspect >=16:9)
  extend only vertical bounds to static object/terrain artwork and retain 1x
  actor size, matching Henesys at 1080p. Three Doors has a 742px scene height
  with 169px top/bottom margins instead of magnifying actors to fill height.
- Tall narrow maps (native width <=1280, height >width) also retain 1x actor
  size and use only the available scene width/height, without imposing 4:3.
  Aqua Central Plaza has x=568..1351, y=49..1030 at 1920x1080. Taller maps
  still scroll vertically while retaining the same native actor size.
- All other maps retain the accepted height-fit rule and original VR bounds.

The local 5,363-map scan classifies 43 short landscape, 1,200 tall narrow and
4,120 normal maps; counts include linked maps and fallback estimates. There
is no map-ID patch list or WZ mutation. HUD spans the full framebuffer.
Guarded LoadObjects/MakeObjLayer entries collect all static animation frames;
LoadTile also collects canvas dimensions and origins. Only numeric rectangles
survive the load. Failed metadata makes short maps fall back to 1x margins.
Both special classes keep their native actor scale at other render sizes too;
the final window scaler still applies to the whole frame. Moving actors,
moving objects and repeating decorative backs cannot enlarge
the map extent. See [sample results](map-magnification-samples.md).

### Ground coverage and the camera bottom

Native fallback VRBottom can extend below the terrain artwork: the supported
EXE adds 100 to the foothold MBR bottom at 64204B..64204E. At 1080p this exposes
the transparent lower edge of a wall while the camera is at its lower limit.
Do not shrink the Fit input rectangle, which would also change the scene clip.
Instead, constrain only the final camera.bottom when there is evidence of a
continuous ground band near that limit.

Guarded LoadTiles entry 63A100 clears per-load metadata. LoadTile 63A843 records
the already-resolved tile property, canvas, layer and x/y immediately before
native CreateLayer. Only bottom end caps (u=enH1) are inspected. Read width,
origin and the initial fully opaque rows through the native canvas interface;
stop at the first partially transparent row. Cache metadata per canvas within
the load and discard borrowed canvas identities after restoring the camera.
Dimensions above 512, COM/inspection failure or allocation failure retain the
previous camera behavior. No per-frame resource or pixel scan is added.

Merge touching end caps on the same layer and at the same top into continuous
bands. A candidate must span the visible width and reach both authored map
sides (allowing up to half an end tile for native corner pieces). Its opaque
bottom must be within 100 world pixels of the previous visible bottom. Choose
the lowest eligible band, leave one pixel before its first transparent row,
and reduce camera.bottom only if the existing camera.top still fits. Broken
bands, isolated platforms, deep voids and fixed-height scenes do not qualify.
Keep camera left/top/right, scale, viewport size, HUD and input transforms.

For Kerning (103000000), the brownBrick/enH1 row at y=690 has 14 opaque rows:
visible bottom 791 becomes 703, camera.bottom 251 becomes 163. For Henesys
(100000000), woodMarble/enH1 at y=660 has at least 9 opaque rows across the band:
visible bottom 761 becomes 668, camera.bottom 221 becomes 128. Both keep scale
1 at 1920x1080. This changes the framing, not terrain or collision coordinates.
The ground rule itself does not adjust Plaza 230000001 or flight maps
200090500/200090510; their framing follows the respective tall-narrow or normal rule.
The rule is conservative: missing end caps or insufficient camera travel need
separate treatment; it does not claim to repair every asset gap.

For flight map 200090500, the tree canvas ends exactly at VRTop=-633. Its
authored VR is (-809,-633)-(2765,179). A 1920x1080 render now shows about
1415.11x796 world pixels at scale 1.3568, filling the render height.
Camera Y=-227 gives a world top of -625,
placing the cut eight world pixels outside the viewport. Moving the tree
independently would break its platform/portal/foothold alignment.

The guarded Gr2D_DX8 RenderLayer detour scales clip-space projection for world
layers only. It follows retained overlay ancestry before checking the root Z,
so relatively positive face/equipment sublayers still follow their world
parent. Negative children of HUD roots retain HUD coordinates. Native avatar
assembly, physics, server positions, skills and portals are unchanged.
The native HUD also has negative Z: StatusBar::CreateWnd pushes C00615D0,
screen messages use C0061634 and ordinary windows C00616FC. TemporaryStatView
creates both Buff icons and cooldown overlays at C006156C (EXE 7B406D and
7B4310), below the status bar. Explicitly exclude this screen-root band from
world classification; other roots below the status-bar boundary retain their
world transform. Checking only Z<0 or only the status-bar boundary loses HUD
layers. Follow overlay ancestry before applying this rule, so children inherit
their root's classification. See [Buff regression evidence](buff-hud-clipping.md).
Projection and viewport state are restored after each draw, including failure
and exception paths. The native point/automatic filter is preserved.

The native raw-quad path adds half a source texel to its UVs for 1:1 drawing.
With extra projection scaling, the last output pixels can sample transparent
texture padding, producing regular grid lines even with point filtering.
A second signature-guarded detour at Gr2D+8877 subtracts that UV bias from the
four stack-local vertices only while a scaled world draw is active. Texture
dimension exponents come from the current raw canvas. Cached meshes, textures,
HUD UVs and unscaled draws are untouched. Thread-local scope is restored on
unwinding. Both detours install in one transaction. No additional
render target, neural pass, CPU pixel readback or cached COM/device reference
is added to production rendering. Shrinking the visible world keeps native
render-sized culling conservative rather than shrinking an actor's cull box.

World mouse events are inversely transformed before stage dispatch. Native
CWndMan::GetCursorPos(bWorld=1) is also transformed before adding the camera
origin, covering handlers that query the cursor rather than use event X/Y.
HUD events and the displayed cursor keep screen coordinates. World dispatch
rejects clicks in all four scene margins. With world scale 1 the inverse is
the identity; the scene clip and integer camera origin still apply. Input requires the active stage
identity. Drawing retains the old scene transform during a null-stage fade,
preventing the outgoing map from briefly expanding into its margins.
Entering a non-field stage disables world drawing transforms; configuration
changes clear them until the next RestoreViewRange.

The LoadBack loop records the exact native root Z for each decorative back
entry (front=0, ry>-100), including tiled and moving types. Their original Y
coordinates are preserved and their complete group uses the same projection,
max(worldScale, renderHeight/600). AquaRoad's two pieces meet at world Y=-273;
shifting only its negative-Y piece formerly separated this join by 252 pixels
at 1080p. The registry is rebuilt on map load and background-only reloads.
World-attached backs (ry<=-100) and foreground keep the world transform so
interactive scenery remains aligned. The older Y-offset rule is only the
unsupported-graphics fallback. Login is excluded. Weather generation range/center
now covers the three remaining old 390/590/300 constants. LimitedView's dark
canvas DrawRectangle now receives height instead of width.

Gr2D PE identity and the draw/overlay/Z/filter instructions must match before
the detour is installed. If unavailable, previous bottom-camera anchoring
remains the fallback. At 600p/720p the world projection stays native. The old
crashing 0x00642105 COM-release cave remains removed.

This is a viewport repair for existing artwork. VR is not proof that every
pixel inside it has matching art. Missing resources, authored seams deeper
inside VR, and unusual scripted layouts remain separate cases; the scan does
not claim that every map or animation has been visually played.

## Centered status bar and popups

The 26-key status bar occupies 1280 logical pixels. Wider modes center the group
at (renderWidth-1280)/2 while keeping a 1280px local CWnd/canvas extent. The
native window-origin result is translated for creation and HP/MP flash effects.
No global COM objects are retained.

System and shortcut menu constructors have separate slide coordinates. The X
immediates at 0x00849E40 and 0x0084A5BE now receive the same horizontal offset;
each constructor uses this for all three slide positions. The four-action help
menu already derives its placement from the shortcut menu, so it follows the
new anchor without changing its actions or resources.

Quickslot hit testing remains relative to the moved CWnd. Its Y displacement
is always -507 because both components share the bottom anchor. The loop ends
after all 26 entries; the former cmp-[esi] corruption no longer reads past the
table on misses.

## Login viewport

The installed frame1920 contains an 800x600 book surrounded by opaque black.
Scaling the whole 1920x1080 buffer also scales that black area. Instead, use the
existing frame1280 and the corresponding centered 1280x720 login composition.
The existing lightweight renderer crops that area on GPU and linearly scales
it to the output. The game buffer stays at the configured resolution; no live
patch rewriting, device-mode switch, CPU readback or CuNNy pass is added.

The native frame RelMove pushes -640/-360, preserving its interleaved MOVSD.
At 1920x1080 the source rectangle is (320,180)-(1600,900). Existing centered
login controls remain in native render coordinates. Physical mouse points map
into that rectangle; cursor warps use the inverse mapping.

A versioned handshake between ijl15 and SilverMoonUpscale enables this only after
the DX9 translator is created, with upscaling enabled, built-in custom login
art, and a 16:9 render mode larger than 1280x720. Missing/older DLLs and custom
user frames keep their former behavior. Native get_stage at BEDED4 and the
CLogin vtable AF6B24 restrict cropping to the login stage. The window input flag
is set after successful presentation and cleared on fallback, reset or field
entry; input also checks the current stage to reject a stale flag.

Windowed login uses the existing synchronized output chain. Fullscreen login
copies the crop to a separate texture before drawing back into the game
backbuffer, then lets native Present submit it. Ordinary fullscreen gameplay
keeps the native fast path; windowed gameplay keeps the accepted lightweight
linear/vsync path and full internal resolution.

## Validation

- All 321 resolution sites have operand/instruction signatures against the
  supported v83 EXE and retain transactional startup validation/rollback.
- Eighteen map-scenery samples render the actual NPC 2140000 sprite through
  PCOM/Gr2D/D3D8-to-9. Its footprint follows the selected proportional scale;
  Three Doors changes from 93x133 to 64x91, matching Henesys. Full-window HUD and scene margins
  are checked in the same frames. See [sample results](map-magnification-samples.md)
  for provenance, reproduction, and limits of this component test.
- The real EXE fixture covers 64 configurations, camera clamps and all 26
  hotkeys including gaps at 800x600, 1280x720, 1920x1080 and 2560x1440.
- Production background/login/camera/world-cursor caves are executed with native stack/register
  conventions, including original local writes and the frame MOVSD.
- Stage transitions, compatibility fallback, upper-layer exclusions and mouse
  round trips are tested. COM integration uses actual PCOM/Shape2D libraries.
- GPU tests verify cropped output pixels, window and in-place fullscreen
  composition, bounds rejection, state restoration and resource release.
- The real D3D8 proxy exercises the versioned bridge, field/login transitions,
  partial-present fallback, resets, managed textures and final Release.
- Independent image references, frame pacing, all four help actions, window
  resize/maximize and placement persistence regressions pass.
- The scene inventory covers 5,363 numeric maps (AreaCode.img is an index),
  167,251 objects, 431,960 tiles and 44,528 back/front layers. All 4,126
  explicit VR rectangles pass the production viewport bounds/input checks.
- Ground audit reads 278 end-cap canvases and builds 2,221 offline map fixtures
  with resolved bounds. Production ground-camera logic adjusts 92 fixtures;
  all keep their scale, viewport and other three camera limits. The two town
  fixtures assert the exact limits above; gaps, platforms, failed reads and
  native stack-local extraction have separate tests. These are data tests,
  not 2,221 in-game visits.
- Real PCOM/Gr2D/Canvas integration with the deployed D3D8-to-9 module verifies
  GPU pixels: world and equipment scale together, a native negative-Z HUD
  stays 1200x40, narrow scene bounds are x=568..1351 while HUD spans x=360..1559,
  and stage exit restores a 60x40 world layer. Adjacent texture fixtures
  reproduce 12 seam pixels with old point UVs, then zero after correction.
  Forced native linear filtering retains its accepted 24-pixel ceiling.
  Joined AquaRoad pieces have no
  gap. It also checks 800-layer timing;
  that synthetic workload is not a game-wide performance guarantee.
- Real PCOM Property/Canvas alpha reads and Gr2D zero-size terrain layers
  reproduce both towns' bottom gaps. Applying the new camera removes all 200
  missing pixels on the sampled bottom-row strip, while actor and HUD sizes
  remain unchanged. The fixture uses native LoadTile's zero width/height;
  passing canvas dimensions would add a half-canvas center offset.

Run tools/build-patch-integrity.ps1, tools/build-window-scaling.ps1
-ToolchainRoot <MSVC-root>, and tools/build-upscaling.ps1. GPU tests need desktop
GPU access. Run out/window-scaling/tests/StatusBarLayoutTests.exe <client-dir>
for real vector integration, and tools/audit-map-viewports.ps1 for inventory.

Research acceptance precedes formal deployment: check login, world/character
selection and mouse placement; the flight map's top/bottom; popup alignment;
and a town, small indoor map and vertically scrolling map. Exclusive fullscreen
mode switching and actual game visuals still require the user's game session.

Run tools/audit-scene-layers.ps1 to regenerate the complete scene/resource
inventory and out/scene-audit/bounds.txt. Pass that file to WorldViewportTests.exe
for data-driven camera checks. tools/test-world-viewport-native.ps1 takes
Client, ToolchainRoot and WzInclude paths; the last points to external WzLib
headers. It reads installed graphics libraries and runs in out/world-native,
without launching the game. See [the Chinese test matrix](map-viewport-test-matrix.md)
for representative map IDs and explicit acceptance limits.

Run tools/audit-ground-camera.ps1 to read end-cap alpha and placements without
saving IMG files; pass out/ground-camera/fixtures.txt to GroundCameraTests.exe.
The scanner skips unresolved offline links and uses recorded native fallback
bounds only for the two towns. Production reads native resolved bounds and
loaded tiles directly, with no map-ID list. map_viewport.log includes
groundCamera=1 when the bottom constraint was applied.
