# Native menu motion proposal

Status: design prototype, not implemented in the runtime.
Preview: `docs/prototypes/menu-motion.html` (self-contained, no network).
The prototype uses current native UI screenshots. Car/diorama movement is a
layer study, not a recording of real 3D interpolation. The retained-car routes
intentionally keep the source snapshot visible throughout the handoff.

## Existing behaviour

`menu_console.c` animates its technical backdrop, awards and shop card over
24 menu ticks. `graphics_overlay.c` draws the backdrop and focused-edge pulse
on the GPU. Most native headings and action lists currently switch immediately.
The original game state machine still owns model turntables, view offsets,
asset readiness and race entry. The host chrome does not yet share a complete
exit/entry timeline with those transitions.

## References in the original source

- `menu_turntable.c`: car rotation, model handoff and returning from a shop.
- `course_select_screen.c`: moving the view out before entering Car Select.
- `shop_price_panel.c`: delayed, rising economy rows.
- `car_spec_panel_animation.c`: engine data sliding and fading into place.
- `course_card.c`: turning a place plaque into view.
- `menu_button.c`: focused-button pulse and a brief confirmation flash.
- `menu_light_burst.c`: technical bands and light rays behind the interface.

Use those movement motifs with newly authored geometry and current UI assets.
Retain the approved silver/red palette and white focus, without green markers.

## Motion vocabulary

One direction per action: forward panels leave left and arrive from the right;
Back reverses the direction. Keep travel short (24–48 design pixels for text,
up to 65 for the shop card). Ease out firmly without overshoot or spring motion.
Stagger rows by 14–22 ms. Header rules, technical spine and stable context stay
visible; do not fade the entire screen to black between related menus.

Do not restart the blueprint or car view when entering an editor. Retain the
same car orientation through Customize / Body Colour / Name / Emblem. Reframe
only as necessary for the content area. Changing the selected car/course can
use the actual turntable, not a 2D rotation of a baked screenshot.

## Timing targets

All times are design targets in milliseconds. Fast Menus divides them by two;
timing must be independent of render frame rate.

| Transition | Normal | Fast | Choreography |
| --- | ---: | ---: | --- |
| Main Menu to mode | 380 | 190 | Brief selected-row flash; mode list leaves; native content arrives. Logo belongs to Main Menu only. |
| Course Select to Car Select | 460 | 230 | Rows leave over 120 ms; diorama leaves; car enters from about 155 ms; name, stats and rows settle by 460 ms. |
| Car Select to Customize | 300 | 150 | Car stays visible; action list changes; engine panel enters last. |
| Customize to Body Colour | 280 | 140 | Car and blueprint persist; controls change; palette appears last. |
| Customize to Name / Emblem | 300 | 150 | Work area replaces the preview; tools arrive as one group; current draft remains intact. |
| Car Select to a shop | 380 | 190 | New action list and model handoff; economy card rises from about 165 ms. |
| Back within a mode | 240 | 120 | Reverse panel motion; restore previous framing and focus. |
| Options category | 180 | 90 | Keep category navigation; replace only the value panel. |
| Pause open / close | 150 | 75 | Compact panel travels 12 pixels and fades; frozen race remains visible and stationary. |
| Confirmation dialog | 160 | 80 | Short reveal over retained context, no entire-screen transition. |
| Race results | 500 | 250 | Place plaque turns in; time/course appear; credits follow. No invented rolling finish position or balance. |

Keep the existing original Music Select presentation. It does not need the
same new chrome. Race start/loading remains driven by real asset readiness.

## Input and loading contract for implementation

- Commit a menu action once. Consume its confirm edge; a held Enter/A must not
  activate a second action on the destination screen.
- Back reverses a pending visual transition where the business action remains
  reversible. Purchases retain their existing confirmation and save semantics.
- Animated pointer targets must follow their drawn positions. Do not retain
  stale invisible hit boxes during travel.
- Restore the previous focused action on Back, including Customize in the
  garage. Hover is not confirmation.
- Never enter a model-dependent state before assets are ready. If loading runs
  longer than the visual target, retain valid outgoing context, show the real
  loading state, and finish entry once ready. Do not repeatedly restart motion.
- A reduced-motion mode would keep context and use brief opacity changes,
  without travel, flips or row cascades. The prototype starts stationary and
  provides manual timeline scrubbing; playback is explicit.

## Rendering plan

Split native presentation into cached layers: backdrop, action rows, heading,
3D view, specifications, economy card and modal. Drive their transforms and
opacity from one transition state at presentation time. Rasterize text only
when content changes; do not repaint the entire font surface every animation
frame. Existing menu and asset state machines remain authoritative.

First implement Course / Car / Customize / Paint and reverse navigation; then
shops, Options/Pause and results. Verify both normal and Fast Menus, repeated
confirm, rapid Back, pointer bounds, changing resolution mid-transition and
asset-load failure. Capture actual native transitions after implementation.
