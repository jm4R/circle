# Czas życia obiektów w Circle i reactive-cpp

Circle korzysta z `trackable<T>` dostępnego na gałęzi `develop`
reactive-cpp. CPM pobiera rewizję przypiętą w [CMakeLists.txt](../CMakeLists.txt).

**Decyzja.** Zostawiamy `invalidate_tracking()` na początku `~item()`.
W `object` prywatne `using` ukrywa tę nazwę w zwykłym wyszukiwaniu,
a `friend class item` udostępnia ją klasie odpowiedzialnej za drzewo.
Osobno wiążemy połączenia z aktualnym rodzicem.

Elementy wizualne tworzymy przez `make_ptr<T>()`, `add<T>()` lub
`trackable<T>`. Zwykłe `rectangle child;` wciąż się kompiluje, ale nie
jest wspierane. Bez właściciela baza unieważnia uchwyty bez publicznego
`before_destroyed`. W próbie z dzieckiem o szerokości 42 po jego zniszczeniu
rodzic nadal raportował `children_width == 42`. Z `trackable<rectangle>`
szerokość wraca do zera, a rodzic raz emituje `children_changed`.

## Od modeli do problemu konstrukcji

Punktem wyjścia był [punkt 10 przeglądu API](api-review.md#10-czas-życia-modeli).
`list_view<T>` i `repeater<T>` przyjmowały `list_model<T>&` i zapamiętywały
surowy wskaźnik. Po wyjściu lokalnego modelu z zakresu przewinięcie widoku
lub ponowne ustawienie delegata mogło prowadzić do odczytu zwolnionej pamięci.

Oba widoki przyjmują `tracking_ptr<list_model<T>>`.
Model może być polem klasy, zmienną lokalną albo obiektem na stercie.

```cpp
auto view = make_ptr<list_view<int>>();
{
    trackable<vector_model<int>> rows{{10, 20, 30}};
    view->set_model(rows);
    rows->append(40);
}
assert(*view->count == 0);

auto rows = make_ptr<vector_model<int>>();
view->set_model(rows);
view->set_model(nullptr);
```

| Rozważany wariant | Zaleta | Koszt lub ograniczenie |
|---|---|---|
| Surowy wskaźnik i obowiązek utrzymania modelu przy życiu | Proste deklaracje i zgodność ze starym API | Kompilator dopuszcza wiszący wskaźnik. |
| `signal<> destroyed` w `~list_model()` | Działa również dla zwykłego modelu na stosie | Dane klasy pochodnej są już zniszczone. Widok może wyłącznie sprzątać. Trzeba utrzymywać osobny mechanizm dla modeli. |
| Dziedziczenie po `circle::object` | Dostęp do mechanizmów Circle | Cięższa baza i zależność od API biblioteki UI. Samo dziedziczenie nie zapewnia wczesnego powiadomienia. |
| Wyłącznie `make_ptr<T>()` i `tracking_ptr<T>` | Właściciel kontroluje początek destrukcji | Wymaga alokacji obiektu na stercie. |
| `trackable<T>` przez dziedziczenie | Możliwy bezpośredni dostęp do pól | Baza śledząca jest niszczona za późno. Wrapper dziedziczący po `T` nie obsłuży m.in. klas `final`. |
| `trackable<T>` przez kompozycję oraz `make_ptr<T>()` | Oba warianty własności udostępniają ten sam rodzaj obserwatora | Zmiana API. Właściciel inline ma stały adres, więc nie można go kopiować ani przenosić. **Wdrożone rozwiązanie.** |

Pozostaliśmy przy nazwie `trackable<T>`. Rozważane aliasy
`tracked_vector_model<T>` i `trackable_vector_model<T>` nie są potrzebne
do działania mechanizmu. Właściciel inline sam nie wymaga alokacji na
stercie. Składowe `T` i subskrypcje mogą alokować pamięć.

W [ListView](../include/circle/list_view.hpp) i [Repeater](../include/circle/repeater.hpp)
zniszczenie modelu korzysta ze ścieżki `set_model(nullptr)`. Repeater
odrzuca oczekujące zmiany. ListView zeruje `count`, ustawia `current_index`
na `-1` i czyści `current_item`. Reset zażądany podczas iteracji czeka na
jej zakończenie, a stare delegaty żyją do następnego `polish`. Strażnik
RAII przywraca flagę aktualizacji także po wyjątku. Oczekujący reset może
być nadal potrzebny. `repeater::item_at()` zwraca śledzony `item_ptr`.

## Dwie różne kolejności niszczenia

`ptr<T>` i `trackable<T>` korzystają z `detail::obj_with_signal<T>`.
Jeżeli `T` dziedziczy po `enable_tracking_from_this`, właściciel korzysta
z sygnału przechowywanego w tej bazie. Dzięki temu `tracking_from_this()`
działa już w konstruktorze. Zwykłe modele nie potrzebują tej bazy.

| Etap | Poprawnie skonstruowany obiekt | Wyjątek w konstruktorze klasy pochodnej |
|---|---|---|
| Początek | Właściciel wywołuje `before_destroyed` na kompletnym obiekcie. | Inicjalizacja obiektu nie kończy się. Właściciel nie może wykonać zwykłej ścieżki powiadomienia. |
| Klasa pochodna | Po zakończeniu emisji uchwyty są puste i rozpoczyna się destruktor klasy pochodnej. | W rozważanym konstruktorze niedelegującym destruktor tej klasy nie zostanie wywołany. Giną już skonstruowane składowe. |
| Bazy | Destruktory baz pracują po unieważnieniu uchwytów. | Destruktory w pełni skonstruowanych baz wykonują się kolejno. Baza śledząca może być ostatnia. |

Callbacki sygnału wykonują się kolejno. Dopiero koniec zwykłej emisji
gwarantuje wyzerowanie wszystkich obserwatorów. Wyjątek rzucony **po**
ukończeniu konstrukcji nadal powoduje normalną destrukcję, nawet podczas
odwijania stosu. Samo `std::uncaught_exceptions()` nie rozróżnia tych sytuacji.

C++ niszczy skonstruowane podobiekty w odwrotnej kolejności ukończenia
ich konstrukcji. Handler konstruktora z `function-try-block` przejmuje
sterowanie już po ich zniszczeniu. Rozważany językowy „pre-destruktor”
pozostaje pomysłem. C++20 i C++23 nie udostępniają bazie automatycznego
punktu wywołania przed rozpoczęciem tej sekwencji. Zobacz
[reguły odwijania stosu](https://eel.is/c++draft/except.ctor).

## Gdzie uchwyt opuszcza konstruowany obiekt

W [konstruktorze item](../src/item.cpp) wyrażenie
`anchors{tracking_from(this)}` przekazuje uchwyt do własnej składowej.
[Anchors](../src/anchors.cpp) przechowuje go jako `item_`. Ta składowa
zostanie zniszczona przed bazą śledzącą. Sam ten zapis nie pozostawia
obserwatora poza obiektem.

Inaczej działa `item::insert()`. Zapisuje uchwyt rodzica w `child->parent_`
i w callbackach podłączonych do sygnałów dziecka. Dziecko może też
przechować rodzica jako cel kotwic. Taki układ powstaje w zwykłym kodzie
Circle budującym drzewo w konstruktorze, w tym w deklaratywnym DSL.

### A. Dziecko ma zewnętrznego właściciela

```cpp
struct panel : item
{
    explicit panel(item_ptr child)
    {
        add(child);
        child->anchors.fill(tracking_from(this));
        throw std::runtime_error{"failed"};
    }
};
```

Po złapaniu wyjątku dziecko nadal żyje. W próbie z reactive-cpp `9e7c0bb`
`child->parent()` pozostał niepusty, a późniejsze zniszczenie dziecka
zakończyło się błędem segmentacji. Po poprawce uchwyt jest pusty. Test
sprawdza też zmianę geometrii, ponowne przypięcie dziecka i jego usunięcie.

### B. Rodzic sam posiada dziecko

```cpp
struct panel : item
{
    explicit panel(int& changes)
    {
        auto child = add<item>();
        child->anchors.fill(tracking_from(this));
        children_changed.connect([&changes] { ++changes; });
        throw std::runtime_error{"failed"};
    }
};
```

1. Po wyjątku giną skonstruowane pola `panel`, a następnie rusza `item::~item()`.
2. Wyczyszczenie `owning_items_` niszczy dziecko i emituje jego `before_destroyed`.
3. Callback z `insert()` sprawdza `self` i `child_ptr->parent()`. Oba mogą
   nadal wskazywać rodzica, bo baza śledząca jeszcze żyje.
4. Rodzic emituje `children_changed`. Powyższy licznik bezpiecznie wykrywa
   wywołanie. Prawdziwy callback przechwytujący `this` mógłby czytać
   zniszczone pola `panel`.

Samo unieważnienie w destruktorze bazy śledzącej naprawiło A, ale w B
pozostało jedno spóźnione wywołanie. Po wczesnym unieważnieniu w `~item()`
licznik wynosi zero. Dodatkowy callback dziecka widzi pusty uchwyt rodzica.

### B.1. Dziecko przechowywane jako pole kontrolki

Jeżeli konstruktor klasy pochodnej rzuci wyjątek, pola w pełni skonstruowanej
kontrolki giną przed wejściem do `~item()`. W testach `group_box` i `tool_bar`
emitowały wtedy po jednym `children_changed`, a `spin_box` i `double_spin_box`
po trzy. Niezależny obserwator dziecka wciąż widział rodzica.

Stałe części tworzymy teraz przez chronione `add_internal<T>(args...)`.
Obie metody, `add<T>()` i `add_internal<T>()`, umieszczają właściciela
w `item::owning_items_`. Tylko pierwsza przenosi własność przy zmianie
rodzica wizualnego. Przykładowo otwarte menu kontekstowe pola tekstowego
należy do edytora przez cały czas wyświetlania na nakładce sceny.

Właściciele wymiennych elementów również mogą zostać w `item`, z oddzielną
operacją odpięcia od drzewa i odebrania właściciela. Wyniki prób dla tych
elementów opisano na końcu dokumentu.

### C. Binding opublikowany przed wyjątkiem

Konstruktor może zapisać wynik `make_binding(..., self)` w zewnętrznym
`value_provider_ptr` i rzucić wyjątek przed przypisaniem go do `property`.
Pierwsza wersja poprawki wywoływała wtedy pusty `before_invalid_`.
`std::bad_function_call` podczas niszczenia prowadził do `std::terminate`.

Aktualny binding pamięta utratę zależności. Podłączony binding odłącza się
i pozostawia ostatnią wartość. Próba późniejszej instalacji wygasłego
bindingu przez `property::assign()` zwraca `false`, pozostawia wartość
i nie instaluje providera. Bezpośrednie `get()` zgłasza `std::logic_error`.

## Rozważane rozwiązania w reactive-cpp

| Rozwiązanie | Ocena |
|---|---|
| A. Udokumentować zakaz publikowania uchwytów przed zakończeniem konstrukcji | Najmniej kodu. Wymagałoby zmiany sposobu budowania drzewa w Circle. Oba przykłady z dziećmi pokazują koszt pomyłki. |
| Zakazać `tracking_from_this()` w konstruktorze | Łatwiejszy do egzekwowania kontrakt, ale koliduje z inicjalizacją `anchors` i kodem DSL. |
| Dwuetapowa inicjalizacja lub fabryka z fazą po konstrukcji | Pozwala odroczyć publikację. Trzeba zapewnić wykonanie drugiej fazy we wszystkich ścieżkach tworzenia obiektów i obsłużyć jej wyjątki. |
| Wyemitować publiczny `before_destroyed` z destruktora bazy | Za późno na odczyt danych klasy pochodnej. Publiczne callbacki mogą legalnie zakładać, że przy zwykłej emisji obiekt jest kompletny. |
| Specjalna obsługa w każdym `signal<>` | Pierwszy działający prototyp selektywnego unieważniania. Dodatkowy zapis przy zwykłej emisji oraz dodatkowa ścieżka w destruktorze każdego sygnału bezargumentowego. |
| B. Wewnętrzny `detail::lifetime_signal` | **Wdrożone rozwiązanie.** Właściciel wywołuje `notify()`. Przy nieudanej konstrukcji uruchamiane są wyłącznie oznaczone połączenia wskaźników i bindingów. |

W wariancie B zwykły `signal<>` nie sprawdza potrzeby awaryjnego
unieważnienia w destruktorze ani nie zeruje tej flagi przy każdej emisji.
Wspólny kontener połączeń nadal przechowuje znaczniki. `observer`
rozróżnia obserwację publiczną i wewnętrzną obserwację bindingu.
To pozostaje kosztem złożoności implementacji.

## Czy można usunąć ręczne wywołanie w Circle?

W [destruktorze item](../src/item.cpp) unieważnienie uchwytów poprzedza
zwolnienie dzieci.

Podobną kolejność stosuje [Qt w QObject](https://doc.qt.io/qt-6/qobject.html#destroyed).
Najpierw powiadamia `QPointer`, potem emituje `destroyed()`, a następnie
usuwa dzieci. W Circle przy poprawnej konstrukcji właściciel zaczyna
powiadamianie jeszcze przed destruktorem najbardziej pochodnej klasy.

Chronione `invalidate_tracking()` jest potrzebne w tej bazie, ponieważ
sama niszczy dzieci mogące się do niej odwołać. Przy zwykłej destrukcji
obserwatorzy zostali już powiadomieni. Klasy dziedziczące po `item` nie
muszą powtarzać tego wywołania dla dzieci przechowywanych przez `item`.

| Rozwiązanie | Co daje | Co pozostaje |
|---|---|---|
| Ręczne `invalidate_tracking()` na początku destruktora bazy | Obejmuje uchwyty rodzica, cele kotwic i zależne bindingi przed zwolnieniem dzieci. | Autor podobnej bazy musi rozpoznać zagrożenie i pamiętać o wywołaniu. |
| Funkcja zaprzyjaźniona w `detail` | Węższe API chronione. | Ręczne wywołanie i zależność Circle od szczegółów reactive-cpp. |
| Prywatne `using` w `object` i `friend class item` | Ukrywa nazwę w zwykłym wyszukiwaniu w klasach pochodnych. | Nie automatyzuje sprzątania ani nie rozwiązuje problemu poza Circle. |
| Flaga `destroying_` sprawdzana w callbackach | Lokalna ochrona wybranych operacji rodzica. | Trzeba sprawdzić każdy callback. Pozostali obserwatorzy nadal widzą niepusty uchwyt. |
| Jawne wyzerowanie `parent_` dzieci | Przerywa część ścieżek wymagających zgodnego rodzica. | Nie obejmuje kopii `self`, kotwic ani innych bindingów. |
| Strażnik RAII jako ostatnia składowa | Może unieważnić uchwyty przed destrukcją wcześniejszych pól. | Ciało destruktora wykonuje się przed strażnikiem. Trzeba przenieść zwalnianie dzieci do destrukcji pól, pilnować kolejności i sprawdzić koszt strażnika. |
| Dziecko przechowuje `scoped_connection` dla swojej relacji z rodzicem | Automatyczne rozłączanie własnych subskrypcji. Możliwość usuwania starych połączeń przy zmianie rodzica. | Nie zeruje wszystkich uchwytów rodzica. |

### Czas życia połączeń rodzic–dziecko

Wcześniej po A → B → A dwa komplety callbacków sprawdzały tożsamość
rodzica i oba widziały A. W teście cztery zmiany geometrii wywoływały
osiem powiadomień. Zmiana widoczności i usunięcie dziecka dawały po dwa.
Tak samo działało odłączenie i ponowne dołączenie do A.

Dziecko ma jednego rodzica, więc przechowuje jeden zestaw sześciu
`scoped_connection` dla `before_destroyed`, `x`, `y`, `width`, `height`
i `visible`. Odłączenie, przeniesienie i zniszczenie rodzica rozłączają
poprzedni zestaw. Zestaw jest przechowywany inline. Na Linux x86-64
z GCC 13 i libstdc++ rozmiar `item` wzrósł z 4984 do 5136 B (+152 B),
również dla korzenia. Samo przechowywanie zestawu nie wymaga dodatkowej
alokacji. Sygnały nadal mogą alokować pamięć przy podłączaniu callbacków.

Rozłączenie chroni subskrypcje drzewa. Niezależny obserwator dziecka
nadal potrzebuje pustego uchwytu rodzica w scenariuszu B. Dlatego
zachowujemy wczesne unieważnianie. Przy nieudanej konstrukcji lub braku
właściciela pola klasy pochodnej mogą zostać zniszczone przed wejściem
do `~item()`, kiedy uchwyty są jeszcze niepuste. Należy ograniczać
publikowanie `this` podczas konstrukcji i unikać odczytu rodzica
z destruktorów jego składowych.

### Zmiana geometrii w destruktorze

Przejście na `trackable<menu_bar>` ujawniło, że `~menu_bar()` usuwając
pozycje menu zmienia rozmiar kontrolki. W tym momencie `anchors::item_`
jest już pusty. Pełne przeliczanie kotwic sprawdzało uchwyt, lecz szybsza
ścieżka w reakcji na zmianę szerokości wciąż wywoływała `calc_x()`.
Po unieważnieniu uchwytu kotwice ignorują teraz zmiany położenia
i rozmiaru na obu osiach.

## Pomiary i testy

Lokalny mikrobenchmark Linux x86-64, libstdc++, `-O3 -DNDEBUG`.
Jeden podłączony callback, pięć milionów emisji na próbę, 15 prób
na jednym rdzeniu. Tabela podaje medianę w nanosekundach na emisję.
Punktem odniesienia był wariant z `trackable` przed obsługą wyjątków.

| Kompilator i sygnał | Punkt odniesienia | Pierwsza poprawka w `signal<>` | Wydzielony `lifetime_signal` |
|---|---:|---:|---:|
| GCC 13, `signal<>` | 4,358 | 5,024 | 4,398 |
| GCC 13, `signal<int>` | 4,361 | 4,379 | 4,372 |
| Clang 20, `signal<>` | 8,922 | 8,981 | 8,819 |
| Clang 20, `signal<int>` | 9,303 | 9,341 | 9,240 |

W tym środowisku `sizeof(signal<>)` wynosiło 16 B, a `sizeof(tracking_ptr<int>)`
40 B we wszystkich wariantach. Usunięcie dwóch pośrednich callbacków
zmniejszyło `sizeof(binding<int, property<int>>)` z 312 do 256 B.
Pomiary nie gwarantują identycznego układu pamięci na innych platformach
ani zerowego kosztu wszystkich operacji na bindingach.

| Weryfikacja lokalna | Wynik |
|---|---:|
| reactive-cpp, CTest | 65/65 |
| reactive-cpp, wybrane testy z ASan i UBSan | 36/36 |
| Circle, CTest z przykładami i testami integracyjnymi | 948/948 |
| Circle, sam program `circle-test` z ASan i UBSan | 945/945 |
| Circle, WASM OpenGL i raster | 2/2 |

Regresje drzewa odtwarzają [testy czasu życia wskaźników](../test/ptr_lifetime_test.cpp).
Zachowanie widoków opisują [testy ListView](../test/list_view_test.cpp)
i [testy Repeater](../test/repeater_reentrant_test.cpp). W repozytorium
reactive-cpp plik `test/trackable_test.cpp` obejmuje m.in. wyjątek
w konstruktorze, normalną destrukcję podczas odwijania stosu, odłożoną
instalację bindingu, przepięcie obserwatora, kaskadową destrukcję
i ponowne wykorzystanie adresu.

## Integracja i weryfikacja

- Przypięta rewizja reactive-cpp zawiera `trackable<T>`, `lifetime_signal`
  i regresje w `test/trackable_test.cpp`.
- W Circle jedyne wywołanie `invalidate_tracking()` pozostaje w `~item()`.
  `add_internal<T>()` przechowuje części w `owning_items_`. Dotyczy to
  GroupBox, ToolBar, obu SpinBoxów, ComboBox, PasswordField, ScrollArea,
  TabBar i menu kontekstowego edytorów. `content_item()` w GroupBox i ToolBar
  zwraca teraz `const item_ptr&`. Zwykłe `add<T>()` przenosi własność przy
  zmianie rodzica wizualnego.
- Regresje obejmują wyjątek po zbudowaniu kontrolki, obie kolejności
  niszczenia po przepięciu i usunięcie pola z otwartym menu. Zobacz
  [ptr_lifetime_test.cpp](../test/ptr_lifetime_test.cpp) oraz
  [input_event_test.cpp](../test/input_event_test.cpp).

Testy natywne można powtórzyć z katalogu Circle.

```bash
cmake --preset debug -B build/tracking
cmake --build build/tracking -j6
CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy ctest --test-dir build/tracking -j5 --output-on-failure
```

### Wymienne części i nakładka

Testy potwierdziły, że po wyjątku w konstruktorze `Loader`, `StackView`,
`Dialog` i `MenuItem` zniszczenie części wywoływało `children_changed`
rodzica. Niezależny obserwator dziecka wciąż widział uchwyt rodzica. `~item()`
zwalnia elementy pozostające w `item` po wywołaniu `retain_item()` dopiero
po unieważnieniu uchwytów. `detach_child()` może odpiąć te elementy z drzewa, a
`take_retained_item()` pozwala odzyskać właściciela. `StackView::pop()` oddaje
właściciela strony także wtedy, gdy animacja wyjścia wciąż trwa. Domyślne części
`Dialog` i domyślną strzałkę `MenuItem` można przywrócić po wymianie.

W `MenuBar` wyjątek ujawnił powiadomienie podczas niszczenia wierszy oraz
wciąż ważny uchwyt paska podczas zwalniania menu. `Container` przechowuje
właścicieli wierszy w `item`. Menu utworzone przez pasek należą do obiektu
dołączonego do `item`, niszczonego po wierszach. `take_menu()` zachowuje
typ `ptr<menu>`, a `remove_menu()` może zwolnić menu przed końcem życia paska.
Test otwiera menu na nakładce przed wyjątkiem i sprawdza kolejność niszczenia.

Tło `Popup` również żyje do `~item()`, także po przeniesieniu na nakładkę.
Przy rysowaniu i obsłudze wejścia sprawdza uchwyt `Popup`. Subskrypcje
domyślnej zawartości i stopki `Dialog` kończą się z polami `Dialog`, zanim
zostaną zniszczone obserwowane części. Testy obejmują wyjątek z otwartą
nakładką oraz wyjątek podczas animowanej wymiany strony `StackView`.

Po tych zmianach przeszło 957/957 testów natywnego CTest, 954/954 testów
programu `circle-test` pod ASan i UBSan oraz 2/2 testy WASM (OpenGL i raster).
Przy bezpośrednim uruchamianiu `circle-test` w trybie bez wyświetlacza ustaw
`SDL_VIDEO_DRIVER=dummy` oraz `SDL_VIDEODRIVER=dummy`, tak jak robi CTest.
Regresje są w [ptr_lifetime_test.cpp](../test/ptr_lifetime_test.cpp) oraz
[stack_view_test.cpp](../test/stack_view_test.cpp).
