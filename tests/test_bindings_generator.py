"""Tests of the Runtime's bindings generator, in native/bindings, on definitions written here.

These need neither Blink's scripts nor a build. The build runs the generator over the Engine Release's whole Web IDL
database, and native/bindings/test/generator_test.py checks there that it refuses an unknown extended attribute with a
message that names it; tests/test_page_bindings.py checks what the bindings it writes do in the Page program.
"""

import dataclasses
import re
from pathlib import Path

import pytest
from bindings_generator import cpp_writer, extended_attributes
from bindings_generator.cpp_names import file_name, function_name, member_name
from bindings_generator.cpp_types import Site, TypeMapper, declared_type
from bindings_generator.cpp_writer import (
    ImplementedInterface,
    Keywords,
    ReflectionKind,
    checks_setter_arguments,
    condition_test,
    reflected_attribute,
    reflected_keywords,
    reflection_kind,
    write_bindings,
)
from bindings_generator.errors import UnhandledError
from bindings_generator.install_plan import Phase, Property, plan_interface
from bindings_generator.known_gaps import KnownGaps, default_tojson_attributes, has_default_tojson
from bindings_generator.listing import write_listing
from bindings_generator.model import (
    ALWAYS,
    Argument,
    Attribute,
    CollectionLike,
    Condition,
    Constant,
    Dictionary,
    DictionaryMember,
    ExposedConstruct,
    ExtendedAttributes,
    IdlType,
    Interface,
    Operation,
    OperationGroup,
    SpecialOperation,
    TypeKind,
)
from bindings_generator.runtime_features import read_features, write_features
from bindings_generator.table_writer import Construct, KnownGapContext, write_tables
from bindings_generator.type_tables import TypeTables
from bindings_generator.web_idl_reader import Definitions, condition_of, group_condition

BINDINGS = Path(__file__).resolve().parents[1] / "native" / "bindings"

BOOLEAN = IdlType(TypeKind.BOOLEAN, "boolean")
UNDEFINED = IdlType(TypeKind.UNDEFINED, "undefined")
STRING = IdlType(TypeKind.STRING, "DOMString")


def _extended(*keys: str) -> ExtendedAttributes:
    return ExtendedAttributes(tuple((key, ()) for key in keys))


def _attribute(name: str, *keys: str, condition: Condition = ALWAYS, readonly: bool = True) -> Attribute:
    return Attribute(name, BOOLEAN, readonly, False, _extended(*keys), condition)


def _operation(name: str, *keys: str, condition: Condition = ALWAYS, length: int = 0) -> OperationGroup:
    operation = Operation(name, (), UNDEFINED, False, _extended(*keys), condition)
    return OperationGroup(name, (operation,), False, length, _extended(*keys), condition)


def _interface(**members: object) -> Interface:
    interface = Interface(
        kind="interface",
        name="Thing",
        parent=None,
        tag=1,
        max_subclass_tag=1,
        exposure=(("Window", None),),
        condition=ALWAYS,
        extended_attributes=ExtendedAttributes(),
        attributes=(),
        constants=(),
        constructor_group=None,
        legacy_factory_functions=(),
        operation_groups=(),
        stringifier=None,
        collection=None,
        special_operations=(),
        legacy_window_aliases=(),
        exposed_constructs=(),
        unscopables=(),
    )
    return dataclasses.replace(interface, **members)  # pyright: ignore[reportArgumentType]


def _names(plan: list[Property]) -> list[str]:
    return [f"{property_.target}.{property_.name}" for property_ in plan]


def test_a_feature_that_chromes_content_layer_turns_on_is_stable() -> None:
    # Chrome's content layer copies a base::Feature of another name, on by default, into each, which the file of
    # features does not say.
    name = "LocalNetworkAccessPermissionPolicy"
    features = read_features([{"name": name, "status": "experimental", "base_feature": "none"}])

    assert [feature.stable for feature in features] == [True]


@pytest.mark.parametrize(
    ("name", "file", "function", "member"),
    [
        ("PopStateEvent", "pop_state_event", "PopStateEvent", "pop_state_event"),
        ("DOMException", "dom_exception", "DOMException", "dom_exception"),
        ("hasUAVisualTransition", "has_ua_visual_transition", "HasUAVisualTransition", "has_ua_visual_transition"),
        # Blink's tokens, which its patterns alone would split.
        ("HTMLOListElement", "html_olist_element", "HTMLOListElement", "html_olist_element"),
        ("innerHTML", "inner_html", "InnerHTML", "inner_html"),
    ],
)
def test_it_names_cpp_after_web_idl(name: str, file: str, function: str, member: str) -> None:
    assert (file_name(name), function_name(name), member_name(name)) == (file, function, member)


class _Exposure:
    """What condition_of() reads of Blink's web_idl.Exposure, which bind_gen counts as context dependent or not."""

    def __init__(self, *, coi_or_features: tuple[str, ...] = (), context_dependent: bool = False) -> None:
        self.only_in_coi_contexts = False
        self.only_in_coi_contexts_or_runtime_enabled_features = coi_or_features
        self.only_in_injection_mitigated_contexts = False
        self.only_in_isolated_contexts = False
        self.only_in_secure_contexts = False
        self.global_names_and_features: tuple[object, ...] = ()
        self.runtime_enabled_features: tuple[object, ...] = ()
        self.context_enabled_features: tuple[str, ...] = ()
        self._context_dependent = context_dependent

    def is_context_dependent(self, global_names: list[str] | None = None) -> bool:
        return self._context_dependent


class _Overload:
    def __init__(self, exposure: _Exposure) -> None:
        self.exposure = exposure


class _Group(list[_Overload]):
    def __init__(self, overloads: list[_Overload], exposure: _Exposure) -> None:
        super().__init__(overloads)
        self.exposure = exposure


def test_a_member_exposed_to_isolated_contexts_or_by_a_feature_is_installed_for_each_context() -> None:
    # Performance.measureUserAgentSpecificMemory(): bind_gen's is_context_dependent() leaves the attribute out, but
    # Chrome for Testing 157 gives it to an isolated window and not to a same-origin frame there that is not isolated,
    # even once the window made Performance's templates. So it goes in the per-context phase, not the templates.
    measure = condition_of(_Exposure(coi_or_features=("UnrestrictedMeasureUserAgentSpecificMemory",)), ["Window"])
    plain = condition_of(_Exposure(), ["Window"])
    group = group_condition(
        _Group(
            [_Overload(_Exposure(coi_or_features=("F",))), _Overload(_Exposure(coi_or_features=("G",)))], _Exposure()
        ),
        ["Window"],
    )

    assert measure.other == ("CrossOriginIsolatedOrRuntimeEnabled=UnrestrictedMeasureUserAgentSpecificMemory",)
    assert measure.context_dependent
    assert not plain.context_dependent
    assert len(group.alternatives) == 2
    assert group.context_dependent


def test_it_knows_every_extended_attribute_with_a_reason() -> None:
    assert all(reason for _, reason in extended_attributes.KNOWN.values())


def test_the_plan_puts_attributes_then_constants_then_operations() -> None:
    interface = _interface(
        attributes=(_attribute("b"), _attribute("a")),
        constants=(Constant("ONE", IdlType(TypeKind.INTEGER, "unsigned short"), 1, ExtendedAttributes(), ALWAYS),),
        operation_groups=(_operation("run"),),
    )

    assert _names(plan_interface(interface)) == [
        "prototype.@@toStringTag",
        "prototype.b",
        "prototype.a",
        "prototype.ONE",
        "interface.ONE",
        "prototype.run",
        "prototype.constructor",
    ]


def test_members_behind_a_feature_come_after_the_others_on_the_templates() -> None:
    feature = Condition(features=("Feature",))
    interface = _interface(
        attributes=(_attribute("gated", condition=feature), _attribute("always")),
        operation_groups=(_operation("later", condition=feature), _operation("now")),
    )

    plan = plan_interface(interface)

    assert _names(plan) == [
        "prototype.@@toStringTag",
        "prototype.always",
        "prototype.now",
        "prototype.gated",
        "prototype.later",
        "prototype.constructor",
    ]
    assert {property_.phase for property_ in plan} == {Phase.TEMPLATE}


def test_fast_calls_come_after_the_other_members_of_their_kind() -> None:
    interface = _interface(operation_groups=(_operation("fast", "NoAllocDirectCall"), _operation("slow")))

    assert _names(plan_interface(interface))[1:3] == ["prototype.slow", "prototype.fast"]


def test_writable_and_replaceable_attributes_have_setters() -> None:
    interface = _interface(attributes=(_attribute("open", readonly=False), _attribute("swap", "Replaceable")))

    setters = {property_.name: property_.setter for property_ in plan_interface(interface)}
    assert (setters["open"], setters["swap"]) == ("set open", "set swap")


def test_the_listing_names_each_member_with_what_it_is_behind() -> None:
    interface = _interface(
        attributes=(_attribute("gated", condition=Condition(features=("Feature",))),),
        constructor_group=_operation("constructor", length=1),
    )

    assert write_listing([interface]).splitlines() == [
        "interface Thing, exposed on Window",
        "  Thing.length = 1",
        "  Thing.prototype.@@toStringTag: value, not enumerable",
        "  Thing.prototype.gated: get [RuntimeEnabled=Feature]",
        "  Thing.prototype.constructor: value",
    ]


def test_stable_features_are_those_stable_on_windows_or_on_by_their_base_feature() -> None:
    features = read_features(
        [
            {"name": "Everywhere", "status": "stable"},
            {"name": "WindowsToo", "status": {"Android": "stable", "default": "stable", "Win": "stable"}},
            {"name": "NotWindows", "status": {"Android": "stable", "default": "experimental"}},
            {"name": "ByBaseFeature", "status": "experimental", "base_feature_status": "enabled"},
            {"name": "OnlyIfOverridden", "base_feature_status": "enabled", "copied_from_base_feature_if": "overridden"},
            {"name": "NoBaseFeature", "base_feature": "none", "base_feature_status": "enabled"},
            {"name": "Test", "status": "test", "depends_on": ["Everywhere"], "implied_by": ["NotWindows"]},
        ]
    )

    assert {feature.name: feature.stable for feature in features} == {
        "Everywhere": True,
        "WindowsToo": True,
        "NotWindows": False,
        "ByBaseFeature": True,
        "OnlyIfOverridden": False,
        "NoBaseFeature": False,
        "Test": False,
    }
    assert (features[-1].depends_on, features[-1].implied_by) == (("Everywhere",), ("NotWindows",))


@pytest.mark.parametrize(
    ("entry", "message"),
    [
        pytest.param({"name": "A", "status": "stable", "unheard": 1}, "does not handle the key unheard", id="key"),
        pytest.param({"name": "A", "depends_on": ["Missing"]}, "names Missing, which is not a feature", id="name"),
    ],
)
def test_it_refuses_a_feature_it_cannot_read(entry: dict[str, object], message: str) -> None:
    with pytest.raises(UnhandledError, match=message):
        read_features([entry])


def test_the_cpp_writer_refuses_a_type_it_cannot_convert_and_names_it() -> None:
    types = TypeMapper(frozenset({"Event"}), frozenset())

    with pytest.raises(UnhandledError, match=r"^argument x of Thing\.f: .* of type boolean\?$"):
        types.argument_type(IdlType(TypeKind.BOOLEAN, "boolean", nullable=True), "argument x of Thing.f")
    with pytest.raises(UnhandledError, match=r"of type boolean\?$"):
        types.return_type(IdlType(TypeKind.BOOLEAN, "boolean", nullable=True), "attribute Thing.on")


def test_64_bit_and_nullable_numbers_convert_with_null_for_null_and_undefined() -> None:
    # CookieInit's expires and maxAge.
    types = TypeMapper(frozenset({"Event"}), frozenset())
    nullable_double = IdlType(TypeKind.FLOATING_POINT, "double", nullable=True)
    nullable_long_long = IdlType(TypeKind.INTEGER, "long long", nullable=True)

    assert types.argument_type(IdlType(TypeKind.INTEGER, "long long"), "x") == "int64_t"
    assert types.argument_type(nullable_double, "x") == "std::optional<double>"
    assert types.argument_type(nullable_long_long, "x") == "std::optional<int64_t>"
    assert types.default_value(nullable_double, "null", "x") == "std::nullopt"
    converted = "\n".join(types.from_v8(nullable_long_long, "info[0]", "value", Site(fail="return;"), "x"))
    assert "if (!info[0]->IsNullOrUndefined()) {" in converted
    assert "FromV8Integer(isolate, info[0], &value_value)" in converted


def test_a_nullable_integer_returns_and_defaults_to_null() -> None:
    # IDBVersionChangeEvent's newVersion, and IDBVersionChangeEventInit's and IDBObjectStoreParameters' defaults.
    types = TypeMapper(frozenset({"Event"}), frozenset())
    nullable_version = IdlType(TypeKind.INTEGER, "unsigned long long", nullable=True)
    string = IdlType(TypeKind.STRING, "DOMString")
    strings = IdlType(TypeKind.SEQUENCE, "sequence", members=(string,))
    key_path = IdlType(TypeKind.UNION, "DOMString or sequence<DOMString>", nullable=True, members=(string, strings))

    assert types.return_type(nullable_version, "x") == "std::optional<uint64_t>"
    assert types.to_v8(nullable_version, "impl->NewVersion()") == "ToV8NullableInteger(isolate, impl->NewVersion())"
    assert types.default_value(nullable_version, "null", "x") == "std::nullopt"
    assert types.default_value(key_path, "null", "x") == "std::nullopt"
    assert "DOMStringOrDOMStringSequence" in types.used_unions


def test_a_nullable_frozen_array_of_elements_converts_as_none_for_null_and_undefined() -> None:
    # The setters of ARIA's relationship attributes, such as ariaControlsElements, as Blink's
    # IDLNullable<IDLArray<Element>> takes them.
    types = TypeMapper(frozenset({"Element"}), frozenset())
    elements = IdlType(
        TypeKind.FROZEN_ARRAY, "FrozenArray<Element>", nullable=True, members=(IdlType(TypeKind.INTERFACE, "Element"),)
    )

    assert types.argument_type(elements, "x") == "const std::optional<std::vector<mitto::Element*>>&"
    converted = "\n".join(types.from_v8(elements, "info[0]", "value", Site(fail="return;"), "x"))
    assert "if (!info[0]->IsNullOrUndefined()) {" in converted
    assert "IterateSequence(isolate, info[0], exception_state" in converted


def test_a_nullable_sequence_of_strings_is_none_for_null() -> None:
    # StartViewTransitionOptions' types, whose default is null too.
    types = TypeMapper(frozenset(), frozenset())
    strings = IdlType(
        TypeKind.SEQUENCE,
        "sequence<DOMString>",
        nullable=True,
        members=(IdlType(TypeKind.STRING, "DOMString"),),
    )

    assert types.argument_type(strings, "x") == "const std::optional<std::vector<std::u16string>>&"
    assert types.default_value(strings, "null", "x") == "std::nullopt"
    converted = "\n".join(types.from_v8(strings, "info[0]", "value", Site(fail="return;"), "x"))
    assert "if (!info[0]->IsNullOrUndefined()) {" in converted
    assert "IterateSequence(isolate, info[0], exception_state" in converted


def test_a_class_can_give_null_for_an_interface_without_a_class_whatever_the_idl_says() -> None:
    # Blink's classes give null for a type that the IDL does not make nullable, as Document's rootElement does.
    types = TypeMapper(frozenset({"Event"}), frozenset())

    assert types.return_type(IdlType(TypeKind.INTERFACE, "SVGSVGElement"), "x") == "bindings::ScriptWrappable*"
    assert types.return_type(IdlType(TypeKind.INTERFACE, "Event"), "x") == "mitto::Event*"


@pytest.mark.parametrize("pydeps", ["generate_bindings.pydeps", "test/generator_test.pydeps"])
def test_the_pydeps_name_every_module_of_the_generator(pydeps: str) -> None:
    # GN rebuilds the bindings when a file that a .pydeps names changes.
    path = BINDINGS / pydeps
    lines = [line for line in path.read_text(encoding="utf-8").splitlines() if not line.startswith("#")]
    named = {(path.parent / line).resolve() for line in lines if not line.startswith("../../")}
    modules = {module.resolve() for module in (BINDINGS / "bindings_generator").glob("*.py")}

    assert modules | {(BINDINGS / "generate_bindings.py").resolve()} <= named


def test_the_pydeps_of_the_features_name_what_their_script_imports() -> None:
    path = BINDINGS / "generate_runtime_features.pydeps"
    lines = [line for line in path.read_text(encoding="utf-8").splitlines() if not line.startswith("#")]
    named = {(path.parent / line).resolve() for line in lines if not line.startswith("../../")}
    package = BINDINGS / "bindings_generator"
    imported = {BINDINGS / "generate_runtime_features.py", package / "__init__.py"}
    for module in (BINDINGS / "generate_runtime_features.py", package / "runtime_features.py", package / "errors.py"):
        for name in re.findall(r"from bindings_generator\.(\w+) import", module.read_text(encoding="utf-8")):
            imported.add(package / f"{name}.py")

    assert named == {module.resolve() for module in imported}


def test_the_table_of_the_features_links_them_by_their_enumerators() -> None:
    features = read_features(
        [
            {"name": "A", "status": "stable"},
            {"name": "B", "status": "test", "depends_on": ["A"], "implied_by": ["C"]},
            {"name": "C", "status": {"Win": "stable", "default": "test"}},
        ]
    )

    files = write_features(features)

    assert "enum class RuntimeFeature : uint16_t {\n  kA,\n  kB,\n  kC,\n};" in files["runtime_features.h"]
    assert "kRuntimeFeatureCount = 3;" in files["runtime_features.h"]
    source = files["runtime_features.cc"]
    assert "constexpr RuntimeFeature kDependsOn1[] = {RuntimeFeature::kA};" in source
    assert "constexpr RuntimeFeature kImpliedBy1[] = {RuntimeFeature::kC};" in source
    assert '    {"A", true, {}, {}},' in source
    assert '    {"B", false, kDependsOn1, kImpliedBy1},' in source
    assert '    {"C", true, {}, {}},' in source


def test_interfaces_from_the_context_snapshot_install_their_featured_members_last() -> None:
    # Chrome's renderer takes Document's objects from its V8 context snapshot, and installs what is behind a feature
    # on them after what the context decides.
    in_the_context = Condition(other=("SecureContext",), context_dependent=True)
    members = {
        "attributes": (
            _attribute("plain"),
            _attribute("featured", condition=Condition(features=("F",))),
            _attribute("secure", condition=in_the_context),
        )
    }
    plan = plan_interface(_interface(name="Document", **members))
    other = plan_interface(_interface(**members))

    assert _names(plan)[1:] == [
        "prototype.plain",
        "prototype.constructor",
        "prototype.secure",
        "prototype.featured",
    ]
    assert _names(other)[1:] == ["prototype.plain", "prototype.featured", "prototype.constructor", "prototype.secure"]
    assert next(p for p in plan if p.name == "featured").phase is Phase.CONTEXT


def test_a_union_loses_the_interfaces_that_have_no_class() -> None:
    types = TypeMapper(frozenset({"Node"}), frozenset())
    trusted = IdlType(TypeKind.INTERFACE, "TrustedScript")
    string = IdlType(TypeKind.STRING, "DOMString")
    node = IdlType(TypeKind.INTERFACE, "Node")

    assert types.reduce(IdlType(TypeKind.UNION, "x", nullable=True, members=(string, trusted))) == dataclasses.replace(
        string, nullable=True
    )
    assert types.reduce(IdlType(TypeKind.UNION, "x", members=(node, string, trusted))).members == (node, string)
    assert not types.can_hold_a_value(IdlType(TypeKind.UNION, "x", members=(trusted,)))
    assert types.argument_type(IdlType(TypeKind.UNION, "x", members=(node, string, trusted)), "a") == (
        "const NodeOrDOMString&"
    )


def test_a_trusted_type_beside_a_string_gives_its_data_to_the_strings_conversion() -> None:
    # ParentNode's append(): (Node or DOMString or TrustedScript) keeps Node, and TrustedScript gives its data, as
    # Blink's union takes it.
    types = TypeMapper(frozenset({"Node", "TrustedHTML", "TrustedScript"}), frozenset())
    html = IdlType(TypeKind.INTERFACE, "TrustedHTML")
    script = IdlType(TypeKind.INTERFACE, "TrustedScript")
    string = IdlType(TypeKind.STRING, "DOMString", extended_attributes=_extended("LegacyNullToEmptyString"))
    node = IdlType(TypeKind.INTERFACE, "Node")
    nodes = IdlType(TypeKind.UNION, "y", members=(node, string, script))
    assert types.reduce(nodes).members == (node, string)
    assert types.trusted_members_beside_a_string(nodes) == ["TrustedScript"]
    # In a union nested in one with a string too, as Web IDL flattens it: one string, and each unwrap once.
    nested = IdlType(TypeKind.UNION, "w", members=(IdlType(TypeKind.UNION, "v", members=(html, script)), string))
    assert types.reduce(nested) == string
    nested_lines = "\n".join(types.from_v8(nested, "info[0]", "value", Site(fail="return;"), "a"))
    assert nested_lines.count("V8TrustedHTML::ToWrappable") == 1
    assert nested_lines.count("V8TrustedScript::ToWrappable") == 1
    # A trusted type with no string beside it stays, as an interface with a class does.
    assert types.trusted_members_beside_a_string(IdlType(TypeKind.UNION, "z", members=(node, html))) == []
    assert types.reduce(IdlType(TypeKind.UNION, "z", members=(node, html))).members == (node, html)


def test_a_sink_of_html_takes_the_string_or_the_trusted_htmls_data_and_which() -> None:
    # Element's innerHTML: (TrustedHTML or [LegacyNullToEmptyString] DOMString) converts to a bindings::TrustedString,
    # as Blink's sinks hold Trusted Types to a string but not to a TrustedHTML.
    types = TypeMapper(frozenset({"TrustedHTML", "TrustedScript"}), frozenset())
    html = IdlType(TypeKind.INTERFACE, "TrustedHTML")
    string = IdlType(TypeKind.STRING, "DOMString", extended_attributes=_extended("LegacyNullToEmptyString"))
    plain = IdlType(TypeKind.STRING, "DOMString")
    union = IdlType(TypeKind.UNION, "x", members=(html, string))

    assert types.argument_type(union, "a") == "const bindings::TrustedString&"
    assert types.value_type(union, "a") == "bindings::TrustedString"
    assert types.default_value(union, '""', "a") == 'bindings::TrustedString{.value = u""}'
    lines = "\n".join(types.from_v8(union, "info[0]", "value", Site(fail="return;"), "a"))
    assert lines.startswith("bindings::TrustedString value;\n")
    assert "if (mitto::TrustedHTML* const trusted = V8TrustedHTML::ToWrappable(isolate, info[0])) {" in lines
    assert lines.index("value.is_trusted = true;") < lines.index("FromV8StringNullToEmpty(isolate, info[0]")
    assert "  value.value = std::move(trusted_string" in lines
    assert "TrustedHTML" in types.used_interfaces
    # DOMParser's parseFromString((DOMString or TrustedHTML) str) converts the same.
    flipped = IdlType(TypeKind.UNION, "y", members=(plain, html))
    assert types.argument_type(flipped, "a") == "const bindings::TrustedString&"
    # Without TrustedHTML's class, the union converts as its string does.
    assert TypeMapper(frozenset({"TrustedScript"}), frozenset()).argument_type(union, "a") == "const std::u16string&"


def test_a_sink_of_scripts_or_urls_takes_the_string_or_the_trusted_types_data_and_which() -> None:
    # HTMLScriptElement's text, (TrustedScript or DOMString), and src, (TrustedScriptURL or USVString), convert as a sink
    # of HTML does, and say which trusted type came.
    types = TypeMapper(frozenset({"TrustedHTML", "TrustedScript", "TrustedScriptURL"}), frozenset())
    script = IdlType(TypeKind.INTERFACE, "TrustedScript")
    url = IdlType(TypeKind.INTERFACE, "TrustedScriptURL")
    text = IdlType(TypeKind.UNION, "x", members=(script, IdlType(TypeKind.STRING, "DOMString")))
    src = IdlType(TypeKind.UNION, "y", members=(url, IdlType(TypeKind.STRING, "USVString")))
    assert types.argument_type(text, "a") == "const bindings::TrustedString&"
    assert types.argument_type(src, "a") == "const bindings::TrustedString&"
    text_lines = "\n".join(types.from_v8(text, "info[0]", "value", Site(fail="return;"), "a"))
    assert "if (mitto::TrustedScript* const trusted = V8TrustedScript::ToWrappable(isolate, info[0])) {" in text_lines
    assert "  value.type = bindings::TrustedString::Type::kScript;" in text_lines
    src_lines = "\n".join(types.from_v8(src, "info[0]", "value", Site(fail="return;"), "a"))
    assert "  value.type = bindings::TrustedString::Type::kScriptURL;" in src_lines
    assert "FromV8USVString(isolate, info[0]" in src_lines or "USV" in src_lines
    # setAttribute()'s folded value, (TrustedHTML or TrustedScript or TrustedScriptURL or DOMString), tries each type
    # in turn.
    mixed = IdlType(
        TypeKind.UNION,
        "z",
        members=(IdlType(TypeKind.INTERFACE, "TrustedHTML"), script, url, IdlType(TypeKind.STRING, "DOMString")),
    )
    assert types.argument_type(mixed, "a") == "const bindings::TrustedString&"
    mixed_lines = "\n".join(types.from_v8(mixed, "info[1]", "value", Site(fail="return;"), "a"))
    assert mixed_lines.count("::ToWrappable(isolate, info[1])") == 3
    assert "} else if (mitto::TrustedScriptURL* const trusted" in mixed_lines
    # Each type's variable has a name of its own, as the chain's conditions share one scope.
    assert (
        len({line.split("* const ")[1].split(" ")[0] for line in mixed_lines.splitlines() if "* const " in line}) == 3
    )
    assert {"TrustedHTML", "TrustedScript", "TrustedScriptURL"} <= types.used_interfaces
    # Node's and HTMLScriptElement's textContent, (DOMString or TrustedScript)?, is null for null and undefined, and
    # otherwise converts as the union does.
    content = dataclasses.replace(text, nullable=True)
    assert types.argument_type(content, "a") == "const std::optional<bindings::TrustedString>&"
    content_lines = types.from_v8(content, "info[0]", "value", Site(fail="return;"), "a")
    assert content_lines[:2] == [
        "std::optional<bindings::TrustedString> value;",
        "if (!info[0]->IsNullOrUndefined()) {",
    ]
    assert any(line.endswith(".type = bindings::TrustedString::Type::kScript;") for line in content_lines)
    assert content_lines[-2].startswith("  value = std::move(trusted_string")
    assert content_lines[-1] == "}"
    # A union with any other member, such as (Node or DOMString or TrustedScript), still converts as its string does
    # after the trusted type gives its data.
    node = IdlType(TypeKind.INTERFACE, "Node")
    with_node = IdlType(TypeKind.UNION, "w", members=(node, IdlType(TypeKind.STRING, "DOMString"), script))
    assert TypeMapper(frozenset({"Node", "TrustedScript"}), frozenset()).trusted_string(with_node) is None


