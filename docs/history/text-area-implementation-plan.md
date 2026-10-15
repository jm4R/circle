# Plan: `text_area` i uporządkowanie komponentów tekstowych

> Historical implementation record, not the current API or build instructions.
> See the [user guide](../user-guide.md), [architecture](../architecture.md),
> [QML guide](../qml-guide.md) and [roadmap](../roadmap.md) for current contracts.

Cel: dodać kontrolkę `text_area` odpowiadającą QML `TextArea` (bez wsparcia HTML/rich text)
oraz usunąć niespójność nazewniczą między istniejącymi komponentami tekstowymi a Qt Quick.

## 1. Analiza: obecny `text_edit` to w praktyce `TextInput`

| Cecha | Circle `text_edit` | QML `TextInput` | QML `TextEdit` |
|---|---|---|---|
| Linie | jedna (usuwa `\n` przy wklejaniu) | jedna | wiele |
| `echoMode` / `passwordCharacter` | są | są | brak |
| Enter | `editing_finished` | `accepted()` + `editingFinished()` | wstawia nową linię |
| `wrapMode`, `lineCount`, `contentHeight` | brak | brak | są |

Potwierdzał to dawny plan pokrycia API (aktualna [tabela](../qml-guide.md#coverage-inventory)), gdzie `TextInput` jest
zmapowany na `text_edit`. Hierarchia również się rozjeżdża: w Qt `TextField` dziedziczy po
`TextInput`, a `TextArea` po `TextEdit`. W Circle `text_field` jest `control`, który zawiera
`text_edit` jako dziecko i synchronizuje z nim tekst w obie strony
([text_field.cpp](../../src/controls/text_field.cpp)).

### Pozostałe niezgodności `text_edit` względem `TextInput`

1. **`value` zamiast `text`.** Uzasadnienie w punkcie 2 listy „unresolved design decisions” w
   [architecture.md](../architecture.md) jest za szerokie: składowa nie może nazywać się tak jak jej
   własna klasa, więc kolizja dotyczy tylko `text` (a przez dziedziczenie `label`). W
   `text_input`/`text_edit` składowa `text` jest dozwolona, tak jak już jest `text_field::text`.
2. **`cursor_position`** jest typu `size_t`, a w QML to `int`. Proponowane: `property<int>` jako
   offset w bajtach UTF-8, udokumentowany jako natywny odpowiednik jednostek kodowych QString.
3. **Zaznaczenie nie jest reaktywne.** `select_start()`/`select_end()` to metody, a w QML to
   read-only `selectionStart`/`selectionEnd`/`selectedText`. Należy użyć wzorca
   `const property<int>& selection_start{selection_start_}` z `progress_bar`/`stack_view`.
4. **Metody.** `cut`/`copy`/`paste`/`undo`/`redo` są prywatne, a w QML publiczne. `select_none()`
   w QML nazywa się `deselect()`. Brakuje `select(start, end)`, `insert`, `remove`, `clear`,
   `get_text`, `position_at`, `position_to_rectangle`, `select_word` oraz `can_undo`,
   `can_redo`, `can_paste` i `length`.
5. **Metody zamiast właściwości read-only.** `display_text()`, `preedit_text()` i
   `input_method_composing()` powinny być właściwościami, a `input_method_cursor_rectangle()`
   odpowiada QML `cursorRectangle`.
6. **Sygnały.** `editing_finished` powinien też wychodzić przy utracie fokusu. Brakuje
   `accepted()` (Enter) i `text_edited()` (tylko zmiany od użytkownika); zob. punkt 3 listy
   „unresolved”.
7. **`echo_mode`.** Brakuje `no_echo` i `password_echo_on_edit`.
8. **Kolor zaznaczenia jest wpisany na sztywno** (`74,159,255`), choć motyw ma `theme::selection`.
   Brakuje `selection_color` i `selected_text_color`.
9. **Mysz.** Kliknięcie tylko ustawia kursor. Nie ma zaznaczania przeciąganiem (`select_by_mouse`,
   w Qt 6.4+ domyślnie `true`), podwójnego kliknięcia ani Shift+klik.
10. **Długi tekst wychodzi poza obramowanie `text_field`**, bo nie ma ani przycinania, ani
    przewijania (`auto_scroll` w QML).

## 2. Docelowy kształt

```
item
├── text_input            (obecny text_edit, po zmianie nazwy)
├── text_edit             (NOWY, wielolinijkowy, tylko plain text)
│   └── text_area         (NOWY, kontrolka z tłem, placeholderem i hover)
└── control
    └── text_field → password_field   (bez zmian w tej iteracji, zob. etap 7)
```

Rekomendacja: `text_area : text_edit`, tak jak w QML. Cała powierzchnia `TextEdit` jest wtedy
dostępna bez ręcznego przekazywania właściwości, które przy kompozycji w stylu `text_field`
wymagałoby dziesiątek par z flagą `syncing_`. Brakuje wtedy dwóch rzeczy z `control`:
`resolved_theme()` wydzielamy do wspólnego helpera `detail::resolve_theme(const item&)`, a
`hovered` dodajemy w `text_area` jako właściwość (QML `TextArea` też ma ją jako własną składową).

HTML jest poza zakresem. Nie będzie `text_format`, `base_url`, `hovered_link` ani
`link_activated`; dokumentacja zapisze, że `text_edit` zawsze pracuje na plain text.

## 3. Etapy

### Etap 0: zmiana nazwy `text_edit` → `text_input` (czysty refaktor)

- `git mv` dla `include/circle/text_edit.hpp` i `src/text_edit.cpp` na `text_input.*`, plus
  aktualizacja `src/CMakeLists.txt`.
- Aktualizacja wszystkich użyć:
  - kod: `text_field`, `password_field` (`text_input::password_echo`),
    `examples/demo/demo.cpp`, `test/input_event_test.cpp`, `test/popup_window_test.cpp`;
  - dokumentacja: architecture §3/§14, external-framework-integration,
    controls-implementation-plan, qml-usage-coverage-plan;
  - skille: `circle-controls-theme`, `circle-item-tree`.
- Bez aliasu `text_edit`, bo ta nazwa za chwilę dostanie nowe znaczenie.
- Osobny commit; testy przechodzą bez zmian.

### Etap 1: wspólne fundamenty w `src/private/`

1. **`text_layout.hpp/.cpp`** przejmuje łamanie linii z `src/text.cpp` (`for_each_line`, greedy
   word-wrap). Wynik: `std::vector<line_span{start, length, width}>`, w którym **każdy bajt
   należy do jakiejś linii**, a spacje na końcu doklejają się do poprzedniej. Edytor potrzebuje
   tego do mapowania kursora, a `text` wygląda tak samo. Dochodzą tryby QML `wrap_anywhere` i
   `wrap` (WrapAtWordBoundaryOrAnywhere) do `text::wrap_mode_t`. `text` przechodzi na ten helper;
   istniejące testy wrapowania pilnują regresji.
2. **`text_editing.hpp/.cpp`** to logika bufora wyciągnięta z `text_input`:
   - zaznaczenie anchor/cursor i stos undo/redo;
   - nawigacja po słowach;
   - `insert`/`remove` z sanitizacją UTF-8 i snap offsetu do granicy code pointu;
   - clipboard przez `scene()`, stan preedit i timer mrugania.

   Klasa jest niepubliczna i używana przez kompozycję w `text_input` i `text_edit`. Różnią się
   tylko layoutem (jedna linia kontra `text_layout`) i obsługą Enter/Up/Down.
3. **Nowe klawisze w `key_code`**: `page_up = 0x4000004b` i `page_down = 0x4000004e` (wartości
   SDL), plus wpisy w `src/private/key_names.hpp`.
4. **Kolejne kliknięcia.** `pointer_event` nie ma licznika kliknięć, więc liczymy je lokalnie z
   `timestamp` i odległości. Alternatywa: pole `click_count` w evencie (rozszerzenie publicznego
   API, do decyzji).

### Etap 2: `text_input` zgodny z `TextInput`

Wdraża punkty 1–10 z sekcji 1:

- `value` → `text`; `cursor_position` jako `int`.
- Reaktywne read-only: `selection_start`, `selection_end`, `selected_text`, `length`,
  `display_text`, `preedit_text`, `input_method_composing`, `cursor_rectangle`, `can_undo`,
  `can_redo`, `can_paste`.
- Publiczne metody: `select`, `deselect`, `select_word`, `cut`, `copy`, `paste`, `undo`, `redo`,
  `insert`, `remove`, `clear`, `get_text`, `position_at`, `position_to_rectangle`.
- Sygnały: `accepted()`, `text_edited()`; `editing_finished` także przy utracie fokusu.
- Mysz: `select_by_mouse{true}`, przeciąganie, podwójne kliknięcie, Shift+klik.
- `selection_color` i `selected_text_color`, domyślnie z motywu przez `text_field`.
- `auto_scroll{true}` z przycinaniem do własnych granic.
- `echo_mode`: `no_echo`, `password_echo_on_edit`.
- Aktualizacja `text_field` (`editor_->text`) i testów.

### Etap 3: nowy `text_edit` (wielolinijkowy, bez HTML)

Plik `include/circle/text_edit.hpp`, klasa `text_edit : public item`.

| Grupa | Składowe (nazwy QML w snake_case) |
|---|---|
| Treść | `text`, `length` (ro), `line_count` (ro), `font`, `color` |
| Zawijanie i układ | `wrap_mode{no_wrap}` (wspólny enum z `text`), `horizontal_alignment`, `vertical_alignment`, `tab_stop_distance`, `padding`, `top/left/right/bottom_padding`, `content_width` i `content_height` (ro) |
| Kursor | `cursor_position` (int), `cursor_rectangle` (ro), `cursor_visible`, `overwrite_mode` |
| Zaznaczenie | `selection_start/end`, `selected_text` (ro), `selection_color`, `selected_text_color`, `select_by_mouse{true}`, `select_by_keyboard{true}`, `persistent_selection{false}`, `mouse_selection_mode` (`select_characters`/`select_words`) |
| Edycja | `read_only`, `can_undo/can_redo/can_paste` (ro), `input_method_composing`, `preedit_text` (ro), `active_focus_on_press{true}` |
| Sygnały | `editing_finished` (przy utracie fokusu) |
| Metody | `append`, `insert`, `remove`, `clear`, `get_text`, `select`, `select_all`, `select_word`, `deselect`, `cut/copy/paste/undo/redo`, `position_at(x, y)`, `position_to_rectangle(pos)`, `move_cursor_selection(pos, mode)` |

Zachowanie:

- **Układ.** Łamanie przez `text_layout` przy każdej zmianie `text`, `font`, `wrap_mode`, `width`
  i paddingu, synchronicznie jak w `text`, ze strażnikiem rekursji. `implicit_width` to naturalna
  szerokość plus padding. `implicit_height` to `line_count × line_height` plus padding; pusty
  tekst liczy się jako jedna linia, żeby kursor miał wysokość.
- **Klawiatura.**
  - Enter wstawia `\n`, a Tab wstawia `\t` (jak w QML; `tab_stop_distance` domyślnie 20 px).
  - Up/Down trzymają zapamiętaną „preferowaną kolumnę X”.
  - Home/End działają na linii wizualnej, Ctrl+Home/End na całym dokumencie.
  - PageUp/PageDown przesuwają o wysokość widoku.
  - Wklejanie zachowuje nowe linie i zamienia `\r\n` na `\n`.
- **Rysowanie.** Każda linia osobno przez `drawSimpleText`. Zaznaczenie może mieć wiele
  prostokątów (każda linia od–do). Kursor stoi w `cursor_rectangle`. Preedit IME renderuje się
  inline w linii kursora, a `input_method_area()` zwraca `cursor_rectangle` zmapowany do sceny.
- **Mysz.** `position_at` wybiera linię po Y i najbliższy code point po X. Przeciąganie zaznacza
  (scena daje implicit grab dla move/release po press).
- **Poza zakresem.** `cursor_delegate`, `text_document`, `input_method_hints`, RTL/BiDi.

### Etap 4: kontrolka `text_area`

Plik `include/circle/controls/text_area.hpp`, klasa `text_area : public text_edit`.

- Składowe: `placeholder_text`, `placeholder_text_color` (domyślnie `theme.foreground_muted`),
  `hovered` (ro), `hover_enabled{true}`.
- Sygnały `pressed()`, `released()`, `press_and_hold()`. W QML mają parametr `MouseEvent`, więc
  wersje bez parametru trzeba zapisać jako provisional w punkcie 3 listy „unresolved”.
- `on_theme_changed()` ustawia `color`, `font.pixel_size`, `selection_color`, domyślny padding
  (`theme.horizontal_padding`, pionowy liczony analogicznie) i `implicit_width` (np. 200).
- `draw()` rysuje po kolei:
  1. tło i obramowanie jak `text_field::draw` (przy fokusie ramka 2 px w `palette.focus`);
  2. placeholder w lewym górnym rogu, z uwzględnieniem paddingu;
  3. `text_edit::draw`.
- Placeholder jest widoczny, gdy `length == 0 && preedit_text.empty()`, także przy fokusie (styl
  QML Basic). `text_field` ukrywa go przy fokusie; tę niespójność rozstrzyga etap 7.
- Wyłączenie `enabled` czyści hover, a kolor przechodzi na `foreground_disabled`.

### Etap 5: przewijanie (odpowiednik `ScrollView { TextArea {} }`)

QML robi to przez attached `TextArea.flickable`, a Circle nie ma jeszcze attached properties.

- Na razie **bez nowego publicznego API**. W przykładzie i teście pokazujemy wzorzec:
  - `scroll_area.add_content<text_area>()`;
  - `content_height` powiązane z `implicit_height`, szerokość z viewportem;
  - obserwator `cursor_rectangle` przewija `content_y`, żeby kursor był widoczny.
- Do sprawdzenia testem: konflikt drag w `flickable` z zaznaczaniem przeciąganiem. `text_edit`
  akceptuje press, więc flickable nie powinien przejąć drag.
- Luka „attached `TextArea.flickable`” trafia do dokumentacji.

### Etap 6: testy, przykład, dokumentacja

- **`test/text_layout_test.cpp`**: pokrycie wszystkich bajtów, trzy tryby wrap, `\n` na końcu.
- **`test/text_input_test.cpp`**: przeniesione i rozszerzone scenariusze z `input_event_test`,
  plus nowe sygnały, reaktywność zaznaczenia i `auto_scroll`.
- **`test/text_edit_test.cpp`**:
  - wstawianie `\n`, `line_count`, Up/Down z preferowaną kolumną;
  - zaznaczenie wielolinijkowe i `selected_text`;
  - `position_at`/`position_to_rectangle` jako funkcje odwrotne;
  - undo/redo, wklejanie `\r\n`, `editing_finished` przy utracie fokusu;
  - preedit IME w drugiej linii i `input_method_area`;
  - `implicit_height` po zmianie `width` przy `word_wrap`.
- **`test/text_area_test.cpp`**: motyw light/dark, placeholder, padding, hover/disabled,
  przeniesienie między oknami.
- Wszystkie testy bezgłowe (`CIRCLE_RENDERER=raster SDL_VIDEODRIVER=dummy`), dopisane w
  `test/CMakeLists.txt`.
- **Przykład:** `text_area` w `scroll_area` w `examples/controls/controls.cpp`.
- **Dokumentacja:**
  - architecture §3: sekcje `text_input` i `text_edit`;
  - architecture §14: hierarchia i opis `text_area`;
  - poprawka punktu 2 listy „unresolved” (kolizja nazw dotyczy tylko `text`/`label`);
  - qml-usage-coverage-plan: wiersze TextInput, TextEdit, TextArea;
  - controls-implementation-plan: usunięcie „multi-line `text_area`” z kolejki;
  - skill `circle-controls-theme`.

### Etap 7 (opcjonalny, osobny PR): `text_field : text_input` jak w QML

Po etapach 0–2 `text_field` może dziedziczyć po `text_input` tym samym wzorcem co `text_area`.

- Znika synchronizacja `syncing_`, a cała powierzchnia `TextInput` jest dostępna bezpośrednio.
- `password_field` ustawia `echo_mode` na sobie.
- `editor()` zostaje usunięty (dotyczy `spin_box`, `double_spin_box` i testów).
- Wyrównanie widoczności placeholdera z `text_area`.

Zmiana łamie API, stąd osobny PR.

## 4. Decyzje

1. `text_area : text_edit` — dziedziczenie, jak w QML (`text_field : text_input` działa już tak
   samo).
2. Pozycje tekstu są typu `int` i liczą jednostki UTF-16, dokładnie jak w QML.
3. Wielokrotne kliknięcia pochodzą z platformy: `pointer_event::click_count` wypełniany z
   `SDL_MouseButtonEvent::clicks` (SDL respektuje systemowy interwał dwukliku); hosty zewnętrzne
   ustawiają go same.
4. Etap 7 jest potrzebny i wykonany razem z etapami 0 i 2.

## 5. Stan

- **Zrobione:** etapy 0, 1, 2, 3 i 7.
  - Wspólna logika edycji trafiła do bazowej klasy `detail::text_editor` (zamiast kompozycji z
    etapu 1.2), bo razem z nią wspólne są publiczne składowe QML; `text_input` i `text_edit`
    implementują tylko układ, rysowanie i klawisze specyficzne dla siebie.
  - `src/private/text_layout.*` łamie linie dla `text` i `text_edit` i mierzy advance'y glifów.
- **Zrobione później:** etapy 4–6.
  - `text_area` i `text_field` dzielą szablon `detail::text_control<Editor>` (placeholder, hover,
    tło i domyślne wartości z motywu), więc nie powstał osobny helper `resolve_theme`.
  - `scroll_area::add_content<text_area>()` podpina `text_area` tak jak QML `ScrollView` podpina
    `TextArea.flickable`: szerokość i wysokość względem viewportu, kursor zawsze widoczny, tło
    nieruchome, PageUp/PageDown o wysokość viewportu. Nie ma publicznego odpowiednika właściwości
    dołączanej, więc zwykły `flickable` nie podpina kontrolki.
