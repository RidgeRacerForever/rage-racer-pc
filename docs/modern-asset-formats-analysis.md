# Własne formaty assetów tras i samochodów — analiza uproszczeń

Stan na 2026-11-21, branch `cleanup/modern-only` (po `91b6bb42d`). To jest
analiza, nie plan zatwierdzony do realizacji. Liczby linii pochodzą z `wc -l`,
liczby wiązań z lokalnie zainstalowanych paczek (`track-packs/PAL`, `rage-car-models/pack`).

## 1. Diagnoza w jednym akapicie

Nowoczesny renderer rysuje dziś nowoczesne dane (float, PBR, PNG/WebP, GLB w
narzędziach), ale **tożsamość każdego assetu to nadal pozycja w danych z płyty
PS1**: numer wpisu w `RAGE.BIN`, numer podsiatki w banku, kolejność, w jakiej
importer napotkał pary `(tpage, CLUT)`, współrzędne w VRAM. Każdy authored
asset jest łatką nakładaną na zdekodowany bank z płyty, a nie samodzielnym
obiektem. Prawie cała złożoność pipeline'u (tabele w C, aliasy `-bankNN`,
narzędzia do łatania po indeksach wierzchołków, osadzanie hex w binarce, siedem
schematów kluczy) wynika z utrzymywania tego mapowania. Własny format z
semantycznymi nazwami (samochód `erriso`, materiał `paint`, węzeł `wheel.fl`,
trasa `mythical-coast`) usuwa tę warstwę u źródła.

## 2. Stan obecny w liczbach

### Samochody

| Element | Dziś |
|---|---|
| Źródło geometrii | bank z płyty (assety 10–72 gracz, 88–134 rywale) dekodowany w runtime przez `native_asset_importer.c` (937) |
| Authored modele | `.blend` → własny eksporter OBJ w Pythonie (`tools/blender/realistic_cars.py`, 1261) → `rage-mesh-obj import` → `.rmesh` → hex `.inc` → kompilacja do binarki |
| Generacje geometrii żyjące równolegle | 4: root `assets/cars/*.obj`, `rounded/`, `realistic/`, `pack/meshes/*.rmesh` w paczce HD |
| Osadzanie | `modern_assets.c.o` = **125 MB**; binarka 141 MB, z czego kod to 5,2 MB; `build/release/authored-cars` = **1,3 GB** pośrednich `.inc`; `modern_assets.c` kompilowany 4× |
| Ręczne tabele w C | `authored_car_data.h` (924: ~240 wierszy `AUTHORED_CAR` + ~60 tabel `{source, page, clut, cacheSlot}`), `authored_car_rounded.h` (423), `authored_car_realistic.h` (379), `authored_car_rounded_wheels.h` (933) — razem 2671 linii |
| Lampy | `src/render/car_lamps.c` (592): literalne prostokąty teksli w atlasie 256 px + pozycje 3D per bank; prostokąty soczewek HD Vainqure w `modern_material_uniform.c:54-74`; Pythonowy `rival_lamps.py` parsuje regexem `car_lamps.c` |
| Nazwy materiałów w Blenderze | `rage_<32-bitowe słowo materiału>` — slot palety + bias głębi + typ powierzchni zakodowane w nazwie |
| Paczka HD v47 | 1172 wiązania siatek → **276 unikalnych plików**; 2042 klucze `car.*`; aliasy klas/tras (`-bankNN`) to 41 dodatkowych wiązań i 11 wariantów lamp tylko dlatego, że retail ma inny atlas dla tej samej bryły |
| Metadane jednego auta | rozrzucone po 5 miejscach: `cars.toml` (fizyka), `rounded/catalog.json` (koła, tylko dla skryptów), `authored_car_data.h` (wiązania), `car_lamps.c` (lampy), `mod.toml` (paczka) |

### Trasy

