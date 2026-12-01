# Modern native menu replacement

Local interactive study: `output/menu-rethink/index.html` (self-contained).
The modern game now uses the native C implementation described below. The HTML
study remains a design reference. Classic is unchanged. The interface is English.

## Findings before this replacement

- `menu_turntable.c::MenuSpinToCar` rebases a full carousel revolution. Its
  comment explicitly preserves a full browsing animation after reversal.
- `car_select_screen.c` accepts browsing only when `MenuCarViewSettled()` and
  `g_CarSwapToIndex < 0`. Presentation completion gates the next decision.
- `menu_console.c::BuildRows` puts Race Start, Customize, shops, Course Select
  and Transmission beside the same left/right model browsing operation.
- Course, car, nested editors and Music Select require context handoffs. The
  previous motion study proposed 300–460 ms transitions on common paths.

These are source findings, not a new native profiling measurement. The browser
prototype's responsiveness is not a performance result for the C renderer.

## Proposed interaction

Main Menu retains the actual title crest and compact mode list. Extra Grand
Prix is absent until unlocked. Utility actions stay separate. There is no new
launcher or career hub.

All offline modes enter a shared Race Setup surface with Course / Car / Setup
sections. Course → Car → Start Race is the normal path. Setup and Music are
optional; the last valid selections persist. Back reverses the current section
and restores its context rather than opening a duplicate menu in the history.
Grand Prix retains class progression, owned cars, credits and both shops.
Time Attack has no rivals; Duel has one CPU opponent; Custom Race exposes laps,
direction and CPU rivals. Online does not offer Duel.

The garage caps car cards at 190 layout units and shows a count for a single owned car. Mouse drag and the right stick rotate the car horizontally.
Race Setup has separate decrease and increase targets for laps. Music and Controls open submenus. Settings offers Undo Reset in the same place as Restore Category until the player edits the category or switches pages. Footer buttons show actions without key legends.

The garage provides a direct car rail and arrow browsing. Focus, selection and
inspection are separate. Input changes the selected index immediately; the
last request wins. A loading model does not blank the valid outgoing model.
No forced turntable revolution is necessary. Dragging left or right rotates the model horizontally. Car / Customize / Shop / Engineer share the same stage.
Customization is a draft, with Cancel and Save Changes replacing Start Race in
the footer. No race action remains underneath an editor. Grip and Drift label
the two ends of tire balance. A purchase states the price and remaining balance.

Existing Music Select can remain the native music presentation, reached from
Setup on request; it must not be an obligatory step before every start. The
prototype includes a functional music-choice schematic rather than a native
recording of that screen. Music/audio playback is intentionally absent.

Online browser → Lobby → Race → same Lobby. Chat reserves its own message
history and input field. Change Car returns to the same lobby. Find a Race is
the separate continuous Arcade entry: use an open race or fill an empty race
with CPU drivers. Arcade results return to the next-course/next-class vote.
There is no global browser chat, separate launcher or online Duel.

GP results continue the championship; Time Attack offers the record name using
keyboard text, Retry and player-only Replay; Duel offers a rematch; Custom Race
offers a retry or setup change. Pause is a compact retained-race overlay.
Options use separate category and value focus. Esc first returns to categories,
then to the owning menu/pause panel. Leaving/restarting an active race and
replacing a save require a specific confirmation.

## Motion and implementation targets

- Section transition: 240 ms; Back: 190 ms; Fast Menus halves durations.
- Car browsing updates selection immediately. Swap the ready model without a
  compulsory spin; UI feedback should occur within one presentation frame.
- Reframe the retained studio camera over about 140–180 ms. No fade to black.
- Reduced motion removes travel. Do not wait for animation before processing
  another navigation action; cancel/re-target presentation independently.
- Consume confirm edges. A held Enter/A must not also activate the next view.
- Cache the current car plus immediate neighbours, including shaders/textures;
  build the next GPU resources before replacing the live model. Keep this cache
  bounded by the existing memory profile. Profile native import/decode/upload
  and menu raster invalidation separately before choosing cache sizes.
