# Native console menu UI

The main desktop frontend uses the approved console layout, implemented in C.
The historical UX notes remain in `docs/prototypes/menu-flow/`; its obsolete
browser runtime has been removed. Current motion studies and artwork previews
are design references and are not embedded in the game.

The original title crest, lettering and copyright are decoded from the loaded
retail title atlas. The logo appears only on the main menu. Extra Grand Prix
is omitted until the existing save-game unlock permits entry.

## Flow and ownership

- Main Menu → mode → Course Select → Car Select → Music Select → race.
- Customize contains body colour, team name, emblem, tires and transmission.
  Nested Save returns to Customize. Cancel restores the relevant draft;
  saving Customize commits the draft and returns to Car Select.
- Shops, credits, class progression, records, save slots and loading retain
  the existing game state machines. Class changes and leaving a mode require
  confirmation. Custom Race also exposes laps, CPU rivals and direction.
- Pause opens a compact panel over the visible, lightly dimmed race.
  Its Options action opens the same native settings UI as Main Options.
  A window-mode change must be confirmed within ten seconds or is reverted.
  Fullscreen uses the current desktop display mode, preserving Retina density
  and the system cursor size; render resolution only changes the 3D target.
  Esc/B returns from settings to the category column; Up/Down selects a
  category, and Right or Enter/A enters its settings. Tab switches columns.
  A second Esc/B leaves Options (or returns to Pause during a race).
  Graphics changes retain GPU scene textures, geometry, shaders and native UI.
  Resolution/aspect changes replace only the scene and mirror targets; filter
  and shadow changes replace only their sampler or shadow map. Screen-effect
  pipelines are reused when toggled, with SSAO buffers retained on normal-memory
  systems. Explicit diagnostic renderer restarts still exercise full teardown.
- Online opens the lobby browser. Join a Race uses the existing continuous
  Arcade mode. Lobby chat has a persistent message area and input field.
  Browser chat is explanatory only: the protocol has no global browser chat.
  Hosts change rules on a dedicated Race Settings page.
- Race HUD and multiplayer transport/simulation remain under their existing
  systems. Classic is independent and has not been changed.

`console_ui.c` provides shared typography, buttons and values in a 1280×720
coordinate space. Presentation fits this space into the window; pointer
coordinates use the same transform. `menu_console.c` adapts scene 8;
`console_aux.c` handles save slots and results; Music Select retains its
original retail presentation and input;
`console_settings.c` handles options/pause; `console_online.c` handles online
layout. `graphics_overlay.c` owns input, texture upload and host settings.
The modern renderer retains actual game course/car geometry behind the
native UI and suppresses the old menu sprites.

## Controls

D-pad/arrows select, Enter/A confirms, Escape/B backs out. Left/Right adjusts
values and browses cars/courses; shoulders change class on Course Select.
Mouse hit testing uses the rendered native geometry. Editors also support
Start to save and L1 to switch between editing and their action list. Team
Name accepts keyboard text. Record entry retains retail character input:
Left/Right changes a character, confirm advances, cancel moves back.

## Verification

```sh
cmake --build build/release -j 8
PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy ctest --test-dir build/release \
  -L 'unit|functional' --output-on-failure -j 8
PSYZ_HEADLESS=1 SDL_AUDIODRIVER=dummy ctest --test-dir build/release \
  -R '^(menu_sweep(_fast)?|graphics_overlay_gpu)$' --output-on-failure
```

`console_menu_state` tests actual native draft cancellation, nested commits,
modal input capture, class-change dispatch and stable redraw revisions.
`graphics_overlay_gpu` exercises native settings raster upload, input and
window-mode reversion. Menu sweeps render all retail menu contexts and eight
native settings pages with both normal and Fast Menus timing.

Headless Metal runs on PAL data additionally verified the normal
course/car/customize/paint/music flow and two completed Grand Prix races
through prize results and into subsequent races. Online presentation,
overlap separation and full race lifecycle tests were also run with the
local PAL disc fixture. No Windows/Android build or physical input-device
session was performed for this change.

## Visual revision: main, course and car selection

The native chrome uses black, silver and red, with condensed italic display
text and horizontal mode labels. Main Menu keeps utility actions in a separate
bottom row; Left/Right can navigate that row as well as the existing Up/Down
sequence. The retail logo and Extra GP unlock rules are retained.