| Element | Dziś |
|---|---|
| Ścieżka A (legacy) | bank z płyty → importer → siatka 32×32 komórek + obiekty; poprawki Mythical Coast to offline'owe transformacje proceduralne kluczowane indeksami wierzchołków/trójkątów i hardkodowanymi boksami świata |
| Ścieżka B (od 2026-11-21, wymagana) | eksport z płyty → `rage-coast-import` (C++, `tools/track-viewer`, 1195) → GLB w metrach → `world.N.rmesh` w zewnętrznej paczce pobieranej z `rage-hd.polanka.ovh` |
| Paczka tras PAL | 22 banki → **18 unikalnych siatek**; 7063 klucze materiałów → **766 unikalnych tekstur**; `mod.toml` 936 KB |
| Pliki autorskie Mythical Coast | `building-shells-{88..128}.txt` (po 1514 linii), `rounding-materials-*.txt`, `protected-openings.txt` — po sześć wariantów, bo każda klasa ma osobny bank z inną numeracją wierzchołków i slotów, choć 88/96/104 są bajtowo identyczne |
| Narzędzia łatające | `rage_track_round`, `rage_building_shell`, `rage_arch_remesh`, `rage_tunnel_road_fix`, `rage_tunnel_surface_refine`, `rage_texture_tile` + `src/content/{building_shell,arch_model,track_round}.c` = 1250 linii |

### Wspólne

- Siedem schematów tożsamości: indeks archiwum, enum `assetSet`, `(assetKey-10)/2` dla tekstur aut,
  surowy bank dla siatek aut (`car.7.*` tekstury łączą się z `car.player.24.*` siatkami),
  nazwy tras `big1..oval6`, numery banków `world.N`, krotki `(tpage, CLUT, okno)`.
- Indeks materiału `m` jest **pozycyjny**: N-ta unikalna krotka napotkana przy przechodzeniu
  ścian banku (`native_asset_importer.c:293`). Zmiana kolejności ścian zmienia klucze.
- Tekstury z płyty: snapshot całego VRAM 1024×512, dekodowanie 4/8/15 bpp, każdy materiał to
  strona 256×256, atlas gracza wklejany w VRAM na x=704, kody lakieru z offsetów palety,
  niebo z hardkodowanego `tpage 0x18 / CLUT 0x798E`.
- Słowo materiału w wierzchołku RRMESH przemyca flagi PS1 (NEAR_ONLY, ENV_CLUT, FOGGED,
  SCROLL_U, bias głębi) — `rmesh.h:61-93`.
- `RageModManifest` ma stałą pojemność ~12 MB (16384 tekstury × 672 B) i jest kopiowany per warstwa;
  pętla HD → mod → baza jest ręcznie napisana ~8 razy w `modern_assets.c`.
- glTF już jest, ale tylko w narzędziach (`tools/gltf.c`, 475, cgltf + yyjson). Runtime go nie czyta.
  Import odrzuca każdą zmianę metallic/roughness/emissive/alpha (`gltf.c:141,177-179,198`), więc
  wygląd materiału **nie da się edytować w Blenderze** — tylko geometria i obraz bazowy.
- Python wciąż obecny: `tools/assetbrowser` (~3100 linii, jedyny producent formatu dev-cache,
  testy CTest uruchamiane gdy jest `python3`) i `tools/blender` (~2100 linii, niezbędne do
  odtworzenia obecnej floty). Razem 5244 linie.

## 3. Proponowany kierunek formatów

Zasada: **jeden asset = jeden katalog z czytelnym manifestem TOML i plikami glTF/PNG, kluczowany
nazwą, nie numerem z płyty**. Blender otwiera i zapisuje to bez dodatków (wbudowany eksporter
glTF, "Include → Custom Properties" zapisuje właściwości jako `extras`). Żadnego Pythona w
pipeline'ie.

### 3.1 Samochód

```
cars/erriso/
  car.toml               # tożsamość, nazwa, fizyka (przeniesiona z cars.toml), warianty, liveries
  g0.gltf + g0.bin       # bryła gradu 0 (glTF Separate: czytelne diffy, tekstury jako osobne pliki)
  g1.gltf + g1.bin
  wheels.gltf            # wspólne koła, jeśli grady ich nie zmieniają
  textures/body.png
  textures/body.paint.png   # maska lakieru (kanał R = strefa 1..14), zamiast kodów z palety
  textures/glass.png
```

Konwencje sceny glTF (sprawdzane przez walidator w C, nie przez skrypt Blendera):