- Pointer targets follow current drawn controls. Hidden editor/race targets are
  removed, not merely faded.

## Visual and asset fidelity

The study embeds the actual 13 player near-body meshes and front/rear wheel
meshes from HD v47, not synthetic stand-ins. It uses the native car-bank →
texture-ID rule `(bank - 10) / 2`, original UVs, authored paint reference masks,
wheel centres from the car catalog and actual title artwork. The browser
presents these with PBR paint/glass, studio reflections and shadows. It is a
presentation proposal, not the native renderer. Browser paint ramps approximate
the native ramps; no promises of pixel-identical paint or materials are made.
Unsupported atlas-only team decals are omitted from the studio preview.

Save, prices, performance bars, course outlines, results and online players are
explicit illustrative data. Model upgrades and replay/race playback are not
simulated. The mock shows navigation, editable choices and state transitions;
it does not run a race or connect to multiplayer. Race/Pause backgrounds are
native captures, clearly disclosed outside the game frame.

Derived models, texture atlases, logo and captures remain reworked/local design
content. See `output/menu-rethink/asset-sources.json` and the provenance registry.
Three.js r170 is bundled locally under its MIT license; no CDN is required.

## Verification

`output/menu-rethink/validation.json` records 32 interaction checks, including
all 13 real models, rapid last-request wins, unlock visibility, edit rollback,
options/pause back navigation, each mode's outcome, chat/code validation,
lobby return, votes and save overwrite. Checks run in hidden Chromium with no
audio. Representative screenshots cover the UI at 1440-wide and a 720p design
frame. No physical-pad session or native performance benchmark is claimed.

## Revision: heritage artwork, actual motion and retained race start

The additional Race Countdown page has been removed from the prototype and
its gallery. Start Race hands over to the existing game race flow; this UI
proposal does not replace the already implemented loading/grid/countdown.
The browser jumps to its static race preview only to represent that handoff.

The former CSS class was assigned to the same persistent screen node on every
render. Reassigning the same class does not restart a finished CSS animation.
`motion.js` now explicitly creates and cancels Web Animations for each distinct
screen/section change. Outgoing controls are inert and pointer-transparent;
the new controls receive input immediately. Repeated navigation removes stale
exit layers. Headers and context stay in place; the real 3D stage is retained.
Editors move their own drawer, while dialogs animate separately from their
parent page. Navigation values do not replay a whole-screen transition.

Normal forward transition is 240 ms; Back 190 ms; editor drawers 260 ms; Pause
and dialogs 160 ms. Fast Menus halves durations. Reduced motion uses a 70 ms
opacity change without panel travel. The review toolbar offers Replay
transition and half-speed preview; these are outside the game frame. An actual
recording of the running mock is in `output/menu-rethink/motion/`.

The new independent top-view wireframe is rendered at 13% opacity as a technical
background motif. Its generation prompt, alpha validation and reference-free
origin are recorded in
`docs/prototypes/assets/menu/car-wireframe-top-v1.authoring.json`.
It is `own` and now included in the native runtime atlas under the project owner’s
authorization. The registry retains the source chain and unselected asset licence.
No existing game graphic was used as an image-generation reference.

Pause applies a 28% dark scrim over the retained race, with a nearly opaque
compact panel. Results reuse the previously generated position artwork:
1–3 use v3 gold/silver/bronze, and 4–12 use v2. The player's main position and
smaller table positions use the same family. The review-only Place control
allows checking each result; Time Attack still has no invented race position.
Those existing artwork files and their provenance are retained without edits.

Updated validation records 32 interaction checks, including repeated actual
animations, replaying a transition, the absence of a countdown page, the pause
scrim, embedded wireframe and decoded result artwork for 1st, 2nd, 3rd and 12th.


## Native implementation — 2026-11-18