Course Select places the course name above a larger diorama and shows the
class only once. Car Select groups the name/grade and compact segmented
performance gauges around the model. Its platform fades into the background.
Menu preview transforms preserve the 2:1 horizontal/vertical scale ratio of
the retail 320×480 interlaced menu geometry.

Both selection hubs have pointer-operable browse arrows. Garage arrows are
dimmed at unavailable neighbours; a one-car garage says so. Pointer browsing
switches focus away from adjustable settings before forwarding the direction
to the existing game state machine, so clicking a car arrow cannot toggle the
transmission by accident.

## Technical backdrops

Course Select and Car Select have monochrome orthographic linework reconstructed
as curves and segments in `console_blueprint.c`, following the retail technical
backdrop motif. The contours are newly drawn vector geometry, not extracted
retail artwork or an enlarged screenshot. The six visible rows of animated
blocks now use newly authored procedural telemetry, independent of disc tables.

Linework is rasterized once at the presentation density (up to 2160 pixels
high), with antialiased strokes and premultiplied coverage. The CPU copy is
released after upload. Reveal/slide animation runs on the GPU and does not
invalidate the cached text/menu texture. Selection changes restart the reveal;
timing uses the existing menu animation clock, including Fast Menus. The
backdrop is clipped to the sidebar so it cannot cover the car or diorama.

Regression coverage checks density 1–3, grayscale/premultiplied coverage,
GPU clipping, distinct reveal frames, reset on selection change and the
existing menu redraw-stability invariant.

## Value selectors

Two- and three-option settings use a segmented control with all options visible.
The current value remains marked independently of row focus. This includes
short class lists after unlocks, gearbox, race toggles and short online lobby
settings. A single available class is read-only. Longer lists keep geometric,
antialiased chevrons in neutral grey pads; browse arrows use the same drawing.
Sliders retain direct dragging.

Pointer hit testing selects the clicked segment explicitly: clicking the active
segment does not cycle it. Native class choices still open the existing reset
confirmation, including direct jumps across a three-class selector. Keyboard
and pad adjustment continues through the existing Left/Right actions.
Online action rows such as joining a lobby or opening Players no longer show
value-adjustment arrows.

The same controls also cover Race/Lap record browsing, Primary/Secondary paint
channels and Paint/Erase emblem tools. Both editors show the selected colour
with the shared bordered swatch style. Emblem ink is selectable with the mouse
or R1; L2 switches tools, and Square/X remains an immediate erase operation.
Cancel still restores the editor snapshot. In editors the canvas/palette owns
pad focus while the toolbar shows current values; L1 returns to the action list.

Native text fields share a neutral input box, editing caret and UTF-8-safe tail
clipping. This covers team name, online name/password/server and lobby chat.
The separate chat screen uses the available full width; inline lobby/Arcade
chat keeps its right-hand column. Record entry now uses the same input box
with direct keyboard input and whole-name confirmation (see the regression
fixes below).


## New artwork: technical panels and awards

All added chrome is authored as analytic geometry in C. No retail sprites,
CLUTs, screenshots or original UI atlas regions are used by the new awards,
economy panels, collection meters, engine panels or telemetry animation.
The existing main-menu logo remains the previously requested authentic logo.
Technical backdrops now also appear in Customize, Body Colour and both shops.

Course awards use the current Grand Prix course progress; places outside 1–3
(including zero and 255) draw nothing. A short reveal turns the new bevelled
plaque into view. Results and trophies use the same newly drawn metalwork.
Collection counts read enabled cars from the current garage. Shop cards use
ShopPrice availability; unavailable entries are never presented as free cars.
Insufficient funds show the positive shortfall rather than a negative balance.
The cards slide into view on entry or when the browsed car changes. Animation
is bounded and revisions settle, retaining the normal texture cache.

Engine figures use the loaded model's real PS, kg-m and RPM data. They describe
the displayed model; they do not invent projections for an unloaded upgrade.
The approved flat performance gauges are retained.

The optional RAGE_UI_GALLERY test export includes a clearly marked artwork
proof sheet with synthetic prices/specifications, without modifying any save.

Tire Balance keeps its five-position selector with permanent DRIFT (low value)
and GRIP (high value) endpoint captions. Transmission and Cancel move down
slightly to preserve spacing; hit testing uses the same updated row geometry.


## Cleanup after native UI adoption

The retired 112×16 title-label path has been removed end to end: its font and
PNG rasterizers, embedded bitmap codec/data, special capture packet metadata,
HD title-texture cache, editor IPC/API, interface workspace, native export tool
and development CLI. Old ui.title.* packs cannot alter native labels. The
editor rejects obsolete interface edits without replacing the active build.

