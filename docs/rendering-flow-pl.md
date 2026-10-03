# Circle: przepływ sceny, renderowania i zdarzeń

Ten dokument daje krótki model mentalny Circle osobie, która zna C++, ale nie zna projektu ani
architektury silników UI. Opisuje drogę od zmiany właściwości do pikseli oraz od zdarzenia systemowego
do kontrolki. Szczegóły API pozostają w anglojęzycznych dokumentach podlinkowanych na końcu.

## 1. Najważniejsza idea

Circle jest **retained-mode UI**: aplikacja buduje trwałe drzewo obiektów (`item`), a silnik pamięta
jego stan. Kod nie rysuje całego interfejsu ręcznie w każdej klatce. Zamiast tego zmienia właściwości,
np. kolor albo położenie, a Circle oznacza scenę jako wymagającą odświeżenia i renderuje ją przy
najbliższej klatce.

Warto rozdzielić pięć ról wewnętrznej architektury:

| Pojęcie | Odpowiedzialność |
|---|---|
| `runtime` | Zegar, timery, animacje, fonty, skróty i informacja, kiedy trzeba obudzić pętlę zdarzeń |
| `scene` | Drzewo UI, fokus, routing wejścia, overlaye oraz stan „scena wymaga renderowania” |
| `item` | Pojedynczy węzeł wizualny: geometria, transformacja, zawartość i dzieci |
| `render_target` | Miejsce docelowe klatki: pamięć CPU, tekstura albo framebuffer OpenGL |
| scheduler/host | Decyduje, kiedy wykonać klatkę i kto ją zaprezentuje na ekranie |

`window` jest wygodnym wariantem `scene`, który dodaje okno SDL, obsługę natywnych zdarzeń i
prezentację. W typowej, wywoływanej co klatkę integracji z Qt, Godotem lub własnym silnikiem plugin
posiada jeden `embedded_view`. Fasada ukrywa prywatne `runtime`, `scene`, target i urządzenie GL,
ale korzysta z tej samej ścieżki renderowania co jawne API. Zewnętrzny framework zachowuje własne
okno, event loop, kontekst, framebuffer i prezentację.

Jawne `runtime` + `scene` + `render_target` pozostają API zaawansowanym dla bufora CPU, snapshotów,
renderowania offscreen, reaktywnego schedulera albo niestandardowych callbacków kontekstu GL.

**Event loop** to pętla oczekująca na zdarzenia, timery i pracę do wykonania. **Scheduler** jest
częścią tej pętli odpowiedzialną za decyzję, kiedy uruchomić następną klatkę.

```mermaid
classDiagram
    class runtime {
        zegar
        timery i animacje
        sygnały schedulera
    }
    class application {
        pętla SDL / browser RAF
    }
    class scene {
        drzewo UI
        fokus i eventy
        stan dirty
    }
    class window {
        okno i prezentacja SDL
    }
    class item {
        geometria i dzieci
        render() / draw()
    }
    class render_target
    class raster_target
    class texture_target
    class external_opengl_target
    class embedded_view {
        update elapsed
        handle_event
        render
    }

    runtime <|-- application
    scene <|-- window
    scene *-- item : content + overlay
    item o-- item : dzieci
    scene ..> runtime : korzysta z usług
    scene ..> render_target : renderuje do
    render_target <|-- raster_target
    render_target <|-- texture_target
    render_target <|-- external_opengl_target
    embedded_view *-- runtime : prywatny
    embedded_view *-- scene : prywatna
    embedded_view ..> external_opengl_target : odświeża prywatnie
```

## 2. Scena i drzewo elementów

`scene` jest logicznym obszarem interfejsu o rozmiarze podanym w jednostkach logicznych. Nie musi
mieć okna. Zawiera dwie publiczne warstwy:

- `content_item` — zwykłą treść aplikacji;
- `overlay` — warstwę rysowaną i testowaną nad treścią, używaną np. przez popupy i dialogi.