def test_an_overload_of_trusted_types_folds_into_the_one_of_a_string() -> None:
    # Element's setAttribute(name, DOMString value) and setAttribute(name, TrustedType value): one overload, whose
    # value converts as a trusted type beside a string does.
    string = IdlType(TypeKind.STRING, "DOMString")
    trusted_type = IdlType(
        TypeKind.UNION,
        "TrustedHTML or TrustedScript or TrustedScriptURL",
        members=tuple(
            IdlType(TypeKind.INTERFACE, name) for name in ("TrustedHTML", "TrustedScript", "TrustedScriptURL")
        ),
    )

    def overload(value: IdlType) -> Operation:
        arguments = (Argument("name", string, False, False, None), Argument("value", value, False, False, None))
        return Operation("setAttribute", arguments, UNDEFINED, False, ExtendedAttributes(), ALWAYS)

    folded = cpp_writer._fold_trusted_overloads([overload(string), overload(trusted_type)])  # pyright: ignore[reportPrivateUsage]

    assert len(folded) == 1
    value = folded[0].arguments[1].idl_type
    assert value.kind is TypeKind.UNION
    assert [member.name for member in value.members] == [
        "TrustedHTML",
        "TrustedScript",
        "TrustedScriptURL",
        "DOMString",
    ]
    types = TypeMapper(frozenset({"TrustedHTML", "TrustedScript", "TrustedScriptURL"}), frozenset())
    assert types.argument_type(value, "a") == "const bindings::TrustedString&"
    assert types.trusted_string(value) is not None
    # Overloads that differ elsewhere too stay apart.
    other = Operation(
        "setAttribute",
        (Argument("value", trusted_type, False, False, None),),
        UNDEFINED,
        False,
        ExtendedAttributes(),
        ALWAYS,
    )
    assert len(cpp_writer._fold_trusted_overloads([overload(string), other])) == 2  # pyright: ignore[reportPrivateUsage]


def test_a_union_converts_a_number_to_its_floating_point_member() -> None:
    types = TypeMapper(frozenset(), frozenset({"Options"}))
    string = IdlType(TypeKind.STRING, "DOMString")
    number = IdlType(TypeKind.FLOATING_POINT, "double")
    union = IdlType(TypeKind.UNION, "x", members=(string, number))

    assert types.argument_type(union, "a") == "const DOMStringOrDouble&"
    assert types.union_alternative(number) == "double"
    header, source = cpp_writer._write_union("DOMStringOrDouble", union, types)  # pyright: ignore[reportPrivateUsage]
    text = "\n".join(source)

    assert "using DOMStringOrDouble = std::variant<std::u16string, double>;" in header
    # A Number converts as the member's own type, with its check of finite values, before anything is a string.
    assert text.index("if (value->IsNumber()) {") < text.index("FromV8String(isolate, value, &string)")
    assert 'FromV8Double(isolate, value, true, "double", &number_double)' in text
    unrestricted = IdlType(TypeKind.UNION, "y", members=(IdlType(TypeKind.FLOATING_POINT, "unrestricted double"),))
    assert types.argument_type(dataclasses.replace(unrestricted, members=(*unrestricted.members, string)), "b") == (
        "const UnrestrictedDoubleOrDOMString&"
    )


def test_a_union_converts_a_number_and_what_no_other_member_takes_to_its_integer_member() -> None:
    # NotificationOptions' vibrate: (unsigned long or sequence<unsigned long>).
    types = TypeMapper(frozenset(), frozenset())
    integer = IdlType(TypeKind.INTEGER, "unsigned long")
    sequence = IdlType(TypeKind.SEQUENCE, "sequence<unsigned long>", members=(integer,))
    union = IdlType(TypeKind.UNION, "(unsigned long or sequence<unsigned long>)", members=(integer, sequence))

    assert types.value_type(union, "a") == "UnsignedLongOrUnsignedLongSequence"
    assert types.union_alternative(integer) == "uint32_t"
    header, source = cpp_writer._write_union("UnsignedLongOrUnsignedLongSequence", union, types)  # pyright: ignore[reportPrivateUsage]
    text = "\n".join(source)

    assert "using UnsignedLongOrUnsignedLongSequence = std::variant<uint32_t, std::vector<uint32_t>>;" in header
    # An object with an @@iterator is the sequence; a Number, and then anything else, converts as the integer does.
    assert text.index("GetIteratorMethod(") < text.index("if (value->IsNumber()) {")
    assert text.count("FromV8Integer(isolate, value, &number)") == 2
    # Web IDL's union has one numeric type at most.
    with pytest.raises(UnhandledError, match="a union"):
        types.value_type(dataclasses.replace(union, members=(integer, IdlType(TypeKind.FLOATING_POINT, "double"))), "b")


def test_a_union_takes_an_array_by_its_indices_before_any_iterator() -> None:
    # bind_gen's union.py: an array goes to the sequence member read by index, so an array whose @@iterator is not
    # callable still converts, as `new Notification('t', {vibrate: pattern})` does in Chrome.
    types = TypeMapper(frozenset(), frozenset())
    integer = IdlType(TypeKind.INTEGER, "unsigned long")
    sequence = IdlType(TypeKind.SEQUENCE, "sequence<unsigned long>", members=(integer,))
    union = IdlType(TypeKind.UNION, "(unsigned long or sequence<unsigned long>)", members=(integer, sequence))

    _, source = cpp_writer._write_union("UnsignedLongOrUnsignedLongSequence", union, types)  # pyright: ignore[reportPrivateUsage]
    text = "\n".join(source)

    assert text.index("if (value->IsArray()) {") < text.index("GetIteratorMethod(")
    assert (
        "IterateSequence(isolate, value, exception_state, SequenceCapacity(IdlTypeKind::kUnsignedLong, false)," in text
    )
    assert text.count("items.push_back(std::move(element));") == 2


def test_a_union_takes_a_callable_object_as_its_callback_function() -> None:
    # Observable's subscribe(): (ObserverCallback or Observer), where bind_gen's union.py takes a function as the
    # callback, and undefined, null and any other object as the dictionary.
    types = TypeMapper(frozenset(), frozenset({"Observer"}))
    callback = IdlType(TypeKind.CALLBACK_FUNCTION, "ObserverCallback")
    dictionary = IdlType(TypeKind.DICTIONARY, "Observer")
    union = IdlType(TypeKind.UNION, "(ObserverCallback or Observer)", members=(callback, dictionary))

    assert types.argument_type(union, "a") == "const ObserverCallbackOrObserver&"
    assert types.union_alternative(callback) == "v8::Local<v8::Function>"
    assert types.default_value(union, "{}", "a") == "ObserverCallbackOrObserver(Observer())"
    header, source = cpp_writer._write_union("ObserverCallbackOrObserver", union, types)  # pyright: ignore[reportPrivateUsage]
    text = "\n".join(source)

    assert "using ObserverCallbackOrObserver = std::variant<v8::Local<v8::Function>, Observer>;" in header
    assert (
        text.index("if (value->IsNullOrUndefined()) {")
        < text.index("if (value->IsFunction()) {")
        < text.index("if (value->IsObject()) {")
    )
    assert "*result = value.As<v8::Function>();" in text
    # Two callback functions are not distinguishable, so a union has one at most.
    with pytest.raises(UnhandledError, match="a union"):
        types.value_type(dataclasses.replace(union, members=(callback, callback)), "b")
    # An empty dictionary is the default only of a union with a dictionary.
    scalars = (IdlType(TypeKind.STRING, "DOMString"), IdlType(TypeKind.BOOLEAN, "boolean"))
    with pytest.raises(UnhandledError, match="default value"):
        types.default_value(dataclasses.replace(union, members=scalars), "{}", "c")


def test_a_union_takes_any_object_as_it_is() -> None:
    # WebCrypto's AlgorithmIdentifier, (object or DOMString): a String object is an object there, not a string.
    types = TypeMapper(frozenset({"CryptoKey"}), frozenset({"Algorithm"}))
    any_object = IdlType(TypeKind.OBJECT, "object")
    union = IdlType(TypeKind.UNION, "(object or DOMString)", members=(any_object, STRING))

    assert types.argument_type(union, "a") == "const ObjectOrDOMString&"
    assert types.value_type(union, "a") == "ObjectOrDOMString"
    assert types.union_alternative(any_object) == "v8::Local<v8::Object>"
    header, source = cpp_writer._write_union("ObjectOrDOMString", union, types)  # pyright: ignore[reportPrivateUsage]
    text = "\n".join(source)

    assert "using ObjectOrDOMString = std::variant<v8::Local<v8::Object>, std::u16string>;" in header
    assert text.index("*result = value.As<v8::Object>();") < text.index("FromV8String(isolate, value, &string)")
    with pytest.raises(UnhandledError, match="a union"):
        types.value_type(dataclasses.replace(union, members=(any_object, any_object)), "b")


@pytest.mark.parametrize(
    "other",
    [
        IdlType(TypeKind.BUFFER_SOURCE, "ArrayBuffer"),
        IdlType(TypeKind.CALLBACK_FUNCTION, "Callback"),
        IdlType(TypeKind.DICTIONARY, "Algorithm"),
        IdlType(TypeKind.INTERFACE, "CryptoKey"),
        IdlType(TypeKind.RECORD, "record<DOMString, DOMString>", members=(STRING, STRING)),
        IdlType(TypeKind.SEQUENCE, "sequence<DOMString>", members=(STRING,)),
    ],
    ids=lambda other: other.name,
)
def test_a_union_refuses_any_object_beside_another_type_of_objects(other: IdlType) -> None:
    # Web IDL cannot tell `object` apart from a type whose values are objects, each of which a string may stand beside.
    types = TypeMapper(frozenset({"CryptoKey"}), frozenset({"Algorithm"}))
    beside_a_string = IdlType(TypeKind.UNION, "(x or DOMString)", members=(other, STRING))
    beside_any_object = dataclasses.replace(beside_a_string, members=(IdlType(TypeKind.OBJECT, "object"), other))

    types.value_type(beside_a_string, "a")
    with pytest.raises(UnhandledError, match="a union"):
        types.value_type(beside_any_object, "b")


def test_a_sequence_names_the_kind_of_its_items_for_blinks_capacity() -> None:
    # CreateIDLSequenceFromV8ArraySlow() refuses an array longer than its Vector of items holds, whose size the
    # Page works out from the item's IdlTypeKind and whether it is nullable.
    types = TypeMapper(frozenset({"Node"}), frozenset())
    node = IdlType(TypeKind.INTERFACE, "Node")
    string = IdlType(TypeKind.STRING, "DOMString", nullable=True)

    assert types.sequence_capacity(node, "a") == "SequenceCapacity(IdlTypeKind::kInterface, false)"
    assert types.sequence_capacity(string, "a") == "SequenceCapacity(IdlTypeKind::kDOMString, true)"
    lines = types.from_v8(
        IdlType(TypeKind.SEQUENCE, "sequence<Node>", members=(node,)), "value", "nodes", Site(fail="return;"), "a"
    )
    assert "SequenceCapacity(IdlTypeKind::kInterface, false)," in "\n".join(lines)


def test_a_dictionary_with_a_required_member_takes_no_undefined_or_null() -> None:
    # QueuingStrategyInit's highWaterMark: Chrome's "The provided value is not of type 'QueuingStrategyInit'." for
    # new CountQueuingStrategy(undefined), as bind_gen's conversion of a dictionary with a required member has it.
    types = TypeMapper(frozenset(), frozenset())
    required = DictionaryMember(
        "highWaterMark",
        IdlType(TypeKind.FLOATING_POINT, "unrestricted double"),
        True,
        None,
        ExtendedAttributes(),
        ALWAYS,
    )
    dictionary = Dictionary("Init", None, (required,), ExtendedAttributes())

    _, required_source = cpp_writer._write_dictionary(dictionary, types, has_required=True)  # pyright: ignore[reportPrivateUsage]
    _, optional_source = cpp_writer._write_dictionary(dictionary, types)  # pyright: ignore[reportPrivateUsage]

    assert "value->IsNullOrUndefined()" not in "\n".join(required_source)
    assert "value->IsNullOrUndefined()" in "\n".join(optional_source)


def test_a_union_converts_a_string_to_its_enumeration_member() -> None:
    # Sanitizer's constructor: (SanitizerConfig or SanitizerPresets), whose enumeration Web IDL counts as a string type.
    types = TypeMapper(frozenset(), frozenset({"SanitizerConfig"}), {"SanitizerPresets": ("default",)})
    dictionary = IdlType(TypeKind.DICTIONARY, "SanitizerConfig")
    enumeration = IdlType(TypeKind.ENUMERATION, "SanitizerPresets")
    union = IdlType(TypeKind.UNION, "(SanitizerConfig or SanitizerPresets)", members=(dictionary, enumeration))

    assert types.argument_type(union, "a") == "const SanitizerConfigOrSanitizerPresets&"
    assert types.union_alternative(enumeration) == "std::u16string"
    header, source = cpp_writer._write_union("SanitizerConfigOrSanitizerPresets", union, types)  # pyright: ignore[reportPrivateUsage]
    text = "\n".join(source)

    assert "using SanitizerConfigOrSanitizerPresets = std::variant<SanitizerConfig, std::u16string>;" in header
    # An object is the dictionary; anything else converts to the enumeration, with the TypeError that names it.
    assert text.index("if (value->IsObject()) {") < text.index("FromV8Enumeration(")
    assert 'static constexpr std::u16string_view kEnumerationValues[] = {u"default"};' in text
    assert 'FromV8Enumeration(isolate, value, kEnumerationValues, "SanitizerPresets", &string)' in text
    # One string type at most: a string and an enumeration are not distinguishable.
    string = IdlType(TypeKind.STRING, "DOMString")
    with pytest.raises(UnhandledError, match="a union"):
        types.value_type(dataclasses.replace(union, members=(string, enumeration)), "b")


def test_a_union_with_an_enumeration_takes_one_of_its_strings_for_its_default() -> None:
    # SetHTMLOptions' sanitizer = "default".
    types = TypeMapper(frozenset(), frozenset({"SanitizerConfig"}), {"SanitizerPresets": ("default",)})
    union = IdlType(
        TypeKind.UNION,
        "(SanitizerConfig or SanitizerPresets)",
        members=(IdlType(TypeKind.DICTIONARY, "SanitizerConfig"), IdlType(TypeKind.ENUMERATION, "SanitizerPresets")),
    )

    assert types.default_value(union, '"default"', "a") == (
        'SanitizerConfigOrSanitizerPresets(std::u16string(u"default"))'
    )
    with pytest.raises(UnhandledError, match="the default"):
        types.default_value(union, '"bogus"', "b")


def test_a_dictionary_member_is_named_after_its_implemented_as() -> None:
    # SanitizerElementNamespace's [ImplementedAs=namespaceURI] DOMString? _namespace, whose name is a C++ keyword.
    types = TypeMapper(frozenset(), frozenset())
    member = DictionaryMember(
        "namespace",
        IdlType(TypeKind.STRING, "DOMString", nullable=True),
        False,
        '"http://www.w3.org/1999/xhtml"',
        ExtendedAttributes((("ImplementedAs", ("namespaceURI",)),)),
        ALWAYS,
    )
    dictionary = Dictionary("SanitizerElementNamespace", None, (member,), ExtendedAttributes())

    header, source = cpp_writer._write_dictionary(dictionary, types)  # pyright: ignore[reportPrivateUsage]

    assert 'std::optional<std::u16string> namespace_uri = u"http://www.w3.org/1999/xhtml";' in "\n".join(header)
    assert "dictionary->namespace_uri" in "\n".join(source)
    # A page still writes the member's own name.
    assert '"namespace"' in "\n".join(source)


def test_a_buffer_source_in_a_dictionary_converts_as_blinks_union_of_a_buffer_and_a_view() -> None:
    # WebAuthn's challenge: BufferSource, which a dictionary member holds as the union it is.
    types = TypeMapper(frozenset(), frozenset())
    buffer = IdlType(TypeKind.BUFFER_SOURCE, "ArrayBuffer")
    view = IdlType(TypeKind.BUFFER_SOURCE, "ArrayBufferView")
    union = IdlType(TypeKind.UNION, "(ArrayBuffer or ArrayBufferView)", members=(buffer, view))

    assert types.value_type(union, "a") == "ArrayBufferOrArrayBufferView"
    header, source = cpp_writer._write_union("ArrayBufferOrArrayBufferView", union, types)  # pyright: ignore[reportPrivateUsage]
    text = "\n".join(source)

    assert (
        "using ArrayBufferOrArrayBufferView = std::variant<v8::Local<v8::ArrayBuffer>, v8::Local<v8::ArrayBufferView>>;"
        in header
    )
    # bind_gen's union.py hands a SharedArrayBuffer to the ArrayBuffer member, whose conversion refuses it, and tries the
    # view next; anything else is not of the union.
    assert text.index("value->IsArrayBuffer() || value->IsSharedArrayBuffer()") < text.index(
        "value->IsArrayBufferView()"
    )
    assert "FromV8ArrayBufferMember(value, exception_state, &buffer_source)" in text
    assert "FromV8ArrayBufferViewMember(value, exception_state, &buffer_source)" in text
    assert 'ExceptionMessages::ValueNotOfType("(ArrayBuffer or ArrayBufferView)")' in text
    # Only BufferSource's members: a typed array of its own is not one the union takes.
    with pytest.raises(UnhandledError, match="a union"):
        types.value_type(dataclasses.replace(union, members=(IdlType(TypeKind.BUFFER_SOURCE, "Uint8Array"), view)), "b")


def test_a_union_with_a_boolean_takes_a_boolean_default() -> None:
    # Document.importNode()'s optional (boolean or ImportNodeOptions) options = false.
    union = IdlType(
        TypeKind.UNION,
        "boolean or ImportNodeOptions",
        members=(BOOLEAN, IdlType(TypeKind.DICTIONARY, "ImportNodeOptions")),
    )
    types = TypeMapper(frozenset(), frozenset({"ImportNodeOptions"}), {})

    assert types.default_value(union, "false", "a") == "BooleanOrImportNodeOptions(false)"


def test_the_cpp_types_of_url_search_params() -> None:
    # Its constructor's optional (sequence<sequence<USVString>> or record<USVString, USVString> or USVString)
    # init = "", and getAll()'s sequence<USVString>.
    string = IdlType(TypeKind.STRING, "USVString")
    pairs = IdlType(
        TypeKind.SEQUENCE,
        "sequence<sequence<USVString>>",
        members=(IdlType(TypeKind.SEQUENCE, "sequence<USVString>", members=(string,)),),
    )
    record = IdlType(TypeKind.RECORD, "record<USVString, USVString>", members=(string, string))
    union = IdlType(TypeKind.UNION, "x", members=(pairs, record, string))
    types = TypeMapper(frozenset(), frozenset(), {})

    assert (
        types.default_value(union, '""', "a")
        == 'USVStringSequenceSequenceOrUSVStringUSVStringRecordOrUSVString(std::u16string(u""))'
    )
    with pytest.raises(UnhandledError, match="default value"):
        types.default_value(dataclasses.replace(union, members=(pairs, record)), '""', "b")
    values = IdlType(TypeKind.SEQUENCE, "sequence<USVString>", members=(string,))
    assert types.return_type(values, "c") == "std::vector<std::u16string>"
    assert types.to_v8(values, "x") == "ToV8StringArray(isolate, x)"


def test_a_sequence_takes_an_empty_list_for_its_default() -> None:
    # OTPCredentialRequestOptions' transports.
    types = TypeMapper(frozenset(), frozenset(), {"OTPCredentialTransportType": ("sms",)})
    transports = IdlType(
        TypeKind.SEQUENCE,
        "sequence<OTPCredentialTransportType>",
        members=(IdlType(TypeKind.ENUMERATION, "OTPCredentialTransportType"),),
    )

    assert types.default_value(transports, "[]", "a") == "{}"
    with pytest.raises(UnhandledError, match="default value"):
        types.default_value(dataclasses.replace(transports, nullable=True), "[]", "b")


_TYPES_BY_NAME = {
    "DOMString": IdlType(TypeKind.STRING, "DOMString"),
    "DOMString?": IdlType(TypeKind.STRING, "DOMString", nullable=True),
    "USVString": IdlType(TypeKind.STRING, "USVString"),
    "boolean": BOOLEAN,
    "long": IdlType(TypeKind.INTEGER, "long"),
    "unsigned long": IdlType(TypeKind.INTEGER, "unsigned long"),
    "unsigned short": IdlType(TypeKind.INTEGER, "unsigned short"),
    "double": IdlType(TypeKind.FLOATING_POINT, "double"),
    "Element?": IdlType(TypeKind.INTERFACE, "Element", nullable=True),
    "[LegacyNullToEmptyString] DOMString": IdlType(
        TypeKind.STRING, "DOMString", extended_attributes=_extended("LegacyNullToEmptyString")
    ),
    "[Clamp] unsigned long": IdlType(TypeKind.INTEGER, "unsigned long", extended_attributes=_extended("Clamp")),
}


@pytest.mark.parametrize(
    ("keys", "type_name", "expected", "kind"),
    [
        ((("Reflect", ()),), "DOMString", "accesskey", ReflectionKind.STRING),
        ((("Reflect", ("http_equiv",)),), "DOMString", "http-equiv", ReflectionKind.STRING),
        ((("Reflect", ()),), "USVString", "accesskey", ReflectionKind.STRING),
        ((("Reflect", ()),), "[LegacyNullToEmptyString] DOMString", "accesskey", ReflectionKind.STRING),
        ((("Reflect", ("aria_label",)),), "DOMString?", "aria-label", ReflectionKind.NULLABLE_STRING),
        ((("Reflect", ()),), "boolean", "accesskey", ReflectionKind.BOOLEAN),
        ((("Reflect", ()),), "long", "accesskey", ReflectionKind.INTEGER),
        ((("Reflect", ()),), "unsigned long", "accesskey", ReflectionKind.UNSIGNED_INTEGER),
        ((("Reflect", ()), ("URL", ())), "DOMString", "accesskey", ReflectionKind.URL),
        ((("Reflect", ()), ("ReflectOnly", ("a",))), "DOMString", "accesskey", ReflectionKind.KEYWORDS),
        ((("Reflect", ()), ("ReflectOnly", ("a",))), "DOMString?", "accesskey", ReflectionKind.NULLABLE_KEYWORDS),
        ((("Reflect", ()), ("ReflectMissing", ("a",))), "DOMString", None, None),
        ((("Reflect", ()), ("ReflectOnly", ("a",))), "boolean", None, None),
        ((("Reflect", ()), ("URL", ())), "DOMString?", None, None),
        ((("Reflect", ()),), "unsigned short", None, None),
        ((("Reflect", ()),), "Element?", None, None),
        ((("Reflect", ()),), "[Clamp] unsigned long", None, None),
        ((), "DOMString", None, None),
    ],
)
def test_the_writer_reflects_strings_booleans_numbers_and_urls_itself(
    keys: tuple[tuple[str, tuple[str, ...]], ...], type_name: str, expected: str | None, kind: ReflectionKind | None
) -> None:
    # bind_gen's _make_reflect_accessor_func_name(): an Element and other types stay with the class.
    idl_type = _TYPES_BY_NAME[type_name]
    attribute = Attribute("accessKey", idl_type, False, False, ExtendedAttributes(keys), ALWAYS)

    assert (reflected_attribute(attribute), reflection_kind(attribute)) == (expected, kind)


@pytest.mark.parametrize(
    ("keys", "type_name", "of_element", "expected"),
    [
        ((("CEReactions", ()), ("Reflect", ())), "DOMString", True, True),
        ((("CEReactions", ()), ("Reflect", ("aria_label",)), ("MeasureAs", ("x",))), "DOMString?", True, True),
        ((("CEReactions", ()), ("Reflect", ())), "boolean", True, True),
        ((("CEReactions", ()), ("Reflect", ())), "[LegacyNullToEmptyString] DOMString", True, True),
        ((("CEReactions", ()), ("Reflect", ()), ("ReflectOnly", ("a",))), "DOMString", True, True),
        ((("CEReactions", ()), ("Reflect", ()), ("URL", ())), "USVString", True, False),
        ((("CEReactions", ()), ("Reflect", ())), "long", True, False),
        ((("Reflect", ()),), "DOMString", True, False),
        ((("CEReactions", ()), ("Reflect", ()), ("Replaceable", ())), "DOMString", True, False),
        ((("CEReactions", ()), ("Reflect", ())), "DOMString", False, False),
    ],
)
def test_a_shared_reflected_setter_checks_its_argument(
    keys: tuple[tuple[str, tuple[str, ...]], ...], type_name: str, of_element: bool, expected: bool
) -> None:
    # bind_gen's optimize_element_cereactions_reflect() and PerformAttributeSetCEReactionsReflect().
    attribute = Attribute("name", _TYPES_BY_NAME[type_name], False, False, ExtendedAttributes(keys), ALWAYS)

    assert checks_setter_arguments(attribute, of_element) is expected


def test_the_cpp_types_of_what_permissions_and_geolocation_take() -> None:
    types = TypeMapper(frozenset(), frozenset())
    descriptor = IdlType(TypeKind.OBJECT, "object")
    timeout = IdlType(TypeKind.INTEGER, "unsigned long", extended_attributes=ExtendedAttributes((("Clamp", ()),)))
    gamepads = IdlType(
        TypeKind.SEQUENCE, "sequence<Gamepad?>", members=(IdlType(TypeKind.INTERFACE, "Gamepad", nullable=True),)
    )
    error_callback = IdlType(TypeKind.CALLBACK_FUNCTION, "PositionErrorCallback", nullable=True)

    # NativeValueTraits<IDLObject>: an object, or a TypeError.
    assert types.argument_type(descriptor, "a") == "v8::Local<v8::Object>"
    assert types.from_v8(descriptor, "value", "permission", Site(fail="return;", argument_index=0), "a")[:2] == [
        "if (!value->IsObject()) {",
        '  exception_state.ThrowTypeError(ExceptionMessages::ArgumentNotOfType(0, "object"));',
    ]
    # [Clamp] converts as Blink's ToSmallerInt() and kin do with it.
    assert types.argument_type(timeout, "a") == "uint32_t"
    assert "if (!FromV8ClampedInteger(isolate, value, &timeout)) {" in types.from_v8(
        timeout, "value", "timeout", Site(fail="return;", dictionary="PositionOptions", member="timeout"), "a"
    )
    assert types.default_value(timeout, "0xFFFFFFFF", "a") == "0xFFFFFFFF"
    # A list of objects or nulls, as navigator.getGamepads() gives with no gamepad.
    assert types.return_type(gamepads, "a") == "std::vector<bindings::ScriptWrappable*>"
    assert types.to_v8(gamepads, "x") == "ToV8Array(isolate, x)"
    assert types.default_value(error_callback, "null", "a") == "v8::Local<v8::Function>()"