| Węzeł / materiał | Znaczenie | Zastępuje |
|---|---|---|
| `body`, `body.lod1` | bryła i daleki LOD | numerację podsiatek 0/1/14, `authored_car_lod.h` |
| `wheel.fl/fr/rl/rr` | koło; **origin węzła = oś obrotu**, `extras.radius` | `modelOffsetX/Y/Z`, `horizon` z nagłówka banku, `renderDepth*2 (+10)` |
| `lamp.head.l`, `lamp.brake.r`… (empty) | pozycja i typ lampy, `extras.color`, `extras.lens = "lens.front"` | ~590 linii literałów w `car_lamps.c`, prostokąty w `modern_material_uniform.c` |
| materiał `paint` + tekstura maski | lakierowalne strefy | `ImportCarPaintCode`, `.paintable/.paintmask` per slot |
| `glass`, `lens.front`, `lens.rear`, `chrome`, `tire`, `decal` | PBR wprost z glTF (roughness/metallic/emissive/alpha/`KHR_materials_clearcoat`) | hardkody PBR per zestaw, wyjątki Vainqure, tabele `{page, clut}` |

Rywale przestają być osobnymi bankami: rywal to `car id + livery`, a przypisanie klasy/trasy →
samochód to tabela danych (`rivals.toml`). To likwiduje aliasy `-bankNN`, 11 wariantów lamp i
duplikaty atlasów — wiązania stają się deduplikacją z definicji, a nie po hashu.

### 3.2 Trasa

```
tracks/mythical-coast/
  track.toml             # nazwa, warianty klas/tras → layouty, niebo, mgła, oświetlenie, dźwięki
  scenery.gltf           # statyczna sceneria; kolekcje Blendera → węzły
  road.gltf              # jezdnia; materiały/extras: surface = road | shoulder | grass | wall
  route.toml             # punkty trasy: pozycja, szerokości, przechyły, łuki (dziś blok 4 z płyty)
  props/*.gltf + props.toml   # ruchome obiekty i ich rozmieszczenie (dziś blok 5/8, `world.N.objects`)
  sky/panorama.png
```

Jedna geometria na trasę zamiast sześciu banków klas. Różnice layoutów (skróty, zamknięte
odcinki) to kolekcje włączane per layout w `track.toml`. Poprawki budynków, łuku i tunelu stają się
zwykłą edycją siatki w `scenery.gltf`, a nie planem łatania po indeksach wierzchołków.

### 3.3 Format runtime

Rekomendacja: **runtime czyta glTF bezpośrednio** (cgltf jest już vendorowany i działa w C);
`.rmesh` zostaje najwyżej jako wewnętrzny, odtwarzalny cache po hashu źródła, nigdy jako format
wymiany ani klucz w manifeście. Chunkowanie jezdni, deduplikacja i mipmapy liczone przy ładowaniu
lub w kroku "cook" przy publikacji paczki (GLB + KTX2/BasisU — enkoder w C/C++, zgodny z
regułami projektu). Pliki źródłowe pozostają edytowalne; paczka wydaniowa to ich kompilacja.

## 4. Co znika lub się upraszcza

### 4.1 Usuwane w całości (po pełnej migracji)

| Co | Gdzie | Rozmiar |
|---|---|---|
| Tabele wiązań aut po `(page, clut, cacheSlot)` | `src/port/modern/authored_car_*.h` | 2671 linii |
| Osadzanie aut w binarce | 3 pętle CMake (`CMakeLists.txt:240-338`), `embed_car_mesh.cmake`, `normalize_bayonet_mesh.cmake` | ~125 MB binarki, 1,3 GB pośrednich plików, 4× kompilacja 125-MB obiektu |
| Narzędzia łatające trasy po indeksach | 6 narzędzi + 3 moduły w `src/content` | 1250 linii |
| Pliki planów łatek Mythical Coast | `building-shells*-{88..128}.txt`, `rounding-materials-*.txt`, `protected-openings.txt` | ~19 plików, ~18 tys. linii |
| Wyjątki per auto w importerze OBJ | `rage_mesh_obj.c:107-140,214-221` (Esperanza), `rage_mesh_symmetric_normals.c` (Bayonet) | ~110 linii + wpisy CMake |
| Pythonowy asset browser i dev-cache | `tools/assetbrowser/*.py`, `rmesh_index.c` (276), ścieżka `MODERN_ASSET_SOURCE_CACHE` w `modern_assets.c:540-657` | ~3100 + ~400 linii |
| Skrypty Blendera jako warunek odtwarzalności floty | `tools/blender/*.py` | ~2100 linii (po jednorazowym wypieczeniu `.gltf` przestają być potrzebne) |
| Parser regexowy lamp, katalog kół tylko dla skryptów | `rival_lamps.py`, `rounded/catalog.json` | — |
| Drugi, ręcznie pisany writer glTF | `tools/track-viewer/import.cpp` (pisze JSON ręcznie, inne jednostki niż `gltf.c`) | część z 1195 linii |
| Legacy łatanie tekstur z rekwantyzacją do CLUT | `texture_patch.c` (508), `legacy_texture_index.h` (43), `rage_pack.c` (138) | ~690 linii |
| Klucze `car.player.N.part.M`, `world.N.material.i`, `track.bigN.terrain.material.M.variant.V` | `asset_id.c` (102), część `modern_assets.c` | 7 schematów → 1 (ścieżka + nazwa) |