Obie znajdują się pod prywatnym korzeniem sceny. Każdy `item` odnajduje scenę przez łańcuch
rodziców (`item::scene()`). `item::window()` jest jedynie skrótem dla sceny prezentowanej przez SDL
i zwraca `nullptr` dla scen offscreen (renderowanych do bufora lub tekstury zamiast widocznego okna)
oraz scen zewnętrznych.

Drzewo jest jednocześnie:

- strukturą relacji rodzic–dziecko i kolejności rysowania;
- układem transformacji — pozycja, skala i obrót dziecka są liczone względem rodzica;
- ścieżką propagacji invalidacji oraz części zdarzeń.

Relacja rodzic–dziecko nie zawsze oznacza własność pamięci. `add<T>()` tworzy i przechowuje dziecko,
natomiast przy `add(existing_ptr)` właściciela musi utrzymywać kod wywołujący.

**Invalidacja** oznacza informację „poprzedni obraz nie odpowiada już stanowi obiektów”. Zmiana
wizualnej właściwości wywołuje `item::redraw()`. Informacja idzie przez rodziców do
`scene::request_update()`. Scena przechodzi wtedy w stan **dirty/pending**, czyli oczekuje na klatkę.
Sygnał `update_requested` jest emitowany tylko przy przejściu ze stanu czystego do dirty. Dziesięć
zmian wykonanych w jednym przebiegu kodu nadal planuje jedną klatkę.

## 3. Od zmiany właściwości do pikseli

```mermaid
flowchart TD
    A[Zmiana właściwości wizualnej] --> B[item::redraw]
    B --> C[Propagacja do korzenia]
    C --> D[scene::request_update]
    D --> E{Scena była czysta?}
    E -- tak --> F[update_requested budzi scheduler]
    E -- nie --> G[Zmiana zostaje scalona z oczekującą klatką]
    F --> H[render_if_needed target]
    G --> H
    H --> I[Polish: ustalenie geometrii]
    I --> J[begin_frame: pozyskanie celu]
    J --> K[Czyszczenie tła]
    K --> L[Render drzewa: content, potem overlay]
    L --> M[end_frame: submit]
    M --> N[Prezentacja przez właściciela targetu]
```

Jedna klatka przebiega następująco:

1. `render_if_needed()` pomija scenę czystą; `render()` wymusza próbę klatki.
2. Circle odrzuca rekurencyjne renderowanie tej samej sceny wynikiem `busy`.
3. Wykonywany jest **polish** — odroczone obliczenia geometrii. Dzieci są przetwarzane przed
   rodzicami, dzięki czemu np. kontener może policzyć rozmiar z gotowych rozmiarów dzieci.
4. Target wykonuje `begin_frame()` i przygotowuje płótno Skia. Brak dostępnego targetu pozostawia
   scenę dirty, aby można było spróbować ponownie.
5. Tło jest czyszczone kolorem motywu, przezroczystością albo pozostawiane bez zmian — zależnie od
   `render_options`.
6. Drzewo renderuje się jedną wspólną ścieżką. `item::render()` nakłada transformację,
   przezroczystość (`opacity`) i przycięcie (`clipping`), `render_content()` składa zawartość z
   dziećmi, a `draw()` rysuje właściwy element.
7. `end_frame()` zatwierdza pracę. Dla klatki prezentacyjnej scena emituje `frame_rendered`.
8. Właściciel targetu prezentuje wynik. Okno SDL robi to samo; target zewnętrzny nigdy nie wykonuje
   swap/present za hosta.

Jeżeli właściwość zmieni się podczas rysowania, scena pozostaje dirty i scheduler wykona kolejną
klatkę. Wyjątek lub nieudane pozyskanie targetu również nie gubi oczekującej aktualizacji.

**Submit** zatwierdza polecenia renderera i kończy pracę nad targetem. **Present** pokazuje gotowy
obraz użytkownikowi, np. przez zamianę przedniego i tylnego bufora okna. Dla zewnętrznego targetu
Circle wykonuje submit, ale present zawsze należy do hosta.