def test_a_list_of_dictionaries_is_the_objects_that_the_class_makes() -> None:
    # HighlightRegistry's highlightsFromPoint() gives a sequence<HighlightHitResult>, an array of the objects, as
    # Blink's ToV8Traits<IDLSequence> of a dictionary makes it.
    types = TypeMapper(frozenset(), frozenset({"HighlightHitResult"}))
    result = IdlType(TypeKind.DICTIONARY, "HighlightHitResult")
    results = IdlType(TypeKind.SEQUENCE, "sequence<HighlightHitResult>", members=(result,))

    assert types.return_type(results, "a") == "std::vector<v8::Local<v8::Value>>"
    assert types.to_v8(results, "x") == "ToV8Array(isolate, x)"


def test_a_nullable_object_argument_is_empty_for_null_and_undefined_and_refuses_a_primitive() -> None:
    # XPathEvaluator's evaluate(), whose inResult is an optional object? = null.
    types = TypeMapper(frozenset(), frozenset())
    in_result = IdlType(TypeKind.OBJECT, "object", nullable=True)

    assert types.argument_type(in_result, "a") == "v8::Local<v8::Object>"
    assert types.default_value(in_result, "null", "a") == "v8::Local<v8::Object>()"
    converted = "\n".join(types.from_v8(in_result, "info[4]", "in_result", Site(fail="return;", argument_index=4), "a"))
    assert "if (info[4]->IsObject()) {" in converted
    assert "} else if (!info[4]->IsNullOrUndefined()) {" in converted
    assert 'ExceptionMessages::ArgumentNotOfType(4, "object")' in converted
    # webkitRequestFileSystem()'s error callback, a nullable callback interface, is empty by default too.
    error_callback = IdlType(TypeKind.CALLBACK_INTERFACE, "ErrorCallback", nullable=True)
    assert types.argument_type(error_callback, "a") == "v8::Local<v8::Object>"
    assert types.default_value(error_callback, "null", "a") == "v8::Local<v8::Object>()"


def test_an_object_attribute_s_setter_refuses_a_primitive_with_native_value_s_message() -> None:
    # HTMLInputElement's valueAsDate, an object?, and an object as Blink's NativeValueTraits<IDLObject> converts it.
    types = TypeMapper(frozenset(), frozenset())
    for idl_type in (IdlType(TypeKind.OBJECT, "object", nullable=True), IdlType(TypeKind.OBJECT, "object")):
        converted = "\n".join(types.from_v8(idl_type, "value", "date", Site(fail="return;"), "a"))
        assert 'ExceptionMessages::FailedToConvertJSValue("object")' in converted
        assert "ValueNotOfType" not in converted


def test_a_nullable_reflected_attribute_reads_its_keywords() -> None:
    def attribute(*keys: tuple[str, tuple[str, ...]]) -> Attribute:
        idl_type = IdlType(TypeKind.STRING, "DOMString", nullable=True)
        return Attribute("crossOrigin", idl_type, False, False, ExtendedAttributes(keys), ALWAYS)

    limited = attribute(
        ("Reflect", ()),
        ("ReflectOnly", ("anonymous", "use-credentials")),
        ("ReflectInvalid", ("anonymous",)),
        ("ReflectEmpty", ("anonymous",)),
    )

    # bind_gen's make_reflect_process_keyword_state() reads what its keywords and defaults say.
    assert reflected_attribute(limited) == "crossorigin"
    assert reflected_keywords(limited) == Keywords(("anonymous", "use-credentials"), None, "anonymous", "anonymous")
    assert reflection_kind(attribute(("Reflect", ()))) is ReflectionKind.NULLABLE_STRING
    assert reflected_keywords(attribute(("Reflect", ()))) is None


@pytest.mark.parametrize(
    ("condition", "test"),
    [
        (ALWAYS, "true"),
        (Condition(features=("F",)), "features.IsEnabled(RuntimeFeature::kF)"),
        (Condition(other=("SecureContext",)), "data->secure_context()"),
        (Condition(other=("RuntimeEnabled=G in the context",)), "features.IsEnabled(RuntimeFeature::kG)"),
        (Condition(other=("Exposed=Window,Worker",)), "true"),
        (Condition(other=("Exposed=Window",)), "data->is_window()"),
        (Condition(other=("Exposed=Worker",)), "!data->is_window()"),
        (Condition(other=("Exposed=ServiceWorker,SharedWorker",)), None),
        # bind_gen's test of a global name whose exposure needs a feature, such as navigator.serviceWorker's.
        (
            Condition(other=("Exposed=ServiceWorker,DedicatedWorker:F",)),
            "(!data->is_window() && (features.IsEnabled(RuntimeFeature::kF)))",
        ),
        (
            Condition(other=("Exposed=Window:F,Worker",)),
            "((data->is_window() && (features.IsEnabled(RuntimeFeature::kF))) || !data->is_window())",
        ),
        (Condition(other=("ContextEnabled=X",)), None),
        (Condition(other=("CrossOriginIsolated",)), "data->cross_origin_isolated()"),
        (
            Condition(other=("CrossOriginIsolatedOrRuntimeEnabled=F,G",)),
            "(data->cross_origin_isolated() || features.IsEnabled(RuntimeFeature::kF) || "
            "features.IsEnabled(RuntimeFeature::kG))",
        ),
    ],
)
def test_a_page_installs_what_its_conditions_allow(condition: Condition, test: str | None) -> None:
    # A Page is a secure top-level window with no origin trials and nothing a context enables, and so are its dedicated
    # workers and worklets. Each context is cross-origin isolated or not, and is a window's or not.
    assert condition_test(condition, "Thing.x") == test


def test_an_interface_names_what_its_class_has() -> None:
    implemented = ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("a", "get b"))
    missing = ImplementedInterface("Thing", "mitto/dom/thing.h", missing=("c",))

    assert [implemented.has_behaviour("a"), implemented.has_behaviour("b", "get")] == [True, True]
    assert [implemented.has_behaviour("b"), implemented.has_behaviour("c")] == [False, False]
    assert [missing.has_behaviour("a"), missing.has_behaviour("c")] == [True, False]


def test_touch_event_detection_starts_as_on_a_desktop_without_a_touch_screen() -> None:
    [feature] = read_features([{"name": "TouchEventFeatureDetection", "status": "stable"}])

    assert not feature.stable


def test_the_cpp_types_of_the_constructs_that_timers_and_fetch_use() -> None:
    types = TypeMapper(frozenset({"Request"}), frozenset(), {"RequestMode": ("navigate", "cors")})
    byte_string = IdlType(TypeKind.STRING, "ByteString")
    pair = IdlType(TypeKind.SEQUENCE, "sequence<ByteString>", members=(byte_string,))
    pairs = IdlType(TypeKind.SEQUENCE, "sequence<sequence<ByteString>>", members=(pair,))
    record = IdlType(TypeKind.RECORD, "record<ByteString, ByteString>", members=(byte_string, byte_string))
    headers_init = IdlType(TypeKind.UNION, "x", members=(pairs, record))

    assert types.argument_type(byte_string, "a") == "const std::string&"
    assert types.argument_type(IdlType(TypeKind.CALLBACK_FUNCTION, "Function"), "a") == "v8::Local<v8::Function>"
    assert types.argument_type(IdlType(TypeKind.ENUMERATION, "RequestMode"), "a") == "const std::u16string&"
    assert types.argument_type(pairs, "a") == "const std::vector<std::vector<std::string>>&"
    assert types.argument_type(record, "a") == "const std::vector<std::pair<std::string, std::string>>&"
    assert types.argument_type(headers_init, "a") == "const ByteStringSequenceSequenceOrByteStringByteStringRecord&"
    assert types.return_type(IdlType(TypeKind.PROMISE, "Promise<any>"), "a") == "v8::Local<v8::Promise>"
    assert types.return_type(dataclasses.replace(byte_string, nullable=True), "a") == "std::optional<std::string>"
    assert types.default_value(IdlType(TypeKind.INTEGER, "long"), "0", "a") == "0"
    assert types.default_value(byte_string, '""', "a") == '""'


def test_the_cpp_types_of_what_navigator_returns() -> None:
    types = TypeMapper(frozenset(), frozenset())
    string = IdlType(TypeKind.STRING, "DOMString")
    languages = IdlType(TypeKind.FROZEN_ARRAY, "FrozenArray<DOMString>", members=(string,))
    hardware_concurrency = IdlType(TypeKind.INTEGER, "unsigned long long")

    # The class makes a frozen array or an object, and returns it as it is.
    assert types.return_type(languages, "a") == "v8::Local<v8::Value>"
    assert types.to_v8(languages, "impl->Languages()") == "impl->Languages()"
    assert types.return_type(IdlType(TypeKind.OBJECT, "object"), "a") == "v8::Local<v8::Object>"
    # A 64-bit integer goes to a page as a Number, which a V8 Integer of 32 bits could not hold.
    assert types.return_type(hardware_concurrency, "a") == "uint64_t"
    assert types.to_v8(hardware_concurrency, "x") == "v8::Number::New(isolate, static_cast<double>(x))"
    assert types.to_v8(IdlType(TypeKind.INTEGER, "unsigned long"), "x") == "v8::Integer::NewFromUnsigned(isolate, x)"


def test_an_enforce_range_integer_and_an_item_of_a_sequence_convert_as_blinks_do() -> None:
    types = TypeMapper(frozenset({"AbortSignal"}), frozenset())
    milliseconds = IdlType(TypeKind.INTEGER, "unsigned long long", extended_attributes=_extended("EnforceRange"))
    signals = IdlType(TypeKind.SEQUENCE, "sequence<AbortSignal>", members=(IdlType(TypeKind.INTERFACE, "AbortSignal"),))

    # AbortSignal.timeout()'s argument: Web IDL's range checks, for a 64-bit type too.
    assert types.argument_type(milliseconds, "a") == "uint64_t"
    converted = "\n".join(types.from_v8(milliseconds, "info[0]", "ms", Site(fail="return;", argument_index=0), "a"))
    assert 'FromV8IntegerEnforceRange(isolate, info[0], "unsigned long long", exception_state, &ms)' in converted
    # A nullable one converts null and undefined to null, as WebTransportOptions' stream counts do.
    count = IdlType(TypeKind.INTEGER, "unsigned short", nullable=True, extended_attributes=_extended("EnforceRange"))
    assert types.argument_type(count, "a") == "std::optional<uint16_t>"
    nullable = "\n".join(types.from_v8(count, "info[0]", "n", Site(fail="return;", argument_index=0), "a"))
    assert "if (!info[0]->IsNullOrUndefined()) {" in nullable
    assert 'FromV8IntegerEnforceRange(isolate, info[0], "unsigned short", exception_state, &n_value)' in nullable
    # An item has NativeValue()'s message, as AbortSignal.any([{}]) throws in Chrome.
    items = "\n".join(types.from_v8(signals, "info[0]", "list", Site(fail="return;", argument_index=0), "a"))
    assert 'ExceptionMessages::FailedToConvertJSValue("AbortSignal")' in items
    # [Clamp] on a 64-bit integer, as Blob.slice()'s arguments have it, rounds and clamps as Blink's ToInt64Slow() does.
    start = IdlType(TypeKind.INTEGER, "long long", extended_attributes=_extended("Clamp"))
    assert types.argument_type(start, "a") == "int64_t"
    clamped = "\n".join(types.from_v8(start, "info[0]", "start", Site(fail="return;", argument_index=0), "a"))
    assert "if (!FromV8ClampedInteger(isolate, info[0], &start)) {" in clamped


def test_a_class_of_a_code_like_interface_marks_its_instances_where_its_feature_is_on() -> None:
    # TrustedScript's [IsCodeLike], as bind_gen and a table install it: only under TrustedTypesUseCodeLike.
    window = _interface(
        name="Window",
        extended_attributes=_extended("Global"),
        exposed_constructs=("Window", "TrustedScript"),
        exposed=(
            ExposedConstruct("Window", "interface", "Window", ALWAYS),
            ExposedConstruct("Window", "interface", "TrustedScript", ALWAYS),
        ),
    )
    script = _interface(name="TrustedScript", extended_attributes=_extended("IsCodeLike"))
    definitions = Definitions({"Window": window, "TrustedScript": script}, {}, {}, {}, frozenset())

    source = write_bindings(
        definitions,
        [
            ImplementedInterface("Window", "mitto/dom/window.h"),
            ImplementedInterface("TrustedScript", "mitto/dom/trusted_script.h"),
        ],
    )["v8_trusted_script.cc"]

    template = " ".join(source.split("void InstallInterfaceTemplate")[1].split())
    assert (
        "if (features.IsEnabled(RuntimeFeature::kTrustedTypesUseCodeLike)) { instance_template->SetCodeLike(); }"
        in template
    )


def test_the_cpp_types_of_what_text_encoder_and_text_decoder_take_and_give() -> None:
    types = TypeMapper(frozenset(), frozenset({"TextEncoderEncodeIntoResult"}))
    uint8_array = IdlType(TypeKind.BUFFER_SOURCE, "Uint8Array")
    buffer_source = IdlType(
        TypeKind.UNION,
        "ArrayBufferView or ArrayBuffer",
        members=(IdlType(TypeKind.BUFFER_SOURCE, "ArrayBufferView"), IdlType(TypeKind.BUFFER_SOURCE, "ArrayBuffer")),
        extended_attributes=_extended("PassAsSpan"),
    )
    dictionary = IdlType(TypeKind.DICTIONARY, "TextEncoderEncodeIntoResult")

    # A view, which the class may write into, and the bytes of a [PassAsSpan] BufferSource.
    assert types.argument_type(uint8_array, "a") == "v8::Local<v8::Uint8Array>"
    assert types.return_type(uint8_array, "a") == "v8::Local<v8::Uint8Array>"
    assert types.argument_type(buffer_source, "a") == "base::span<const uint8_t>"
    view = "\n".join(types.from_v8(uint8_array, "info[1]", "view", Site(fail="return;", argument_index=1), "a"))
    assert "if (!info[1]->IsUint8Array()) {" in view
    assert 'ExceptionMessages::ArgumentNotOfType(1, "Uint8Array")' in view
    assert 'CheckArrayBufferViewNotShared(view, "Uint8Array", exception_state)' in view
    span = types.from_v8(buffer_source, "info[0]", "bytes", Site(fail="return;", argument_index=0), "a")
    assert span[0] == "ByteSpanArgument bytes;"
    assert "FromV8ByteSpan(info[0], 0, exception_state, &bytes)" in span[1]
    # The class gets the bytes once every argument has converted, which may have detached their buffer.
    assert types.value_type(buffer_source, "a") == "ByteSpanArgument"
    assert types.is_byte_span(buffer_source)
    # The class makes a dictionary's object, and returns it as it is.
    assert types.return_type(dictionary, "a") == "v8::Local<v8::Object>"
    assert types.to_v8(dictionary, "result") == "result"
    # [PassAsSpan] goes with an argument alone, and with no other annotation.
    with pytest.raises(UnhandledError, match="does not handle a value of type"):
        types.from_v8(buffer_source, "value", "bytes", Site(fail="return false;", dictionary="D", member="m"), "a")
    shared = dataclasses.replace(buffer_source, extended_attributes=_extended("PassAsSpan", "AllowShared"))
    with pytest.raises(UnhandledError, match=r"does not handle \[PassAsSpan\]"):
        types.argument_type(shared, "a")


def test_the_cpp_types_of_what_crypto_takes_and_returns() -> None:
    types = TypeMapper(frozenset(), frozenset())
    view = IdlType(TypeKind.BUFFER_SOURCE, "ArrayBufferView")
    quota = IdlType(TypeKind.FLOATING_POINT, "double", nullable=True)

    # A view goes to the class and back as it is, once Blink's checks of NotShared<DOMArrayBufferView> pass.
    assert types.argument_type(view, "a") == "v8::Local<v8::ArrayBufferView>"
    assert types.return_type(view, "a") == "v8::Local<v8::ArrayBufferView>"
    assert types.to_v8(view, "x") == "x"
    lines = types.from_v8(view, "value", "array", Site(fail="return;", argument_index=1), "a")
    assert lines[:3] == [
        "if (!value->IsArrayBufferView()) {",
        '  exception_state.ThrowTypeError(ExceptionMessages::ArgumentNotOfType(1, "ArrayBufferView"));',
        "  return;",
    ]
    assert 'if (!CheckArrayBufferViewNotShared(array, "ArrayBufferView", exception_state)) {' in lines
    # A nullable double is null or a Number.
    assert types.return_type(quota, "a") == "std::optional<double>"
    assert types.to_v8(quota, "x") == "ToV8NullableNumber(isolate, x)"
    with pytest.raises(UnhandledError, match="does not handle an argument of type"):
        types.argument_type(dataclasses.replace(view, nullable=True), "a")


def test_an_enumeration_converts_only_to_its_strings() -> None:
    types = TypeMapper(frozenset(), frozenset(), {"RequestMode": ("navigate", "cors")})
    lines = types.from_v8(IdlType(TypeKind.ENUMERATION, "RequestMode"), "value", "mode", Site(fail="return;"), "a")

    assert 'u"navigate", u"cors"' in lines[0]
    assert "FromV8Enumeration(isolate, value, " in lines[2]
    assert '"RequestMode"' in lines[2]
    with pytest.raises(UnhandledError, match="the enumeration Other is not in the database"):
        types.argument_type(IdlType(TypeKind.ENUMERATION, "Other"), "a")


def test_a_promise_argument_is_the_promise_or_one_resolved_with_the_value() -> None:
    # PromiseRejectionEventInit's promise, as Blink's NativeValueTraits<IDLPromise<T>> convert it.
    types = TypeMapper(frozenset(), frozenset())
    promise = IdlType(TypeKind.PROMISE, "Promise<any>", members=(IdlType(TypeKind.ANY, "any"),))

    lines = types.from_v8(promise, "value", "converted", Site(fail="return false;", dictionary="Init"), "a")

    assert types.argument_type(promise, "a") == "v8::Local<v8::Promise>"
    assert lines == [
        "v8::Local<v8::Promise> converted;",
        "if (!FromV8Promise(isolate, value, &converted)) {",
        "  return false;",
        "}",
    ]


def _window(*constructs: ExposedConstruct) -> Interface:
    return _interface(
        name="Window",
        extended_attributes=_extended("Global"),
        attributes=(_attribute("window"),),
        operation_groups=(_operation("alert"),),
        exposed=constructs,
    )


def test_a_global_objects_exposed_constructs_come_between_its_constants_and_operations() -> None:
    # bind_gen installs the attributes, then the constants, then the exposed constructs, then the operations, and puts
    # those that each context decides on the global object later.
    secure = Condition(other=("SecureContext",), context_dependent=True)
    window = _window(
        ExposedConstruct("Node", "interface", "Node", ALWAYS),
        ExposedConstruct("Cache", "interface", "Cache", secure),
        ExposedConstruct("CSS", "namespace", "CSS", ALWAYS),
    )

    plan = plan_interface(window)

    assert [(p.target, p.name, p.phase) for p in plan if p.target == "instance"] == [
        ("instance", "window", Phase.TEMPLATE),
        ("instance", "Node", Phase.TEMPLATE),
        ("instance", "CSS", Phase.TEMPLATE),
        ("instance", "alert", Phase.TEMPLATE),
        ("instance", "Cache", Phase.CONTEXT),
    ]
    node = next(p for p in plan if p.name == "Node")
    assert (node.kind, node.enumerable, node.configurable, node.writable) == ("construct", False, True, True)


def test_a_window_behind_a_feature_exposes_its_featured_constructs_with_each_context() -> None:
    # Window's objects come from Chrome's context snapshot, which holds what is always there.
    window = _window(ExposedConstruct("Gated", "interface", "Gated", Condition(features=("F",))))

    gated = next(p for p in plan_interface(window) if p.name == "Gated")

    assert gated.phase is Phase.CONTEXT


def test_namespaces_and_callback_interfaces_have_constants_on_their_object_only() -> None:
    constant = Constant("ONE", IdlType(TypeKind.INTEGER, "unsigned short"), 1, ExtendedAttributes(), ALWAYS)

    namespace = plan_interface(_interface(kind="namespace", constants=(constant,)))
    callback = plan_interface(_interface(kind="callback interface", constants=(constant,)))

    assert _names(namespace) == ["interface.@@toStringTag", "interface.ONE"]
    assert _names(callback) == ["interface.ONE"]


def test_an_operation_is_installed_where_any_of_its_overloads_is() -> None:
    either = Condition(alternatives=(Condition(features=("A",)), Condition(other=("Exposed=ServiceWorker",))))
    on_workers = Condition(alternatives=(Condition(features=("A",)), Condition(other=("Exposed=Worker",))))
    always = Condition(alternatives=(Condition(features=("A",)), ALWAYS))

    assert condition_test(either, "Thing.f") == "((features.IsEnabled(RuntimeFeature::kA)))"
    assert condition_test(on_workers, "Thing.f") == "((features.IsEnabled(RuntimeFeature::kA)) || (!data->is_window()))"
    assert condition_test(always, "Thing.f") == "true"
    assert on_workers.describe() == "([RuntimeEnabled=A]) or ([Exposed=Worker])"


def test_the_listing_names_what_each_exposed_construct_gives() -> None:
    window = _window(
        ExposedConstruct("webkitURL", "alias", "URL", ALWAYS),
        ExposedConstruct("Image", "factory function", "HTMLImageElement", ALWAYS, length=0),
    )

    lines = write_listing([window]).splitlines()

    assert "  Window instance.webkitURL: interface object of URL, not enumerable" in lines
    assert "  Window instance.Image: factory function of HTMLImageElement, length 0, not enumerable" in lines


def _context() -> KnownGapContext:
    return KnownGapContext(_types(), _gaps(set(), {"Thing"}, {"Thing": None}))


def test_a_table_holds_each_member_in_the_plans_order_with_its_condition() -> None:
    interface = _interface(
        attributes=(_attribute("on", readonly=False), _attribute("gated", condition=Condition(features=("F",)))),
        operation_groups=(_operation("run", length=2),),
        constructor_group=_operation("constructor", length=1),
    )
    construct = Construct(interface, 7, None, in_global_prototype_chain=False)

    files = write_tables([construct], 2, lambda name: False, condition_test, _context())

    source = files["interfaces_without_class_0.cc"]
    rows = [line.strip() for line in source.splitlines() if line.startswith('    {"')]
    assert [row.split(",")[0] for row in rows] == ['{"on"', '{"run"', '{"gated"']
    assert "kMemberHasSetter" in rows[0]
    assert "&Condition0" in rows[2]
    assert "return features.IsEnabled(RuntimeFeature::kF);" in source
    assert "ConstructorKind::kKnownGap" in source
    assert "    7,\n    &kThingTable," in source
    assert files["interfaces_without_class_1.cc"].count("const WrapperTypeInfo") == 0
    assert "class V8Thing final {" in files["interfaces_without_class.h"]


def test_an_iterators_table_keeps_its_display_name_apart_from_its_identifier() -> None:
    # Chrome's errors name the identifier, "Failed to execute 'next' on 'AsyncIterator_ReadableStream'", and its
    # @@toStringTag the display name, "ReadableStream AsyncIterator".
    interface = _interface(name="AsyncIterator_Thing", kind="async iterator")
    construct = Construct(interface, 3, None, False, "Thing AsyncIterator", "v8::kAsyncIteratorPrototype")

    source = write_tables([construct], 1, lambda name: False, condition_test, _context())[
        "interfaces_without_class_0.cc"
    ]

    assert '    {1},\n    "AsyncIterator_Thing",' in source
    assert '    "Thing AsyncIterator",\n};' in source


def test_a_table_leaves_out_what_a_page_never_installs() -> None:
    interface = _interface(attributes=(_attribute("isolated", condition=Condition(other=("IsolatedContext",))),))

    source = write_tables([Construct(interface, 0, None, False)], 1, lambda name: False, condition_test, _context())[
        "interfaces_without_class_0.cc"
    ]

    assert '"isolated"' not in source


def test_iterator_symbols_can_be_replaced_and_the_others_cannot() -> None:
    # Blink installs @@iterator with v8::DontEnum alone, and @@toStringTag and @@unscopables read-only.
    pair = CollectionLike("iterable", (), (_operation("entries"),), "entries")
    indexed = _interface(special_operations=(SpecialOperation("indexed getter", _operation("item").overloads[0]),))
    iterable = _interface(collection=pair, unscopables=("x",))

    def writable(interface: Interface) -> dict[str, bool | None]:
        return {p.name: p.writable for p in plan_interface(interface) if p.name.startswith("@@")}

    assert writable(indexed) == {"@@toStringTag": False, "@@iterator": True}
    assert writable(iterable) == {"@@toStringTag": False, "@@unscopables": False, "@@iterator": True}


def _gaps(classes: set[str], bindings: set[str], parents: dict[str, str | None]) -> KnownGaps:
    return KnownGaps(parents, classes.__contains__, bindings.__contains__)


def test_a_known_gap_keeps_todays_error_where_its_default_would_be_unsafe() -> None:
    # Node has a class, Attr inherits from it, AbortSignal's class behind is EventTarget's, Worklet is a worker's.
    parents = {"Node": None, "Attr": "Node", "EventTarget": None, "AbortSignal": "EventTarget", "Plain": None}
    gaps = _gaps({"Node", "EventTarget"}, {"Node", "Attr", "EventTarget", "AbortSignal", "Plain"}, parents)

    def interface(name: str, nullable: bool = False) -> IdlType:
        return IdlType(TypeKind.INTERFACE, name, nullable=nullable)

    assert [gaps.default_is_safe(interface(name)) for name in ("Node", "Attr", "AbortSignal", "Plain")] == [
        False,
        False,
        True,
        True,
    ]
    assert gaps.default_is_safe(interface("Node", nullable=True))
    assert not gaps.default_is_safe(interface("Worklet"))
    assert gaps.default_is_safe(IdlType(TypeKind.SEQUENCE, "sequence", members=(interface("Node"),)))
    assert not gaps.default_is_safe(IdlType(TypeKind.PROMISE, "Promise", members=(interface("Attr"),)))
    assert gaps.default_is_safe(IdlType(TypeKind.UNION, "x", members=(interface("Node"), interface("Plain"))))
    assert gaps.refuses(_interface(name="SubtleCrypto"), _attribute("getPublicKey"))
    assert not gaps.refuses(_interface(name="Crypto"), _attribute("subtle"))
    assert gaps.refuses(_interface(name="Attr"), None)
    assert not gaps.refuses(_interface(name="AbortSignal"), None)


