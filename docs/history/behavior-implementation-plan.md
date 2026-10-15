# Behavior — ustalenia i plan implementacji

> Historical implementation record, not the current API or build instructions.
> See the [user guide](../user-guide.md), [architecture](../architecture.md),
> [QML guide](../qml-guide.md) and [roadmap](../roadmap.md) for current contracts.

Status: plan historyczny; implementacja znajduje się w Circle i osobnym worktree
`../reactive-cpp-behavior`. Aktualne API: [Behavior](../user-guide.md#behavior).
Aktualny sposób budowania: [instrukcja użytkownika](../user-guide.md#build-and-install).
Po rozważeniu animatora jako pola zachowano przekazywanie `ptr<number_animation>`,
aby zachować tożsamość obiektu i nie kopiować ręcznie wybranych pól konfiguracji.
API zwraca `behavior&`; pierwszy zakres nie zawiera przeciążenia ze wskaźnikiem
do pola. Poniższy tekst zachowuje plan i uzasadnienie decyzji.
Dokument jest samodzielną specyfikacją pierwszego zakresu. Przed pracą przeczytaj
docs/architecture.md oraz aktualne źródła. Ścieżki i obserwacje poniżej sprawdzono
2026-09-08; kod może się zmienić.

## 1. Cel i ostatecznie wybrany kierunek

Dodać odpowiednik podstawowego QML Behavior: animator automatycznie prowadzi
właściwość od bieżącej wartości do nowej wartości zadanej, zarówno dla zwykłego
przypisania, jak i aktualizacji bindingu.

Ostateczne ustalenia z użytkownikiem:

- API behavior_on przyjmuje właściwość i GOTOWY animator.
- Behavior przechowuje animator, ustawia mu from/to i uruchamia go ponownie.
- Pozostała konfiguracja animatora (duration, easing, loops) pozostaje zachowana.
- Jedna instancja animatora jest używana przez cały czas życia Behavior.
- Nie tworzymy animation_factory ani number_animation_factory.
- Nie implementujemy Behavior jako wrappera value_provider.
- Nie implementujemy go jako obserwatora value_changed cofającego wartość.
- Do poprawnej integracji potrzebne jest przechwytywanie żądań zapisu w property
  i osobny kanał publikowania próbek, zachowujący binding.

Dokumentacja punktu odniesienia:
https://doc.qt.io/qt-6/qml-qtquick-behavior.html
Pierwszy zakres nie oznacza pełnej zgodności ze wszystkimi funkcjami Qt Behavior.

## 2. Docelowe API

Proponowany podstawowy overload (nazwy zwracanego typu są robocze):

```cpp
auto animation = make_ptr<number_animation>();
animation->duration = 250;
animation->easing = easing::linear;

auto behavior = rectangle_obj->behavior_on(
    rectangle_obj->width,
    std::move(animation));

rectangle_obj->width = 300; // nowy cel, animacja
```

- Wykorzystaj istniejące circle::ptr / tracking_ptr, po sprawdzeniu ich semantyki.
  Nie zakładaj, że samo std::move daje wyłączność wszystkich istniejących aliasów.
- Obiekt będący odbiorcą behavior_on przechowuje Behavior poza drzewem item.
- Sugerowana lokalizacja API i storage: object; implementację i typy pomocnicze
  oddziel tak, żeby uniknąć cyklu include object.hpp <-> number_animation.hpp.
- Sugerowany zwrot: tracking_ptr do Behavior umożliwiający ustawienie enabled.
- Podstawowy overload przyjmuje property<unit>& i ptr<number_animation>.
  Nie trzeba projektować hierarchii wszystkich przyszłych Animation.
- W pierwszym etapie można obsługiwać wyłącznie unit / number_animation.
- Opcjonalny overload ze wskaźnikiem do pola:
  rectangle_obj->behavior_on(&rectangle::width, std::move(animation)).
  To cukier składniowy, nie warunek ukończenia. Uwaga: width pochodzi z item,
  więc wskaźnik do pola może mieć typ związany z klasą bazową.
- Nie zmieniaj CHILD: Behavior nie jest wizualnym dzieckiem.

Animator po dołączeniu jest sterowany przez Behavior: from, to, running i kanał
próbek. Użytkownik może nadal konfigurować duration/easing/loops, ale nie powinien
równolegle sterować przebiegiem ani przepinać targetu.
Drugi Behavior dla tej samej property oraz ponowne użycie zajętego animatora
powinny być jawnie odrzucane, także w buildzie release. Preferuj logic_error.
Przed odrzuceniem nie zmieniaj istniejącego powiązania.
Przekazany działający lub już podpięty do innego celu animator należy odrzucić
zamiast po cichu przepinać. Szczegóły tego sprawdzenia dopasuj do obecnego API.

## 3. Dlaczego istniejące sygnały nie wystarczą

Obecne reactive-cpp/property.hpp:

- operator=(wartość) i assign(wartość) wykonują detach().
- assign(provider) zastępuje dotychczasowy provider.
- assign_impl zapisuje value_ PRZED value_changing i value_changed.
- materialize() odczytuje provider i wykonuje pierwszą fazę publikacji;
  on_provider_updated() obsługuje drugą fazę.
- get() odczytuje zmaterializowaną wartość, nie wywołuje providera.

Obserwator zmiany zobaczy cel dopiero po zapisie. Cofnięcie wartości spowoduje
powiadomienia ze skokiem do celu i z powrotem. Flaga ignorująca własne zapisy
nie naprawia tego i może zgubić zagnieżdżony zewnętrzny zapis.
Obecny number_animation zapisuje klatki przez operator= i usuwałby binding.

Nie omijaj tych problemów blokowaniem wszystkich sygnałów, const_cast, zależnością
od kolejności obserwatorów ani ponownym podpinaniem bindingu po każdej klatce.

## 4. Zmiana w reactive-cpp: żądanie a publikacja

Potrzebny ogólny, opcjonalny interceptor wartości, niezależny od value_provider.
Biblioteka reactive-cpp nie może zależeć od Circle, SDL, animatora ani easing.

Przepływ:

```text
przypisanie wartości / wynik bindingu
                 |
          request_value(target)
                 |
          interceptor Behavior
                 |
          animator: from -> to
                 |
          commit_value(sample)
                 |
       property i zależne bindingi
```

Nazwy request_value i commit_value opisują role; konkretne sygnatury zaprojektuj
zgodnie z biblioteką. Preferuj bezpieczny, unieważnialny uchwyt publikacji,
nie publiczną funkcję pozwalającą dowolnie ominąć lifetime.

Kontrakty:

1. Żądanie trafia do interceptora przed zmianą value_ i przed sprawdzeniem
   równości z wartością publikowaną. Cel może być równy obecnej próbce, a mimo
   to musi anulować ruch do wcześniejszego celu.
2. Zwykłe przypisanie odłącza binding jak dotychczas, ALE zachowuje interceptor.
   Obowiązuje to również przy przypisaniu wartości równej aktualnej.
3. Zmiana wyniku bindingu nie odłącza ani bindingu, ani interceptora.
4. Przypisanie nowego providera zachowuje interceptor, a pierwszy wynik nowego
   providera jest nowym żądaniem.
5. Publikowanie klatki omija interceptor, zachowuje provider i emituje standardowe
   powiadomienia wyłącznie, gdy publiczna wartość rzeczywiście się zmieniła.
6. request nie może emitować value_changed z nieopublikowanym celem.
7. Zewnętrzne przypisanie wykonane przez callback klatki jest nowym żądaniem;
   nie wolno go zgubić przez ogólną flagę "animator właśnie zapisuje".
8. Bez interceptora property zachowuje dotychczasową semantykę i kolejność
   dwufazowych powiadomień. Z interceptorem ścieżka natychmiastowej publikacji
   też musi poprawnie współpracować z fazami providera.
9. detach() usuwa źródłowy binding, nie Behavior. Proponowana polityka:
   pozostająca animacja kończy się na ostatnim celu; unieważnienie źródła
   bindingu obsługujemy tak samo. To polityka Circle, nie deklaracja zgodności Qt.
10. Kopiowanie property kopiuje widoczną wartość, nie powiązanie z Behavior.
    Przenoszenie musi bezpiecznie przenieść powiązanie/uchwyt i zaktualizować
    callbacki. Sprawdź osobno move assignment do już kontrolowanej property;
    stary kontroler musi być unieważniony przed podmianą.
11. Ustal i opisz wynik bool assign przy odroczonej zmianie. Rekomendacja:
    zachować interpretację "zmieniono publiczną wartość synchronicznie";
    przy samym przyjęciu celu zwracać false. Sprawdź użycia w bibliotece.
12. Sprawdź transaction: odroczone cele nie mogą podszywać się pod zmiany wartości
    publikowanej. W pierwszym zakresie dopuszczamy kolejne retargety w jednej
    transakcji; nie obiecujemy grupowego atomowego startu animacji.

Sprawdź lifetime podczas samego callbacka. Unieważniony token/generacja ma
zablokować opóźniony zapis ze starej animacji. Nie przechowuj niechronionego this
w funkcji, która może przeżyć cel.

## 5. Kontrakt Behavior

- Publiczne enabled domyślnie true; running i target_value tylko do odczytu.
- Podpięcie nie animuje aktualnej wartości i nie usuwa istniejącego bindingu.
- Od chwili podpięcia następne żądania podlegają Behavior. W Circle nie ma tu
  automatycznego odpowiednika QML componentComplete; wartości początkowe ustaw
  przed podpięciem albo z enabled=false.
- Nowy cel: zapamiętaj bieżącą wartość property, zatrzymaj stary przebieg,
  ustaw from i to, uruchom tę samą instancję animatora od początku.
- Powtórzenie ostatniego celu nie restartuje aktywnego przebiegu.
- Jeśli nowy cel jest równy bieżącej próbce, anuluj poprzedni przebieg.
- Ciągłość wartości przy retargetowaniu; brak obietnicy ciągłości prędkości.
- enabled=false: nowe cele publikuj synchronicznie.
- Wyłączenie w trakcie: zatrzymaj animator i opublikuj ostatni cel.
- duration<=0: opublikuj cel natychmiast, bez rejestracji w driverze.
- Zwykłe ukończenie kończy dokładnie na to; przerwany stary przebieg nie może
  później emitować finished ani nadpisać nowego celu.
- duration/easing/loops nie są nadpisywane przez Behavior. Domyślne loops=1.
  Zachowaj semantykę powtarzania animatora: loops=-1 nie kończy się samo.
  Nie wymuszaj loops=1 po cichu. duration<=0 pozostaje natychmiastowe.
- Ustal reguły zmian konfiguracji podczas przebiegu i zachowaj dotychczasowe
  działanie standalone number_animation, jeśli nie wymaga ono naprawy błędu.
- Jawne odłączenie Behavior od żywego celu: zatrzymaj animację, opublikuj ostatni
  cel, usuń interceptor, zachowaj binding.
- Zniszczenie celu/obiektu właściciela: anuluj bez publikacji i bez finished.
  Odróżnij teardown od jawnego odłączenia.

## 6. Animator i driver: konieczne poprawki

Aktualne pliki:
include/circle/number_animation.hpp, src/number_animation.cpp,
include/circle/animation_driver.hpp, src/animation_driver.cpp.

Zweryfikowane problemy:

- Domyślny konstruktor number_animation nie instaluje callbacków from/running,
  które są zakładane tylko przez konstruktor z targetem. set_target tego nie
  uzupełnia. Wspólna inicjalizacja jest konieczna dla uzgodnionego API.
- target_ jest surowym wskaźnikiem do property; trzeba obsłużyć destruction/move.
- start() ustawia running=true; nie restartuje już aktywnej animacji.
- from_set_ zależy od value_changed. Jawne from=0 przy domyślnym 0 nie wywoła
  sygnału. Behavior musi ustawić faktyczny start przebiegu w sposób niezależny
  od tego heurystycznego pola, np. wewnętrzną operacją restart(from,to).
- advance() zapisuje próbkę przez operator=. Dodaj kanał publikowania próbek,
  z którego Behavior może skorzystać bez operator= na publicznej property.
  Standalone number_animation(target) ma nadal działać.
- Driver iteruje bezpośrednio po vectorze. Callback może dodać animację,
  unieważnić iteratory, zatrzymać lub zniszczyć bieżącą animację.
- remove() pozostawia puste miejsce do ticka; sprawdź zatrzymywanie zegara i
  zwalnianie continuous rendering także po usunięciu ostatniej animacji.

Zalecane rozwiązania:

- Bezpieczna kolejka zmian/lista przebiegów lub snapshot z kontrolą generacji.
- Animacja dodana podczas ticka otrzymuje pierwszy advance najwcześniej w
  następnym ticku; usunięta/restartowana nie może dostać starego advance.
- Unikalność rejestracji: jedna instancja nie może dostać dwóch ticków na klatkę.
- Przebieg posiada numer generacji. Po zewnętrznym callbacku sprawdź, czy
  przebieg nadal jest aktualny, zanim wykonasz stop, finalny zapis lub finished.
- Sama tracking_ptr nie utrzymuje obiektu przy życiu. Numer generacji nie
  rozwiązuje zniszczenia this podczas callbacka. Stan pracy musi pozostać
  bezpieczny do powrotu callbacka albo nie wolno potem odczytywać zniszczonego
  obiektu; dopasuj rozwiązanie do rzeczywistej semantyki circle::ptr.
- Restart nie może generować finished poprzedniego przebiegu.
- Nie używaj sleep do testowania czasu.

## 7. Ownership i kolejność destrukcji

Behavior nie jest dzieckiem item. Potrzebny jest osobny magazyn kontrolerów
na obiekcie oraz połączenie z lifetime samej property.

Pola klasy pochodnej (np. item::width) giną przed destruktorem bazy object.
Jeśli object przechowuje Behavior, kontroler może przeżyć kontrolowaną property.
Nie wolno dopiero w ~object odczytywać jej wartości lub wywoływać detach na
martwym adresie. Sygnał before_destroyed musi wcześniej anulować animację
i unieważnić kanał publikacji.

Wyklucz cykle właścicielskie Behavior -> animator -> callback -> Behavior.
W czasie teardown nie emituj zmian publicznej geometrii. Zmiany z callbacków
mogą niszczyć właściciela; testuj to jawnie.

## 8. Gdzie zmieniać zależność

Circle pobiera jm4R/reactive-cpp#develop przez CPM w głównym CMakeLists.txt.
build/codex-debug/_deps/reactive-cpp-src to zaobserwowana kopia do ODCZYTU,
nie trwałe miejsce implementacji.

- Zlokalizuj właściwy checkout reactive-cpp i jego instrukcje AGENTS.md.
- Przygotuj zmiany oraz testy w źródłowym repozytorium.
- Do lokalnej integracji użyj obsługiwanego przez aktualny CPM override
  katalogu źródłowego. Sprawdź dokładną nazwę opcji zamiast ją zgadywać.
- Nie publikuj commitów ani nie aktualizuj zdalnej gałęzi w ramach tej pracy.
- Nie kończ zadania z fixem obecnym wyłącznie w cache builda.
- Raport końcowy ma wskazać oba repozytoria, sposób lokalnego podłączenia i
  co jest wymagane do odtworzenia buildu na czystym checkout.
- Jeśli źródła są poza dozwolonym obszarem zapisu, użyj normalnej procedury
  uprawnień. Nie zastępuj brakującej zależności niepoprawnym obserwatorem sygnału.

## 9. Kolejność pracy i kryteria etapów

### Etap A — kontrakt i testy reactive-cpp

1. Przeczytaj property.hpp, bind.hpp, observer.hpp, transaction.hpp oraz testy.
2. Wprowadź ogólny interceptor i bezpieczny kanał publikacji.
3. Zweryfikuj zwykłe zapisy, oba etapy providera, attach/detach i lifetime.
4. Wszystkie stare testy biblioteki muszą przechodzić.

### Etap B — number_animation i driver

1. Napraw wspólną inicjalizację.
2. Dodaj publikowanie próbek i jednoznaczne uruchomienie od from do to.
3. Napraw lifetime, bezpieczną iterację i restart/reentrancję.
4. Zweryfikuj dotychczasowe standalone animacje i łańcuchy finished.

### Etap C — Behavior i behavior_on

1. Dodaj kontroler, storage właściciela i podstawowy overload z referencją.
2. Zaimplementuj semantykę z sekcji 5, walidację i ownership.
3. Dodaj pliki do src/CMakeLists.txt i test/CMakeLists.txt.
4. Dopiero po przejściu testów rozważ overload ze wskaźnikiem do pola.

### Etap D — integracja, demo i dokumentacja

1. Dodaj demo do experiments: kliknięcie zmienia width oraz osobny przykład
   bindingu, którego cel zmienia się przed zakończeniem animacji.
2. Zachowaj istniejące dema i zmiany użytkownika.
3. Uzupełnij docs/architecture.md: API, lifetime, bindingi i ograniczenia.
4. Uruchom wymagane testy obu bibliotek i Circle oraz ASan/UBSan, jeśli dostępne.
5. W raporcie podaj wykonane sprawdzenia i ograniczenia; nie deklaruj zgodności
   z niezaimplementowanymi funkcjami QML.

## 10. Minimalna macierz testów akceptacyjnych

Testy deterministyczne z ręcznie sterowanym driverem, bez GUI i czekania.

- Start 100 -> 300: tuż po przypisaniu wartość pozostaje 100; po połowie
  czasu przy linear wynosi 200; na końcu dokładnie 300.
- Zależny binding nigdy nie obserwuje 300 przed odpowiednim końcem animacji.
- Binding źródłowy przeżywa wiele klatek i kolejne zakończone animacje.
- Bezpośrednie przypisanie usuwa binding, ale pozostawia Behavior.
- Podmiana bindingu zachowuje Behavior i animuje nowy wynik.
- Powtórzenie celu nie restartuje; nowy cel w trakcie używa aktualnej próbki.
- Cel równy bieżącej próbce zatrzymuje ruch do wcześniejszego celu.
- Wyłączenie, ponowne włączenie, duration=0 i duration<0.
- Jawne from=0 działa nawet po wcześniejszych przebiegach z innym startem.
- Konfiguracja animatora pozostaje zachowana; loops=2 i loops=-1 działają.
- Zewnętrzny zapis celu z callbacka klatki nie jest ignorowany.
- Nowy cel z callbacka końcowej klatki nie jest zatrzymany przez stary przebieg.
- Dwie jednoczesne animacje; callback uruchamia/zatrzymuje inną animację.
- Brak podwójnego advance po restartach.
- Zniszczenie targetu, właściciela lub Behavior w trakcie callbacka jest bezpieczne.
- Jawne odłączenie zachowuje binding i publikuje cel; teardown nie publikuje.
- Kopiowanie/przenoszenie property, invalidacja źródła i transaction.
- Drugie Behavior / zajęty animator są odrzucane bez uszkodzenia pierwszego.
- Driver poprawnie zatrzymuje zegar / oddaje continuous rendering.
- Regresja: property bez Behavior, width z implicit_width, number_animation
  używany bez Behavior oraz existing finished chains.

## 11. Poza pierwszym zakresem

ColorAnimation, interpolacja struktur/gradientów, sekwencje i grupy równoległe,
QML States/Transitions i ich priorytet, targetProperty.name, fabryki animatorów,
wrapper animated_value_provider, zmiany DSL oraz pełna zgodność inicjalizacji QML.

Nie rozszerzaj zakresu o te funkcje. Nie uznawaj natomiast lifetime, reentrancji
i zachowania bindingu za opcjonalne dodatki: stanowią kryteria poprawności.

## 12. Instrukcja przekazania modelowi wykonawczemu

"Zaimplementuj docs/behavior-implementation-plan.md etapami A–D.
Najpierw sprawdź aktualne źródła i instrukcje repozytoriów. Zachowaj API
behavior_on(property, animator); nie wprowadzaj fabryki ani wrappera bindingu.
Po każdym etapie uruchom odpowiednie testy. Nie zmieniaj kontraktu na obserwator
value_changed i cofanie wartości. Zgłoś konkretne rozbieżności aktualnego kodu
z planem. Zakończ działającą integracją oraz raportem zmian w obu bibliotekach."

Rekomendacja organizacyjna: etapy A/B wymagają szczególnie starannego przeglądu
ze względu na sygnały synchroniczne, destrukcję i reentrancję. Test samego obrazu
lub płynności demo nie wystarcza do ich zatwierdzenia.