### Polish, warstwy i snapshoty

`polish()` nie oznacza rysowania. Jest fazą porządkowania odroczonych obliczeń tuż przed klatką.
Każda scena ma własną kolejkę polish, dlatego renderowanie sceny A nie aktualizuje przypadkiem
geometrii sceny B.

`item.layer` i efekty mogą najpierw wyrenderować poddrzewo do powierzchni pośredniej, a potem użyć
jej jako tekstury. Powierzchnia pośrednia korzysta z tego samego backendu i urządzenia co bieżąca
klatka. Cache zawiera identyfikator urządzenia, więc po utracie lub wymianie kontekstu stare zasoby
GPU nie zostaną użyte ponownie.

`scene::snapshot()` oraz `window::snapshot()` przechodzą przez tę samą ścieżkę rysowania, ale są
obserwacyjne: nie kasują oczekującej klatki prezentacyjnej i nie emitują `frame_rendered`.

## 4. Kto uruchamia kolejne klatki

Circle domyślnie działa **reaktywnie**: kiedy nic się nie zmienia, nie renderuje. Timery, animacje i
żywe efekty mogą zażądać trybu **continuous**, czyli klatek w rytmie wyświetlacza.

- `application::exec()` obsługuje natywną pętlę SDL i wszystkie `window`.
- W WebAssembly schedulerem pozostaje browser `requestAnimationFrame` (RAF).
- Host klatkowy wywołuje `embedded_view::update(elapsed)` oraz bezwarunkowe
  `embedded_view::render()`. Nie podłącza schedulera Circle.
- Zaawansowany host reaktywny sam wywołuje `runtime::advance(elapsed)` i
  `scene::render_if_needed(target)`.

`runtime` udostępnia trzy informacje dla schedulera:

- `wake_requested` — przerwij oczekiwanie, bo zmienił się deadline;
- `continuous_render_changed` — zacznij albo zakończ klatki ciągłe;
- `state().next_timer` — maksymalny czas bezpiecznego uśpienia event loopa.

Do `advance()` należy przekazywać surowy czas od poprzedniego kroku. Runtime sam zachowuje części
milisekundy i przesuwa timery oraz domyślny sterownik animacji.

`embedded_view::update()` robi to samo dla runtime'u należącego wyłącznie do danego widoku. Dwa
pluginy na tym samym wątku mogą otrzymywać różne delty; nie współdzielą zegara, timerów, animacji,
skrótów, kolejki eventów ani mutowalnej konfiguracji fontów.

## 5. Przepływ zdarzeń wejściowych

Circle nie przekazuje do kontrolek surowych `SDL_Event`. Adapter platformy tłumaczy zdarzenie na
neutralny typ Circle, dzięki czemu ta sama scena działa pod SDL i w zewnętrznym frameworku.

```mermaid
flowchart LR
    A[SDL / Qt / Godot / host] --> B[Adapter platformy]
    B --> C[pointer, wheel, key, text lub IME event]
    C --> D[embedded_view::handle_event lub scene::send_*_event]
    D --> E{Rodzaj zdarzenia}
    E -- pointer / wheel --> F[Hit-test i grab]
    E -- klawisz --> G[Skróty, fokus i bubbling]
    E -- tekst / IME --> H[Element z fokusem]
    F --> I[Kontrolka lub pointer_handler]
    G --> I
    H --> I
    I --> J[accepted wraca do hosta]

    I -. kursor / IME / schowek .-> K[Usługi platformowe sceny]
    K -.-> A
```

Najważniejsze reguły:

- Pozycje pointera i dokładne delty scrolla są w logicznych współrzędnych sceny, nie w pikselach
  framebuffera.
- **Hit-test** odpowiada na pytanie „który element znajduje się pod punktem?”. Używa odwrotności
  tych samych transformacji co rendering, więc uwzględnia zagnieżdżoną skalę i obrót.