def _types(dictionaries: dict[str, Dictionary] | None = None) -> TypeTables:
    return TypeTables(
        dictionaries or {},
        {"Mode": ("a", "b")},
        frozenset({"EventHandlerNonNull"}),
        lambda name: f"&V8{name}::kWrapperTypeInfo" if name != "Unknown" else None,
        condition_test,
    )


def test_each_distinct_type_gets_one_table_with_chromes_name_for_it() -> None:
    types = _types()
    long_type = IdlType(TypeKind.INTEGER, "long", extended_attributes=_extended("EnforceRange"))
    union = IdlType(
        TypeKind.UNION, "x", members=(IdlType(TypeKind.STRING, "DOMString"), IdlType(TypeKind.INTERFACE, "Blob"))
    )

    first = types.type(long_type, "a")

    assert types.type(long_type, "b") == first
    assert types.type(IdlType(TypeKind.INTEGER, "long"), "c") != first
    types.type(union, "d")
    types.type(IdlType(TypeKind.ENUMERATION, "Mode"), "e")
    types.type(IdlType(TypeKind.CALLBACK_FUNCTION, "EventHandlerNonNull", nullable=True), "f")
    types.type(IdlType(TypeKind.INTERFACE, "Unknown"), "g")
    _, source = types.write(set())
    assert '"long", IdlTypeKind::kLong, kIdlTypeEnforceRange, nullptr' in source
    assert '"(Blob or DOMString)", IdlTypeKind::kUnion' in source
    assert "constexpr const char* kValues" in source
    assert '{"a", "b"}' in source
    assert "kIdlTypeLegacyTreatNonObjectAsNull | kIdlTypeNullable" in source
    assert '"Unknown", IdlTypeKind::kInterface, 0, nullptr' in source


def test_a_dictionary_table_holds_its_members_with_their_defaults() -> None:
    member = DictionaryMember("once", BOOLEAN, False, "false", ExtendedAttributes(), ALWAYS)
    required = DictionaryMember("type", IdlType(TypeKind.STRING, "DOMString"), True, None, ExtendedAttributes(), ALWAYS)
    types = _types({"Options": Dictionary("Options", None, (member, required), ExtendedAttributes())})

    types.type(IdlType(TypeKind.DICTIONARY, "Options"), "a")

    header, source = types.write(set())
    assert "extern const DictionaryInfo kDictionary0;" in header
    assert '{"once", &kIdlType' in source
    assert ', nullptr, false, "false"},' in source
    assert ", nullptr, true, nullptr}," in source


def test_an_operation_table_holds_each_overload_with_its_arguments() -> None:
    optional = Argument("x", BOOLEAN, True, False, None)
    rest = Argument("rest", IdlType(TypeKind.ANY, "any"), False, True, None)
    overloads = (
        Operation("f", (optional,), UNDEFINED, False, ExtendedAttributes(), ALWAYS),
        Operation("f", (rest,), BOOLEAN, False, ExtendedAttributes(), Condition(features=("F",))),
    )
    group = OperationGroup("f", overloads, False, 0, ExtendedAttributes(), ALWAYS)
    types = _types()

    reference = types.operation(group, "Thing.f")

    _, source = types.write(set())
    assert reference == "&kOperation0"
    assert "constexpr ArgumentInfo kArguments0_0[] = {{&kIdlType0, kArgumentOptional}};" in source
    assert "kArgumentVariadic" in source
    assert "kOverloads0[] = {{kArguments0_0, &kIdlType1, nullptr}, {kArguments0_1, &kIdlType0, &Condition0}};" in (
        source
    )


def _collection(*specials: str, unenumerable: bool = True) -> Interface:
    """An interface like PluginArray, with `length`, item() and namedItem(), and the special operations named."""
    thing = IdlType(TypeKind.INTERFACE, "Thing", nullable=True)
    item = Operation(
        "item",
        (Argument("index", IdlType(TypeKind.INTEGER, "unsigned long"), False, False, None),),
        thing,
        False,
        ExtendedAttributes(),
        ALWAYS,
    )
    named_item = Operation(
        "namedItem",
        (Argument("name", IdlType(TypeKind.STRING, "DOMString"), False, False, None),),
        thing,
        False,
        ExtendedAttributes(),
        ALWAYS,
    )
    operations = {"indexed getter": item, "indexed setter": item, "named getter": named_item}
    return _interface(
        attributes=(
            Attribute("length", IdlType(TypeKind.INTEGER, "unsigned long"), True, False, ExtendedAttributes(), ALWAYS),
        ),
        operation_groups=tuple(
            OperationGroup(operation.name, (operation,), False, 1, ExtendedAttributes(), ALWAYS)
            for operation in (item, named_item)
        ),
        special_operations=tuple(SpecialOperation(kind, operations[kind]) for kind in specials),
        extended_attributes=_extended("LegacyUnenumerableNamedProperties") if unenumerable else ExtendedAttributes(),
    )


def test_a_global_object_s_indexed_getter_is_on_its_template_and_its_named_ones_are_refused() -> None:
    # Window's `getter Window (unsigned long index)`, its child frames, which bind_gen puts on the global object's
    # instance template; its named properties are its named properties object's, WindowProperties.
    implemented = ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("length", "item", "indexed getter"))
    indexed = dataclasses.replace(_collection("indexed getter"), extended_attributes=_extended("Global"))

    source = _bindings_of(indexed, implemented)

    assert "HolderOf(isolate, holder)->Item(index)" in source
    assert "InstallIndexedAndNamedProperties(isolate, instance_template, kIndexedAndNamedProperties);" in source
    named = dataclasses.replace(_collection("indexed getter", "named getter"), extended_attributes=_extended("Global"))
    with pytest.raises(UnhandledError, match=r"does not handle the named properties of a global object$"):
        _bindings_of(
            named,
            ImplementedInterface(
                "Thing", "mitto/dom/thing.h", implemented=("length", "item", "indexed getter", "named getter")
            ),
        )


def _bindings_of(
    interface: Interface, implemented: ImplementedInterface, dictionaries: dict[str, Dictionary] | None = None
) -> str:
    """The bindings that the C++ writer gives the interface, beside a Window that exposes it."""
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Window"),
        exposed=tuple(ExposedConstruct(name, "interface", name, ALWAYS) for name in ("Thing", "Window")),
    )
    definitions = Definitions({"Thing": interface, "Window": window}, dictionaries or {}, {}, {}, frozenset())
    files = write_bindings(definitions, [implemented, ImplementedInterface("Window", "mitto/dom/window.h")])
    return files["v8_thing.cc"]


def test_overloads_that_return_promises_choose_a_dictionary_for_undefined_null_and_objects() -> None:
    # CookieStore's get(): a string or optional options, and an error in either rejects the promise.
    promise = IdlType(TypeKind.PROMISE, "Promise", members=(IdlType(TypeKind.ANY, "any"),))
    by_name = Operation(
        "get",
        (Argument("name", IdlType(TypeKind.STRING, "USVString"), False, False, None),),
        promise,
        False,
        _extended("RaisesException"),
        ALWAYS,
    )
    by_options = Operation(
        "get",
        (Argument("options", IdlType(TypeKind.DICTIONARY, "Options"), True, False, "{}"),),
        promise,
        False,
        _extended("RaisesException"),
        ALWAYS,
    )
    member = DictionaryMember("name", IdlType(TypeKind.STRING, "USVString"), False, None, ExtendedAttributes(), ALWAYS)
    interface = _interface(
        operation_groups=(OperationGroup("get", (by_name, by_options), False, 0, ExtendedAttributes(), ALWAYS),)
    )

    source = _bindings_of(
        interface,
        ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("get",)),
        {"Options": Dictionary("Options", None, (member,), ExtendedAttributes())},
    )

    assert "ExceptionToRejectPromiseScope reject_promise_scope(info);" in source
    assert "if (info[0]->IsUndefined() || info[0]->IsNull() || info[0]->IsObject()) {" in source
    assert "info.Length() <" not in source


def test_overloads_that_return_promises_count_the_arguments_before_checking_the_receiver() -> None:
    # As CookieStore's set() and delete(): a call of too few arguments on another object rejects for the arguments.
    promise = IdlType(TypeKind.PROMISE, "Promise", members=(IdlType(TypeKind.ANY, "any"),))
    name = Argument("name", IdlType(TypeKind.STRING, "DOMString"), False, False, None)
    flag = Argument("flag", BOOLEAN, False, False, None)
    overloads = (
        Operation("request", (name,), promise, False, ExtendedAttributes(), ALWAYS),
        Operation("request", (name, flag), promise, False, ExtendedAttributes(), ALWAYS),
    )
    interface = _interface(
        operation_groups=(OperationGroup("request", overloads, False, 1, ExtendedAttributes(), ALWAYS),)
    )

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("request",)))

    body = source[source.index("void RequestOperationCallback") :]
    assert body.index("if (info.Length() < 1) {") < body.index("Illegal invocation")


def test_constructors_of_a_string_and_a_sequence_choose_the_sequence_for_an_iterable_object() -> None:
    # PresentationRequest's constructor(USVString url) and constructor(sequence<USVString> urls).
    url = Argument("url", IdlType(TypeKind.STRING, "USVString"), False, False, None)
    strings = IdlType(TypeKind.SEQUENCE, "sequence<USVString>", members=(IdlType(TypeKind.STRING, "USVString"),))
    urls = Argument("urls", strings, False, False, None)
    raises = _extended("RaisesException")
    constructors = OperationGroup(
        "constructor",
        (
            Operation("constructor", (url,), UNDEFINED, False, raises, ALWAYS),
            Operation("constructor", (urls,), UNDEFINED, False, raises, ALWAYS),
        ),
        False,
        1,
        ExtendedAttributes(),
        ALWAYS,
    )

    source = _bindings_of(
        _interface(constructor_group=constructors), ImplementedInterface("Thing", "mitto/dom/thing.h")
    )

    body = source[source.index("void ConstructorCallback") :]
    # bind_gen's dispatcher: an array or an object with an @@iterator, whose reading may throw, then the string.
    assert "if (info.Length() < 1) {" in body
    assert "if (info[0]->IsArray() || IsIterableObject(isolate, info[0], &iterator_threw)) {" in body
    assert body.index("IsIterableObject") < body.index("if (iterator_threw) {") < body.rindex("FromV8USVString")
    assert body.count("mitto::Thing* const impl = mitto::Thing::Create(") == 2
    # Its promises and wrappers are of the current realm, even within a call of another realm's receiver.
    assert body.index("const ReceiverRealmScope current_realm(isolate);") < body.index("if (info.Length() < 1) {")


def _post_message_overloads(
    second: Argument, third: Argument | None = None
) -> tuple[OperationGroup, dict[str, Dictionary]]:
    """postMessage(any message, `second`[, `third`]) and postMessage(any message, optional Options options = {})."""
    message = Argument("message", IdlType(TypeKind.ANY, "any"), False, False, None)
    options = Argument("options", IdlType(TypeKind.DICTIONARY, "Options"), True, False, "{}")
    raises = _extended("RaisesException")
    first_arguments = (message, second) if third is None else (message, second, third)
    group = OperationGroup(
        "postMessage",
        (
            Operation("postMessage", first_arguments, UNDEFINED, False, raises, ALWAYS),
            Operation("postMessage", (message, options), UNDEFINED, False, raises, ALWAYS),
        ),
        False,
        1,
        ExtendedAttributes(),
        ALWAYS,
    )
    flag = DictionaryMember("flag", BOOLEAN, False, "false", ExtendedAttributes(), ALWAYS)
    return group, {"Options": Dictionary("Options", None, (flag,), ExtendedAttributes())}


def test_overloads_of_a_sequence_and_a_dictionary_choose_neither_for_a_primitive() -> None:
    # MessagePort's postMessage(message, sequence<object> transfer) and postMessage(message, optional options).
    objects = IdlType(TypeKind.SEQUENCE, "sequence<object>", members=(IdlType(TypeKind.OBJECT, "object"),))
    group, dictionaries = _post_message_overloads(Argument("transfer", objects, False, False, None))

    source = _bindings_of(
        _interface(operation_groups=(group,)),
        ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("postMessage",)),
        dictionaries,
    )

    body = source[source.index("void PostMessageOperationCallback") :]
    # bind_gen's dispatcher: one argument takes the dictionary, an iterable object the sequence, undefined, null and
    # any other object the dictionary, and a primitive fails.
    assert "if (info.Length() < 1) {" in body
    assert "if (info[1]->IsArray() || IsIterableObject(isolate, info[1], &iterator_threw)) {" in body
    assert "if (!info[1]->IsNullOrUndefined() && !info[1]->IsObject()) {" in body
    assert body.index("IsIterableObject") < body.index("Overload resolution failed.") < body.index("Options arg2")


def test_overloads_of_a_callback_function_and_a_dictionary_choose_neither_for_a_primitive() -> None:
    # Document's startViewTransition(), startViewTransition(callback) and startViewTransition(options), here with a
    # message before what differs.
    callback = IdlType(TypeKind.CALLBACK_FUNCTION, "ViewTransitionCallback")
    group, dictionaries = _post_message_overloads(Argument("update", callback, False, False, None))

    source = _bindings_of(
        _interface(operation_groups=(group,)),
        ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("postMessage",)),
        dictionaries,
    )

    body = source[source.index("void PostMessageOperationCallback") :]
    assert "if (info[1]->IsFunction()) {" in body
    assert "if (!info[1]->IsNullOrUndefined() && !info[1]->IsObject()) {" in body
    assert body.index("IsFunction()") < body.index("Overload resolution failed.") < body.index("Options arg2")


def test_overloads_of_an_interface_and_a_dictionary_choose_the_interface_for_its_objects() -> None:
    # Element's setHTMLUnsafe(html, TrustedHTMLParserOptions options) and setHTMLUnsafe(html, optional
    # SetHTMLUnsafeOptions options = {}): a Vetted takes the first, undefined, null and any other object the second, and
    # a primitive fails.
    group, dictionaries = _post_message_overloads(
        Argument("vetted", IdlType(TypeKind.INTERFACE, "Vetted"), False, False, None)
    )
    thing = _interface(operation_groups=(group,))
    vetted = _interface(name="Vetted", tag=3, max_subclass_tag=3)
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Vetted", "Window"),
        exposed=tuple(ExposedConstruct(n, "interface", n, ALWAYS) for n in ("Thing", "Vetted", "Window")),
    )
    definitions = Definitions({"Thing": thing, "Vetted": vetted, "Window": window}, dictionaries, {}, {}, frozenset())
    files = write_bindings(
        definitions,
        [
            ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("postMessage",)),
            ImplementedInterface("Vetted", "mitto/dom/vetted.h"),
            ImplementedInterface("Window", "mitto/dom/window.h"),
        ],
    )

    body = files["v8_thing.cc"][files["v8_thing.cc"].index("void PostMessageOperationCallback") :]
    assert "if (V8Vetted::ToWrappable(isolate, info[1])) {" in body
    assert "if (!info[1]->IsNullOrUndefined() && !info[1]->IsObject()) {" in body
    assert body.index("V8Vetted::ToWrappable") < body.index("Overload resolution failed.") < body.index("Options arg2")


def test_overloads_of_an_optional_interface_and_a_dictionary_are_not_handled() -> None:
    # set(html, optional Vetted value) and set(html, Options options), whose dictionary is required: only the first
    # takes one argument, and undefined at the second would choose it too, which the writer does not handle, so it
    # refuses rather than send undefined to the dictionary.
    html = Argument("html", IdlType(TypeKind.STRING, "DOMString"), False, False, None)
    vetted = Argument("value", IdlType(TypeKind.INTERFACE, "Vetted"), True, False, None)
    options = Argument("options", IdlType(TypeKind.DICTIONARY, "Options"), False, False, None)
    group = OperationGroup(
        "set",
        tuple(
            Operation("set", arguments, UNDEFINED, False, ExtendedAttributes(), ALWAYS)
            for arguments in ((html, vetted), (html, options))
        ),
        False,
        1,
        ExtendedAttributes(),
        ALWAYS,
    )
    flag = DictionaryMember("flag", BOOLEAN, True, None, ExtendedAttributes(), ALWAYS)
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Vetted", "Window"),
        exposed=tuple(ExposedConstruct(n, "interface", n, ALWAYS) for n in ("Thing", "Vetted", "Window")),
    )
    definitions = Definitions(
        {
            "Thing": _interface(operation_groups=(group,)),
            "Vetted": _interface(name="Vetted", tag=3, max_subclass_tag=3),
            "Window": window,
        },
        {"Options": Dictionary("Options", None, (flag,), ExtendedAttributes())},
        {},
        {},
        frozenset(),
    )

    with pytest.raises(UnhandledError, match="does not handle these overloads"):
        write_bindings(
            definitions,
            [
                ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("set",)),
                ImplementedInterface("Vetted", "mitto/dom/vetted.h"),
                ImplementedInterface("Window", "mitto/dom/window.h"),
            ],
        )


def test_overloads_by_count_choose_by_type_between_two_that_take_as_many() -> None:
    # Element's setHTMLUnsafe(html), setHTMLUnsafe(html, SetHTMLUnsafeOptions options) and setHTMLUnsafe(html,
    # TrustedHTMLParserOptions options): one argument takes the first, and two the type at the second chooses between
    # the others, a primitive failing.
    html = Argument("html", IdlType(TypeKind.STRING, "DOMString"), False, False, None)
    options = Argument("options", IdlType(TypeKind.DICTIONARY, "Options"), False, False, None)
    vetted = Argument("options", IdlType(TypeKind.INTERFACE, "Vetted"), False, False, None)
    group = OperationGroup(
        "set",
        tuple(
            Operation("set", arguments, UNDEFINED, False, ExtendedAttributes(), ALWAYS)
            for arguments in ((html,), (html, options), (html, vetted))
        ),
        False,
        1,
        ExtendedAttributes(),
        ALWAYS,
    )
    flag = DictionaryMember("flag", BOOLEAN, False, "false", ExtendedAttributes(), ALWAYS)
    thing = _interface(operation_groups=(group,))
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Vetted", "Window"),
        exposed=tuple(ExposedConstruct(n, "interface", n, ALWAYS) for n in ("Thing", "Vetted", "Window")),
    )
    definitions = Definitions(
        {"Thing": thing, "Vetted": _interface(name="Vetted", tag=3, max_subclass_tag=3), "Window": window},
        {"Options": Dictionary("Options", None, (flag,), ExtendedAttributes())},
        {},
        {},
        frozenset(),
    )
    files = write_bindings(
        definitions,
        [
            ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("set",)),
            ImplementedInterface("Vetted", "mitto/dom/vetted.h"),
            ImplementedInterface("Window", "mitto/dom/window.h"),
        ],
    )

    body = files["v8_thing.cc"][files["v8_thing.cc"].index("void SetOperationCallback") :]
    assert "if (info.Length() < 1) {" in body
    assert body.index("if (info.Length() >= 2) {") < body.index("V8Vetted::ToWrappable(isolate, info[1])")
    assert body.index("V8Vetted::ToWrappable") < body.index("Overload resolution failed.") < body.index("Options arg2")
    assert body.count("impl->Set(") == 3


def test_overloads_of_two_interfaces_choose_by_the_object_and_fail_for_anything_else() -> None:
    # URL's createObjectURL(Blob blob) and createObjectURL(MediaSource source), both of which have classes.
    string = IdlType(TypeKind.STRING, "DOMString")
    overloads = tuple(
        Operation(
            "make",
            (Argument("source", IdlType(TypeKind.INTERFACE, name), False, False, None),),
            string,
            False,
            ExtendedAttributes(),
            ALWAYS,
        )
        for name in ("Blob", "Source")
    )
    thing = _interface(operation_groups=(OperationGroup("make", overloads, False, 1, ExtendedAttributes(), ALWAYS),))
    blob = _interface(name="Blob", tag=3, max_subclass_tag=3)
    source = _interface(name="Source", tag=4, max_subclass_tag=4)
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Blob", "Source", "Thing", "Window"),
        exposed=tuple(
            ExposedConstruct(name, "interface", name, ALWAYS) for name in ("Blob", "Source", "Thing", "Window")
        ),
    )
    definitions = Definitions(
        {"Thing": thing, "Blob": blob, "Source": source, "Window": window}, {}, {}, {}, frozenset()
    )
    files = write_bindings(
        definitions,
        [
            ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("make",)),
            ImplementedInterface("Blob", "mitto/dom/blob.h"),
            ImplementedInterface("Source", "mitto/dom/source.h"),
            ImplementedInterface("Window", "mitto/dom/window.h"),
        ],
    )

    body = files["v8_thing.cc"][files["v8_thing.cc"].index("void MakeOperationCallback") :]
    # bind_gen's dispatcher: a Blob takes the first, a Source the second, and anything else, null among it, fails.
    assert "if (V8Blob::ToWrappable(isolate, info[0])) {" in body
    assert "if (!V8Source::ToWrappable(isolate, info[0])) {" in body
    assert body.index("V8Blob::ToWrappable") < body.index("Overload resolution failed.") < body.index("mitto::Source*")


def _supports_overloads(length: IdlType) -> OperationGroup:
    """SubtleCrypto's supports(DOMString operation, AlgorithmIdentifier algorithm, optional unsigned long? length = null)
    and supports(DOMString operation, AlgorithmIdentifier algorithm, AlgorithmIdentifier additionalAlgorithm), both of
    which are static, with `length` as the type of the first one's last argument."""
    identifier = IdlType(TypeKind.UNION, "(object or DOMString)", members=(IdlType(TypeKind.OBJECT, "object"), STRING))
    both = (Argument("operation", STRING, False, False, None), Argument("algorithm", identifier, False, False, None))
    overloads = tuple(
        Operation("supports", (*both, last), BOOLEAN, True, ExtendedAttributes(), ALWAYS)
        for last in (
            Argument("length", length, True, False, "null"),
            Argument("additionalAlgorithm", identifier, False, False, None),
        )
    )
    return OperationGroup("supports", overloads, True, 2, ExtendedAttributes(), ALWAYS)


def test_overloads_of_a_nullable_number_and_a_union_choose_the_number_for_numbers_and_nothing() -> None:
    group = _supports_overloads(IdlType(TypeKind.INTEGER, "unsigned long", nullable=True))

    source = _bindings_of(
        _interface(operation_groups=(group,)),
        ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("supports",)),
    )

    body = source[source.index("void SupportsStaticOperationCallback") :]
    # bind_gen's dispatcher: undefined, as a call of two arguments has, null and a number take the first, and anything
    # else, a boolean among it, the second, whose union makes a string of it.
    count = body.index("if (info.Length() < 2) {")
    test = body.index("if (info[2]->IsNullOrUndefined() || info[2]->IsNumber()) {")
    assert count < test < body.index("arg3_length") < body.index("arg3_additional_algorithm")
    assert body.count("bool result = mitto::Thing::Supports(arg1_operation, arg2_algorithm, arg3_") == 2


def test_overloads_of_a_number_that_is_not_nullable_and_a_union_are_not_handled() -> None:
    group = _supports_overloads(IdlType(TypeKind.INTEGER, "unsigned long"))

    with pytest.raises(UnhandledError, match="does not handle these overloads"):
        _bindings_of(
            _interface(operation_groups=(group,)),
            ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("supports",)),
        )


def test_overloads_of_an_interface_and_a_string_choose_the_interface_for_its_objects() -> None:
    # FormData's append(USVString name, USVString value) and append(USVString name, Blob value, optional USVString
    # filename): a Blob takes the second, anything else, null among it, the first, and three arguments the second.
    string = IdlType(TypeKind.STRING, "USVString")
    name = Argument("name", string, False, False, None)
    with_string = Operation(
        "add", (name, Argument("value", string, False, False, None)), UNDEFINED, False, ExtendedAttributes(), ALWAYS
    )
    with_blob = Operation(
        "add",
        (
            name,
            Argument("value", IdlType(TypeKind.INTERFACE, "Blob"), False, False, None),
            Argument("filename", string, True, False, None),
        ),
        UNDEFINED,
        False,
        ExtendedAttributes(),
        ALWAYS,
    )
    thing = _interface(
        operation_groups=(OperationGroup("add", (with_string, with_blob), False, 2, ExtendedAttributes(), ALWAYS),)
    )
    blob = _interface(name="Blob", tag=3, max_subclass_tag=3)
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Blob", "Thing", "Window"),
        exposed=tuple(ExposedConstruct(n, "interface", n, ALWAYS) for n in ("Blob", "Thing", "Window")),
    )
    definitions = Definitions({"Thing": thing, "Blob": blob, "Window": window}, {}, {}, {}, frozenset())
    files = write_bindings(
        definitions,
        [
            ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("add",)),
            ImplementedInterface("Blob", "mitto/dom/blob.h"),
            ImplementedInterface("Window", "mitto/dom/window.h"),
        ],
    )

    body = files["v8_thing.cc"][files["v8_thing.cc"].index("void AddOperationCallback") :]
    assert "if (info.Length() >= 3) {" in body
    assert "if (V8Blob::ToWrappable(isolate, info[1])) {" in body
    assert body.index("info.Length() >= 3") < body.index("if (V8Blob::ToWrappable") < body.index("arg2_value;")


def test_a_pair_iterable_with_behaviour_takes_its_source_from_the_class() -> None:
    # Headers' iterable<ByteString, ByteString>.
    string = IdlType(TypeKind.STRING, "ByteString")
    callback = Argument("callback", IdlType(TypeKind.CALLBACK_FUNCTION, "ForEachIteratorCallback"), False, False, None)
    this_arg = Argument("thisArg", IdlType(TypeKind.ANY, "any"), True, False, None)

    def group(name: str, arguments: tuple[Argument, ...], returns: IdlType) -> OperationGroup:
        operation = Operation(name, arguments, returns, False, ExtendedAttributes(), ALWAYS)
        return OperationGroup(name, (operation,), False, len(arguments), ExtendedAttributes(), ALWAYS)

    iterator = IdlType(TypeKind.ITERATOR, "SyncIterator_Thing")
    iterable = CollectionLike(
        "iterable",
        (),
        (
            group("entries", (), iterator),
            group("keys", (), iterator),
            group("values", (), iterator),
            group("forEach", (callback, this_arg), UNDEFINED),
        ),
        "entries",
        iterator="SyncIterator_Thing",
        key_type=string,
        value_type=string,
    )

    source = _bindings_of(
        _interface(collection=iterable), ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("iterable",))
    )

    assert '#include "mitto/bindings/pair_iterable.h"' in source
    for kind in ("kKeyValue", "kKey", "kValue"):
        assert f"impl->CreateIterationSource(), PairIterationKind::{kind})" in source
    # The iterator is of the receiver's realm, as bind_gen makes it with the receiver's ScriptState.
    assert "const v8::Local<v8::Context> context = ReceiverRealmScope::CreationContext(isolate);" in source
    assert "NewPairIterator(context, V8SyncIterator_Thing::kWrapperTypeInfo," in source
    assert "impl->CreateIterationSource()->ForEach(isolate, arg1_callback, info[1], info.This());" in source
    assert "v8::Symbol::GetIterator(isolate)" in source


