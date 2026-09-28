# Review gałęzi `rendering` względem `external-rendering-implementation-plan.md`

**Zakres:** commity `3fe4a11..802e4f4` (od `1c46a1c`) plus niezacommitowane zmiany w `.agents/skills`.
**Data:** 2026-09-27

## Werdykt

Architektura jest zrealizowana w całości. Są `scene`, `render_target` (raster, texture, external GL),
SDL-free `runtime`, neutralne eventy, IME, borrowed OpenGL i przykład hosta. Kod jest w większości
czysty, a odstępstwa od planu (`window : scene`, brak `render_control`, flaga zamiast rewizji) są
rozsądne i udokumentowane. Mimo to status „✅ Complete, no hidden gaps” jest zbyt optymistyczny.
Znaleziono 2 realne regresje, kilka luk w kontrakcie dla hostów zewnętrznych i nieaktualną
dokumentację.

**Weryfikacja wykonana podczas review:**

- `build/debug` ma zepsuty cache (`skia_DIR-NOTFOUND`). Rekonfiguracja się nie udaje, więc
  `ctest` w tym katalogu uruchamia stare binarki.
- W świeżym katalogu build przechodzi czysto i testy dają **242/242**.
- `circle-gpu-test` na prawdziwym GL (RTX 3060): wszystko przechodzi (143 asercje, 3 test case'y).
- `circle-external-sdl-host --smoke-test` kończy się kodem 0.

---

## 🔴 Błędy

### 1. `snapshot()` „zjada” oczekującą aktualizację sceny (regresja)

Pliki: [scene.cpp:197-209](../src/scene.cpp), [window.cpp:83-109](../src/window.cpp).

`snapshot()` woła pełne `render()`, które zeruje `update_pending_` i emituje `frame_rendered`.
Stary `window::snapshot()` nie ruszał `dirty_`. Potwierdzone małym programem:

```
pending before snapshot: 1
pending after snapshot: 0
render_if_needed after snapshot: up_to_date (stale target!)
```

Skutki:

- Okno albo FBO hosta zostaje z nieaktualną klatką aż do następnej zmiany.
- `window::frame_rendered` odpala bez prezentacji, a [architecture.md](architecture.md) mówi, że
  sygnał oznacza prezentację.
- Wynik `render()` jest ignorowany, więc przy `busy` snapshot zwraca pustą teksturę bez błędu.

Plan (§6.7) wprost wymaga, żeby snapshot trzymał się rewizji sceny. Poprawka: snapshot powinien
zachowywać stan `update_pending_` i nie emitować `frame_rendered` (np. osobna ścieżka bez
bookkeepingu). Brakuje też testu na ten przypadek.

Przy okazji `window::snapshot()` przesłania `scene::snapshot(float, render_options)`, więc
`win.snapshot(2.0f)` się nie kompiluje.

### 2. Zegar animacji i timerów gubi końcówki milisekund (regresja)

Pliki: [application.cpp:139-143](../src/application.cpp),
[external-sdl-host/main.cpp:483-487](../examples/external-sdl-host/main.cpp), wzorzec w
[external-framework-integration.md](external-framework-integration.md).

`duration_cast<milliseconds>(now - last_step_)` obcina wynik, a potem `last_step_ = now` wyrzuca
resztę. Domyślnie działa teraz `manual_animation_driver` tykany z `advance()`, więc:

- przy 60 Hz animacje i timery zwalniają o ok. 3%, przy 144 Hz o ok. 7%, przy 240 Hz o ok. 12%;
- jeśli iteracja pętli trwa poniżej 1 ms (continuous bez vsync, szybki raster), `elapsed` wynosi
  zawsze 0 i animacje stoją w miejscu.

Poprawka: `last_step_ += elapsed` zamiast `= now`. To samo trzeba zmienić w przykładzie i w
dokumentacji integracji, bo integratorzy skopiują ten wzorzec.

### 3. Adapter SDL dubluje wejście dotyku i pióra

Plik: [event.cpp:184-215](../src/event.cpp).

Adapter tłumaczy `FINGER_*` i `PEN_*`, ale nie odrzuca syntetycznych zdarzeń myszy, które SDL
generuje domyślnie (`which == SDL_TOUCH_MOUSEID` / `SDL_PEN_MOUSEID`). Na ekranie dotykowym każde
naciśnięcie dociera więc dwa razy. Przed tą gałęzią dotyk nie był obsługiwany, więc to nowa
ścieżka. Wymaga filtra w `pointer_from_mouse_*` / `to_circle_event`.

### 4. `external_opengl_device` może wołać callbacki hosta po swoim zniszczeniu

Pliki: [opengl.cpp:189](../src/opengl.cpp), destruktor `render_device::impl` w
[render_device.cpp](../src/private/render_device.cpp).

Destruktor wrappera jest `= default`. Wewnętrzny `gfx::render_device` żyje dalej, dopóki trzymają
go cache warstw i efektów w itemach (`gfx::texture` ma `shared_ptr` do urządzenia). Jeśli host
zniszczy wrapper bez `invalidate()`, destruktor urządzenia wywoła później `is_valid` i
`make_current` na `user_data`, który może już nie istnieć (use-after-free).

Komentarz w [opengl.hpp:11-14](../include/circle/opengl.hpp) sugeruje, że zniszczenie wrappera
wystarczy. Tak nie jest. Najprościej: `~external_opengl_device()` powinien wołać `invalidate()`
(jest idempotentne).

---

## 🟠 Luki w kontrakcie dla hostów zewnętrznych

5. **Flaga `accepted` jest martwa dla pointer, wheel, text i IME.**
   [scene.cpp:211-251](../src/scene.cpp) kopiuje ją z powrotem, ale
   `object::on_event(const event&)` przyjmuje `const`, więc nikt nie może jej ustawić.
   Dokumentacja integracji obiecuje, że „accepted flag is copied back”. Host (Godot, gra) nie ma
   jak sprawdzić, czy Circle skonsumował klik, a to kluczowe przy embeddingu. Wheel dodatkowo
   bąbelkuje do wszystkich przodków bez względu na `accepted`, przez co zagnieżdżone flickable
   przewijają się oba (to akurat było tak już wcześniej).

6. **Brak routingu wielu wskaźników.** `pointer_event::id` jest ignorowane
   ([scene.cpp:350-369](../src/scene.cpp)): jeden `mouse_grab_`, a drugi palec nadpisuje grab
   pierwszego. Dokumentacja mówi „Pointer IDs must remain stable for a gesture”, co sugeruje
   obsługę, której nie ma. Trzeba to albo zaimplementować, albo wyraźnie zapisać jako
   ograniczenie (single-pointer).

7. **Rdzeń „SDL-free” nadal zależy od SDL.** Chodzi o schowek w `text_edit`
   ([text_edit.cpp:547-558](../src/text_edit.cpp)), `key_name()`
   ([event.cpp:351](../src/event.cpp)) i parser skrótów (`SDL_GetKeyFromName`). W hoście
   Qt/Godot bez `SDL_Init(VIDEO)` kopiuj/wklej po cichu nie działa. Schowek powinien być usługą
   platformy w scenie, tak jak kursor i IME.

8. **`texture_target` w hoście bez `application`.** `render_device::acquire()` robi
   `SDL_CreateWindow` i `SDL_GL_CreateContext` bez `SDL_Init`. Dokumentacja integracji wymienia
   ten tryb jako dostępny. Powinien albo zgłaszać czytelny błąd, albo mieć opis wymagań.

9. **Obszar IME aktualizowany z `draw()`.** Chodzi o
   [text_edit.cpp:710-723](../src/text_edit.cpp). Przy cache'owanej warstwie `draw()` się nie
   wywołuje (przykład ma `panel->layer.enabled = true`), więc po przesunięciu panelu okienko
   kandydatów IME zostaje w starym miejscu. Do tego callback hosta jest wołany w trakcie renderu,
   także przy snapshotach i przechwytywaniu przez `shader_effect_source`.

10. **Semantyka klawiszy i kółka nieopisana.**
    - `key_code` ma ok. 20 nazwanych wartości (brak np. Tab, F-klawiszy, cyfr), a wartości to po
      cichu keycode'y SDL. Host Qt musi to wiedzieć.
    - `angle_delta` zawiera „kroki” SDL, a nie kąty jak Qt `angleDelta` (1/8 stopnia).
    - `pixel_delta` nigdy nie jest wypełniane przez adapter.
    - Jednostka `timestamp` nie jest udokumentowana.

11. **`hardware()` dla borrowed GL** zwraca `true`, gdy host nie poda nazwy renderera. Plan
    (§6.5) wymaga stanu „unknown” zamiast zgadywania. Można zapytać `GL_RENDERER` przez
    `get_proc_address`.

---

## 🟡 Drobniejsze

- [runtime.cpp:344-368](../src/runtime.cpp): `dispatch_shortcut` trzyma surowe `shortcut*`.
  Handler `activated_ambiguously`, który zniszczy inny shortcut, doprowadzi do UB.
- [application.cpp:51-55](../src/application.cpp): każde przejście sceny do stanu pending robi
  `SDL_PushEvent` przez `wake_requested`. Działa, ale to zbędny ruch i dodatkowa iteracja pętli.
- W przykładzie host przy `continuous_frames` bez zmian w scenie kręci pętlę z timeoutem 0 bez
  `present` (100% CPU). Na razie ratuje to fakt, że animacja zawsze coś zmienia.
- `object::window_` i `set_window()` to wciąż martwy kod. Plan (§4) zlecał audyt.
- [scene.cpp:204](../src/scene.cpp) używa `std::ceil` bez `<cmath>` (kompiluje się tylko dzięki
  przechodnim includom).
- `scene::snapshot` przy ułamkowym rozmiarze sceny zaokrągla w górę wymiary logiczne tekstury.

---

## 📄 Dokumentacja i porządek

- **Nieaktualne opisy.**
  - [architecture.md:1187](architecture.md) wciąż wymienia `dirty_`.
  - `circle-effects-gpu/SKILL.md:106` mówi o `dirty_`.
  - `circle-reactive-core/SKILL.md` podaje `timer_driver` jako domyślny, a domyślny jest teraz
    manual driver tykany z `advance()`.
- **Niezacommitowana zmiana w `circle-effects-gpu/SKILL.md` jest nieprawdziwa.** Twierdzi
  „no event is posted”, a `application` wysyła zdarzenie SDL przy wake (patrz wyżej).
- **Plan, §9:** brak pustej linii przed `## 10`. Liczba „29 assertions” opisuje sam test external,
  nie całą binarkę GPU (cała binarka to 143 asercje).
- **Weryfikacja nie jest w CTest.** `--smoke-test` z `external-sdl-host` i przykład `offscreen`
  nie są zarejestrowane, mimo że plan opisuje je jako automatyczną kontrolę. Nie ma też testów
  pętli `application` (timing) ani regresji snapshotu.
- **Śmieci w drzewie roboczym:** `*.orig`, `test/scene_test.cpp.rej` (hunk jest de facto już
  zastosowany) i nieśledzony katalog `qml/`. Instalacja je odfiltrowuje, ale lepiej je usunąć
  przed merge.
- **Zepsuty katalog `build/debug`:** wymaga
  `cmake --preset debug -Dskia_DIR=$PWD/third_party/skia/install/lib/cmake/skia`.

## Zgodność z planem

| Obszar | Ocena |
|---|---|
| Faza 1–3: target, scene, frame control | ✅ Poprawne, dobre RAII i obsługa reentrancji. Wyjątek: błąd nr 1 (snapshot) |
| Faza 4: raster/texture | ✅ Z zastrzeżeniem nr 8 |
| Faza 5: neutralne wejście | ⚠️ Typy OK. Braki: `accepted`, multi-pointer, dubel dotyku, schowek i nazwy klawiszy przez SDL |
| Faza 6: runtime/host loop | ⚠️ Kontrakt OK. Błąd zegara nr 2 |
| Faza 7: borrowed GL | ✅ Solidne. Do poprawy: ryzyko nr 4 i heurystyka `hardware()` |
| Faza 8: adapter | ✅ Działa. Powiela błąd zegara i nie jest w CTest |

---

# Runda 2: weryfikacja poprawek (`cedd1ea..d5a1fd1`)

**Data:** 2026-09-28

## Weryfikacja

Build HEAD `d5a1fd1` w świeżym katalogu:

- testy headless: **250/250**, łącznie ze smoke testem przykładu offscreen;
- `circle-gpu-test` na prawdziwym GL: **152 asercje w 4 test case'ach**;
- `ctest -L gpu`: **2/2**, łącznie ze smoke testem `external-sdl-host`.

Przy `-DCIRCLE_GPU_TEST=ON` i prefiksie `SDL_VIDEODRIVER=dummy` z AGENTS.md test
`circle-external-sdl-host-smoke` pada, bo dziedziczy sterownik dummy.

## Status punktów z rundy 1

| # | Punkt | Status |
|---|---|---|
| 1 | Snapshot „zjadał” pending update | ✅ Naprawione, jest test |
| 2 | Obcinanie końcówek milisekund | ✅ Naprawione w `application` i przykładzie, jest test |
| 3 | Syntetyczne zdarzenia myszy z dotyku i pióra | ✅ Odfiltrowane, jest test |
| 4 | Destruktor urządzenia GL | ✅ Woła `shutdown()`, jest test GPU |
| 5 | Flaga `accepted` | ⚠️ Działa częściowo (patrz niżej) |
| 6 | Wiele wskaźników | ✅ Jawne ograniczenie do jednego wskaźnika. ⚠️ Nowe ryzyko |
| 7 | Schowek i nazwy klawiszy przez SDL | ✅ Schowek to usługa sceny, `key_name` i skróty bez SDL |
| 8 | `texture_target` bez SDL | ✅ Czytelny wyjątek |
| 9 | Obszar IME z `draw()` | ✅ Poza rysowaniem. ⚠️ Przekomplikowane |
| 10–11 | Klawisze, jednostki, `hardware()` | ✅ |
| Drobne | Skróty, martwy `object::window_`, `<cmath>`, dokumentacja | ✅ |

## 🔴 Nowy błąd: `accepted` nadpisywane na `false` w trakcie przeciągania

Potwierdzone programem:

```
drag from A onto B accepted: 0  (A pressed=1)
button press accepted: 1, drag while pressed accepted: 0
```

- Przeciąganie między dwoma `mouse_area`: `scene::on_mouse_motion` dostarcza ruch do starego,
  a potem do nowego elementu pod kursorem. `mouse_area` ustawia `accepted = pressed`, więc
  nienaciśnięty element B nadpisuje `true` od elementu A, który trzyma grab.
- Przeciąganie naciśniętego `button`: `control::on_event` nie akceptuje ruchu.

Host dostaje ruch jako nieskonsumowany w trakcie przeciągania kontrolki.

## 🟠 Nowe ryzyka

1. **Zablokowana sekwencja wskaźnika.** Jeśli host zgubi release/cancel dla dotyku,
   `pointer_sequence_active_` zostaje na zawsze. Kolejne dotyki mają nowe `fingerID`, więc są
   odrzucane do końca życia sceny. `window` nie wysyła `cancel` przy utracie fokusu, a
   dokumentacja nie wymaga tego od hosta.
2. **Wyjątek w destruktorze.** `~external_opengl_device` woła `shutdown()`, które rzuca
   `logic_error` z niewłaściwego wątku, co kończy się `std::terminate`.

## ✂️ Możliwe uproszczenia

1. **IME: pobieranie przez scenę zamiast wysyłania z kontrolki.** `publish_input_method_area()`
   jest wołane z czterech miejsc; wystarczy wywołanie w klatce. Host dostaje
   `set_text_input_area` w każdej klatce. Metoda wirtualna na `object` wciąga sprawę edycji tekstu
   do bazy całej hierarchii. `input_method_caret_x()` powiela geometrię preedit z `draw()`.
2. **`accepted` liczone centralnie.** Zdarzenie w trakcie aktywnego grabu jest skonsumowane;
   itemy decydują tylko przy naciśnięciu i tylko ustawiają `true`.
3. **Zegar w `runtime`.** `advance()` może przyjmować dokładny `duration` i sam trzymać resztę,
   zamiast uczyć każdego hosta triku z `previous += elapsed`.
4. **`render_frame(..., bool consume_update, bool notify_frame)`**: flagi zawsze występują
   razem; wystarczy jeden enum.
5. **Obsługa wyniku snapshotu skopiowana trzy razy**, z różnymi warunkami.
6. **Nazwy klawiszy w trzech miejscach** (enum, `key_name()`, `named_key()`); wystarczy jedna
   tabela.
7. **Stan sekwencji wskaźnika w trzech luźnych polach**; wystarczy `std::optional`.
8. **Typowane `send_*_event` kopiują payload do dużego `event` i z powrotem**; typowane metody
   mogą być rdzeniem, a `send_event` tylko dispatcherem.

## Rozwiązanie rundy 2

| Punkt | Commit |
|---|---|
| `accepted` nadpisywane w trakcie przeciągania; akceptacja liczona centralnie | Accept whole consumed pointer sequences |
| Stan sekwencji wskaźnika jako jedna wartość | Track the active pointer sequence as one value |
| Ryzyko 1: zablokowana sekwencja (`scene::cancel_pointer_sequence()`, anulowanie przy utracie fokusu) | Let hosts cancel a lost pointer sequence |
| Ryzyko 2: wyjątek w destruktorze urządzenia GL | Never throw from external GL device destruction |
| IME pobierane przez scenę, jedna geometria preedit, wysyłka tylko przy zmianie | Let the scene pull the IME cursor area |
| Reszta milisekund w `runtime::advance()` | Keep sub-millisecond clock remainder in runtime |
| Enum zamiast dwóch flag w `render_frame` | Replace frame flags with a frame kind |
| Jedna obsługa błędów snapshotu | Share snapshot failure handling |
| Jedna tabela nazw klawiszy | Share one key name table |
| Testy GPU pod prefiksem headless | Run GPU tests under the headless test prefix |

Punkt 8 (odwrócenie `send_*_event`) pominięty: itemy konsumują pełny `event&`, więc opakowanie
powstaje niezależnie od kierunku wywołań i zmiana nie usuwa kopii.
