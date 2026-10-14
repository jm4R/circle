# Native substitutes for QML mechanisms

## States: explicit bindings

For the current Circle application model, QML State/PropertyChanges is treated
as syntax sugar over reactive properties. Do not introduce a state interpreter
just to select colors, assets, visibility, opacity or sizes. Express the desired
value for every case in one binding, with explicit priority for overlapping
conditions:

```cpp
circle::property<bool> live{true};
circle::property<bool> pressed{false};
circle::property<bool> hovered{false};

panel->visible = BIND_EQ(live);
panel->opacity = BIND((pressed, p), (hovered, h),
                      p ? 0.6f : (h ? 1.0f : 0.8f));
```

The source properties must outlive their bindings. Configure an
[existing Behavior](behavior.md) on a numeric target if its binding changes
should animate, or use [explicit animation groups](animations.md) for an
ordered operation. Popup/ListView native transitions remain available for their
specific entry/exit and delegate use cases.

No standalone State, PropertyChanges, AnchorChanges or state-matching Transition
engine is implemented in this delivery, by design. A binding computes the
current desired value; it does not reproduce Qt's automatic restoration of
overwritten bindings, transactional multi-property state application, anchor
rollback or wildcard transition matching. Geometry can usually be expressed
through numeric bindings; changes to anchor topology still need explicit native
anchor configuration rather than pretending they are ordinary value bindings.

## Translations: temporary application bindings

Circle does not yet implement `tr`/`qsTr`, translation catalogs or a library
language-selection service. A translation mechanism is planned for future work;
none is implemented in this delivery. Until then, application-owned bindings can
select translated strings and update them when the language changes:

```cpp
circle::property<std::string> language{"pl"};
label->text = BIND((language, lang),
                   lang == "pl" ? std::string{"Zapisz"}
                                : std::string{"Save"});
```

Keep the language property alive for as long as the text binding. For a larger
application, the binding can call its own dictionary lookup; include a reactive
catalog/revision dependency if dictionary contents may change without changing
the language. This is an application workaround, not a built-in translation
catalog API. Plurals, extraction tooling, locale formatting, fallback rules and
built-in control messages are not supplied by it. Built-in Circle button/menu
strings remain English until a library localization mechanism exists.