def test_a_pair_iterable_that_is_missing_writes_no_source() -> None:
    string = IdlType(TypeKind.STRING, "USVString")
    iterator = IdlType(TypeKind.ITERATOR, "SyncIterator_Thing")
    entries = Operation("entries", (), iterator, False, ExtendedAttributes(), ALWAYS)
    iterable = CollectionLike(
        "iterable",
        (),
        (OperationGroup("entries", (entries,), False, 0, ExtendedAttributes(), ALWAYS),),
        "entries",
        iterator="SyncIterator_Thing",
        key_type=string,
        value_type=string,
    )

    source = _bindings_of(
        _interface(collection=iterable), ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=())
    )

    assert "CreateIterationSource" not in source


def test_a_union_of_a_class_and_a_string_is_a_value_the_class_makes() -> None:
    # FormData's get(), (File or USVString)?, and getAll(), sequence<(File or USVString)>.
    union = IdlType(
        TypeKind.UNION,
        "Blob or USVString",
        members=(IdlType(TypeKind.INTERFACE, "Blob"), IdlType(TypeKind.STRING, "USVString")),
    )
    nullable = IdlType(TypeKind.UNION, "Blob or USVString", nullable=True, members=union.members)
    get = Operation("get", (), nullable, False, ExtendedAttributes(), ALWAYS)
    get_all = Operation(
        "getAll", (), IdlType(TypeKind.SEQUENCE, "sequence", members=(union,)), False, ExtendedAttributes(), ALWAYS
    )
    thing = _interface(
        operation_groups=(
            OperationGroup("get", (get,), False, 0, ExtendedAttributes(), ALWAYS),
            OperationGroup("getAll", (get_all,), False, 0, ExtendedAttributes(), ALWAYS),
        )
    )
    blob = _interface(name="Blob", tag=3, max_subclass_tag=3)
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Blob", "Thing", "Window"),
        exposed=tuple(ExposedConstruct(n, "interface", n, ALWAYS) for n in ("Blob", "Thing", "Window")),
    )
    definitions = Definitions({"Thing": thing, "Blob": blob, "Window": window}, {}, {}, {}, frozenset())
    files = write_bindings(
        definitions,
        [
            ImplementedInterface("Thing", "mitto/dom/thing.h"),
            ImplementedInterface("Blob", "mitto/dom/blob.h"),
            ImplementedInterface("Window", "mitto/dom/window.h"),
        ],
    )

    source = files["v8_thing.cc"]
    assert "v8::Local<v8::Value> result = impl->Get();" in source
    assert "info.GetReturnValue().Set(result);" in source
    assert "std::vector<v8::Local<v8::Value>> result = impl->GetAll();" in source
    assert "info.GetReturnValue().Set(ToV8Array(isolate, result));" in source


def test_a_union_of_undefined_and_a_class_is_a_value_the_class_makes() -> None:
    # StylePropertyMapReadOnly's get(), (undefined or CSSStyleValue): the class gives undefined or the value's wrapper.
    union = IdlType(TypeKind.UNION, "undefined or Value", members=(UNDEFINED, IdlType(TypeKind.INTERFACE, "Value")))
    get = Operation("get", (), union, False, ExtendedAttributes(), ALWAYS)
    thing = _interface(operation_groups=(OperationGroup("get", (get,), False, 0, ExtendedAttributes(), ALWAYS),))
    value = _interface(name="Value", tag=3, max_subclass_tag=3)
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Value", "Window"),
        exposed=tuple(ExposedConstruct(n, "interface", n, ALWAYS) for n in ("Thing", "Value", "Window")),
    )
    definitions = Definitions({"Thing": thing, "Value": value, "Window": window}, {}, {}, {}, frozenset())
    files = write_bindings(
        definitions,
        [
            ImplementedInterface("Thing", "mitto/dom/thing.h"),
            ImplementedInterface("Value", "mitto/dom/value.h"),
            ImplementedInterface("Window", "mitto/dom/window.h"),
        ],
    )

    source = files["v8_thing.cc"]
    assert "v8::Local<v8::Value> result = impl->Get();" in source
    assert "info.GetReturnValue().Set(result);" in source
    assert '#include "mitto/dom/value.h"' in source


def test_overloads_with_optional_arguments_choose_by_count_then_by_type() -> None:
    # Window's postMessage(message, USVString targetOrigin, optional sequence<object> transfer = []) and
    # postMessage(message, optional options = {}).
    objects = IdlType(TypeKind.SEQUENCE, "sequence<object>", members=(IdlType(TypeKind.OBJECT, "object"),))
    group, dictionaries = _post_message_overloads(
        Argument("targetOrigin", IdlType(TypeKind.STRING, "USVString"), False, False, None),
        Argument("transfer", objects, True, False, "[]"),
    )

    source = _bindings_of(
        _interface(operation_groups=(group,)),
        ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("postMessage",)),
        dictionaries,
    )

    body = source[source.index("void PostMessageOperationCallback") :]
    # Three arguments take the first overload, two choose by the second's type, and one takes the second overload.
    three = body.index("if (info.Length() >= 3) {")
    two = body.index("if (info.Length() == 2) {")
    by_type = body.index("if (info[1]->IsUndefined() || info[1]->IsNull() || info[1]->IsObject()) {")
    assert body.index("if (info.Length() < 1) {") < three < two < by_type
    assert body.count("impl->PostMessage(") == 4


def test_an_optional_any_argument_is_given_where_a_later_argument_is() -> None:
    # Observable's reduce(Reducer reducer, optional any initialValue, optional SubscribeOptions options = {}): bind_gen
    # calls the class without initialValue only where it and every argument after it are undefined. An optional
    # argument of another type, and the last one, take undefined as none.
    anything = IdlType(TypeKind.ANY, "any")
    arguments = (
        Argument("initialValue", anything, True, False, None),
        Argument("label", IdlType(TypeKind.STRING, "DOMString"), True, False, None),
        Argument("last", anything, True, False, None),
    )
    operation = Operation("reduce", arguments, UNDEFINED, False, ExtendedAttributes(), ALWAYS)
    group = OperationGroup("reduce", (operation,), False, 0, ExtendedAttributes(), ALWAYS)

    source = _bindings_of(
        _interface(operation_groups=(group,)),
        ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("reduce",)),
    )

    body = source[source.index("void ReduceOperationCallback") :]
    assert "if (0 < NonUndefinedArgumentLength(info)) {" in body
    assert "if (!info[1]->IsUndefined()) {" in body
    assert "if (!info[2]->IsUndefined()) {" in body


def test_a_count_that_no_overload_takes_fails_overload_resolution() -> None:
    # setRangeText(DOMString replacement) and setRangeText(DOMString replacement, unsigned long start, unsigned long
    # end, optional SelectionMode selectionMode = "preserve"): two arguments take neither.
    string = IdlType(TypeKind.STRING, "DOMString")
    integer = IdlType(TypeKind.INTEGER, "unsigned long")
    replacement = Argument("replacement", string, False, False, None)
    raises = _extended("RaisesException")
    group = OperationGroup(
        "setRangeText",
        (
            Operation("setRangeText", (replacement,), UNDEFINED, False, raises, ALWAYS),
            Operation(
                "setRangeText",
                (
                    replacement,
                    Argument("start", integer, False, False, None),
                    Argument("end", integer, False, False, None),
                    Argument("selectionMode", string, True, False, '"preserve"'),
                ),
                UNDEFINED,
                False,
                raises,
                ALWAYS,
            ),
        ),
        False,
        1,
        ExtendedAttributes(),
        ALWAYS,
    )

    source = _bindings_of(
        _interface(operation_groups=(group,)),
        ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("setRangeText",)),
    )

    body = source[source.index("void SetRangeTextOperationCallback") :]
    body = body[: body.index("\n}\n")]
    four = body.index("if (info.Length() >= 4) {")
    three = body.index("if (info.Length() == 3) {")
    two = body.index("if (info.Length() == 2) {")
    assert body.index("if (info.Length() < 1) {") < four < three < two
    assert body.index('exception_state.ThrowTypeError("Overload resolution failed.");', two) < body.index(
        "impl->SetRangeText(arg1_replacement, exception_state);"
    )
    assert body.count("impl->SetRangeText(") == 3


def test_a_nullable_interface_whose_default_is_null_is_no_object() -> None:
    # MessageEventInit's source and userActivation.
    types = TypeMapper(frozenset({"EventTarget"}), frozenset())
    source = IdlType(TypeKind.INTERFACE, "EventTarget", nullable=True)

    assert types.default_value(source, "null", "a") == "nullptr"
    with pytest.raises(UnhandledError, match="default value"):
        TypeMapper(frozenset(), frozenset()).default_value(source, "null", "b")


def test_a_class_with_a_window_alias_gives_the_window_both_names() -> None:
    # PermissionsPolicy's [LegacyWindowAlias=FeaturePolicy]: the alias is the same interface object.
    thing = _interface(extended_attributes=ExtendedAttributes((("LegacyWindowAlias", ("OldThing",)),)))
    exposed = (
        ExposedConstruct("Thing", "interface", "Thing", ALWAYS),
        ExposedConstruct("Window", "interface", "Window", ALWAYS),
        ExposedConstruct("OldThing", "alias", "Thing", ALWAYS),
    )
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Window"),
        exposed=exposed,
    )
    definitions = Definitions({"Thing": thing, "Window": window}, {}, {}, {}, frozenset())
    implemented = [
        ImplementedInterface("Thing", "mitto/dom/thing.h"),
        ImplementedInterface("Window", "mitto/dom/window.h"),
    ]

    source = write_bindings(definitions, implemented)["v8_window.cc"]

    assert '{"Thing", &V8Thing::kWrapperTypeInfo, ExposedConstructInfo::Kind::kInterfaceObject' in source
    assert '{"OldThing", &V8Thing::kWrapperTypeInfo, ExposedConstructInfo::Kind::kInterfaceObject' in source


def test_a_class_stringifier_gives_its_attributes_getter() -> None:
    # DOMTokenList's `stringifier attribute DOMString value`: Blink's toString() is the getter.
    value = Attribute("value", IdlType(TypeKind.STRING, "DOMString"), False, False, ExtendedAttributes(), ALWAYS)
    thing = _interface(attributes=(value,), stringifier="value")

    source = _bindings_of(thing, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    callback = source[source.index("void ToStringOperationCallback") :]
    assert "impl->Value()" in callback[: callback.index("\n}")]
    assert '"toString", kInterfaceName, ToStringOperationCallback, 0' in source


def test_a_call_with_a_receiver_makes_the_wrappers_it_returns_in_the_receivers_realm() -> None:
    # bind_gen converts a return value with the receiver's ScriptState::ForRelevantRealm(), and a static member's,
    # which has no receiver, with the current realm's.
    thing = IdlType(TypeKind.INTERFACE, "Thing")
    interface = _interface(
        attributes=(
            Attribute("next", thing, True, False, ExtendedAttributes(), ALWAYS),
            Attribute("first", thing, True, True, ExtendedAttributes(), ALWAYS),
        )
    )

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    getter = source[source.index("void NextAttributeGetCallback") :]
    getter = getter[: getter.index("\n}")]
    scope = "const ReceiverRealmScope receiver_realm(isolate, info.This());"
    assert getter.index("if (!impl) {") < getter.index(scope) < getter.index("impl->Next()")
    static_getter = source[source.index("void FirstAttributeGetCallback") :]
    static_getter = static_getter[: static_getter.index("\n}")]
    assert "receiver_realm" not in static_getter
    assert static_getter.index("const ReceiverRealmScope current_realm(isolate);") < static_getter.index(
        "Thing::First()"
    )
    assert '#include "mitto/bindings/per_context_data.h"' in source


def test_a_node_wrap_in_own_context_member_wraps_its_node_in_the_realm_of_its_roots_document() -> None:
    # bind_gen's [NodeWrapInOwnContext]: the node that TreeWalker or NodeIterator gives goes in the realm of the root's
    # document, null without a call where that realm has no context, while what the call makes stays in the receiver's.
    node = IdlType(TypeKind.INTERFACE, "Node", nullable=True)
    own = _extended("NodeWrapInOwnContext")
    next_node = Operation("nextNode", (), node, False, own, ALWAYS)
    interface = _interface(
        attributes=(Attribute("currentNode", node, True, False, own, ALWAYS),),
        operation_groups=(OperationGroup("nextNode", (next_node,), False, 0, own, ALWAYS),),
    )

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    for callback, call in (
        ("CurrentNodeAttributeGetCallback", "impl->CurrentNode()"),
        ("NextNodeOperationCallback", "impl->NextNode()"),
    ):
        body = source[source.index(f"void {callback}") :]
        body = body[: body.index("\n}")]
        receiver = body.index("const ReceiverRealmScope receiver_realm(isolate, info.This());")
        wrap = body.index("NodeWrapContext(isolate, *impl->Root(), ReceiverRealmScope::CreationContext(isolate))")
        null = body.index("info.GetReturnValue().SetNull();")
        scope = body.index("const ReceiverRealmScope node_realm(isolate, node_context);")
        # The realm of the root first, and null without calling the class where it has no context.
        assert receiver < wrap < null < body.index(call) < scope < body.index("info.GetReturnValue().Set(ToV8(")


def _location_attribute() -> Attribute:
    """Window's location: [PutForwards=href, LegacyUnforgeable, CrossOrigin=(Getter,Setter)] readonly Location."""
    extended = ExtendedAttributes(
        (("PutForwards", ("href",)), ("LegacyUnforgeable", ()), ("CrossOrigin", ("Getter", "Setter")))
    )
    return Attribute("location", IdlType(TypeKind.INTERFACE, "Location"), True, False, extended, ALWAYS)


def _href_attribute() -> Attribute:
    """Location's href: [CrossOrigin=Setter, RaisesException=Setter, LegacyUnforgeable] attribute USVString."""
    extended = ExtendedAttributes(
        (("CrossOrigin", ("Setter",)), ("RaisesException", ("Setter",)), ("LegacyUnforgeable", ()))
    )
    return Attribute("href", IdlType(TypeKind.STRING, "USVString"), False, False, extended, ALWAYS)


_EXPOSING_LOCATION = {
    "exposed_constructs": ("Window", "Location"),
    "exposed": (
        ExposedConstruct("Window", "interface", "Window", ALWAYS),
        ExposedConstruct("Location", "interface", "Location", ALWAYS),
    ),
}


def _with_a_window(location: Interface) -> tuple[Definitions, list[ImplementedInterface]]:
    """`location` with the Window that every Page has, which exposes it."""
    window = _interface(name="Window", extended_attributes=_extended("Global"), **_EXPOSING_LOCATION)
    definitions = Definitions({"Location": location, "Window": window}, {}, {}, {}, frozenset())
    return definitions, [
        ImplementedInterface("Location", "mitto/dom/location.h"),
        ImplementedInterface("Window", "mitto/dom/window.h"),
    ]


def _cross_origin_location(*attributes: Attribute) -> Interface:
    unforgeable = ExtendedAttributes((("CrossOrigin", ()), ("LegacyUnforgeable", ())))
    replace = Operation("replace", (), UNDEFINED, False, unforgeable, ALWAYS)
    return _interface(
        name="Location",
        attributes=(_href_attribute(), *attributes),
        operation_groups=(
            OperationGroup("replace", (replace,), False, 1, unforgeable, ALWAYS),
            _operation("reload", "LegacyUnforgeable"),
        ),
    )


def test_a_members_receiver_goes_unchecked_only_where_another_origin_may_reach_it() -> None:
    # bind_gen's cross_origin_check: [CrossOrigin] leaves an operation's receiver and an attribute's getter's unchecked,
    # [CrossOrigin=Setter] an attribute's setter's, and a static member has no receiver to check. So a window's location
    # goes unchecked both ways, and a Location's href only when set.
    getter = ExtendedAttributes((("CrossOrigin", ("Getter",)),))
    window = _interface(
        name="Window",
        extended_attributes=_extended("Global"),
        attributes=(
            _attribute("closed", "CrossOrigin"),
            Attribute("getter", BOOLEAN, True, False, getter, ALWAYS),
            _location_attribute(),
            _attribute("name", readonly=False),
            Attribute("first", BOOLEAN, False, True, ExtendedAttributes(), ALWAYS),
        ),
        operation_groups=(
            _operation("close", "CrossOrigin"),
            _operation("stop"),
        ),
        **_EXPOSING_LOCATION,
    )
    definitions = Definitions({"Location": _cross_origin_location(), "Window": window}, {}, {}, {}, frozenset())

    written = write_bindings(
        definitions,
        [
            ImplementedInterface("Location", "mitto/dom/location.h"),
            ImplementedInterface("Window", "mitto/dom/window.h"),
        ],
    )
    source = written["v8_window.cc"]

    def checks_of(name: str, file: str = "v8_window.cc") -> tuple[str, ...]:
        installs = " ".join(written[file].split("void InstallInterfaceTemplate")[1].split()).split(";")
        install = next(line for line in installs if f'"{name}", kInterfaceName' in line)
        return tuple(re.findall(r"CrossOriginCheck::k\w+", install))

    unchecked, checked = "CrossOriginCheck::kDoNotCheck", "CrossOriginCheck::kCheck"
    assert checks_of("closed") == checks_of("getter") == (unchecked, checked)
    assert checks_of("location") == checks_of("first") == (unchecked, unchecked)
    assert checks_of("name") == (checked, checked)
    assert checks_of("close") == (unchecked,)
    assert checks_of("stop") == (checked,)
    assert checks_of("href", "v8_location.cc") == (checked, unchecked)
    assert checks_of("replace", "v8_location.cc") == (unchecked,)
    assert checks_of("reload", "v8_location.cc") == (checked,)
    assert (
        "  InstallCrossOriginProperties(isolate, instance_template, &mitto::Window::AccessCheckCallback, "
        "kCrossOriginProperties);"
    ) in source
    assert (
        "  InstallCrossOriginProperties(isolate, instance_template, &mitto::Location::AccessCheckCallback, "
        "kCrossOriginProperties);"
    ) in written["v8_location.cc"]

    # A call that goes unchecked has no realm of its receiver's, which may be of another origin, but a window's
    # Location, which bind_gen wraps in the window's realm whoever reads it, so that V8 checks each caller of another
    # origin.
    def realm_of(callback: str) -> str:
        body = source[source.index(f"{callback}(") :]
        body = body[: body.index("\n}")]
        return next(line.strip() for line in body.splitlines() if "ReceiverRealmScope" in line)

    current = "const ReceiverRealmScope current_realm(isolate);"
    receiver = "const ReceiverRealmScope receiver_realm(isolate, info.This());"
    assert realm_of("void ClosedAttributeGetCallback") == realm_of("void CloseOperationCallback") == current
    assert realm_of("void LocationAttributeGetCallback") == realm_of("void NameAttributeGetCallback") == receiver
    assert realm_of("void StopOperationCallback") == receiver
    assert realm_of("v8::Intercepted ClosedAttributeGetCallbackCrossOrigin") == current
    assert (
        realm_of("v8::Intercepted LocationAttributeGetCallbackCrossOrigin")
        == "const ReceiverRealmScope receiver_realm(isolate, info.Holder());"
    )


def _cross_origin_window(*attributes: Attribute) -> Interface:
    return _interface(
        name="Window",
        extended_attributes=_extended("Global"),
        attributes=attributes,
        operation_groups=(
            _operation("postMessage", "CrossOrigin", length=1),
            _operation("close", "CrossOrigin"),
            _operation("blur", "CrossOrigin"),
            _operation("stop"),
        ),
        exposed_constructs=("Window",),
        exposed=(ExposedConstruct("Window", "interface", "Window", ALWAYS),),
    )


def test_a_window_gives_another_origin_its_cross_origin_members_from_bind_gens_tables() -> None:
    # bind_gen's make_cross_origin_property_callbacks_and_install_node(): the attributes that another origin may read
    # or set, in the interface's order, with the callbacks of their getters and setters and the "...CrossOrigin" ones
    # that a read and a write call, and the operations by name, a Known Gap's with its member.
    window = dataclasses.replace(
        _cross_origin_window(
            _attribute("closed", "CrossOrigin"),
            _location_attribute(),
            _attribute("name"),
            _attribute("opener", "CrossOrigin"),
        ),
        **_EXPOSING_LOCATION,
    )
    definitions = Definitions({"Location": _cross_origin_location(), "Window": window}, {}, {}, {}, frozenset())
    implemented = [
        ImplementedInterface("Location", "mitto/dom/location.h"),
        ImplementedInterface("Window", "mitto/dom/window.h", missing=("blur",)),
    ]

    source = write_bindings(definitions, implemented)["v8_window.cc"]

    assert '#include "mitto/bindings/cross_origin_properties.h"' in source
    tables = source[source.index("constexpr CrossOriginAttributeTableEntry") :]
    tables = tables[: tables.index("void InstallInterfaceTemplate")]
    blur = re.search(r"&kKnownGapMembers\[(\d+)\]", tables)
    assert blur is not None
    # The Known Gap's member that its own install names, which the table of Known Gaps holds once.
    install = next(line for line in source.splitlines() if 'signature, "blur", kInterfaceName' in line)
    assert f"kKnownGapMembers[{blur.group(1)}])" in install
    assert source.count('{"blur", &V8Window::kWrapperTypeInfo') == 1
    assert tables == "\n".join(
        [
            "constexpr CrossOriginAttributeTableEntry kCrossOriginAttributeTable[] = {",
            '    {"closed", ClosedAttributeGetCallback, nullptr, ClosedAttributeGetCallbackCrossOrigin, nullptr},',
            '    {"location", LocationAttributeGetCallback, LocationAttributeSetCallback, '
            "LocationAttributeGetCallbackCrossOrigin, LocationAttributeSetCallbackCrossOrigin},",
            '    {"opener", OpenerAttributeGetCallback, nullptr, OpenerAttributeGetCallbackCrossOrigin, nullptr},',
            "};",
            "",
            "constexpr CrossOriginOperationTableEntry kCrossOriginOperationTable[] = {",
            f'    {{"blur", &KnownGapOperation, 0, &kKnownGapMembers[{blur.group(1)}]}},',
            '    {"close", CloseOperationCallback, 0, nullptr},',
            '    {"postMessage", PostMessageOperationCallback, 1, nullptr},',
            "};",
            "",
            "constexpr CrossOriginProperties kCrossOriginProperties = {",
            "    &V8Window::kWrapperTypeInfo,",
            "    kCrossOriginAttributeTable,",
            "    kCrossOriginOperationTable,",
            "    &mitto::Window::FailedAccessCheckFor,",
            "    nullptr,",
            "    nullptr,",
            "    nullptr,",
            "};",
            "",
            "",
        ]
    )
    # The getter that a read calls takes the holder as its receiver and makes its wrappers in the current realm.
    body = source[source.index("v8::Intercepted ClosedAttributeGetCallbackCrossOrigin(v8::Local<v8::Name> property,") :]
    body = body[: body.index("\n}")]
    assert "ToWrappableOf<mitto::Window>(isolate, V8Window::kWrapperTypeInfo, info.Holder());" in body
    assert body.index("const ReceiverRealmScope current_realm(isolate);") < body.index("impl->Closed()")
    # A write of the window's location takes [PutForwards]'s steps on the holder, through V8, so that it reaches the
    # window's Location as another origin's caller and sets its href there, as bind_gen's does.
    body = source[
        source.index("v8::Intercepted LocationAttributeSetCallbackCrossOrigin(v8::Local<v8::Name> property,") :
    ]
    body = body[: body.index("\n}")]
    get = body.index('info.Holder()->Get(context, v8::String::NewFromUtf8Literal(isolate, "location"))')
    put = body.index('->Set(context, v8::String::NewFromUtf8Literal(isolate, "href"), v8_value)')
    assert get < body.index('ThrowTypeError(isolate, "The attribute value is not an object");') < put


def test_a_location_gives_another_origin_its_href_setter_and_replace() -> None:
    # bind_gen's tables for Location: href, which another origin may only set, through a setter that converts the
    # value in the current realm and calls the class's with the holder as its receiver, and replace(); no children,
    # and the window's SecurityError for the rest.
    definitions, implemented = _with_a_window(_cross_origin_location(_attribute("origin")))

    source = write_bindings(definitions, implemented)["v8_location.cc"]

    tables = source[source.index("constexpr CrossOriginAttributeTableEntry") :]
    tables = tables[: tables.index("void InstallInterfaceTemplate")]
    assert tables == "\n".join(
        [
            "constexpr CrossOriginAttributeTableEntry kCrossOriginAttributeTable[] = {",
            '    {"href", nullptr, HrefAttributeSetCallback, nullptr, HrefAttributeSetCallbackCrossOrigin},',
            "};",
            "",
            "constexpr CrossOriginOperationTableEntry kCrossOriginOperationTable[] = {",
            '    {"replace", ReplaceOperationCallback, 1, nullptr},',
            "};",
            "",
            "constexpr CrossOriginProperties kCrossOriginProperties = {",
            "    &V8Location::kWrapperTypeInfo,",
            "    kCrossOriginAttributeTable,",
            "    kCrossOriginOperationTable,",
            "    &mitto::Location::FailedAccessCheckFor,",
            "    nullptr,",
            "    nullptr,",
            "    nullptr,",
            "};",
            "",
            "",
        ]
    )
    body = source[source.index("v8::Intercepted HrefAttributeSetCallbackCrossOrigin(v8::Local<v8::Name> property,") :]
    body = body[: body.index("\n}")]
    lines = [line.strip() for line in body.splitlines()]
    holder = lines.index("ToWrappableOf<mitto::Location>(isolate, V8Location::kWrapperTypeInfo, info.Holder());")
    realm = lines.index("const ReceiverRealmScope current_realm(isolate);")
    assert holder < realm < lines.index("impl->SetHref(value, exception_state);")
    assert "v8_value" in body[body.index("ExceptionState exception_state(isolate);") : body.index("impl->SetHref")]


def test_a_cross_origin_operation_with_overloads_left_out_has_its_member() -> None:
    # The overloads that no "x/N" names go to the Known Gap's callback, which reads the member's table entry, so the
    # function that another origin gets has it too, as the operation's install does.
    string = IdlType(TypeKind.STRING, "DOMString")
    cross_origin = _extended("CrossOrigin")
    overloads = tuple(
        Operation(
            "postMessage",
            tuple(Argument(f"argument{index}", string, False, False, None) for index in range(count)),
            UNDEFINED,
            False,
            cross_origin,
            ALWAYS,
        )
        for count in (1, 2)
    )
    window = _interface(
        name="Window",
        extended_attributes=_extended("Global"),
        operation_groups=(OperationGroup("postMessage", overloads, False, 1, cross_origin, ALWAYS),),
        exposed_constructs=("Window",),
        exposed=(ExposedConstruct("Window", "interface", "Window", ALWAYS),),
    )
    definitions = Definitions({"Window": window}, {}, {}, {}, frozenset())
    implemented = ImplementedInterface("Window", "mitto/dom/window.h", implemented=("postMessage/1",))

    source = write_bindings(definitions, [implemented])["v8_window.cc"]

    row = re.search(r'\{"postMessage", PostMessageOperationCallback, 1, &kKnownGapMembers\[(\d+)\]\}', source)
    assert row is not None
    install = next(line for line in source.splitlines() if 'signature, "postMessage", kInterfaceName' in line)
    assert f"kKnownGapMembers[{row.group(1)}])" in install


def test_a_window_with_no_cross_origin_member_has_empty_tables() -> None:
    # C++ has no array of no entries.
    window = _interface(
        name="Window",
        extended_attributes=_extended("Global"),
        attributes=(_attribute("name"),),
        exposed_constructs=("Window",),
        exposed=(ExposedConstruct("Window", "interface", "Window", ALWAYS),),
    )
    definitions = Definitions({"Window": window}, {}, {}, {}, frozenset())

    source = write_bindings(definitions, [ImplementedInterface("Window", "mitto/dom/window.h")])["v8_window.cc"]

    assert "kCrossOriginAttributeTable" not in source
    assert (
        "constexpr CrossOriginProperties kCrossOriginProperties = {\n    &V8Window::kWrapperTypeInfo,\n    {},\n    {},\n"
        "    &mitto::Window::FailedAccessCheckFor,\n" in source
    )


def test_an_attribute_that_another_origin_may_set_needs_a_setter_of_the_class() -> None:
    # A Known Gap's setter, or a read-only attribute's none, has nothing that another origin's write could call.
    setter = ExtendedAttributes((("CrossOrigin", ("Setter",)),))
    window = _cross_origin_window(Attribute("href", BOOLEAN, True, False, setter, ALWAYS))
    definitions = Definitions({"Window": window}, {}, {}, {}, frozenset())

    with pytest.raises(
        UnhandledError, match=r"^attribute Window\.href: a Known Gap's setter, or none, across origins$"
    ):
        write_bindings(definitions, [ImplementedInterface("Window", "mitto/dom/window.h")])


def test_a_cross_origin_member_has_to_be_on_the_instance() -> None:
    # The interceptors give the callbacks that the instance's own properties have, as bind_gen's tables do, so a
    # [CrossOrigin] member on the prototype is no member that they could give.
    definitions, implemented = _with_a_window(
        _interface(name="Location", attributes=(_attribute("ancestor", "CrossOrigin"),))
    )

    with pytest.raises(UnhandledError, match=r"^attribute Location\.ancestor: a \[CrossOrigin\] member that the"):
        write_bindings(definitions, implemented)


def test_a_put_forwards_setter_sets_the_forwarded_attribute_through_v8() -> None:
    # Element's [PutForwards=value] classList: bind_gen's make_steps_of_put_forwards().
    list_type = IdlType(TypeKind.INTERFACE, "Thing")
    forwards = ExtendedAttributes((("PutForwards", ("value",)),))
    attribute = Attribute("classList", list_type, True, False, forwards, ALWAYS)
    thing = _interface(attributes=(attribute,))

    source = _bindings_of(thing, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    setter = source[source.index("void ClassListAttributeSetCallback") :]
    setter = setter[: setter.index("\n}")]
    assert 'v8::String::NewFromUtf8Literal(isolate, "classList")' in setter
    assert '"The attribute value is not an object"' in setter
    assert 'v8::String::NewFromUtf8Literal(isolate, "value"), info[0]' in setter


def test_an_observable_array_is_the_class_s_own_and_its_setter_takes_a_sequence() -> None:
    # DocumentOrShadowRoot's adoptedStyleSheets.
    array = IdlType(TypeKind.OBSERVABLE_ARRAY, "ObservableArray", members=(IdlType(TypeKind.INTERFACE, "Thing"),))
    attribute = Attribute("things", array, False, False, ExtendedAttributes(), ALWAYS)
    thing = _interface(attributes=(attribute,))

    source = _bindings_of(thing, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    getter = source[source.index("void ThingsAttributeGetCallback") :]
    assert "info.GetReturnValue().Set(impl->Things()->ToV8(isolate));" in getter[: getter.index("\n}")]
    setter = source[source.index("void ThingsAttributeSetCallback") :]
    setter = setter[: setter.index("\n}")]
    assert "std::vector<mitto::Thing*> value;" in setter
    assert "IterateSequence(isolate, info[0], exception_state, " in setter
    assert "impl->SetThings(value, exception_state);" in setter


def test_an_attribute_setter_of_an_enumeration_ignores_another_string_with_blinks_warning() -> None:
    # History's scrollRestoration: Web IDL's attribute setter returns for a string that is none of the enumeration's,
    # and bind_gen's ReportInvalidEnumSetToAttribute() warns in the console.
    mode = IdlType(TypeKind.ENUMERATION, "ScrollRestoration")
    attribute = Attribute("scrollRestoration", mode, False, False, ExtendedAttributes(), ALWAYS)
    thing = _interface(attributes=(attribute,))
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Window"),
        exposed=tuple(ExposedConstruct(name, "interface", name, ALWAYS) for name in ("Thing", "Window")),
    )
    definitions = Definitions(
        {"Thing": thing, "Window": window}, {}, {}, {"ScrollRestoration": ("auto", "manual")}, frozenset()
    )
    implemented = [
        ImplementedInterface("Thing", "mitto/dom/thing.h"),
        ImplementedInterface("Window", "mitto/dom/window.h"),
    ]
    source = write_bindings(definitions, implemented)["v8_thing.cc"]

    setter = source[source.index("void ScrollRestorationAttributeSetCallback") :]
    setter = setter[: setter.index("\n}")]
    assert 'u"auto", u"manual"' in setter
    assert "FromV8EnumerationForSetter(isolate, info[0], " in setter
    assert '"ScrollRestoration", &value)' in setter
    assert "FromV8Enumeration(" not in setter
    assert "impl->SetScrollRestoration(value);" in setter


def test_a_factory_function_with_behaviour_calls_the_class_and_the_window_installs_it() -> None:
    # HTMLImageElement's [LegacyFactoryFunction=Image(optional unsigned long width, optional unsigned long height)].
    width = Argument("width", IdlType(TypeKind.INTEGER, "unsigned long"), True, False, None)
    height = Argument("height", IdlType(TypeKind.INTEGER, "unsigned long"), True, False, None)
    image = Operation(
        "Image", (width, height), IdlType(TypeKind.INTERFACE, "Thing"), False, ExtendedAttributes(), ALWAYS
    )
    group = OperationGroup("Image", (image,), False, 0, ExtendedAttributes(), ALWAYS)
    thing = _interface(legacy_factory_functions=(group,))
    exposed = (
        ExposedConstruct("Thing", "interface", "Thing", ALWAYS),
        ExposedConstruct("Window", "interface", "Window", ALWAYS),
        ExposedConstruct("Image", "factory function", "Thing", ALWAYS, length=0),
    )
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Window"),
        exposed=exposed,
    )
    definitions = Definitions({"Thing": thing, "Window": window}, {}, {}, {}, frozenset())
    implemented = [
        ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("Image",)),
        ImplementedInterface("Window", "mitto/dom/window.h"),
    ]

    files = write_bindings(definitions, implemented)

    assert "static void ImageLegacyFactoryFunctionCallback(" in files["v8_thing.h"]
    source = files["v8_thing.cc"]
    assert "mitto::Thing::CreateForJSConstructor(arg1_width, arg2_height)" in source
    assert "ExceptionMessages::ConstructorCalledAsFunction()" in source
    assert "&V8Thing::ImageLegacyFactoryFunctionCallback}" in files["v8_window.cc"]


