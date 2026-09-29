# Podsumowanie poprawek po review external rendering

**Zakres:** `cedd1ea..29d6d06` (poprawki po review gałęzi `rendering`)
**Źródła:** [external-rendering-code-review.md](external-rendering-code-review.md) (rundy 1 i 2),
[external-rendering-follow-up-review.md](external-rendering-follow-up-review.md),
[external-rendering-fixes-review.md](external-rendering-fixes-review.md)

## Stan końcowy

Wszystkie znaleziska z pięciu rund review są rozwiązane. Zestaw testów przechodzi w całości
(**259/259**, łącznie z oboma testami GPU i smoke testami przykładów `offscreen` i
`external-sdl-host`). Zmiany zachowania mają testy regresyjne z jednym wyjątkiem: zakończenie
procesu przy niszczeniu `external_opengl_device` na obcym wątku nie ma testu (wymagałoby
osobnego procesu z kontekstem GL). Pełny build WASM przechodzi, a oba przeglądarkowe smoke
testy (`opengl` i `raster`) przechodzą w headless Chromium.

## Runda 1: regresje i luki w kontrakcie hosta

Commity `cedd1ea` Fix external rendering regressions, `d49f17c` Complete external host
contracts, `d5a1fd1` Document external rendering hardening.

| Problem | Poprawka |
|---|---|
| `snapshot()` „zjadał” oczekującą aktualizację i emitował `frame_rendered` | Snapshot renderuje tą samą ścieżką, ale nie zmienia stanu prezentacji; błędy (`busy`, niedostępny target) są zgłaszane wyjątkiem; `window` znów udostępnia oba warianty `snapshot()` |
| Zegar gubił końcówki milisekund (animacje zwalniały lub stały) | Reszta czasu jest zachowywana między klatkami |
| Adapter SDL dublował dotyk i pióro | Syntetyczne zdarzenia myszy z dotyku/pióra są odfiltrowane |
| Callbacki hosta po zniszczeniu `external_opengl_device` | Zniszczenie wrappera unieważnia wewnętrzne urządzenie |
| Martwa flaga `accepted` | `on_event` przyjmuje `event&`; wynik konsumpcji wraca do hosta, także z `send_sdl_input_event` |
| Wiele wskaźników nadpisywało sobie grab | Jawne ograniczenie do jednej sekwencji wskaźnika na scenę; drugi wskaźnik jest odrzucany |
| Schowek, nazwy klawiszy i skróty zależne od SDL | Schowek jako usługa sceny; `key_name()` i parser skrótów bez SDL |
| `texture_target` bez zainicjalizowanego SDL | Czytelny wyjątek zamiast niejawnej inicjalizacji |
| Obszar IME aktualizowany z `draw()` | Publikacja poza rysowaniem i snapshotami |
| Niekompletny `key_code`, nieopisane jednostki | Dodane Tab, cyfry, A–Z, F1–F12; opisane jednostki `angle_delta`, `pixel_delta`, `timestamp` |
| `hardware()` zgadywał `true` dla borrowed GL | Odpytanie `GL_RENDERER`; brak nazwy oznacza „nieznane” |
| Drobne | Skróty trzymane przez `tracking_ptr`, usunięty martwy `object::window_`, poprawione include'y, smoke testy przykładów w CTest, zaktualizowana dokumentacja i skille |

## Runda 2: błąd, ryzyka i uproszczenia

| Commit | Zmiana |
|---|---|
| `b3ddba5` Accept whole consumed pointer sequences | Naprawa `accepted` nadpisywanego na `false` w trakcie przeciągania. Skonsumowane naciśnięcie oznacza skonsumowaną całą sekwencję; itemy decydują tylko przy naciśnięciu. Modalne tło popupu zawsze konsumuje kliknięcie. |
| `ae6dcab` Track the active pointer sequence as one value | Trzy luźne pola zastąpione jednym `std::optional`; routing wydzielony do `route_pointer_event` |
| `3d859c1` Let hosts cancel a lost pointer sequence | `scene::cancel_pointer_sequence()`; `window` i przykładowy host wołają ją przy utracie fokusu, więc zgubione zwolnienie nie blokuje kolejnych dotyków |
| `69b07a2` Never throw from external GL device destruction | Destruktor urządzenia GL nie rzucał wyjątku (zastąpione w rundzie 3) |
| `cf65cb3` Let the scene pull the IME cursor area | Scena pobiera `item::input_method_area()` po polish i wysyła do hosta tylko przy zmianie. Usunięte 4 miejsca wysyłania i metoda wirtualna na `object`; geometria preedit liczona w jednym miejscu. |
| `6e8c13a` Keep sub-millisecond clock remainder in runtime | `runtime::advance()` przyjmuje dowolną precyzję i sam trzyma resztę; hosty podają surową różnicę czasu. Usunięty helper `elapsed_clock.hpp`. |
| `3602d6f` Replace frame flags with a frame kind | Enum `frame_kind` zamiast dwóch sprzężonych flag `bool` |
| `129c7df` Share snapshot failure handling | Jedna obsługa błędów snapshotu; `window::snapshot()` w trybie raster używa `scene::snapshot()` |
| `cc51824` Share one key name table | Jedna tabela nazw klawiszy dla `key_name()` i parsera skrótów |
| `0779138` Run GPU tests under the headless test prefix | Testy GPU działają także pod prefiksem `SDL_VIDEODRIVER=dummy` z AGENTS.md |

Pominięte: odwrócenie typowanych `send_*_event`. Itemy konsumują pełny `event&`, więc
opakowanie powstaje niezależnie od kierunku wywołań i zmiana nie usunęłaby kopii.