The renderer's remaining generic image pipeline belongs to HUD atlases, sky
and retained game UI, not the retired title labels. Its 14 title-only texture
slots are gone; capture packets no longer store title-only fields. The common
stb_truetype implementation now lives in font_raster.c rather than a title-label
module. Touch controls and in-race online notifications still use their rasterizer.

The old 600-unit Esc layout, tab geometry, pointer handler and compatibility
paint wrapper were removed. Model tests keep settings/state semantics; real
native pointer/category/brightness-drag coverage lives in graphics_overlay_gpu.
A release ends a drag, and a later motion cannot restart it without a press.

Native full-screen menus explicitly mask letterbox/pillarbox margins so legacy
framebuffer artwork cannot show around their 16:9 surface. This mask preserves
the live model/diorama region; pause continues to show the race behind its panel.

Obsolete title/options sprite-specific render fixtures have been replaced by
HD atlas and region tests against the retained round/Music Select screen, using
an explicitly supplied PAL image. The shared STP blend shader test remains.
The native title regression still installs retired title keys and compares its
capture against a clean run.

Game-state handlers, asset readiness, showroom/carousel timing, shop/save logic,
input calibration math and the original music screens remain runtime dependencies.
Classic and authored car payloads were not changed by this cleanup. The new
rank PNG family and motion study remain staged design work.

Cleanup validation on macOS / Metal (headless, dummy audio): production and
smoke builds succeeded; 473 unit/functional cases had no failures (four fixture-
dependent cases skipped), all eight selected menu/render regressions passed,
and 24 editor project/mod tests passed. This includes normal/Fast menu sweeps,
live preview capture, native pointer/drag/matte GPU checks, ignored retired
bitmap overrides, retained Music Select atlas/region replacement and STP blend.
Classic's source tree and the authored-car payload/build option were untouched.

### Own race HUD (November 2026)

The approved original-style HUD is active for single player, custom/duel races,
Time Attack, replay and online. It uses the four independently generated source
PNGs under assets/ui/hud/generated-v1, authorized for bundling by the project
owner on 2026-11-14. The prompt chain and hashes are in generation.json and
assets/provenance.json; docs/own-hud-assets.txt accompanies release packages.
The contextual AI mockup is not a runtime input or bundled asset.

The compiled rage-hud-art-build tool creates a canonical premultiplied RGBA
atlas and semantic regions. It removes disconnected alpha flecks, retains edge
coverage and adds transparent gutters. The normal build embeds the canonical
PNG through CMake, including in cross builds; players do not need external HUD
files or an authoring command. The texture uploads once per GPU-device lifetime;
live values only change GPU quads. Aspect ratios, pixel density, HUD visibility
and edge-anchor settings are applied independently of the 3D render resolution.

RANK, RECORD and TIME LIMIT retain the approved floating layout and original
visual direction. Position, entrant count, lap rows, reference/current times,
time limit, splits, countdown, READY/GO, wrong way, finish and replay consume
semantic race data. Podium positions use gold numerals; other positions use
white. The existing car-specific speedometer, its HD overrides, needle, speed,
gear and lighting remain on their previous rendering path. Instrument primitive
ownership is captured explicitly, without guessing original UV coordinates.
Other retail HUD primitives are suppressed; sky and full-screen transitions
remain. Classic is a separate tree and is unchanged.

Offline and online share the same layout and own artwork. Online exports live
race values and individual finish status. Its old HUD packet/VRAM-swapping shim
has been removed; the new HUD does not overwrite offline menu VRAM. The online
car-specific tachometer path remains.

The other regression fixes remain: PCM music stops on return to the frontend,
menu chrome uses physical display resolution, Time Attack replay excludes CPU
cars, and record names accept keyboard input with a six-character save-format
limit, replacement, Backspace/Delete, Ctrl/Cmd+A, Ctrl/Cmd+V, Enter to save and
Esc to retain the name.

Coverage includes atlas completeness, bounds, premultiplication and packing;
reproduction from approved sources; counters, visibility, anchors, 4:3/16:9,
one to six laps, warnings/countdown/fade/replay; GPU transparency and texture
reuse; unchanged instrument packet ownership; online HUD values and VRAM
isolation. Headless PAL runs inspect real gameplay, countdown and no-rivals
replay; the isolated online fixture runs the actual GPU game through start,
classified finish, results and the next round.