def test_a_dedicated_workers_global_object_has_what_workers_expose() -> None:
    # Once DedicatedWorkerGlobalScope has a class, a construct that only workers expose gets a table, and the worker's
    # global object a function of its own that sets it up; until then, neither.
    thing = _interface(name="WorkerThing", exposure=(("Worker", None),))

    def global_object(name: str, tag: int, exposure: str, names: tuple[str, ...]) -> Interface:
        return _interface(
            name=name,
            tag=tag,
            max_subclass_tag=tag,
            exposure=((exposure, None),),
            extended_attributes=_extended("Global"),
            exposed_constructs=names,
            exposed=tuple(ExposedConstruct(construct, "interface", construct, ALWAYS) for construct in names),
        )

    window = global_object("Window", 2, "Window", ("Window",))
    worker = global_object(
        "DedicatedWorkerGlobalScope", 3, "DedicatedWorker", ("DedicatedWorkerGlobalScope", "WorkerThing")
    )
    definitions = Definitions(
        {"WorkerThing": thing, "Window": window, "DedicatedWorkerGlobalScope": worker}, {}, {}, {}, frozenset()
    )
    window_class = ImplementedInterface("Window", "mitto/dom/window.h")
    worker_class = ImplementedInterface("DedicatedWorkerGlobalScope", "mitto/dom/dedicated_worker_global_scope.h")

    with_workers = write_bindings(definitions, [window_class, worker_class])
    without = write_bindings(definitions, [window_class])

    def tables(files: dict[str, str]) -> str:
        return "".join(content for name, content in files.items() if name.startswith("interfaces_without_class_"))

    assert "void InstallWorkerInterfaceObjects(v8::Local<v8::Context> context);" in with_workers["interface_objects.h"]
    assert "V8DedicatedWorkerGlobalScope::kWrapperTypeInfo" in with_workers["interface_objects.cc"]
    assert '"WorkerThing"' in tables(with_workers)
    assert "InstallWorkerInterfaceObjects" not in without["interface_objects.h"]
    assert '"WorkerThing"' not in tables(without)


def _worklet_definitions(member: Attribute) -> tuple[Definitions, list[ImplementedInterface]]:
    """A window and a paint worklet that both expose Thing, which has `member`."""
    thing = _interface(exposure=(("Window", None), ("PaintWorklet", None)), attributes=(member,))

    def global_object(name: str, tag: int, exposure: str) -> Interface:
        names = (name, "Thing")
        return _interface(
            name=name,
            tag=tag,
            max_subclass_tag=tag,
            exposure=((exposure, None),),
            extended_attributes=_extended("Global"),
            exposed_constructs=names,
            exposed=tuple(ExposedConstruct(construct, "interface", construct, ALWAYS) for construct in names),
        )

    interfaces = {
        "Thing": thing,
        "Window": global_object("Window", 2, "Window"),
        "PaintWorkletGlobalScope": global_object("PaintWorkletGlobalScope", 3, "PaintWorklet"),
    }
    return Definitions(interfaces, {}, {}, {}, frozenset()), [
        ImplementedInterface("Window", "mitto/dom/window.h"),
        ImplementedInterface("PaintWorkletGlobalScope", "mitto/dom/paint_worklet_global_scope.h"),
    ]


def test_a_paint_worklets_global_object_has_what_worklets_expose() -> None:
    definitions, implemented = _worklet_definitions(_attribute("size"))

    files = write_bindings(definitions, implemented)
    without = write_bindings(definitions, implemented[:1])

    header = files["interface_objects.h"]
    assert "void InstallPaintWorkletInterfaceObjects(v8::Local<v8::Context> context);" in header
    assert "// once a paint worklet's context exists." in header
    assert "V8PaintWorkletGlobalScope::kWrapperTypeInfo" in files["interface_objects.cc"]
    assert "InstallPaintWorkletInterfaceObjects" not in without["interface_objects.h"]


@pytest.mark.parametrize(
    ("exposed", "context_dependent", "written"),
    [
        # A window's isolate makes the template that its worklets take too, so what is the window's alone waits for the
        # context.
        ("Exposed=Window", True, True),
        ("Exposed=Window", False, False),
        ("Exposed=Window,Worker,Worklet", False, True),
        # is_window() says no in a worker and in a worklet.
        ("Exposed=Window,Worker", True, False),
        ("Exposed=PaintWorklet", True, False),
    ],
)
def test_a_worklet_gets_no_member_that_it_does_not_expose(exposed: str, context_dependent: bool, written: bool) -> None:
    condition = Condition(other=(exposed,), context_dependent=context_dependent)
    definitions, implemented = _worklet_definitions(_attribute("size", condition=condition))

    if written:
        write_bindings(definitions, implemented)
    else:
        with pytest.raises(UnhandledError, match=r"Thing\.size: .* does not tell a worklet apart"):
            write_bindings(definitions, implemented)


def test_a_stringifier_has_the_condition_of_its_declaration() -> None:
    # DOMMatrixReadOnly's stringifier is [Exposed=Window], so a worker's DOMMatrixReadOnly has no toString().
    on_window = Condition(other=("Exposed=Window",), context_dependent=True)
    thing = _interface(exposure=(("Window", None), ("Worker", None)), stringifier="", stringifier_condition=on_window)
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Window"),
        exposed=(
            ExposedConstruct("Thing", "interface", "Thing", ALWAYS),
            ExposedConstruct("Window", "interface", "Window", ALWAYS),
        ),
    )
    definitions = Definitions({"Thing": thing, "Window": window}, {}, {}, {}, frozenset())

    files = write_bindings(definitions, [ImplementedInterface("Window", "mitto/dom/window.h")])

    tables = "".join(content for name, content in files.items() if name.startswith("interfaces_without_class_"))
    assert "data->is_window()" in tables


def test_a_class_declared_in_a_shared_header_is_included_from_it() -> None:
    # svg_elements.h declares the classes of SVG that have nothing of their own, which interfaces.gni's `header` names.
    part = _interface(name="Part", tag=3, max_subclass_tag=3)
    thing = _interface(
        attributes=(Attribute("part", IdlType(TypeKind.INTERFACE, "Part"), True, False, ExtendedAttributes(), ALWAYS),)
    )
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Part", "Thing", "Window"),
        exposed=tuple(ExposedConstruct(name, "interface", name, ALWAYS) for name in ("Part", "Thing", "Window")),
    )
    definitions = Definitions({"Part": part, "Thing": thing, "Window": window}, {}, {}, {}, frozenset())
    implemented = [
        ImplementedInterface("Part", "mitto/dom/parts.h"),
        ImplementedInterface("Thing", "mitto/dom/thing.h"),
        ImplementedInterface("Window", "mitto/dom/window.h"),
    ]

    files = write_bindings(definitions, implemented)

    assert '#include "mitto/dom/parts.h"' in files["v8_part.cc"]
    assert '#include "mitto/dom/parts.h"' in files["v8_thing.cc"]
    assert "mitto/dom/part.h" not in files["v8_thing.cc"]


def test_a_class_with_indexed_and_named_getters_has_interceptors_that_call_it() -> None:
    source = _bindings_of(
        _collection("indexed getter", "named getter"), ImplementedInterface("Thing", "mitto/dom/thing.h")
    )

    assert "return HolderOf(isolate, holder)->Length();" in source
    assert "return ToV8(isolate, HolderOf(isolate, holder)->Item(index));" in source
    assert "const auto result = HolderOf(isolate, holder)->NamedItem(name);" in source
    assert "return HolderOf(isolate, holder)->NamedPropertyEnumerator();" in source
    assert "return HolderOf(isolate, holder)->NamedPropertyQuery(name);" in source
    assert "    kNamedPropertiesUnenumerable,\n    nullptr,\n    nullptr,\n    nullptr,\n};" in source
    assert "InstallIndexedAndNamedProperties(isolate, instance_template, kIndexedAndNamedProperties);" in source
    # %Array.prototype.values%, as Blink installs it for an indexed getter.
    assert "SetIntrinsicDataProperty(v8::Symbol::GetIterator(isolate), v8::kArrayProto_values," in source


def test_a_named_getter_alone_leaves_the_indices_to_it() -> None:
    source = _bindings_of(
        _collection("named getter", unenumerable=False), ImplementedInterface("Thing", "mitto/dom/thing.h")
    )

    assert "kIndexedAndNamedProperties = {\n    nullptr,\n    nullptr,\n    &NamedPropertyGetter," in source
    assert "    0,\n    nullptr,\n    nullptr,\n    nullptr,\n};" in source
    assert "kArrayProto_values" not in source


def test_a_not_enumerable_named_getter_gives_no_names() -> None:
    # HTMLFormElement's `[NotEnumerable] getter (RadioNodeList or Element) (DOMString name)`: bind_gen writes neither a
    # query nor an enumerator for it, its properties are not enumerable, and the class still says whether a name is
    # supported, for [[Set]].
    # Its return type is a union of classes that is not nullable, whose class gives null for no such property.
    union = IdlType(
        TypeKind.UNION,
        "(Thing or Window)",
        members=(IdlType(TypeKind.INTERFACE, "Thing"), IdlType(TypeKind.INTERFACE, "Window")),
    )
    collection = _collection("named getter", unenumerable=False)
    getter = collection.special_operations[0]
    operation = dataclasses.replace(getter.operation, return_type=union, extended_attributes=_extended("NotEnumerable"))
    not_enumerable = dataclasses.replace(
        collection, special_operations=(dataclasses.replace(getter, operation=operation),)
    )

    source = _bindings_of(not_enumerable, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert "  if (!result) {\n    return v8::Local<v8::Value>();\n  }" in source
    assert "NamedPropertyEnumerator" not in source
    assert "return HolderOf(isolate, holder)->NamedPropertyQuery(name);" in source
    assert (
        "    &NamedPropertyGetter,\n    nullptr,\n    &NamedPropertyQuery,\n    kNamedPropertiesUnenumerable," in source
    )


def test_the_plugin_elements_abuse_named_properties_as_bind_gen_says() -> None:
    # HTMLObjectElement's and HTMLEmbedElement's `[NotEnumerable] getter any (DOMString name)` and
    # `setter any (DOMString name, any value)`, of an interface with [LegacyOverrideBuiltIns]: bind_gen names both
    # among the interfaces that abuse named properties, whose setter runs for each assignment and says whether it
    # intercepted it and whose definer intercepts nothing, which the same declarations of another interface do not get.
    name = Argument("name", IdlType(TypeKind.STRING, "DOMString"), False, False, None)
    value = Argument("value", IdlType(TypeKind.ANY, "any"), False, False, None)
    any_type = IdlType(TypeKind.ANY, "any")
    getter = Operation("", (name,), any_type, False, _extended("NotEnumerable"), ALWAYS)
    setter = Operation("", (name, value), any_type, False, ExtendedAttributes(), ALWAYS)
    sources = {}
    for interface_name in ("HTMLObjectElement", "HTMLEmbedElement", "Thing"):
        interface = _interface(
            name=interface_name,
            extended_attributes=_extended("LegacyOverrideBuiltIns"),
            special_operations=(SpecialOperation("named getter", getter), SpecialOperation("named setter", setter)),
        )
        window = _interface(
            name="Window",
            tag=2,
            max_subclass_tag=2,
            extended_attributes=_extended("Global"),
            exposed_constructs=(interface_name, "Window"),
            exposed=tuple(ExposedConstruct(each, "interface", each, ALWAYS) for each in (interface_name, "Window")),
        )
        definitions = Definitions({interface_name: interface, "Window": window}, {}, {}, {}, frozenset())
        implemented = ImplementedInterface(interface_name, "mitto/dom/thing.h")
        files = write_bindings(definitions, [implemented, ImplementedInterface("Window", "mitto/dom/window.h")])
        sources[interface_name] = next(
            text for file, text in files.items() if file.endswith(".cc") and file != "v8_window.cc"
        )

    for interface_name in ("HTMLObjectElement", "HTMLEmbedElement"):
        assert "kNamedPropertiesOverrideBuiltIns | kNamedPropertiesAbused" in sources[interface_name]
        assert (
            "return HolderOf(isolate, holder)->AnonymousNamedSetter(name, property_value);" in sources[interface_name]
        )
    assert "kNamedPropertiesOverrideBuiltIns" in sources["Thing"]
    assert "kNamedPropertiesAbused" not in sources["Thing"]
    assert (
        "  HolderOf(isolate, holder)->AnonymousNamedSetter(name, property_value);\n  return true;" in sources["Thing"]
    )


def test_an_indexed_getter_takes_the_length_that_its_interface_inherits() -> None:
    # HTMLFormControlsCollection's `getter Node (unsigned long index)`, of an interface whose length is HTMLCollection's.
    collection = _collection("indexed getter")
    base = _interface(name="Base", tag=3, max_subclass_tag=4, attributes=collection.attributes)
    thing = dataclasses.replace(collection, parent="Base", tag=4, max_subclass_tag=4, attributes=())
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Base", "Thing", "Window"),
        exposed=tuple(ExposedConstruct(name, "interface", name, ALWAYS) for name in ("Base", "Thing", "Window")),
    )
    definitions = Definitions({"Base": base, "Thing": thing, "Window": window}, {}, {}, {}, frozenset())
    thing_class = ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("item", "indexed getter"))
    window_class = ImplementedInterface("Window", "mitto/dom/window.h")

    files = write_bindings(definitions, [ImplementedInterface("Base", "mitto/dom/base.h"), thing_class, window_class])

    assert "return HolderOf(isolate, holder)->Length();" in files["v8_thing.cc"]
    # The base's class, whose length is a Known Gap, gives the getter none.
    base_without_length = ImplementedInterface("Base", "mitto/dom/base.h", implemented=())
    with pytest.raises(UnhandledError, match="indexed getter of Thing: the C\\+\\+ writer needs the class's length"):
        write_bindings(definitions, [base_without_length, thing_class, window_class])


def test_a_getter_that_is_a_known_gap_has_no_interceptor() -> None:
    implemented = ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("length", "item", "namedItem"))

    source = _bindings_of(_collection("indexed getter", "named getter"), implemented)

    assert "InstallIndexedAndNamedProperties" not in source
    assert "kArrayProto_values" in source


def _string_map(*keys: str) -> Interface:
    """An interface like DOMStringMap, with a named getter, setter and deleter without identifiers."""
    string = IdlType(TypeKind.STRING, "DOMString")
    name = Argument("name", string, False, False, None)
    getter = Operation("", (name,), string, False, ExtendedAttributes(), ALWAYS)
    setter = Operation(
        "", (name, Argument("value", string, False, False, None)), UNDEFINED, False, _extended(*keys), ALWAYS
    )
    deleter = Operation("", (name,), UNDEFINED, False, ExtendedAttributes(), ALWAYS)
    return _interface(
        special_operations=(
            SpecialOperation("named getter", getter),
            SpecialOperation("named setter", setter),
            SpecialOperation("named deleter", deleter),
        ),
        extended_attributes=_extended("LegacyOverrideBuiltIns"),
    )


def test_a_named_setter_and_deleter_call_the_class() -> None:
    source = _bindings_of(_string_map("RaisesException"), ImplementedInterface("Thing", "mitto/dom/thing.h"))

    # A DOMString getter's class gives std::nullopt for no property.
    assert "const auto result = HolderOf(isolate, holder)->AnonymousNamedGetter(name);" in source
    assert "return ToV8String(isolate, *result);" in source
    assert "HolderOf(isolate, holder)->AnonymousNamedSetter(name, property_value, exception_state);" in source
    assert "return HolderOf(isolate, holder)->AnonymousNamedDeleter(name);" in source
    assert (
        "    kNamedPropertiesOverrideBuiltIns,\n    &NamedPropertySetter,\n    &NamedPropertyDeleter,\n    nullptr,\n};"
        in source
    )


def test_a_named_getter_and_deleter_that_raise_take_an_exception_state() -> None:
    # Storage's getItem() and removeItem(), which throw for a window that has gone.
    string = IdlType(TypeKind.STRING, "DOMString")
    nullable = IdlType(TypeKind.STRING, "DOMString", nullable=True)
    name = Argument("name", string, False, False, None)
    raises = _extended("RaisesException")
    getter = Operation("getItem", (name,), nullable, False, raises, ALWAYS)
    setter = Operation(
        "setItem", (name, Argument("value", string, False, False, None)), UNDEFINED, False, raises, ALWAYS
    )
    deleter = Operation("removeItem", (name,), UNDEFINED, False, raises, ALWAYS)
    interface = _interface(
        special_operations=(
            SpecialOperation("named getter", getter),
            SpecialOperation("named setter", setter),
            SpecialOperation("named deleter", deleter),
        ),
    )

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert (
        "  ExceptionState exception_state(isolate);\n"
        "  const auto result = HolderOf(isolate, holder)->GetItem(name, exception_state);\n"
        "  if (exception_state.HadException()) {\n"
        "    return v8::Local<v8::Value>();\n"
        "  }\n"
    ) in source
    assert (
        "  ExceptionState exception_state(isolate);\n"
        "  const bool deleted = HolderOf(isolate, holder)->RemoveItem(name, exception_state);\n"
        "  return deleted && !exception_state.HadException();\n"
    ) in source


def test_the_writer_refuses_what_it_cannot_install_of_named_properties() -> None:
    implemented = ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("named setter",))
    with pytest.raises(UnhandledError, match="interface Thing: a named setter or deleter needs the named getter"):
        _bindings_of(_string_map(), implemented)
    with pytest.raises(UnhandledError, match="interface Thing: an indexed setter needs the indexed getter"):
        _bindings_of(_collection("indexed setter"), ImplementedInterface("Thing", "mitto/dom/thing.h"))


def _list() -> Interface:
    """An interface like SVGNumberList, whose indexed getter, getItem(), and anonymous indexed setter raise
    exceptions."""
    thing = IdlType(TypeKind.INTERFACE, "Thing")
    index = Argument("index", IdlType(TypeKind.INTEGER, "unsigned long"), False, False, None)
    get_item = Operation("getItem", (index,), thing, False, _extended("RaisesException"), ALWAYS)
    setter = Operation(
        "",
        (index, Argument("newItem", thing, False, False, None)),
        UNDEFINED,
        False,
        _extended("RaisesException"),
        ALWAYS,
    )
    return _interface(
        attributes=(
            Attribute("length", IdlType(TypeKind.INTEGER, "unsigned long"), True, False, ExtendedAttributes(), ALWAYS),
        ),
        operation_groups=(OperationGroup("getItem", (get_item,), False, 1, ExtendedAttributes(), ALWAYS),),
        special_operations=(SpecialOperation("indexed getter", get_item), SpecialOperation("indexed setter", setter)),
    )


