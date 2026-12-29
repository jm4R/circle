# Circle — wygoda publicznego API i podobieństwo do QML

Analiza z 15 grudnia 2026 r. dla Circle `6de17a5` i reactive-cpp `10e9d7a`.
Obejmuje publiczne nagłówki, implementację wybranych mechanizmów, przykłady
aplikacji i dokumentację Qt Quick 6. Oceny kosztów są orientacyjne.
Przykłady oznaczone jako propozycje pokazują docelową składnię.

Najpierw warto zabezpieczyć operacje na drzewie elementów, czas życia modeli
i obliczenia reaktywne. W tych miejscach kod, który wygląda poprawnie i się
kompiluje, może doprowadzić do niespójnego stanu, odczytu zniszczonego obiektu
albo przepełnienia stosu. Najprostszym usprawnieniem codziennej pracy będzie
ujednolicenie właściwości `count`.

## Stan wdrożenia

Zmiany powstały na gałęzi `improve-api` i są już w `develop`, ale jeszcze nie
w `master`. Tabelę porównano z kodem 29 grudnia 2026 r.

Poniższa tabela aktualizuje pierwotną analizę. Opisy i przykłady w dalszych
sekcjach dokumentują stan wyjściowy oraz rozważane warianty.

| Punkt | Zaimplementowano | Pozostało |
|---|---|---|
| 1 | Spójne, obserwowalne `count`, rozmiary dzieci tylko do odczytu i ułamkowe `z` | — |
| 2 | `parent()` i `children()` zwracają stałe referencje. Rodzica zmienia się przez `add()`, `insert()` lub `insert_after()`. Uchwyty do zawartości sceny, nakładki, GroupBox i ToolBar są chronione przed podmianą. | Binding do właściwości rodzica trzeba ponownie zainstalować po zmianie rodzica. |
| 3 | `item::children_rect` obejmuje wszystkie bezpośrednie dzieci, również ukryte. Dotychczasowe wymiary dotyczą widocznych dzieci. | — |
| 4A | `make_binding` przyjmuje lambdy z capture, również przenoszalne bez kopiowania. `BIND` nadal generuje lambdę bez capture. | Warianty 4B i 4C pozostają eksperymentami. |
| 5 | `property::has_provider()` informuje o podłączonym źródle wartości. Cykle kotwic są wykrywane i zgłaszane. Niestabilne cykle bindingów są przerywane i zgłaszane z miejscem utworzenia bindingu, domyślnie tylko w debug. | Diagnostyka utraty bindingów. |
| 7 | `stack_layout` z `count`, `current_index`, wyborem strony i obliczaniem rozmiaru z podpowiedzi wszystkich stron. | Właściwości dołączone StackLayout i wyłączenie wypełnienia osi przez `Layout.fillWidth/Height`. |
| 8 | `combo_box::highlighted_index`, `highlighted(int)` i `text_at(int)`. | Role modelu, `find()`, `display_text`. |
| 9 | `slider::live` oraz `snap_mode`. Aby zachować przyciąganie podczas przeciągania, ustaw `slider::snap_always`. | — |
| 10 | Zaimplementowano. ListView i Repeater przyjmują `tracking_ptr` i odłączają się po zniszczeniu modelu. | — |

Punkty 6 i 11 pozostają otwarte.

## Proponowana kolejność prac