- **Grab** oznacza, że rozpoczęta interakcja pozostaje przypisana do elementu także po wyjściu
  kursora poza jego granice. Zapobiega to przeniesieniu trwającego drag/tap do innej kontrolki.
- Klawisz najpierw może aktywować skrót, a następnie trafia do elementu z fokusem i może propagować
  się w górę drzewa (**bubbling**).
- `accepted` informuje hosta, czy Circle skonsumował zdarzenie.
- `embedded_view::handle_event()` dostarcza event synchronicznie na wątku właściciela i zachowuje
  `accepted`. `post_event()` jest ograniczoną, bezpieczną wątkowo kolejką dla producentów z innych
  wątków; jest opróżniana przy następnym `update()`, a po zapełnieniu odrzuca najnowszy event.
- Scena obsługuje obecnie jedną aktywną sekwencję pointera. Po utracie fokusu lub zgubieniu release
  host musi wywołać `cancel_pointer_sequence()`.
- Wprowadzanie tekstu ma dwa tory: zatwierdzony UTF-8 (`text_input`) oraz trwającą kompozycję IME,
  np. przy wpisywaniu znaków azjatyckich (`input_method`). IME (Input Method Editor) to systemowy
  mechanizm składania znaków, podpowiedzi i wyboru wariantów tekstu.

Usługi wychodzące z Circle — zmiana kursora, uruchomienie klawiatury/IME, położenie okna kandydatów
oraz schowek — `window` realizuje przez SDL. Dla fasady plugin instaluje opcjonalne callbacki
`embedded_platform_services`; brakujące callbacki są bezpiecznymi no-opami. W zaawansowanym API
host może nadal nadpisać odpowiednie metody w małej podklasie `scene`.

## 6. Target, backend i DPR

`render_target` opisuje **gdzie** trafi klatka, a backend/graphics device — **jakim urządzeniem**
powstają piksele. To rozdzielenie jest ważne: target nie jest sceną, nie ma fokusu ani eventów.
Framebuffer to bufor obrazu po stronie GPU; FBO jest obiektem OpenGL wskazującym taki cel
renderowania.

| Target | Zastosowanie | Kto prezentuje |
|---|---|---|
| `raster_target` | Własny lub pożyczony bufor RGBA w pamięci CPU | Aplikacja/host |
| `texture_target` | Tekstura GPU na urządzeniu SDL/OpenGL należącym do Circle | Zwykle dalszy kod Circle |
| prywatny target klasy `window` | Natywne okno SDL, raster albo OpenGL | Circle/SDL |
| `external_opengl_target` | Framebuffer OpenGL/OpenGL ES należący do hosta | Zewnętrzny host |

**DPR (device pixel ratio)** to stosunek pikseli fizycznych do jednostek logicznych. Scena o
rozmiarze 800×600 przy DPR 2 renderuje do 1600×1200 pikseli, ale layout, input i IME nadal używają
800×600. Zmiana rozmiaru zewnętrznego okna wymaga osobnej aktualizacji logicznego rozmiaru sceny,
fizycznego rozmiaru targetu i DPR.

Wbudowane okno wybiera backend przez `CIRCLE_RENDERER`: OpenGL/Ganesh albo raster. Ganesh jest
warstwą GPU biblioteki Skia; raster wykonuje rysowanie na CPU. Zewnętrzny target OpenGL używa
kontekstu hosta bez automatycznego fallbacku do CPU. Host zachowuje własność kontekstu, FBO, stanu
GL i prezentacji oraz musi unieważnić urządzenie Circle przed zniszczeniem kontekstu.

W ścieżce fasady `initialize_opengl(context_identity)` wykrywa bieżący natywny kontekst GLX, EGL,
WGL albo macOS OpenGL. Przy każdym `render()` Circle odczytuje aktualnie związany FBO, viewport,
liczbę próbek i stencil. Viewport musi zaczynać się w `(0, 0)`, a jego fizyczny rozmiar odpowiadać
rozmiarowi logicznemu razy DPR. `embedded_view` nie korzysta z `CIRCLE_RENDERER` i nie przechodzi
automatycznie na raster.