def test_an_indexed_getter_and_setter_that_raise_take_an_exception_state() -> None:
    source = _bindings_of(_list(), ImplementedInterface("Thing", "mitto/dom/thing.h"))

    # The interceptor calls the getter only below the length, so an index past the end gives undefined.
    assert "const auto result = HolderOf(isolate, holder)->GetItem(index, exception_state);" in source
    assert "  if (exception_state.HadException()) {\n    return v8::Local<v8::Value>();\n  }" in source
    assert "HolderOf(isolate, holder)->AnonymousIndexedSetter(index, property_value, exception_state);" in source
    assert "    nullptr,\n    nullptr,\n    &IndexedPropertySetter,\n};" in source


def test_each_iterable_gets_an_iterator_of_its_own() -> None:
    # Blink's database merges an iterable's iterator into the interface, so the generator writes its table itself.
    pair = CollectionLike("iterable", (), (_operation("entries"),), "entries", iterator="SyncIterator_Thing")
    streamed = CollectionLike(
        "async iterable", (), (_operation("values"),), "values", iterator="AsyncIterator_Stream", has_return=True
    )
    window = _window(ExposedConstruct("Thing", "interface", "Thing", ALWAYS))
    interfaces = {
        "Window": window,
        "Thing": _interface(collection=pair),
        "Stream": _interface(name="Stream", collection=streamed),
    }
    definitions = Definitions(interfaces, {}, {}, {}, frozenset())

    iterators = cpp_writer._iterators(definitions, ["Thing", "Stream"])  # pyright: ignore[reportPrivateUsage]

    thing, thing_name, thing_parent = iterators["SyncIterator_Thing"]
    stream, stream_name, stream_parent = iterators["AsyncIterator_Stream"]
    assert (thing.kind, thing_name, thing_parent) == ("sync iterator", "Thing Iterator", "v8::kIteratorPrototype")
    assert [group.name for group in thing.operation_groups] == ["next"]
    assert (stream_name, stream_parent) == ("Stream AsyncIterator", "v8::kAsyncIteratorPrototype")
    assert [group.name for group in stream.operation_groups] == ["next", "return"]


def test_the_default_tojson_steps_read_json_attributes_of_each_interface_that_declares_tojson() -> None:
    to_json = Operation("toJSON", (), IdlType(TypeKind.OBJECT, "object"), False, ExtendedAttributes(), ALWAYS)
    group = OperationGroup("toJSON", (to_json,), False, 0, ExtendedAttributes(), ALWAYS)

    def attribute(name: str, idl_type: IdlType) -> Attribute:
        return Attribute(name, idl_type, True, False, ExtendedAttributes(), ALWAYS)

    long_type = IdlType(TypeKind.INTEGER, "long")
    base = _interface(
        name="Base",
        attributes=(
            attribute("a", long_type),
            attribute("p", IdlType(TypeKind.PROMISE, "Promise", members=(long_type,))),
        ),
        operation_groups=(group,),
    )
    middle = _interface(name="Middle", parent="Base", attributes=(attribute("m", long_type),))
    leaf = _interface(
        name="Leaf",
        parent="Middle",
        attributes=(
            attribute("b", IdlType(TypeKind.INTERFACE, "Base", nullable=True)),
            attribute("n", IdlType(TypeKind.ANY, "any")),
        ),
        operation_groups=(group,),
    )
    interfaces = {interface.name: interface for interface in (base, middle, leaf)}

    assert has_default_tojson(group)
    assert [a.name for a in default_tojson_attributes(leaf, interfaces, {})] == ["a", "b"]
    types = _types()
    assert types.json_attributes(default_tojson_attributes(leaf, interfaces, {}), "Leaf.toJSON") == 0
    _, source = types.write(set())
    assert 'constexpr JsonAttributeInfo kJsonAttributes0[] = {{"a", nullptr}, {"b", nullptr}};' in source
    assert "return kJsonAttributeLists[static_cast<size_t>(index)];" in source


def test_a_known_gap_may_make_an_object_of_a_class_that_makes_one_for_it() -> None:
    # HTMLCollection's class makes an empty one, and HTMLFormControlsCollection, without a class, gets one behind it.
    parents = {"HTMLCollection": None, "HTMLFormControlsCollection": "HTMLCollection", "Node": None, "Attr": "Node"}
    classes = {"HTMLCollection", "Node"}
    gaps = KnownGaps(parents, classes.__contains__, set(parents).__contains__, {"HTMLCollection"}.__contains__)

    def interface(name: str) -> IdlType:
        return IdlType(TypeKind.INTERFACE, name)

    assert gaps.default_is_safe(interface("HTMLCollection"))
    assert gaps.default_is_safe(interface("HTMLFormControlsCollection"))
    assert not gaps.default_is_safe(interface("Node"))
    assert not gaps.default_is_safe(interface("Attr"))
    assert gaps.object_behind("HTMLFormControlsCollection") == "kClass"
    assert gaps.object_behind("Attr") == "kNone"
    assert not gaps.refuses(_interface(name="HTMLCollection"), None)


def test_an_interface_without_a_class_that_inherits_from_an_event_class_has_an_event_behind_it() -> None:
    # The hook that makes an event gives TouchEvent a UIEvent, its nearest class, and TransitionEvent an Event.
    parents = {
        "EventTarget": None,
        "FileReader": "EventTarget",
        "Event": None,
        "TransitionEvent": "Event",
        "UIEvent": "Event",
        "TouchEvent": "UIEvent",
    }
    classes = {"EventTarget", "Event", "UIEvent"}
    gaps = KnownGaps(parents, classes.__contains__, set(parents).__contains__)

    assert gaps.object_behind("FileReader") == "kEventTarget"
    assert gaps.object_behind("TransitionEvent") == "kEvent"
    assert gaps.object_behind("TouchEvent") == "kEvent"
    assert gaps.default_is_safe(IdlType(TypeKind.INTERFACE, "TouchEvent"))


def _made(*implemented: str, constructor: bool = True) -> str:
    """The bindings of a class that a Known Gap may make, with a constructor that takes a boolean."""
    group = None
    if constructor:
        argument = Argument("on", BOOLEAN, False, False, None)
        operation = Operation("constructor", (argument,), UNDEFINED, False, ExtendedAttributes(), ALWAYS)
        group = OperationGroup("constructor", (operation,), False, 1, ExtendedAttributes(), ALWAYS)
    interface = _interface(attributes=(_attribute("on"),), constructor_group=group)
    implemented_interface = ImplementedInterface(
        "Thing", "mitto/dom/thing.h", implemented=implemented, made_by_known_gaps=True
    )
    return _bindings_of(interface, implemented_interface)


def test_a_class_that_a_known_gap_may_make_says_how_and_may_leave_its_constructor_a_known_gap() -> None:
    source = _made("on")

    assert "  return mitto::Thing::CreateForKnownGap(info);" in source
    assert "    &CreateForKnownGap,\n};" in source
    assert "KnownGapConstructorOfClass(info, V8Thing::kWrapperTypeInfo, *&kOperation0, 0);" in source
    assert "mitto::Thing::Create(" not in source
    assert "mitto::Thing::Create(arg1_on)" in _made("on", "constructor")


def test_a_class_without_it_has_its_constructor_and_makes_nothing_for_known_gaps() -> None:
    argument = Argument("on", BOOLEAN, False, False, None)
    operation = Operation("constructor", (argument,), UNDEFINED, False, ExtendedAttributes(), ALWAYS)
    group = OperationGroup("constructor", (operation,), False, 1, ExtendedAttributes(), ALWAYS)

    source = _bindings_of(
        _interface(constructor_group=group), ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=())
    )

    assert "mitto::Thing::Create(arg1_on)" in source
    assert "    nullptr,\n    nullptr,\n};" in source
    with pytest.raises(UnhandledError, match="Thing has no member constructor"):
        _bindings_of(
            _interface(constructor_group=group),
            ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("constructor",)),
        )


def test_a_static_attribute_with_save_same_object_is_kept_on_the_interface_object() -> None:
    strings = IdlType(TypeKind.FROZEN_ARRAY, "FrozenArray", members=(IdlType(TypeKind.STRING, "DOMString"),))
    count = IdlType(TypeKind.INTEGER, "unsigned long")
    interface = _interface(
        attributes=(
            Attribute("kinds", strings, True, True, _extended("SameObject", "SaveSameObject"), ALWAYS),
            Attribute("most", count, True, True, ExtendedAttributes(), ALWAYS),
        )
    )

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert 'v8::String::NewFromUtf8Literal(isolate, "mitto:Thing.kinds"));' in source
    assert "  value = mitto::Thing::Kinds();" in source
    assert "info.GetReturnValue().Set(v8::Integer::NewFromUnsigned(isolate, mitto::Thing::Most()));" in source


def _namespace_bindings(namespace: Interface, implemented: ImplementedInterface) -> dict[str, str]:
    """The files that the C++ writer gives a namespace named Thing, beside a Window that exposes it."""
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Window"),
        exposed=(
            ExposedConstruct("Thing", "namespace", "Thing", ALWAYS),
            ExposedConstruct("Window", "interface", "Window", ALWAYS),
        ),
    )
    definitions = Definitions({"Thing": namespace, "Window": window}, {}, {}, {}, frozenset())
    return write_bindings(definitions, [implemented, ImplementedInterface("Window", "mitto/dom/window.h")])


def test_a_namespace_with_a_class_calls_its_static_methods() -> None:
    # CSS's `highlights`, which a partial namespace adds, and its other members, which stay Known Gaps.
    ready = Attribute("ready", BOOLEAN, True, True, ExtendedAttributes(), ALWAYS)
    later = Attribute("later", BOOLEAN, True, True, ExtendedAttributes(), ALWAYS)
    run = Operation("run", (), UNDEFINED, True, ExtendedAttributes(), ALWAYS)
    namespace = _interface(
        kind="namespace",
        attributes=(ready, later),
        operation_groups=(OperationGroup("run", (run,), True, 0, ExtendedAttributes(), ALWAYS),),
    )

    files = _namespace_bindings(
        namespace, ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("ready", "run"))
    )
    header, source = files["v8_thing.h"], files["v8_thing.cc"]

    assert "static const WrapperTypeInfo kWrapperTypeInfo;" in header
    assert "ToWrappable" not in header + source
    assert "WrapperTypeInfo::Kind::kNamespace," in source
    assert "construct_template.As<v8::ObjectTemplate>();" in source
    assert "v8::Symbol::GetToStringTag(isolate), v8::String::NewFromUtf8Literal(isolate, kInterfaceName)," in source
    assert "info.GetReturnValue().Set(v8::Boolean::New(isolate, mitto::Thing::Ready()));" in source
    assert "  mitto::Thing::Run();" in source
    assert '"later", kInterfaceName, &KnownGapAttributeGetter' in source
    assert "SetUpInterfaceTemplate" not in source
    assert "data->InterfaceTemplate(" not in source
    assert "ExposedConstructInfo::Kind::kNamespaceObject" in files["v8_window.cc"]
    assert "&V8Thing::kWrapperTypeInfo" in files["v8_window.cc"]


def test_a_namespace_without_a_class_keeps_its_table() -> None:
    namespace = _interface(
        kind="namespace", attributes=(Attribute("ready", BOOLEAN, True, True, ExtendedAttributes(), ALWAYS),)
    )
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Window"),
        exposed=(
            ExposedConstruct("Thing", "namespace", "Thing", ALWAYS),
            ExposedConstruct("Window", "interface", "Window", ALWAYS),
        ),
    )
    definitions = Definitions({"Thing": namespace, "Window": window}, {}, {}, {}, frozenset())

    files = write_bindings(definitions, [ImplementedInterface("Window", "mitto/dom/window.h")])

    assert "v8_thing.cc" not in files
    assert "WrapperTypeInfo::Kind::kNamespace" in files["interfaces_without_class_0.cc"]


def test_only_an_interface_or_a_namespace_has_a_class() -> None:
    callback = _interface(kind="callback interface")
    definitions = Definitions({"Thing": callback}, {}, {}, {}, frozenset())

    with pytest.raises(UnhandledError, match="Thing is not an interface or a namespace of the database"):
        write_bindings(definitions, [ImplementedInterface("Thing", "mitto/dom/thing.h")])


def test_a_read_only_maplike_with_behaviour_reads_the_classs_entries() -> None:
    string = IdlType(TypeKind.STRING, "DOMString")
    size = Attribute("size", IdlType(TypeKind.INTEGER, "unsigned long"), True, False, ExtendedAttributes(), ALWAYS)
    key = Argument("key", string, False, False, None)
    callback = Argument("callback", IdlType(TypeKind.CALLBACK_FUNCTION, "ForEachIteratorCallback"), False, False, None)
    this_arg = Argument("thisArg", IdlType(TypeKind.ANY, "any"), True, False, None)

    def group(name: str, arguments: tuple[Argument, ...], returns: IdlType) -> OperationGroup:
        operation = Operation(name, arguments, returns, False, ExtendedAttributes(), ALWAYS)
        return OperationGroup(name, (operation,), False, len(arguments), ExtendedAttributes(), ALWAYS)

    iterator = IdlType(TypeKind.ITERATOR, "SyncIterator_Thing")
    maplike = CollectionLike(
        "maplike",
        (size,),
        (
            group("entries", (), iterator),
            group("forEach", (callback, this_arg), UNDEFINED),
            group("get", (key,), IdlType(TypeKind.ANY, "any")),
            group("has", (key,), BOOLEAN),
        ),
        "entries",
        iterator="SyncIterator_Thing",
        key_type=string,
        value_type=IdlType(TypeKind.INTEGER, "unsigned long long"),
    )

    source = _bindings_of(
        _interface(collection=maplike), ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("maplike",))
    )

    assert "for (const auto& item : impl->MaplikeEntries()) {" in source
    assert "static_cast<uint32_t>(impl->MaplikeEntries().size())" in source
    assert "NewIteratorOverList(context, V8SyncIterator_Thing::kWrapperTypeInfo, items)" in source
    assert "->Call(context, info[1], 3, arguments).IsEmpty()" in source
    assert "info.GetReturnValue().Set(v8::Undefined(isolate));" in source
    assert "info.GetReturnValue().Set(v8::False(isolate));" in source


def test_a_setlike_with_delete_and_clear_calls_the_class_and_iterates_live() -> None:
    # CustomStateSet's setlike<DOMString>, which defines add() itself.
    string = IdlType(TypeKind.STRING, "DOMString")
    size = Attribute("size", IdlType(TypeKind.INTEGER, "unsigned long"), True, False, ExtendedAttributes(), ALWAYS)
    value = Argument("value", string, False, False, None)
    callback = Argument("callback", IdlType(TypeKind.CALLBACK_FUNCTION, "ForEachIteratorCallback"), False, False, None)
    this_arg = Argument("thisArg", IdlType(TypeKind.ANY, "any"), True, False, None)

    def group(name: str, arguments: tuple[Argument, ...], returns: IdlType) -> OperationGroup:
        operation = Operation(name, arguments, returns, False, ExtendedAttributes(), ALWAYS)
        return OperationGroup(name, (operation,), False, len(arguments), ExtendedAttributes(), ALWAYS)

    iterator = IdlType(TypeKind.ITERATOR, "SyncIterator_Thing")
    setlike = CollectionLike(
        "setlike",
        (size,),
        (
            group("entries", (), iterator),
            group("forEach", (callback, this_arg), UNDEFINED),
            group("has", (value,), BOOLEAN),
            group("delete", (value,), BOOLEAN),
            group("clear", (), UNDEFINED),
        ),
        "values",
        iterator="SyncIterator_Thing",
        value_type=string,
    )

    source = _bindings_of(
        _interface(collection=setlike), ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("setlike",))
    )

    assert '#include "mitto/bindings/pair_iterable.h"' in source
    assert "static_cast<uint32_t>(impl->size())" in source
    assert "info.GetReturnValue().Set(impl->Has(arg1_value));" in source
    assert "info.GetReturnValue().Set(impl->DeleteForBinding(arg1_value));" in source
    assert "impl->ClearForBinding();" in source
    assert "impl->CreateIterationSource(), PairIterationKind::kKeyValue)" in source
    assert "impl->CreateIterationSource()->ForEach(isolate, arg1_callback, info[1], info.This());" in source
    assert "SetlikeValues" not in source


def test_a_writable_setlikes_add_calls_the_class_and_gives_the_setlike() -> None:
    # Highlight's setlike<AbstractRange>, whose add(), delete() and clear() Web IDL gives.
    range_ = IdlType(TypeKind.INTERFACE, "AbstractRange")
    size = Attribute("size", IdlType(TypeKind.INTEGER, "unsigned long"), True, False, ExtendedAttributes(), ALWAYS)
    value = Argument("value", range_, False, False, None)
    this = IdlType(TypeKind.INTERFACE, "Thing")

    def group(name: str, arguments: tuple[Argument, ...], returns: IdlType) -> OperationGroup:
        operation = Operation(name, arguments, returns, False, ExtendedAttributes(), ALWAYS)
        return OperationGroup(name, (operation,), False, len(arguments), ExtendedAttributes(), ALWAYS)

    iterator = IdlType(TypeKind.ITERATOR, "SyncIterator_Thing")
    setlike = CollectionLike(
        "setlike",
        (size,),
        (
            group("entries", (), iterator),
            group("has", (value,), BOOLEAN),
            group("add", (value,), this),
            group("delete", (value,), BOOLEAN),
            group("clear", (), UNDEFINED),
        ),
        "values",
        iterator="SyncIterator_Thing",
        value_type=range_,
    )
    abstract_range = _interface(name="AbstractRange", tag=3, max_subclass_tag=3)
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("AbstractRange", "Thing", "Window"),
        exposed=tuple(
            ExposedConstruct(name, "interface", name, ALWAYS) for name in ("AbstractRange", "Thing", "Window")
        ),
    )
    definitions = Definitions(
        {"AbstractRange": abstract_range, "Thing": _interface(collection=setlike), "Window": window},
        {},
        {},
        {},
        frozenset(),
    )

    source = write_bindings(
        definitions,
        [
            ImplementedInterface("AbstractRange", "mitto/dom/abstract_range.h"),
            ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("setlike",)),
            ImplementedInterface("Window", "mitto/dom/window.h"),
        ],
    )["v8_thing.cc"]

    assert "impl->AddForBinding(arg1_value, exception_state);" in source
    assert "info.GetReturnValue().Set(info.This());" in source
    assert "info.GetReturnValue().Set(impl->DeleteForBinding(arg1_value));" in source
    assert "impl->ClearForBinding();" in source
    assert "impl->CreateIterationSource(), PairIterationKind::kKeyValue)" in source
    assert 'exception_state.ThrowTypeError(ExceptionMessages::ArgumentNotOfType(0, "AbstractRange"));' in source


def test_a_writable_maplike_calls_the_class_and_iterates_live() -> None:
    # HighlightRegistry's maplike<DOMString, Highlight>, whose set(), delete() and clear() Web IDL gives.
    string = IdlType(TypeKind.STRING, "DOMString")
    highlight = IdlType(TypeKind.INTERFACE, "Thing")
    size = Attribute("size", IdlType(TypeKind.INTEGER, "unsigned long"), True, False, ExtendedAttributes(), ALWAYS)
    key = Argument("key", string, False, False, None)
    value = Argument("value", highlight, False, False, None)
    callback = Argument("callback", IdlType(TypeKind.CALLBACK_FUNCTION, "ForEachIteratorCallback"), False, False, None)
    this_arg = Argument("thisArg", IdlType(TypeKind.ANY, "any"), True, False, None)

    def group(name: str, arguments: tuple[Argument, ...], returns: IdlType) -> OperationGroup:
        operation = Operation(name, arguments, returns, False, ExtendedAttributes(), ALWAYS)
        return OperationGroup(name, (operation,), False, len(arguments), ExtendedAttributes(), ALWAYS)

    iterator = IdlType(TypeKind.ITERATOR, "SyncIterator_Thing")
    maplike = CollectionLike(
        "maplike",
        (size,),
        (
            group("entries", (), iterator),
            group("forEach", (callback, this_arg), UNDEFINED),
            group("get", (key,), IdlType(TypeKind.ANY, "any")),
            group("has", (key,), BOOLEAN),
            group("keys", (), iterator),
            group("set", (key, value), highlight),
            group("delete", (key,), BOOLEAN),
            group("clear", (), UNDEFINED),
        ),
        "entries",
        iterator="SyncIterator_Thing",
        key_type=string,
        value_type=highlight,
    )

    source = _bindings_of(
        _interface(collection=maplike), ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("maplike",))
    )

    assert '#include "mitto/bindings/pair_iterable.h"' in source
    assert "static_cast<uint32_t>(impl->size())" in source
    assert "mitto::Thing* value{};" in source
    assert "if (!impl->GetMapEntry(arg1_key, value)) {" in source
    assert "info.GetReturnValue().Set(impl->Has(arg1_key));" in source
    assert "impl->SetForBinding(arg1_key, arg2_value, exception_state);" in source
    assert 'exception_state.ThrowTypeError(ExceptionMessages::ArgumentNotOfType(1, "Thing"));' in source
    assert "info.GetReturnValue().Set(info.This());" in source
    assert "info.GetReturnValue().Set(impl->DeleteForBinding(arg1_key));" in source
    assert "impl->ClearForBinding();" in source
    assert "impl->CreateIterationSource(), PairIterationKind::kKeyValue)" in source
    assert "impl->CreateIterationSource(), PairIterationKind::kKey)" in source
    assert "impl->CreateIterationSource()->ForEach(isolate, arg1_callback, info[1], info.This());" in source
    assert "MaplikeEntries" not in source


def test_a_maplike_with_add_is_refused() -> None:
    string = IdlType(TypeKind.STRING, "DOMString")
    add = Operation(
        "add", (Argument("key", string, False, False, None),), UNDEFINED, False, ExtendedAttributes(), ALWAYS
    )
    maplike = CollectionLike(
        "maplike",
        (),
        (OperationGroup("add", (add,), False, 1, ExtendedAttributes(), ALWAYS),),
        "entries",
        iterator="SyncIterator_Thing",
        key_type=string,
        value_type=string,
    )

    with pytest.raises(UnhandledError, match="maplike of Thing: the C\\+\\+ writer handles the members that Web IDL"):
        _bindings_of(
            _interface(collection=maplike), ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("maplike",))
        )


def test_a_value_async_iterable_with_behaviour_takes_its_source_from_the_class() -> None:
    # ReadableStream's async_iterable<any>(optional ReadableStreamIteratorOptions options = {}).
    options = Argument("options", IdlType(TypeKind.ANY, "any"), True, False, None)
    iterator = IdlType(TypeKind.ITERATOR, "AsyncIterator_Thing")
    values = Operation("values", (options,), iterator, False, ExtendedAttributes(), ALWAYS)
    async_iterable = CollectionLike(
        "async iterable",
        (),
        (OperationGroup("values", (values,), False, 0, ExtendedAttributes(), ALWAYS),),
        "values",
        iterator="AsyncIterator_Thing",
        has_return=True,
        value_type=IdlType(TypeKind.ANY, "any"),
    )

    source = _bindings_of(_interface(collection=async_iterable), ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert '#include "mitto/bindings/async_iterable.h"' in source
    assert "impl->CreateAsyncIterationSource(arg1_options, exception_state);" in source
    assert "NewAsyncIterator(context, V8AsyncIterator_Thing::kWrapperTypeInfo, source)" in source
    assert "v8::Symbol::GetAsyncIterator(isolate)" in source


def test_a_value_async_iterable_that_is_missing_writes_no_source() -> None:
    iterator = IdlType(TypeKind.ITERATOR, "AsyncIterator_Thing")
    values = Operation("values", (), iterator, False, ExtendedAttributes(), ALWAYS)
    async_iterable = CollectionLike(
        "async iterable",
        (),
        (OperationGroup("values", (values,), False, 0, ExtendedAttributes(), ALWAYS),),
        "values",
        iterator="AsyncIterator_Thing",
        value_type=IdlType(TypeKind.ANY, "any"),
    )

    source = _bindings_of(
        _interface(collection=async_iterable), ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=())
    )

    assert "CreateAsyncIterationSource" not in source


def test_a_nullable_view_attribute_gives_null_for_an_empty_handle() -> None:
    # ReadableStreamBYOBRequest's view, which is null once the request is answered.
    view = IdlType(TypeKind.BUFFER_SOURCE, "ArrayBufferView", nullable=True)
    interface = _interface(attributes=(Attribute("view", view, True, False, ExtendedAttributes(), ALWAYS),))

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert "info.GetReturnValue().Set(ToV8NullableObject(isolate, impl->View()));" in source


def test_a_nullable_dictionary_gives_null_for_an_empty_handle() -> None:
    # RTCRtpSender's getCapabilities(), which is null for a kind that it does not know.
    types = TypeMapper(frozenset(), frozenset())
    capabilities = IdlType(TypeKind.DICTIONARY, "RTCRtpCapabilities")
    nullable = IdlType(TypeKind.DICTIONARY, "RTCRtpCapabilities", nullable=True)

    assert types.return_type(nullable, "x") == "v8::Local<v8::Object>"
    assert types.to_v8(nullable, "value") == "ToV8NullableObject(isolate, value)"
    assert types.to_v8(capabilities, "value") == "value"


def test_a_promise_attribute_that_is_a_known_gap_has_no_signature() -> None:
    # So that its getter rejects for a receiver of another kind, as Chrome's "get ready" of FontFaceSet does.
    promise = IdlType(TypeKind.PROMISE, "Promise", members=(UNDEFINED,))
    interface = _interface(
        attributes=(
            Attribute("ready", promise, True, False, ExtendedAttributes(), ALWAYS),
            Attribute("on", BOOLEAN, True, False, ExtendedAttributes(), ALWAYS),
        )
    )

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=()))

    lines = [line for line in source.splitlines() if "InstallAttribute(" in line]
    assert "v8::Local<v8::Signature>()" in next(line for line in lines if '"ready"' in line)
    assert 'signature, "on"' in next(line for line in lines if '"on"' in line)


