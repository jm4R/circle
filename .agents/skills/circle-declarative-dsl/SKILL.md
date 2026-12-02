---
name: circle-declarative-dsl
description: Reference for Circle's QML-like declarative component macros in declarative.hpp — COMPONENT, DECLARE, BODY, CHILD, CHILDREN — used to define reusable, self-contained UI components in C++. Use this skill whenever you define a new reusable Circle component/widget, nest children declaratively inside one, bind a child property to a repeater model, or see/write code using COMPONENT(...)/BODY(...)/CHILD(...)/CHILDREN(...) macros — including debugging "use of undeclared identifier root/obj/parent/anchors" style errors inside one of these macro bodies.
---

# Circle declarative DSL

Use the project documentation as the source of truth. Read the linked sections
relevant to the task before changing this subsystem; do not duplicate their
architecture or API descriptions in this skill.

- [Macro usage, scope, inheritance and model examples](../../../docs/user-guide.md#declarative-dsl).
- [Declared-child lookup and macro implementation](../../../docs/architecture.md#declarative-macro-implementation).