Kolejność i koszty pochodzą z pierwotnej analizy. Kolumna „Stan” podsumowuje
[tabelę wdrożenia](#stan-wdrożenia).

| Priorytet | Zadanie | Koszt | Stan |
|---|---|---|---|
| P0 | [Zabezpieczenie parent i children()](#2-drzewo-elementów) | Średni/duży | Gotowe |
| P0 | [Bezpieczny czas życia modeli](#10-czas-życia-modeli) | Średni | Gotowe |
| P0 | [Diagnostyka cykli bindingów](#5-diagnostyka-bindingów) | Duży | Gotowe |
| P1 | [Ujednolicenie count i właściwości pochodnych](#1-spójność-właściwości) | Mały | Gotowe |
| P1 | [children_rect i z typu unit](#3-geometria-dzieci) | Średni | Gotowe |
| P1 | [make_binding z capture](#4-ergonomia-bindingów) | Mały | Gotowe |
| P1 | [Slider.live i snap_mode](#9-slider) | Średni | Gotowe |
| P1 | [StackLayout](#7-stacklayout) | Średni | Częściowo |
| P2 | [Rozbudowa ComboBox](#8-combobox) | Średni/duży | Częściowo |
| P2 | [Ergonomia anchors](#6-anchors) | Średni | Otwarte |
| P2 | [Ujednolicenie obserwacji właściwości](#11-obserwacja-właściwości-i-sygnały) | Mały | Otwarte |
| Eksperyment | [Automatyczne wykrywanie zależności](#4-ergonomia-bindingów) | Duży | Otwarte |

## 1. Spójność właściwości

Po wprowadzeniu `readonly_property<T, Owner>` warto domknąć migrację
wartości pochodnych. W szczególności użytkownik powinien móc obserwować
liczbę elementów w taki sam sposób we wszystkich kontrolkach.

| Element | Obecne API | Propozycja |
|---|---|---|
| [list_view](../include/circle/list_view.hpp) | `readonly_property<int, ...> count` | Zachować |
| [container](../include/circle/controls/container.hpp) | `readonly_property<int, ...> count` | Zachować |
| [repeater](../include/circle/repeater.hpp) | `property<int> count` | `readonly_property<int, ...> count` |
| [combo_box](../include/circle/controls/combo_box.hpp) | `int count() const` | `readonly_property<int, ...> count` |
| [menu](../include/circle/controls/menu.hpp) | `int count() const` | `readonly_property<int, ...> count` |
| [item](../include/circle/item.hpp) | Zapisywalne `children_width`, `children_height` | Ograniczyć zapis do właściciela, rozważyć `children_rect` |
| [item](../include/circle/item.hpp) | `property<int> z` | `property<unit> z` |

Dziś przycisk zależny od liczby opcji w ComboBox musi obserwować cały model.

```cpp
button->enabled = BIND((combo->model, model), !model.empty());
```

Po zmianie można byłoby obserwować wyłącznie liczbę opcji.

```cpp
button->enabled = BIND((combo->count, count), count > 0);
```

Przy migracji z `count()` do `count` trzeba też zmienić wywołania w aplikacjach.
W Qt Quick 6.10.3 `Repeater.count` wynosi zero, gdy ustawiono model, ale
jeszcze nie przypisano delegata. Po przypisaniu delegata licznik odzwierciedla
rozmiar modelu. Circle zachowuje tę samą kolejność. Dostępność konkretnej
instancji można sprawdzić przez `item_at(index)`.

Qt definiuje `Item.z` jako `real`. Typ `unit` pozwoliłby umieścić element
pomiędzy warstwami 0 i 1. Warto przy tym sprawdzić sortowanie rodzeństwa
i kolejność trafień przy obsłudze wejścia.

Źródła Qt — [ComboBox](https://doc.qt.io/qt-6/qml-qtquick-controls-combobox.html#count-prop),
[Menu](https://doc.qt.io/qt-6/qml-qtquick-controls-menu.html#count-prop),
[Repeater](https://doc.qt.io/qt-6/qml-qtquick-repeater.html#count-prop),
[Item.z](https://doc.qt.io/qt-6/qml-qtquick-item.html#z-prop).

## 2. Drzewo elementów

**Wdrożono.** W aktualnym API poniższe bezpośrednie modyfikacje nie kompilują
się. Użyj `other_parent->add(child)`, a do odczytu `child->parent()`.
Szczegóły opisuje [przewodnik](user-guide.md#ownership-and-the-visual-tree).

### Stan przed zmianą

[Publiczny interfejs item](../include/circle/item.hpp) udostępnia pole
`item_ptr parent` i modyfikowalną referencję do wektora zwracanego przez
`children()`. Oba poniższe zapisy omijają część pracy wykonywanej przez
[mechanizmy dołączania i odłączania dzieci](../src/item.cpp).

```cpp
child->parent = other_parent;
parent->children().clear();
```

W efekcie rodzic i dziecko mogą inaczej opisywać tę samą relację.
Subskrypcje, geometria i przypisanie do sceny również mogą stać się nieaktualne.
W QML przypisanie do `parent` zmienia rodzica wizualnego.

| Wariant | Zalety i koszty |
|---|---|
| Specjalizowana właściwość `parent` | Zachowuje naturalny zapis `child->parent = other_parent`. Wymaga przeprowadzenia pełnego przepięcia przy każdym zapisie. |
| Odczyt `parent` i metoda `set_parent()` | Jawna operacja łatwiejsza do kontrolowania w C++. Zmienia składnię przypisania. |

W obu wariantach publiczne `children()` powinno udostępniać kolekcję do odczytu.
Zmiana rodzica wizualnego musi mieć jasno określone konsekwencje dla własności
obiektu. Circle rozróżnia dzieci utworzone przez `add<T>()` i istniejące obiekty
dołączone przez wskaźnik śledzący. Warto zachować to rozróżnienie.

Zobacz [własność i drzewo wizualne](user-guide.md#ownership-and-the-visual-tree)
oraz [Qt Item.parent](https://doc.qt.io/qt-6/qml-qtquick-item.html#parent-prop).

## 3. Geometria dzieci

[Obecne obliczenia](../src/item.cpp) wyznaczają maksymalną prawą i dolną
krawędź widocznych dzieci, zaczynając od zera. Dla jednego widocznego dziecka
o `x = -20` i `width = 100` wynik `children_width` to 80. Prostokąt obejmujący
dziecko zaczyna się w −20 i ma szerokość 100.

Proponowane API odpowiada grupie [Item.childrenRect](https://doc.qt.io/qt-6/qml-qtquick-item.html#childrenRect-prop)
i pozwala publikować cztery współrzędne w jednym powiadomieniu.

```cpp
readonly_property<rect, item> children_rect;
```

```cpp
obj.width = BIND((root->children_rect, bounds), bounds.width + 20);
```

Przed zastąpieniem obecnych pól trzeba sprawdzić, które miejsca w bibliotece
potrzebują zasięgu od początku układu współrzędnych, a które szerokości
prostokąta. Warto też ustalić zachowanie dla ukrytych dzieci i pustego rodzica.

## 4. Ergonomia bindingów

Obecna składnia jest krótka dla lokalnych właściwości. W komponentach
deklaratywnych dodatkowy koszt to powtarzanie nazw pól.

```cpp
width = BIND(height, height * 2);
obj.width = BIND((root->width, width), (root->padding, padding),
                 width - 2 * padding);
```

Odpowiednik drugiego wyrażenia w QML wygląda tak:

```qml
width: root.width - 2 * root.padding
```

W Circle `BIND(root, root.width / 2)` śledzi czas życia obiektu.
Odczyt pola wewnątrz wyrażenia nie rejestruje jego zmian. Aby obserwować
szerokość, należy podać ją jawnie jako zależność.

```cpp
obj.width = BIND((root->width, w), w / 2);
```

### A. Lambdy z capture w make_binding — rekomendacja

Proponuję rozszerzyć `make_binding` o przechowywanie obiektu wywoływalnego
przez wartość. Można zachować istniejące `BIND` z pustą listą capture,
konkretnymi typami parametrów i podpowiedziami IDE.

```cpp
obj.width = make_binding(
    [padding](unit width) { return width - 2 * padding; },
    root->width);
```

Tutaj lokalna liczba `padding` jest kopią z chwili utworzenia bindingu.
Przeliczenie wyzwala zmiana `root->width`. Jeśli padding również ma
wyzwalać przeliczenie, należy przekazać go jako obserwowaną właściwość.
Przy przechwyceniu referencji lub `this` za czas życia odpowiada autor lambdy.
Decyzję o dodatkowym makrze `CBIND` warto oprzeć na rzeczywistych użyciach.

### B. Operatory składające wyrażenia — wariant do rozważenia

```cpp
obj.width = bind(root->width) - 2 * bind(root->padding);
obj.visible = bind(root->count) > 0;
obj.enabled = bind(root->valid) && bind(root->connected);
```

Alternatywna krótka nazwa to `on(root->width)`. Jawny początek wyrażenia
pozwala zachować obecne znaczenie arytmetyki na zwykłych `property`.
Zyskujemy mniej powtórzeń i podpowiedzi IDE. Kosztem są szablony składające
wyrażenia, złożoność przeciążeń, czas kompilacji i czytelność diagnostyki.

### C. Automatyczne wykrywanie zależności — eksperyment

```cpp
obj.width = computed([root] {
    return root->expanded
        ? *root->expanded_width
        : *root->collapsed_width;
});
```

Podczas ewaluacji odczyty właściwości rejestrowałyby zależności. Po zmianie
`expanded` mechanizm powinien przełączyć obserwowaną gałąź. To wymaga
rozwiązania kwestii czasu życia, ponownej ewaluacji, cykli, kolejności
powiadomień i kosztu każdego odczytu. Warto ocenić to w osobnym prototypie.

## 5. Diagnostyka bindingów

Zwykłe przypisanie usuwa istniejący binding, zgodnie z zachowaniem QML.
W większym komponencie łatwo przeoczyć, gdzie do tego doszło.

```cpp
width = BIND(height, height * 2);
width = 100;
```

`detach()` i `set_current_value()` już istnieją. Przydałyby się także:

- `has_provider()` do sprawdzenia, czy właściwość ma źródło wartości.
  Osobne `has_binding()` ma sens, jeśli API rozróżni binding i inne providery.
- Opcjonalne raportowanie usuwania bindingów.
- `std::source_location` do wskazania miejsca utworzenia bindingu.
- Diagnostyka niestabilnych cykli, które dziś mogą przepełnić stos.

```cpp
a = BIND(b, b + 1);
b = BIND(a, a + 1);
```

Detekcja powinna uwzględniać zbieżne cykle, np. dwa wzajemne `BIND_EQ`,
które mogą się ustabilizować. Zobacz [protokół powiadomień](architecture.md#notification-and-binding-protocol)
i [decyzje projektowe](roadmap.md#foundations-and-unresolved-decisions).

## 6. Anchors

[Obecny interfejs](../include/circle/anchors.hpp) rozróżnia osie przez typy
wyliczeniowe i pozwala zapisać:

```cpp
obj.anchors.set_left(other, anchors::right);
obj.anchors.set_top(parent, anchors::top);
obj.anchors.left_margin = 10;
```

W QML linie kotwic są wartościami, które można przypisywać.

```qml
anchors.left: other.right
anchors.top: parent.top
anchors.leftMargin: 10
```

Pierwszy wariant dla Circle wymagałby metod udostępniających linie na `item`.

```cpp
obj.anchors.left = other->right();
obj.anchors.top = parent->top();
```

Drugi skupia operacje w obiekcie `anchors`.

```cpp
obj.anchors.left = other->anchors.right;
obj.anchors.top = parent->anchors.top;
```

Oba warianty wymagają rozwiązania kolizji z obecnymi nazwami enumów.
Chciałbym zachować sprawdzanie osi podczas kompilacji oraz zmierzyć wpływ
nowych pól na rozmiar każdego `item`. Obecne `anchors.fill(parent)`
i `anchors.center_in(parent)` warto zachować.

## 7. StackLayout

W [przykładzie kontrolek](../examples/controls/controls.cpp) kolejne strony
powtarzają binding widoczności zależny od `tabs->current_index`. W QML tę
logikę skupia [StackLayout](https://doc.qt.io/qt-6/qml-qtquick-layouts-stacklayout.html).

```qml
StackLayout {
    currentIndex: tabs.currentIndex
    GeneralPage {}
    NetworkPage {}
    SettingsPage {}
}
```

Proponowana składnia w Circle:

```cpp
CHILD(stack_layout, pages)
{
    anchors.fill(parent);
    obj.current_index = BIND_EQ(root->tabs->current_index);

    CHILD(general_page, general) {}
    CHILD(network_page, network) {}
    CHILD(settings_page, settings) {}
}
```

Layout powinien zarządzać widocznością i geometrią stron oraz wyznaczać
rozmiar implicit na podstawie największych wymiarów dzieci. Obecny
`stack_view` służy do nawigacji i zarządzania cyklem życia stron.
`StackLayout` jest już w [planie rozwoju](roadmap.md#current-gaps-at-a-glance).

## 8. ComboBox

[Obecna kontrolka](../include/circle/controls/combo_box.hpp) używa wektora
napisów. W aplikacjach często trzeba wyświetlać etykietę i przechowywać
osobny identyfikator lub wartość enum. W QML pomagają w tym `textRole`,
`valueRole` i `currentValue`.

Do rozważenia jest typowany adapter C++, który przyjmuje wskaźniki do pól.

```cpp
enum class quality { low, medium, high };

struct quality_option
{
    std::string label;
    quality value;
};

combo->set_model(qualities, &quality_option::label, &quality_option::value);
```

Do ustalenia pozostaje typ odczytu wybranej wartości i czas życia modelu.
Warto zachować typowanie C++ i unikać wprowadzania `std::any` wyłącznie
w celu odwzorowania QML-owego `var`.

Niezależnie od adaptera można wprowadzić `count`, `highlighted_index`,
`highlighted(int)`, `text_at(int)`, `find(...)` i `display_text`.
[Implementacja](../src/controls/combo_box.cpp) już przechowuje
`highlighted_index_`. Udostępnienie go jako obserwowalnej właściwości
pozwoli odróżnić podświetlenie opcji od zatwierdzenia wyboru.

Zobacz [Qt Quick ComboBox](https://doc.qt.io/qt-6/qml-qtquick-controls-combobox.html).

## 9. Slider

W [obecnej implementacji](../src/controls/slider.cpp) `set_from_local()`
wywołuje `snapped()`, więc dodatni `step_size` zaokrągla wartość podczas
przeciągania. Qt Quick oddziela krok od sposobu przyciągania i chwili
publikacji wartości.

```qml
Slider {
    stepSize: 10
    snapMode: Slider.SnapOnRelease
    live: false
}
```

Proponowane API z domyślnymi wartościami Qt:

```cpp
enum snap_mode_t
{
    no_snap,
    snap_always,
    snap_on_release
};

property<snap_mode_t> snap_mode{no_snap};
property<bool> live{true};
```

Przy migracji trzeba uwzględnić zmianę zachowania istniejących suwaków
z ustawionym krokiem. Aplikacje oczekujące ciągłego przyciągania powinny
móc wybrać `snap_always`.

Zobacz [Qt Quick Slider](https://doc.qt.io/qt-6/qml-qtquick-controls-slider.html).

## 10. Czas życia modeli

Wdrożone rozwiązanie, odtworzone błędy i rozważane rozwiązania opisuje
[analiza czasu życia obiektów w Circle i reactive-cpp](tracking-lifetime.md).

### Stan wyjściowy

[ListView](../include/circle/list_view.hpp) i [Repeater](../include/circle/repeater.hpp)
przechowywały surowy wskaźnik `list_model<T>* model_`. Przekazanie modelu
lokalnego mogło zostawić widok z wiszącym wskaźnikiem.

```cpp
void configure(list_view<std::string>& view)
{
    vector_model<std::string> model;
    view.set_model(model);
}
```

Oba widoki obserwują teraz model przez `tracking_ptr<list_model<T>>`.
Zniszczenie modelu zeruje `count` i usuwa delegatów. ListView dodatkowo
czyści `current_item` i ustawia `current_index` na `-1`. Zobacz
[zasady czasu życia modeli](user-guide.md#model-lifetime).

## 11. Obserwacja właściwości i sygnały

| Składnia | Kiedy callback jest wywoływany |
|---|---|
| `prop.connect(callback)`, `prop \|= callback` | Natychmiast i przy kolejnych zmianach |
| `prop.value_changed().connect(callback)`, `prop.value_changed() += callback` | Przy kolejnych zmianach |
| `button.clicked.connect(callback)`, `button.clicked += callback` | Po emisji sygnału |

Rozważyłbym `observe()` jako nazwę operacji dostarczającej również wartość
początkową. W dokumentacji warto konsekwentnie pokazywać jeden podstawowy
idiom dla każdego przypadku, zachowując istniejące operatory.

```cpp
prop.observe(callback);             // propozycja: od razu i po zmianach
prop.value_changed() += callback;   // tylko po zmianach
button.clicked += callback;         // po kliknięciu
```

## Co warto zachować

- `property<T>`, `readonly_property<T, Owner>` i wspólny `property_view<T>`.
- `BIND` z konkretnymi typami parametrów dla IDE oraz `BIND_EQ`.
- `signal<>` i składnię `+=`.
- Rozróżnienie własności przez `ptr<T>` i obserwacji przez `tracking_ptr<T>`.
- Makra `COMPONENT`, `BODY`, `CHILD`, `DECLARE` i `SLOT`.
- `obj.layout().fill_width` jako odpowiednik właściwości dołączonych.
- `anchors.fill()` i `anchors.center_in()`.
- Konwencję `snake_case` odwzorowującą Qt Quick oraz standard C++20.

## Materiały projektowe

- [Przewodnik użytkownika](user-guide.md)
- [Porównanie z QML i reguły zgodności API](qml-guide.md#api-compatibility-rules)
- [Architektura Circle](architecture.md)
- [Plan rozwoju](roadmap.md)