The modern executable replaces the previous main menu, race preparation,
customization, shops and supporting panel presentation with the common
silver/red console UI. The real disc-imported title logo appears only in the
main menu. A reference-free own wireframe is the main-menu backdrop; the
native garage uses actual game meshes, paint and performance data.

Course / Car / Setup are real navigation sections backed by the game state.
Course → Car → Start Race invokes the existing round loading and countdown.
Setup exposes transmission, grip/drift tire balance and the actual music
selection; Custom Race also exposes laps, reverse and CPU rivals. The existing
Music Select scene and race renderer remain intact. The asset-ready boundary
still gates entering a race, but no turntable revolution gates browsing.
Pending car selections replace older pending requests. The outgoing complete
model remains visible until the new asset bank is ready. Dragging horizontally turns the car directly. Editors and shops preserve the car pose and smoothly
reframe its camera; customization Save/Cancel retains the existing tested draft
transaction and shop confirmation rules.

Menu transitions are presentation-only and interruptible: 240 ms forward,
190 ms back, 260 ms editor, 160 ms modal/panel. Fast Menus halves these.
Gameplay → Reduced motion persists through preferences and uses a 70 ms fade
without sliding or camera interpolation. Repainting tracks selected car,
pending assets, setup section and music; it does not rasterize the old animated
blueprint each frame. UI uses physical-display density independently of 3D
resolution, with a lower density on low-memory profiles. Retired blueprint
allocation, drawing and reveal timers have been removed.

Online browser and lobby use native controls and the existing transport/model.
Find a Race remains continuous Arcade with CPU fill. Lobby chat has persistent
visible history and its input field. Readiness/start/leave occupy the footer;
the server counts class and course votes. The browser shows the preferred model,
its first eligible lobby class and transmission. The native garage previews the
actual model and supports colour, transmission and tire changes. The server
advertises lobby codes and tire adjustment in its welcome message. Changing
lobby class selects the eligible grade of each member's model, or the first
available car if that model is locked. Results retain the game's actual
championship, record, replay and prize lifecycle rather than applying the
prototype's illustrative game actions. Record names accept keyboard input.
The generated own rank art is used for offline placement and the online
classification table. Pause uses a compact panel over a 28% dark scrim.

The canonical own atlas is assets/ui/menu/runtime/atlas.png, built with the C
rage-menu-art-build tool and embedded by CMake. Sources, mechanical derivation,
checksums, source prompts and owner authorization are in assets/provenance.json
and assets/ui/menu/runtime/README.md. No game-derived car or track assets were
added to this menu atlas; existing HD models still use their current mod path.

Verification uses hidden, silent native Metal rendering. The retained evidence
is under output/native-menu-rethink: suite.log covers 19 targeted tests,
showroom-tests.log covers warm forward/back browsing and all Custom Race car
banks, modes-validation.json covers real keyboard navigation into a race in
GP, Time Attack, Custom Race and Duel. online-tests.log records a passing actual
client/server online race lifecycle (final frame, results, next race). The
native transition recording and capture-time details are in motion/.
Unchanged online panels no longer rasterize/upload every racing tick.
The panel gallery uses explicit fixture data; garage/main/course captures and
the video come from the running game. Captures are review evidence, not
performance benchmarks or physical Windows/Android/pad certification.

### Native studio and navigation

The main menu starts with the Pegase. Browsing a player car in the offline garage
updates the title display to its installed model, grade, colours and name for
the current session. The camera frames the body using the native mesh bounds. Its dedicated import reads the selected disc or mod without occupying
a gameplay model slot. The course map uses the active track pack's road ring and
race-event origin. The arrow follows the lap-progress direction for the series.
These views require no bundled car render or course illustration.

Grand Prix shows a card for each owned car. Larger Custom Race rosters scroll as the selection moves. Left/right browses, the shoulder
buttons change sections, and up/down moves between actions. Back returns from
Setup or Customize to the originating garage action. In Setup, directional
input belongs to the controls, including held keys between repeat events.