### 4.2 Wychodzi z runtime do jednorazowego eksportera

Dekodowanie płyty pod kątem grafiki (≈3750 linii: `native_asset_importer.c`,
`native_mesh_writer.c`, `native_import_stream.h`, `track_texture_snapshot.*`,
`track_material_page.h`, `native_visibility.c`, `terrain_seams.c`, `car_paint.c` w części
rampy retail, `sky_panorama_layout.c`) przestaje być wołane przy każdym wyścigu. Zostaje jako
narzędzie `rage-extract`/eksporter, które raz zamienia bank z płyty na `cars/<id>/` lub
`tracks/<id>/` — punkt wyjścia dla treści `reworked`. To spełnia docelowy kontrakt z
`docs/asset-distribution.md` (z płyty tylko muzyka i SFX), zamiast z nim walczyć.

### 4.3 Upraszcza się

- **`modern_assets.c` (1644)**: zamiast ~8 ręcznych pętli HD → mod → baza i trzech kanałów
  override'ów siatek (`world.*`, `[meshes]`, embedded) — jeden resolver "warstwy paczek → plik
  w katalogu assetu". Wyjątki Vainqure/asset 68 (`:1349-1366`), drużynowa maska maski
  (`BuildTeamHood`, stałe 152.95/6.15/76.3/57.6) i oznaczenia gracza z VRAM stają się teksturami
  i materiałami w pliku.
- **`render_mesh_build.c` (1091)**: odpadają reguły retail — culling par quadów (`:233-281`),
  heurystyczne podnoszenie farby drogowej (`:78-105`), przyciąganie do krawędzi komórek,
  interpretacja flag PS1 ze słowa materiału (`:430-517`). Decale dostają jawny materiał `decal`.
- **Słowo materiału w wierzchołku**: zwykły indeks materiału; flagi (mgła, przewijanie UV, bias)
  stają się właściwościami materiału. Wierzchołek runtime można odchudzić.
- **Materiały**: `render_material.c` już jest bliski glTF metallic-roughness. Wystarczy czytać
  materiał z glTF zamiast z `rage-rmat`/property-stringów; dochodzą mapy normalnych/ORM/emissive.
- **Manifest**: zamiast 16 384 płaskich kluczy tekstur w `mod.toml` — paczka to drzewo
  katalogów `cars/` i `tracks/`; manifest wymienia assety, nie pojedyncze tekstury. `RageModManifest`
  o stałej pojemności 12 MB staje się zbędny.
- **Konwersje osi i jednostek**: znikają ×0,25 GTE, ÷32 do metrów, flipy Y/Z, rotacje ±90° w
  skryptach, odwracanie V w OBJ, konwersja sRGB↔linear kolorów wierzchołków (glTF ma jasne
  konwencje: metry, +Y w górę, kolory liniowe, Blender konwertuje sam).
- **Kod sieciowy**: `src/online/runtime/engine` (16 tys. linii) trzyma rozjechane kopie
  `rmesh.c`, `car_lamps.c`, `render_mesh_build.c`, `mod_manifest.c` (41–388 linii różnic).
  Wspólny, mały loader glTF zmniejsza to, co trzeba trzymać w dwóch miejscach.

### 4.4 Workflow artysty: dziś vs po zmianie

**Samochód dziś** (10 kroków): sklonuj prywatne repo modeli, wybierz właściwą z trzech generacji
`.blend`, znajdź obiekt eksportowy wśród ukrytych, nie ruszaj nazw `rage_<słowo>`, wyeksportuj
skryptem Pythona body/LOD/każde koło, dopisz `#include` i wiersz `AUTHORED_CAR` w C, dorób kopię
`-bankNN` dla każdej klasy z innym atlasem, popraw literały lamp w `car_lamps.c`, przebuduj
binarkę 141 MB, dopisz klucze `car.player.N.part.M` do `mod.toml` i opublikuj paczkę.