## Runda 3: follow-up review

| Commit | Zmiana |
|---|---|
| `463c524` Keep the pointer grab until all buttons are released | Zwolnienie jednego z kilku przycisków nie kasuje grabu; kontrolka nie zostaje naciśnięta |
| `9b6bcaa` Republish the IME area after a focus change | Zmiana fokusu czyści zapamiętany obszar IME, więc nowa sesja wprowadzania tekstu zawsze go dostaje |
| `7764da2` Enforce owner-thread external GL destruction | Ścisły kontrakt wątku: unieważnienie i zniszczenie urządzenia GL tylko na wątku właściciela. Naruszenie kończy proces z komunikatem (jak zniszczenie joinable `std::thread`). Usunięte `render_device::abandon()` i test, który sprawdzał tylko brak awarii. |

## Runda 4: review poprawek

| Commit | Zmiana |
|---|---|
| `77d1f95` Keep the first grabber for further button presses | Kolejne naciśnięcie w trwającej sekwencji trafia do pierwotnego elementu i nie restartuje pointer handlerów. `tap_handler` i `drag_handler` ignorują zwolnienie innego przycisku zamiast kończyć gest. |
| `597277a` Keep mouse_area pressed until all buttons are released | `mouse_area::pressed` zgodnie z kontraktem oznacza „dowolny przycisk wciśnięty”; `clicked` jest emitowane raz, po zwolnieniu ostatniego przycisku |
| `0ace950` Test drag handler across button releases | Bezpośredni test gałęzi `drag_handler` ignorującej zwolnienie innego przycisku |

Deklaracja o pełnym pokryciu testami została skorygowana (patrz „Stan końcowy”).

## Runda 5: końcowy audyt planu

| Commit | Zmiana |
|---|---|
| `29d6d06` Disambiguate window snapshot overloads | Usunięta niejednoznaczność Clanga/Emscripten między `window::snapshot()` i odziedziczonym `scene::snapshot()` z argumentami domyślnymi. `window` jawnie deklaruje oba warianty, a overload z DPR/opcjami deleguje do sceny. Test okna sprawdza oba wywołania i zachowanie oczekującej prezentacji. |

Końcowa weryfikacja obejmuje natywny build debug, **257/257** testów bez etykiety GPU,
**2/2** testy z etykietą GPU oraz pełny build `wasm-debug`.

## Runda 6: test przeglądarkowy

Chromium był zainstalowany, ale cache `build/wasm-debug` pochodził z konfiguracji, w której go
nie znaleziono (`CIRCLE_WASM_TEST_BROWSER-NOTFOUND`), więc CTest nie rejestrował testów.
Rekonfiguracja je zarejestrowała, a pierwszy przebieg wykrył regresję:

| Commit | Zmiana |
|---|---|
| `4e30dfd` Restore RAF timing before runtime callbacks | W trybie raster SDL przy pierwszym pobraniu zdarzeń przełącza pętlę Emscripten na `setTimeout`. Wcześniej timery SDL przychodziły asynchronicznie, więc nie mogły działać w tej klatce. Deterministyczny runtime może wywołać timer już w pierwszej klatce, zanim `exec()` przywracało RAF. Przywracanie RAF przeniesiono do `process_frame()`, zaraz po pobraniu zdarzeń, przed `advance()`. |

Oba smoke testy przeglądarkowe przechodzą (5 kolejnych przebiegów), natywny zestaw 259/259.

## Zmiany kontraktu dla integratorów

- `scene::snapshot()` i `window::snapshot()` nie zmieniają stanu prezentacji i rzucają
  wyjątek, gdy klatki nie da się wyrenderować.
- `runtime::advance()` przyjmuje dowolny `duration`; nie trzeba ręcznie obcinać do milisekund.
- Flaga `accepted` jest wiarygodna dla wszystkich zdarzeń; skonsumowane naciśnięcie oznacza
  skonsumowaną całą sekwencję aż do zwolnienia wszystkich przycisków lub `cancel`.
- Grab ustala pierwsze naciśnięcie sekwencji; kolejne przyciski trafiają do tego samego
  elementu. `mouse_area` i pointer handlery kończą gest dopiero po zwolnieniu wszystkich
  przycisków (`mouse_area`) lub przycisku, który go rozpoczął (handlery).
- Scena obsługuje jedną sekwencję wskaźnika. Host, który może zgubić koniec gestu, wywołuje
  `scene::cancel_pointer_sequence()`.
- Hosty bez SDL nadpisują w scenie usługi schowka (`clipboard_text`, `set_clipboard_text`),
  obok kursora i IME.
- Obszar IME przychodzi przez `set_text_input_area()` po polish w klatce prezentacji, tylko
  przy zmianie lub nowej sesji.
- `texture_target` wymaga zainicjalizowanego SDL video; hosty bez SDL używają `raster_target`
  lub `external_opengl_target`.
- `external_opengl_device` musi być unieważnione i zniszczone na wątku właściciela.

## Pozostałe ograniczenia

- Brak routingu wielu wskaźników jednocześnie (multi-touch).
- Tylko natywny OpenGL/OpenGL ES; bez borrowed WebGL, Vulkan, Metal, Direct3D i eksportu
  natywnych tekstur.
- Testy GPU i przeglądarkowe pozostają opcjonalne tam, gdzie brakuje wyświetlacza lub Chromium.
  Po instalacji Chromium trzeba zrekonfigurować `build/wasm-*`, bo `ctest` nie odświeża cache.
