# nanodrc

Prosty, wielowątkowy **design rule checker (DRC) dla layoutów GDSII**, napisany w C++20 z OpenMP

nanodrc wczytuje layout chipu, spłaszcza hierarchię komórek i sprawdza geometrię względem zestawu reguł: minimalną szerokość, minimalny odstęp (także notche i odległość narożnik–narożnik), minimalne pole i enclosure via przez metal. Naruszenia wypisuje jako tekst, JSON, warstwę markerów w GDS albo bazę markerów KLayouta (`.lyrdb`), którą można przeglądać w Marker Browserze

## Po co

DRC sprawdza, czy layout da się wyprodukować w danej technologii, zanim pójdzie do fabryki. Błąd znaleziony dopiero na krzemie kosztuje nowy zestaw masek. Chciałem zrozumieć, jak takie narzędzie działa od środka: od parsowania binarnego, przez algorytmy geometryczne, po zrównoleglenie na OpenMP

## Plany rozwoju

- reguła gęstości metalu (`density`),
- reguły między dwiema warstwami (separation),
- tryb hierarhiczny, który nie sprawdza powtarzanych komórek wielokrotnie

## Szybki start

Wymagania: CMake ≥ 3.20, kompilator z C++20 (testowane na g++ 13), OpenMP

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build                     #50 testów

#generuje layout 200x200um2 z 24 wstrzykniętymi błędami i go sprawdza
./build/nanodrc-gen synth.gds --blocks 20 20 --defects 3 --truth truth.json
./build/nanodrc synth.gds rules/synthetic.drc --lyrdb synth.lyrdb --json synth.json
```

```
  RULE         KIND       LAYER                     LIMIT VIOLATIONS      TIME
  M1.W         width      met1                   0.140 um          3    0.018s
  M1.S         space      met1                   0.140 um          9    0.018s
  M1.A         area       met1                  0.083 um2          3    0.012s
  ...
  TOTAL                                                           24
```

Layout otwierasz w KLayoucie, a `synth.lyrdb` wczytujesz przez *Tools → Marker Browser*

Opcje: `-j N` (wątki), `--tile UM` (rozmiar kafelka), `--flat` (bez kafelkowania), `--top CELL`, `--markers out.gds`, `--profile` (czasy poszczególnych etapów). Kod wyjścia: 0 = czysto, 1 = są naruszenia, 2 = błąd

## Wizualizacja błędów
![wizualizacja błędów](docs/bledy.png)
Błędy znalezione przez nanodrc w layoucie demo, po jednym z każdego typu. Czerwone prostokąty to markery błędów. Od lewej: za wąska ścieżka (M1.W), za mały odstęp (M1.S), notch (M1.S), odstęp narożnik-narożnik (M1.S), za małe pole (M1.A) i za mały enclosure via (V.M1)

**Jak wygenerować**
```bash
./build/nanodrc-gen synth.gds --blocks 20 20 --defects 3
./build/nanodrc synth.gds rules/synthetic.drc -q --markers markers.gds
python3 tools/render_markers.py synth.gds markers.gds docs/defects.png \
  --tiles "5,205,M1.W;15,205,M1.S;25,205,M1.S notch;35,205,M1.S narożnik;5,215,M1.A;15.12,215,V.M1" --half 0.8
```
- --markers zapisuje błędy jako warstwę GDS
- render_markers.py rysuje je na layoucie rendererem KLayouta (wymaga pip install klayout pillow)
- --tiles to lista kadrów w formacie x,y,podpis (w µm), a --half to połowa szerokości kadru


## Rule deck


```
layer met1 68/20
layer via  68/44

rule M1.W  width     met1 0.14            // minimalna szerokość
rule M1.S  space     met1 0.14 euclidean  // minimalny odstęp, też notche i narożniki
rule M1.A  area      met1 0.083           // minimalne pole w um2
rule V.M1  enclosure via met1 0.055       // met1 musi wystawać 55nm poza via
```

Przykład z regułami SkyWater sky130: [`rules/sky130_subset.drc`](rules/sky130_subset.drc)

## Jak to działa

```
GDSII -> reader ->  flatten -> kafelki + halo -> scanline (runy) -> kernele reguł -> klastrowanie -> raporty
```

- **Współrzędne całkowite** Wszystko liczone w `int64_t` w jednostkach bazy (dbu), bez `double`, aby unknąć błędów zaokrągleń
- **Flatten z memoizacją** Każda komórka jest rozkładana na prostokąty raz na warstwę. Blok wstawiony 10 000 razy liczy się raz
- **Scanline i „runy”** Każda reguła pracuje na maksymalnych odcinkach pokrycia wyznaczanych zamiatając layout wzdłuż osi. Za wąski run to błąd width, za mała przerwa między runami to błąd space
- **Kafelki z marginesem** Layout jest dzielony na kafelki sprawdzane równolegle. Margines `max reguła + 1` gwarantuje, że podział nie gubi ani nie dubluje błędów
- **Min area między kafelkami** Spójne kawałki łączone są przez union-find

## Testy

- testy jednostkowe w GoogleTest,
- testy własnościowe: wynik porównywany z rastrem pikseli na losowych layoutach
- wynik z kafelkami == wynik bez kafelków, 1 wątek == 4 wątki
- skrypty porównujące z KLayoutem: `tools/klayout_crosscheck.py`, `tools/klayout_compare.py`
- build z AddressSanitizer + UBSan: `-DNANODRC_SANITIZE=ON`


## Ograniczenia

- tylko geometria Manhattan (kształty z ukośnymi krawędziami są pomijane)
- sprawdzanie płaskie, bez trybu hierarchicznego
- brak warstw pochodnych i reguł między dwiema warstwami
- tylko GDSII

## Struktura

```
include/nanodrc/   nagłówki
src/               implementacja + CLI (main.cpp)
tests/             testy GoogleTest
tools/             generator layoutów, skrypty KLayout
rules/             przykładowe rule decki
docs/              notatki o architekturze
```

## Plany rozwoju

- reguła gęstości metalu (`density`): min. i max. pokrycie warstwy w oknie
- reguły między dwiema warstwami
- dopracowanie trybu hierarchicznego
- warstwy pochodne np. `gate = poly AND diff`