**Samochód po zmianie** (3 kroki): otwórz `cars/erriso/g0.gltf` (lub `.blend` obok), edytuj
bryłę, przesuń empty `lamp.head.l`, zmień roughness lakieru; File → Export glTF; uruchom grę
(lub `rage-asset check cars/erriso`). Bez rebuildu, bez tabel w C.

**Budynek na trasie dziś**: wyeksportuj bank, wyeksportuj podsiatkę, edytuj, zaimportuj z
zachowaniem liczby podsiatek, powtórz dla sześciu banków o innej numeracji, przelicz plany łatek
oparte na indeksach wierzchołków, spakuj RRHD — a i tak ścieżka B tego nie narysuje (sekcja 6).
**Po zmianie**: edytuj obiekt w `tracks/mythical-coast/scenery.gltf`, eksport, uruchom.

## 5. Czego własne formaty NIE uproszczą

- **Logika gry z dekompilacji** potrzebuje z płyty więcej niż grafiki: punktów trasy (blok 4:
  segmenty, postęp okrążenia, AI, kamery mety, powtórki — ~14 plików w `car/`), zdarzeń wyścigu
  (blok 9), kamer (blok 10), palety i osi czasu otoczenia (bloki 1–2), tabeli renderu (blok 0),
  parametrów aut z nagłówka banku. Dopóki trasa to dane z płyty, `route.toml` musi być
  **eksportem** tych bloków w formacie, który gra czyta zamiast bloku — inaczej geometria drogi
  edytowana w Blenderze rozjedzie się z trasą AI (`--audit-road` dziś tylko to wykrywa).
  To osobna, większa praca niż grafika: format trasy musi zachować wartości stałoprzecinkowe
  co do bitu, żeby nie zmienić fizyki ani determinizmu online.
- **Kolizja aut** to stałe w `host_state_car.c:18-33`, nie siatka — format modelu jej nie dotyczy
  (i dobrze: zmiana bryły nie zmienia fizyki).
- **Determinizm online**: serwer (`online/server/sim.ts:64`, `rage_server.c:47`) próbkuje tę samą
  siatkę jezdni. Ładowanie glTF musi dawać bitowo ten sam wynik na każdej platformie (kolejność
  trójkątów, brak zależności od FMA) albo serwer musi czytać ten sam wypieczony cache.
- **Wygląd retail**: kolory wierzchołków PS1, bias głębi decali i przezroczystość STP trzeba
  jawnie przenieść do materiałów przy eksporcie — inaczej pierwsze `reworked` paczki będą
  wyglądały inaczej niż dziś.
- **Prawa**: zmiana formatu nie zmienia kategorii. Eksport banku z płyty do `.gltf` to nadal
  `reworked` (zewnętrzna paczka), nie `own`. Własne formaty upraszczają *dostarczanie* i
  *edycję*, nie decyzję o publikacji.
- **UI/HUD**: nadpisania UI kluczowane `page/clut/u,v` i próbkowanie VRAM w HUD to osobny temat,
  poza zakresem tras i aut.

## 6. Problemy znalezione przy okazji (warte zgłoszenia niezależnie od migracji)

1. **Poprawki Mythical Coast nie są dziś renderowane.** Gdy paczka tras jest zamontowana,
   `GameRenderWorldPublishTerrainGrid` wysyła chunki świata zamiast komórek
   (`render_world_game.c:987-990`), a `GameRenderWorldPublishCourseObjects` wychodzi od razu
   (`:1033`). Budynki, łuk, tunel, fasady i trybuny są kluczowane `track.bigN.terrain*` i
   szukane tylko dla tych instancji. Ścieżka B wypieka tylko zaokrąglanie (`convert.cmake:50-55`).
2. **Światła w tunelu prawdopodobnie zniknęły**: `RenderTunnelMaterial` wymaga zestawu TERRAIN i
   retailowych ID materiałów (`tunnel_lights.c:7-20`), a chunki świata to COURSE z indeksami
   obrazów GLB. Niezweryfikowane w uruchomionej grze.