def test_a_promise_attribute_of_a_class_rejects_for_a_receiver_of_another_kind() -> None:
    # NavigationTransition's finished, whose getter Chrome rejects with "Illegal invocation" for its prototype.
    promise = IdlType(TypeKind.PROMISE, "Promise", members=(UNDEFINED,))
    interface = _interface(attributes=(Attribute("finished", promise, True, False, ExtendedAttributes(), ALWAYS),))

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    getter = source[source.index("void FinishedAttributeGetCallback") :]
    getter = getter[: getter.index("\n}\n")]
    assert "ExceptionToRejectPromiseScope reject_promise_scope(info);" in getter
    assert 'ThrowTypeError(isolate, "Illegal invocation");' in getter
    install = next(line for line in source.splitlines() if "InstallAttribute(" in line and '"finished"' in line)
    assert "v8::Local<v8::Signature>()" in install


def test_a_class_returns_a_nullable_callback_interface_and_a_nullable_union_of_classes() -> None:
    # TreeWalker's filter, and HTMLAllCollection's item(), which gives an Element or an HTMLCollection.
    types = TypeMapper(frozenset({"Element", "HTMLCollection"}), frozenset())
    filter_type = IdlType(TypeKind.CALLBACK_INTERFACE, "NodeFilter", nullable=True)
    union = IdlType(
        TypeKind.UNION,
        "(HTMLCollection or Element)",
        nullable=True,
        members=(IdlType(TypeKind.INTERFACE, "HTMLCollection"), IdlType(TypeKind.INTERFACE, "Element")),
    )

    assert types.return_type(filter_type, "x") == "v8::Local<v8::Object>"
    assert types.to_v8(filter_type, "value") == "ToV8NullableObject(isolate, value)"
    assert types.return_type(union, "x") == "bindings::ScriptWrappable*"
    assert types.to_v8(union, "value") == "ToV8(isolate, value)"


def test_a_class_returns_a_union_of_values_and_takes_it_nullable() -> None:
    # HTMLElement's hidden, a (boolean or unrestricted double or DOMString)?.
    types = TypeMapper(frozenset(), frozenset())
    members = (BOOLEAN, IdlType(TypeKind.FLOATING_POINT, "unrestricted double"), IdlType(TypeKind.STRING, "DOMString"))
    union = IdlType(TypeKind.UNION, "(boolean or unrestricted double or DOMString)", nullable=True, members=members)

    assert types.return_type(union, "x") == "v8::Local<v8::Value>"
    assert types.to_v8(union, "value") == "value"
    assert types.argument_type(union, "x") == "const std::optional<BooleanOrUnrestrictedDoubleOrDOMString>&"
    assert not types.used_unions["BooleanOrUnrestrictedDoubleOrDOMString"].nullable
    converted = types.from_v8(union, "info[0]", "value", Site(fail="return;", argument_index=0), "x")
    # Null and undefined leave it empty; anything else converts as the union does.
    assert converted == [
        "std::optional<BooleanOrUnrestrictedDoubleOrDOMString> value;",
        "if (!info[0]->IsNullOrUndefined() &&",
        "    !FromV8BooleanOrUnrestrictedDoubleOrDOMString(isolate, info[0], exception_state, &value.emplace())) {",
        "  return;",
        "}",
    ]
    # A union with an interface that has a class is a value the class makes too, as FormData's get() gives a File or
    # a string.
    node_or_string = IdlType(
        TypeKind.UNION, "x", nullable=True, members=(IdlType(TypeKind.INTERFACE, "Node"), members[2])
    )
    assert TypeMapper(frozenset({"Node"}), frozenset()).return_type(node_or_string, "x") == "v8::Local<v8::Value>"


def test_a_union_with_a_dictionary_goes_to_a_class_and_back() -> None:
    # Animation's rangeStart, a (TimelineRangeOffset or CSSNumericValue or DOMString).
    types = TypeMapper(frozenset({"CSSNumericValue"}), frozenset({"TimelineRangeOffset"}))
    offset = IdlType(TypeKind.DICTIONARY, "TimelineRangeOffset")
    string = IdlType(TypeKind.STRING, "DOMString")
    union = IdlType(TypeKind.UNION, "x", members=(offset, IdlType(TypeKind.INTERFACE, "CSSNumericValue"), string))

    assert types.argument_type(union, "x") == "const TimelineRangeOffsetOrCSSNumericValueOrDOMString&"
    assert types.return_type(union, "x") == "v8::Local<v8::Value>"
    assert types.used_dictionaries == ["TimelineRangeOffset"]


def test_null_and_undefined_leave_a_nullable_union_with_a_dictionary_empty() -> None:
    # BaseKeyframe's offset, a (double? or TimelineRangeOffset or DOMString): one nullable member makes all of it
    # nullable, and Web IDL has null come before the dictionary that null and undefined would make too.
    types = TypeMapper(frozenset(), frozenset({"TimelineRangeOffset"}))
    double = IdlType(TypeKind.FLOATING_POINT, "double")
    offset = IdlType(TypeKind.DICTIONARY, "TimelineRangeOffset")
    string = IdlType(TypeKind.STRING, "DOMString")
    inner = IdlType(TypeKind.UNION, "(double or TimelineRangeOffset)", nullable=True, members=(double, offset))
    union = types.reduce(IdlType(TypeKind.UNION, "x", members=(inner, string)))

    assert (union.nullable, union.members) == (True, (double, offset, string))
    name = "DoubleOrTimelineRangeOffsetOrDOMString"
    assert types.argument_type(union, "x") == f"const std::optional<{name}>&"
    converted = types.from_v8(union, "info[0]", "value", Site(fail="return;", argument_index=0), "x")
    assert converted[:2] == [f"std::optional<{name}> value;", "if (!info[0]->IsNullOrUndefined() &&"]


def test_a_class_returns_a_sequence_of_objects() -> None:
    # KeyframeEffect's getKeyframes().
    types = TypeMapper(frozenset(), frozenset())
    keyframes = IdlType(TypeKind.SEQUENCE, "sequence<object>", members=(IdlType(TypeKind.OBJECT, "object"),))

    assert types.return_type(keyframes, "x") == "std::vector<v8::Local<v8::Value>>"


def test_a_union_takes_a_number_or_an_empty_list_for_its_default() -> None:
    # EffectTiming's delay = 0 and duration = "auto", and BasePropertyIndexedKeyframe's easing = [].
    types = TypeMapper(frozenset({"CSSNumericValue"}), frozenset())
    numeric = IdlType(TypeKind.INTERFACE, "CSSNumericValue")
    string = IdlType(TypeKind.STRING, "DOMString")
    strings = IdlType(TypeKind.SEQUENCE, "sequence<DOMString>", members=(string,))
    delay = IdlType(TypeKind.UNION, "x", members=(IdlType(TypeKind.FLOATING_POINT, "double"), numeric))
    easing = IdlType(TypeKind.UNION, "y", members=(string, strings))

    assert types.default_value(delay, "0", "x").startswith("DoubleOrCSSNumericValue(")
    assert types.default_value(easing, "[]", "y") == "DOMStringOrDOMStringSequence(std::vector<std::u16string>())"
    with pytest.raises(UnhandledError):
        types.default_value(IdlType(TypeKind.UNION, "z", members=(numeric, string)), "0", "z")


def test_unions_of_the_same_c_plus_plus_type_convert_on_their_own() -> None:
    # BasePropertyIndexedKeyframe's composite refuses strings that its easing takes, and both are a std::variant of a
    # string and a list of strings.
    def string_or_list(member: IdlType) -> IdlType:
        sequence = IdlType(TypeKind.SEQUENCE, f"sequence<{member.name}>", members=(member,))
        return IdlType(TypeKind.UNION, f"({member.name} or {sequence.name})", members=(member, sequence))

    composite = string_or_list(IdlType(TypeKind.ENUMERATION, "Mode"))
    easing = string_or_list(IdlType(TypeKind.STRING, "DOMString"))
    members = (
        DictionaryMember("composite", composite, False, None, ExtendedAttributes(), ALWAYS),
        DictionaryMember("easing", easing, False, None, ExtendedAttributes(), ALWAYS),
    )
    options = Dictionary("Options", None, members, ExtendedAttributes())
    definitions = Definitions({"Window": _window()}, {"Options": options}, {}, {"Mode": ("add",)}, frozenset())
    implemented = [ImplementedInterface("Window", "mitto/dom/window.h")]

    files = write_bindings(definitions, implemented, dictionaries=["Options"])

    variant = "std::variant<std::u16string, std::vector<std::u16string>>;"
    for name in ("ModeOrModeSequence", "DOMStringOrDOMStringSequence"):
        assert f"using {name} = {variant}" in files["dictionaries.h"]
        assert files["dictionaries.cc"].count(f"bool FromV8{name}(") == 1
        assert f"if (!FromV8{name}(isolate, value, exception_state, &converted)) {{" in files["dictionaries.cc"]


def test_a_class_can_have_a_dictionary_that_no_member_takes() -> None:
    # KeyframeEffect takes its keyframes as an object, and converts each to a BaseKeyframe itself.
    base = Dictionary("BaseKeyframe", None, (), ExtendedAttributes())
    definitions = Definitions({"Window": _window()}, {"BaseKeyframe": base}, {}, {}, frozenset())
    implemented = [ImplementedInterface("Window", "mitto/dom/window.h")]

    assert "struct BaseKeyframe" not in write_bindings(definitions, implemented)["dictionaries.h"]
    files = write_bindings(definitions, implemented, dictionaries=["BaseKeyframe"])
    assert "struct BaseKeyframe" in files["dictionaries.h"]
    with pytest.raises(UnhandledError, match="Other is not a dictionary of the database"):
        write_bindings(definitions, implemented, dictionaries=["Other"])


def test_a_sequence_of_an_interface_without_a_class_takes_no_item() -> None:
    # GetHTMLOptions' shadowRoots: no value is a ShadowRoot while ShadowRoot has no class.
    types = TypeMapper(frozenset(), frozenset())
    roots = IdlType(TypeKind.SEQUENCE, "sequence<ShadowRoot>", members=(IdlType(TypeKind.INTERFACE, "ShadowRoot"),))
    site = Site(fail="return false;", dictionary="GetHTMLOptions", member="shadowRoots")

    assert types.argument_type(roots, "a") == "const std::vector<bindings::ScriptWrappable*>&"
    assert types.default_value(roots, "[]", "a") == "{}"
    converted = "\n".join(types.from_v8(roots, "value", "roots", site, "a"))
    assert 'exception_state.ThrowTypeError(ExceptionMessages::FailedToConvertJSValue("ShadowRoot"));' in converted
    assert "push_back" not in converted
    assert 'CPPGC_PLUGIN_IGNORE("Always empty, as no object is of an interface without a class.")' in converted


def test_a_list_of_objects_from_a_page_says_what_holds_them() -> None:
    # The collector does not look into a std::vector's buffer, which blink-gc-plugin reports.
    exception = (
        'CPPGC_PLUGIN_IGNORE("Each item came in a v8::Local, which holds it until the binding\'s call returns.")'
    )
    things = IdlType(TypeKind.SEQUENCE, "sequence<Thing>", members=(IdlType(TypeKind.INTERFACE, "Thing"),))
    given = Argument("given", things, False, False, None)
    left_out = Argument("leftOut", things, True, False, "[]")
    rest = Argument("rest", things.members[0], False, True, None)
    operation = Operation("take", (given, left_out, rest), UNDEFINED, False, ExtendedAttributes(), ALWAYS)
    group = OperationGroup("take", (operation,), False, 1, ExtendedAttributes(), ALWAYS)

    source = _bindings_of(_interface(operation_groups=(group,)), ImplementedInterface("Thing", "mitto/dom/thing.h"))

    for declaration in (
        "std::vector<mitto::Thing*> arg1_given;",
        "std::vector<mitto::Thing*> arg2_left_out = {};",
        "std::vector<mitto::Thing*> arg2_left_out_value;",
        "std::vector<mitto::Thing*> arg3_rest;",
    ):
        assert f"{exception} {declaration}" in source
    # A pair with an object is one too, and a list of anything else is not.
    assert declared_type("std::vector<std::pair<std::u16string, mitto::Thing*>>").startswith(exception)
    assert declared_type("std::vector<std::u16string>") == "std::vector<std::u16string>"
    assert declared_type("mitto::Thing*") == "mitto::Thing*"


def test_a_returned_list_of_objects_is_of_the_type_that_the_class_gives() -> None:
    # A HeapValueVector holds the objects while their wrappers are made.
    things = IdlType(TypeKind.SEQUENCE, "sequence<Thing>", members=(IdlType(TypeKind.INTERFACE, "Thing"),))
    operation = Operation("getAll", (), things, False, ExtendedAttributes(), ALWAYS)
    group = OperationGroup("getAll", (operation,), False, 0, ExtendedAttributes(), ALWAYS)

    source = _bindings_of(_interface(operation_groups=(group,)), ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert "const auto result = impl->GetAll();" in source
    assert "info.GetReturnValue().Set(ToV8Array(isolate, result));" in source


def test_a_dictionary_that_points_to_an_object_is_for_the_stack_alone() -> None:
    def dictionary(name: str, member_type: IdlType, parent: str | None = None) -> Dictionary:
        member = DictionaryMember("member", member_type, False, None, ExtendedAttributes(), ALWAYS)
        return Dictionary(name, parent, (member,), ExtendedAttributes())

    holds_nothing = IdlType(TypeKind.DICTIONARY, "Plain")
    itself = IdlType(TypeKind.DICTIONARY, "Direct")
    listed = IdlType(TypeKind.SEQUENCE, "sequence<Direct>", members=(itself,))
    dictionaries = {
        "Plain": dictionary("Plain", BOOLEAN),
        "HoldsPlain": dictionary("HoldsPlain", holds_nothing),
        # An interface without a class has no value, so its member has no field.
        "WithoutClass": dictionary("WithoutClass", IdlType(TypeKind.INTERFACE, "Unwritten")),
        "Direct": dictionary("Direct", IdlType(TypeKind.INTERFACE, "Window")),
        "Inherits": dictionary("Inherits", BOOLEAN, parent="Direct"),
        "InUnion": dictionary("InUnion", IdlType(TypeKind.UNION, "(boolean or Direct)", members=(BOOLEAN, itself))),
        "InList": dictionary("InList", listed),
    }
    definitions = Definitions({"Window": _window()}, dictionaries, {}, {}, frozenset())

    header = write_bindings(
        definitions, [ImplementedInterface("Window", "mitto/dom/window.h")], dictionaries=list(dictionaries)
    )["dictionaries.h"]

    marked = {
        name
        for name in dictionaries
        if "  CPPGC_STACK_ALLOCATED();\n};" in header[header.index(f"struct {name}") :].split("\n\n//")[0]
    }
    assert marked == {"Direct", "Inherits", "InUnion", "InList"}


def test_a_stringifier_operation_calls_the_classs_to_string() -> None:
    source = _bindings_of(_interface(stringifier=""), ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert "info.GetReturnValue().Set(ToV8String(isolate, impl->ToString()));" in source
    assert '"toString", kInterfaceName, StringifierCallback, 0, v8::DontDelete' not in source
    assert '"toString", kInterfaceName, StringifierCallback, 0, v8::None' in source


def test_a_stringifier_operation_that_raises_passes_an_exception_state() -> None:
    # DOMMatrixReadOnly's `[Exposed=Window, RaisesException] stringifier;`, which throws for a NaN.
    thing = _interface(stringifier="", stringifier_raises=True)

    source = _bindings_of(thing, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    callback = source[source.index("void StringifierCallback") :]
    callback = callback[: callback.index("\n}")]
    assert "impl->ToString(exception_state)" in callback
    assert callback.index("if (exception_state.HadException()) {") < callback.index("info.GetReturnValue().Set(")


def test_an_attribute_setter_throws_blinks_message_for_a_value_that_is_no_object_of_its_interface() -> None:
    # TreeWalker's currentNode: NativeValueTraitsInterfaceNotOfType() without an argument index.
    node = IdlType(TypeKind.INTERFACE, "Thing")
    current = Attribute("current", node, False, False, ExtendedAttributes(), ALWAYS)
    source = _bindings_of(_interface(attributes=(current,)), ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert 'ExceptionMessages::FailedToConvertJSValue("Thing")' in source
    assert "impl->SetCurrent(" in source


def _set_html_unsafe(*counts: int) -> OperationGroup:
    """An operation like Element's setHTMLUnsafe(): one overload for each count, of that many strings."""
    string = IdlType(TypeKind.STRING, "DOMString")
    overloads = tuple(
        Operation(
            "setHTMLUnsafe",
            tuple(Argument(f"argument{index}", string, False, False, None) for index in range(count)),
            UNDEFINED,
            False,
            _extended("RaisesException"),
            ALWAYS,
        )
        for count in counts
    )
    return OperationGroup("setHTMLUnsafe", overloads, False, min(counts), ExtendedAttributes(), ALWAYS)


def test_an_overload_that_x_slash_n_names_calls_the_class_and_the_rest_stay_known_gaps() -> None:
    # Element's setHTMLUnsafe(html) has its behaviour while its forms with options stay Known Gaps: a call with more
    # arguments goes to the Known Gap's callback, which reads the member's table entry for its overloads.
    interface = _interface(operation_groups=(_set_html_unsafe(1, 2),))
    implemented = ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("setHTMLUnsafe/1",))
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Thing", "Window"),
        exposed=tuple(ExposedConstruct(name, "interface", name, ALWAYS) for name in ("Thing", "Window")),
    )
    definitions = Definitions({"Thing": interface, "Window": window}, {}, {}, {}, frozenset())
    marks: dict[tuple[str, str, str], str] = {}

    source = write_bindings(
        definitions, [implemented, ImplementedInterface("Window", "mitto/dom/window.h")], marks=marks
    )["v8_thing.cc"]

    assert "if (info.Length() > 1) {\n    KnownGapOperation(info);\n    return;\n  }" in source
    assert "impl->SetHTMLUnsafe(" in source
    assert '"setHTMLUnsafe", kInterfaceName, SetHTMLUnsafeOperationCallback, 1,' in source
    assert (
        "SetHTMLUnsafeOperationCallback, 1, v8::None, v8::SideEffectType::kHasSideEffect, CrossOriginCheck::kCheck, "
        "DataOfMember(isolate, kKnownGapMembers[" in source
    )
    assert marks[("Thing", "prototype", "setHTMLUnsafe")] == "Known Gap, but with 1 argument"


@pytest.mark.parametrize(
    ("counts", "entry", "message"),
    [
        ((1, 2), "setHTMLUnsafe/2", r"must take fewer arguments than the rest$"),
        ((1, 2), "setHTMLUnsafe/3", r"has no overload that takes 3 arguments$"),
        ((1, 2), "nothing/1", r"has no operation nothing for nothing/1$"),
        ((1,), "setHTMLUnsafe/1", r"must take fewer arguments than the rest$"),
    ],
)
def test_the_writer_refuses_an_x_slash_n_entry_it_cannot_follow(
    counts: tuple[int, ...], entry: str, message: str
) -> None:
    interface = _interface(operation_groups=(_set_html_unsafe(*counts),))

    with pytest.raises(UnhandledError, match=message):
        _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=(entry,)))


def test_a_member_with_ce_reactions_runs_its_reactions_once_its_call_returns() -> None:
    # bind_gen's CEReactionsScope begins the callback of an operation and of an attribute's setter with [CEReactions],
    # and only theirs.
    interface = _interface(
        attributes=(_attribute("open", "CEReactions", readonly=False),),
        operation_groups=(_operation("go", "CEReactions"), _operation("stay")),
    )

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    scope = "CEReactionsScope ce_reactions_scope(isolate);"
    assert '#include "mitto/dom/custom_element_reactions.h"' in source
    for callback in ("GoOperationCallback", "OpenAttributeSetCallback"):
        body = source.split(f"void {callback}(", 1)[1]
        assert body.split("\n")[2].strip() == scope
    assert scope not in source.split("void StayOperationCallback(", 1)[1].split("\n}\n", 1)[0]


def test_a_constructor_behind_a_feature_is_illegal_where_the_feature_is_off() -> None:
    # SnapEvent's, behind CSSScrollSnapEventConstructorExposed: Chrome's SnapEvent.length is 0, and `new` throws.
    behind = _operation("constructor", condition=Condition(features=("F",)), length=1)
    implemented = ImplementedInterface("Thing", "mitto/dom/thing.h")

    source = _bindings_of(_interface(constructor_group=behind), implemented)

    assert (
        "  if (features.IsEnabled(RuntimeFeature::kF)) {\n"
        "    InstallConstructor(interface_template, ConstructorCallback, 1);\n"
        "  } else {\n"
        "    InstallIllegalConstructor(interface_template, IllegalConstructorCallback);\n"
        "  }\n"
    ) in source
    always = _bindings_of(_interface(constructor_group=_operation("constructor", length=1)), implemented)
    assert "\n  InstallConstructor(interface_template, ConstructorCallback, 1);\n" in always
    assert "IllegalConstructor" not in always


def test_an_html_constructor_asks_the_dom() -> None:
    # V8HTMLConstructor::HtmlConstructor(): the DOM's custom elements answer [HTMLConstructor] (interface_table.h).
    interface = _interface(constructor_group=_operation("constructor", "HTMLConstructor"))

    source = _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert "RunHTMLConstructor(info, V8Thing::kWrapperTypeInfo);" in source
    assert '"Illegal constructor"' not in source.split("void ConstructorCallback(", 1)[1].split("\n}\n", 1)[0]


def test_the_writer_refuses_x_slash_n_when_another_overload_takes_as_few_arguments() -> None:
    # x(DOMString) beside x(DOMString, optional boolean): a call with one argument may choose either, so a count alone
    # cannot send it to the right one.
    string = IdlType(TypeKind.STRING, "DOMString")
    one = Operation("x", (Argument("a", string, False, False, None),), UNDEFINED, False, ExtendedAttributes(), ALWAYS)
    optional = Operation(
        "x",
        (Argument("a", string, False, False, None), Argument("b", BOOLEAN, True, False, None)),
        UNDEFINED,
        False,
        ExtendedAttributes(),
        ALWAYS,
    )
    interface = _interface(
        operation_groups=(OperationGroup("x", (one, optional), False, 1, ExtendedAttributes(), ALWAYS),)
    )

    with pytest.raises(UnhandledError, match=r"must take fewer arguments than the rest$"):
        _bindings_of(interface, ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("x/1",)))


def test_a_dashed_attribute_has_callbacks_beside_those_of_the_same_name_in_camel_case() -> None:
    # CSSPositionTryDescriptors' marginTop and margin-top, both of which the class has.
    names = ("marginTop", "margin-top")
    thing = _interface(attributes=tuple(_attribute(name, readonly=False) for name in names))

    source = _bindings_of(thing, ImplementedInterface("Thing", "mitto/dom/thing.h"))

    assert source.count("void MarginTopAttributeGetCallback(") == 1
    assert source.count("void DashedMarginTopAttributeGetCallback(") == 1
    assert source.count("void DashedMarginTopAttributeSetCallback(") == 1


@pytest.mark.parametrize(
    "element", [IdlType(TypeKind.DICTIONARY, "FunctionParameter"), IdlType(TypeKind.INTEGER, "unsigned long")]
)
def test_a_sequence_of_dictionaries_or_numbers_holds_the_values_that_the_class_makes(element: IdlType) -> None:
    # CSSFunctionRule's getParameters() and CSSFontFeatureValuesMap's get().
    values = IdlType(TypeKind.SEQUENCE, f"sequence<{element.name}>", members=(element,))
    operation = Operation("getValues", (), values, False, ExtendedAttributes(), ALWAYS)
    thing = _interface(
        operation_groups=(OperationGroup("getValues", (operation,), False, 0, ExtendedAttributes(), ALWAYS),)
    )
    dictionary = Dictionary("FunctionParameter", None, (), ExtendedAttributes())

    source = _bindings_of(thing, ImplementedInterface("Thing", "mitto/dom/thing.h"), {"FunctionParameter": dictionary})

    assert "std::vector<v8::Local<v8::Value>> result = impl->GetValues();" in source
    assert "info.GetReturnValue().Set(ToV8Array(isolate, result));" in source


def test_an_interface_without_exposed_is_no_global_but_one_exposed_elsewhere_is_refused() -> None:
    # CSSFontFeatureValuesMap has no [Exposed], and its prototype object gives its interface object.
    window = _interface(
        name="Window",
        tag=2,
        max_subclass_tag=2,
        extended_attributes=_extended("Global"),
        exposed_constructs=("Window",),
        exposed=(ExposedConstruct("Window", "interface", "Window", ALWAYS),),
    )
    implemented = [ImplementedInterface(name, f"mitto/dom/{name.lower()}.h") for name in ("Thing", "Window")]

    def write(thing: Interface) -> dict[str, str]:
        return write_bindings(Definitions({"Thing": thing, "Window": window}, {}, {}, {}, frozenset()), implemented)

    assert "v8_thing.cc" in write(_interface())
    with pytest.raises(UnhandledError, match="interfaces not exposed on Window: Thing"):
        write(_interface(extended_attributes=_extended("Exposed")))


def test_a_count_between_overloads_without_optional_arguments_fails_overload_resolution() -> None:
    # CSSRotate's constructors, of an angle and of three numbers and an angle.
    arguments = tuple(Argument(name, BOOLEAN, False, False, None) for name in ("angle", "x", "y", "z"))
    raises = _extended("RaisesException")
    constructors = OperationGroup(
        "constructor",
        (
            Operation("constructor", arguments[:1], UNDEFINED, False, raises, ALWAYS),
            Operation("constructor", arguments, UNDEFINED, False, raises, ALWAYS),
        ),
        False,
        1,
        ExtendedAttributes(),
        ALWAYS,
    )

    source = _bindings_of(
        _interface(constructor_group=constructors), ImplementedInterface("Thing", "mitto/dom/thing.h")
    )

    body = source[source.index("void ConstructorCallback") :]
    all_four = body.index("if (info.Length() >= 4) {")
    neither = body.index("if (info.Length() > 1) {")
    assert all_four < neither < body.index("Overload resolution failed.") < body.rindex("Thing::Create(")


def test_overloads_that_take_each_count_in_turn_never_fail_by_their_count() -> None:
    name = Argument("name", IdlType(TypeKind.STRING, "DOMString"), False, False, None)
    flag = Argument("flag", BOOLEAN, False, False, None)
    overloads = (
        Operation("request", (name,), UNDEFINED, False, ExtendedAttributes(), ALWAYS),
        Operation("request", (name, flag), UNDEFINED, False, ExtendedAttributes(), ALWAYS),
    )
    thing = _interface(operation_groups=(OperationGroup("request", overloads, False, 1, ExtendedAttributes(), ALWAYS),))

    source = _bindings_of(thing, ImplementedInterface("Thing", "mitto/dom/thing.h", implemented=("request",)))

    assert "Overload resolution failed." not in source