Domyślna polityka `preserve` zachowuje udokumentowany stan GL hosta. `host_resets` pomija koszt
odczytu i odtworzenia stanu, ale po `render()` pozostawia go nieokreślonym; wolno jej użyć tylko,
gdy silnik i tak odbudowuje cały stan. Widoki korzystające z tego samego kontekstu współdzielą
wewnętrzne urządzenie Ganesh, lecz mają osobne sceny i cache logiczne. Wymiana kontekstu tworzy
nową generację urządzenia, więc cache warstw i efektów nie przechodzi do nowego kontekstu.

## 7. Zalecana integracja zewnętrzna

Host nie musi znać żadnego typu Circle. Ładuje plugin implementujący jego własny interfejs widoku,
a plugin posiada `embedded_view`, tłumaczy eventy i przekazuje pięć wywołań cyklu życia.

```mermaid
sequenceDiagram
    participant H as Host
    participant P as Plugin / custom_view
    participant V as embedded_view
    participant I as Wspólna scene/target/device path

    H->>P: init(current_context)
    P->>V: initialize_opengl(identity)
    P->>V: make_content<plugin_ui>()
    H->>P: set_size(width, height, dpr)
    P->>V: set_size(...)
    H->>P: on_event(native_event)
    P->>V: handle_event(neutral_event)
    V-->>P: accepted
    H->>P: on_update(delta)
    P->>V: update(delta)
    H->>P: on_render() przy związanym FBO
    P->>V: render()
    V->>I: prepare, begin_frame, draw, submit
    I-->>V: rendered
    H->>H: present / swap
```

Wszystkie operacje cyklu życia, bezpośrednie eventy i rendering widoku odbywają się na wątku jego
właściciela. Host prezentuje dopiero po powrocie z `render()`. Przy utracie kontekstu wywołuje się
`abandon_context()`, a po utworzeniu zamiennika ponownie `initialize_opengl()`. Widok trzeba
zniszczyć przed rozładowaniem pluginu; dynamiczne pluginy muszą rozwiązywać ten sam współdzielony
obraz biblioteki `circle-core`, zamiast statycznie osadzać własną kopię.

### Wariant zaawansowany

Reaktywny host lub integracja CPU/offscreen używa jawnego grafu:

```mermaid
sequenceDiagram
    participant H as Event loop hosta
    participant R as runtime
    participant S as scene
    participant T as render_target

    S-->>H: update_requested
    R-->>H: wake_requested / continuous demand
    H->>R: advance(elapsed)
    H->>S: send_*_event(...)
    H->>S: render_if_needed(T)
    S->>T: begin_frame, draw, end_frame
    T-->>H: submitted / pixels ready
    H->>H: present / swap
```

W tym wariancie przy zamykaniu najpierw zatrzymuje się nowe callbacki, potem niszczy scenę i jej
zasoby, unieważnia `external_opengl_device`, niszczy target oraz wrapper urządzenia, a dopiero na
końcu kontekst/okno hosta i `runtime`.

Najważniejsze obecne ograniczenia to: brak równoczesnego multi-touch, brak osobnego wątku
renderującego, brak adopcji istniejącego okna przez `circle::window`, brak eksportu natywnej tekstury
Circle oraz brak borrowed WebGL/Vulkan/Metal/Direct3D. Obsługiwane ścieżki integracji to bufor CPU
przez API zaawansowane albo bezpośrednie renderowanie do natywnego FBO OpenGL/OpenGL ES hosta.

## Dalsza lektura

- [Pełna architektura](architecture.md)
- [Rendering i schedulery](rendering-architecture.md)
- [Integracja z zewnętrznym frameworkiem](external-framework-integration.md)
- [Backend GPU](gpu-rendering.md)
- [Warstwy i efekty](effects.md)
- [Referencyjny host SDL/OpenGL](../examples/external-sdl-host/README.md)
- [Minimalny adapter w stylu Godot](../examples/external-godot-adapter/README.md)