3. **Start zależy od serwera**: bez paczki tras gra kończy z błędem
   (`track_pack_startup.c:64-66`), a paczka jest pobierana z `rage-hd.polanka.ovh`. `AGENTS.md`
   wymaga, żeby gra sama wygenerowała wszystkie natywne assety po wskazaniu płyty — dziś
   generator tras działa tylko offline (`tools/track-viewer/build-pack.cmake`).
4. **Osadzone auta `reworked`** są domyślnie wkompilowane (`RAGE_EMBED_*` = ON), co
   `docs/asset-distribution.md:89-94` sam wskazuje jako niezgodne z kontraktem. Te same auta są
   też w paczce HD.
5. **Python w CTest**: `tests/tooling/CMakeLists.txt:2-11` uruchamia testy `tools/assetbrowser`,
   gdy znajdzie `python3` — wbrew regule z `AGENTS.md`.

## 7. Proponowana kolejność migracji (każdy krok testowalny)

1. **Specyfikacja i walidator** — `docs/asset-format.md` (konwencje węzłów, materiałów, jednostek,
   extras) + `rage-asset check` w C na cgltf. Testy na syntetycznych plikach.
2. **Loader glTF w runtime** obok RRMESH, za tym samym interfejsem siatki/materiału. Test: ten
   sam bank przez obie ścieżki → identyczne obrazy referencyjne (istniejące testy obrazowe).
3. **Jeden samochód end-to-end** (Erriso): eksporter bank → `cars/erriso/`, konwersja obecnego
   realistic `.blend` do konwencji, lampy jako empties, koła jako węzły. Porównanie przed/po
   z kilku kamer; potem wyłączenie jego wierszy w `authored_car_data.h`.
4. **Reszta floty + rywale jako `car id + livery`**; usunięcie tabel `authored_car_*.h`,
   osadzania w CMake i `car_lamps.c` po pokryciu testami. Auta `reworked` tylko z zewnętrznej
   paczki.
5. **Trasa Mythical Coast**: `scenery.gltf` + `road.gltf` z obecnego GLB ścieżki B, ręczne
   przeniesienie poprawek budynków/łuku/tunelu jako edycji siatki (naprawia problem 1),
   światła tunelu jako materiał/empty (naprawia problem 2). Usunięcie narzędzi łatających.
6. **Generator na starcie** z płyty do formatu katalogowego (naprawia problem 3), zamiast
   pobierania paczki tras jako warunku startu.
7. **Format trasy (route/events/cameras)** — osobny etap z twardym testem bitowej zgodności
   fizyki i replay'ów; dopiero po nim edycja drogi w Blenderze jest bezpieczna.
8. **Sprzątanie**: `rmesh_index.c`, dev-cache, `tools/assetbrowser`, `texture_patch.c`,
   `asset_id.c`, flagi PS1 w słowie materiału, retailowe reguły w `render_mesh_build.c`.

Szacunkowo po krokach 1–5 i 8 z runtime i narzędzi znika lub wychodzi do eksportera
**~11–13 tys. linii** (2,7 tys. tabel, 3,75 tys. dekodera grafiki, 1,25 tys. narzędzi łatających,
~5,2 tys. Pythona, ~0,7 tys. legacy tekstur, części `modern_assets.c` i `render_mesh_build.c`),
binarka spada z 141 MB do kilkunastu MB, build traci ~1,3 GB pośrednich plików, a edycja auta lub
budynku przestaje wymagać zmian w C.

## 8. Otwarte decyzje

- **Źródło prawdy**: `.blend` czy `.gltf`? Rekomendacja: `.gltf` w repo jako kanoniczny i
  walidowany (diffowalny, otwierany w każdym narzędziu), `.blend` opcjonalnie obok jako plik
  roboczy.
- **glTF Separate vs GLB**: Separate w źródłach (PNG edytowalne w Krita/GIMP, dedup tekstur
  naturalny), GLB + KTX2 w paczce wydaniowej.
- **Czytać glTF w runtime czy wypiekać cache**: rekomendacja czytać, cache tylko jako
  optymalizacja z hashem źródła; do rozstrzygnięcia po pomiarze czasu ładowania największej
  trasy.
- **Zakres generatora na starcie**: czy gra ma generować z płyty cały katalog `tracks/`/`cars/`
  (kontrakt z `AGENTS.md`), czy grafika tras/aut przychodzi wyłącznie z paczek `reworked`/`own`
  (kierunek z `asset-distribution.md`). Te dwa dokumenty trzeba ze sobą pogodzić.
