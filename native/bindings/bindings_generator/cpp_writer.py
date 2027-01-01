# Copyright 2019 The Chromium Authors
# Copyright 2020 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""Writes the C++ of the bindings for the interfaces that have a C++ class.

For each such interface it writes v8_<name>.h and .cc: a callback for each attribute, operation and constructor, which
checks its receiver and arguments, converts them and calls the class, a function that installs them on V8's templates
in the order of the install plan, and one that installs what each context decides on that context's objects. It also
writes the dictionaries and unions those use, and the function that puts the interface objects on a Page's global
object.

What the callbacks check, and in which order, follows bind_gen's interface.py: the receiver, through V8's signature
check, whose message is "Illegal invocation"; then for a constructor that it is called with `new`; then the number of
arguments; then each argument in turn. Each failure throws the message that Blink's ExceptionMessages has for it, in
the context that ExceptionState adds, such as "Failed to execute 'x' on 'Y': ".

A member whose behaviour the Runtime does not have yet is a Known Gap: it is installed as Chrome installs it, and its
callback throws. A reflected attribute, [Reflect], of a string, a nullable string, a boolean, a long or an unsigned long,
or of a URL, or one that [ReflectOnly] limits to its keywords, has its behaviour from the writer itself, which reads
and writes the content attribute through the element, as bind_gen's _make_reflect_accessor_func_name() names the
element's accessors.
"""

# Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/interface.py
# Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/dictionary.py
# Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/union.py
# Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/codegen_expr.py

import dataclasses
import enum
import itertools
from collections.abc import Callable, Iterable

from bindings_generator.cpp_names import attribute_function_name, file_name, function_name, member_name
from bindings_generator.cpp_types import (
    TRUSTED_STRING_TYPES,
    Site,
    TypeMapper,
    declared_type,
    flat_members,
    header_of,
    is_object_list,
    union_converter,
    union_name,
)
from bindings_generator.errors import UnhandledError
from bindings_generator.extended_attributes import KNOWN, Role
from bindings_generator.install_plan import Phase, Property, plan_interface
from bindings_generator.known_gaps import KnownGaps
from bindings_generator.model import (
    ALWAYS,
    Argument,
    Attribute,
    CollectionLike,
    Condition,
    Constant,
    Dictionary,
    ExposedConstruct,
    ExtendedAttributes,
    IdlType,
    Interface,
    Operation,
    OperationGroup,
    SpecialOperation,
    TypeKind,
)
from bindings_generator.table_writer import HEADER as TABLES_HEADER
from bindings_generator.table_writer import Construct, KnownGapContext, member_row, write_tables
from bindings_generator.type_tables import HEADER as TYPES_HEADER
from bindings_generator.type_tables import SOURCE as TYPES_SOURCE
from bindings_generator.type_tables import TypeTables
from bindings_generator.web_idl_reader import (
    PAGE_GLOBAL_NAME,
    PAGE_GLOBALS,
    WORKER_GLOBAL_NAMES,
    WORKLET_GLOBAL_NAMES,
    Definitions,
    GlobalObject,
)

__all__ = ["WRITTEN", "ImplementedInterface", "write_bindings"]

# The extended attributes beyond those of role NONE that the writer follows on a member it writes behaviour for.
# - ActiveScriptWrappable: a C++ object and its wrapper hold each other, so the wrapper and its listeners live as long as
#   anything reaches the object, as the navigator does its connection, which is all that Blink's pending activity adds
#   for most classes that have it. Blink also keeps a MediaQueryList with change listeners alive while nothing reaches
#   it, which only a WeakRef or FinalizationRegistry can see; a class with it says in its header what it keeps.
# - CEReactions: a CEReactionsScope begins the callback of an operation, an attribute's setter or a named or indexed
#   property's setter or deleter, as bind_gen's does, so that the custom element reactions that the call queues run
#   once it returns (custom_element_reactions.h).
# - CachedAccessor: kWindowProxy's getters are V8's cached accessors, which give what the window's global proxy holds
#   when a script reads the property, as IDLMemberInstaller makes them (InstallWindowProxyCachedAttribute()); with any
#   other value, as with CachedAttribute, a page sees the same value either way, and caching only saves calls.
# - CrossOrigin: the receiver of a member that a caller of another origin may reach goes unchecked (_receiver_check()),
#   and a window's access check gives such a caller these members alone, through its interceptors
#   (cross_origin_properties()).
# - NewObject: the class returns a new object, which Blink only checks.
# - NoAllocDirectCall: the install plan puts the member where Blink does; V8's fast call itself only saves time.
# - SameObject: the class keeps the object and returns it on every call, so the bindings keep nothing of their own.
# - SaveSameObject: the bindings keep what a static attribute's getter gave on the interface object, as bind_gen's do on
#   the receiver; the class keeps what an instance's attribute gives.
# - PutForwards: the setter sets the attribute it names on what the getter gives, as bind_gen's
#   make_steps_of_put_forwards() does.
# - LegacyLenientSetter: only an attribute's setter does nothing, and the writer refuses that setter's behaviour, so an
#   attribute with it can have its getter alone.
# - Serializable and Transferable: only structured cloning reads them, which nothing in a Page can reach yet: it has
#   neither postMessage() nor structuredClone().
# - V8EnableIndexOf and V8EnableIterableToList: interceptors that let V8 take its fast paths through an indexed
#   collection, which give what V8's ordinary steps give over the indexed properties.
# The others are followed by the install plan, by the context's install function, or here. A Known Gap needs none of
# them: the install plan and its condition decide where it goes, and its callback only throws.
WRITTEN = frozenset(
    {
        "ActiveScriptWrappable",
        "CEReactions",
        "CachedAccessor",
        "CachedAttribute",
        # A class's getter that returns a window's document or frame element gives null to a caller of another origin,
        # as contentDocument and frameElement do.
        "CheckSecurity",
        "ContextEnabled",
        # Blink's compiler also writes the dictionary's conversion back to an object, for its own C++. A page sees such
        # an object only from a member that returns the dictionary, whose class makes the object.
        "ConvertibleToObject",
        "CrossOrigin",
        # condition_test() installs the construct where PerContextData says the context is cross-origin isolated.
        "CrossOriginIsolated",
        "CrossOriginIsolatedOrRuntimeEnabled",
        "Exposed",
        "Global",
        "HTMLConstructor",
        # The iterator's table gives it return(), which the class's iteration source runs (async_iterable.h).
        "HasAsyncIteratorReturnAlgorithm",
        # V8 takes an instance for code in eval() where TrustedTypesUseCodeLike is on, as a table's instance (template
        # function).
        "IsCodeLike",
        # The global object's install function installs the factory function, which the class's bindings write.
        "LegacyFactoryFunction",
        "LegacyFactoryFunction_RaisesException",
        "LegacyLenientSetter",
        "LegacyNoInterfaceObject",
        # It changes only named properties, which the interceptors' flag says, and a named property operation that is
        # a Known Gap is not installed.
        "LegacyOverrideBuiltIns",
        "LegacyUnenumerableNamedProperties",
        "LegacyUnforgeable",
        # The global object's table of exposed constructs installs the alias.
        "LegacyWindowAlias",
        "NewObject",
        "NoAllocDirectCall",
        # The node goes in the realm of its walker's root's document (_node_wrap_in_own_context()).
        "NodeWrapInOwnContext",
        "NotEnumerable",
        "PutForwards",
        "RaisesException",
        "Reflect",
        "ReflectEmpty",
        "ReflectInvalid",
        "ReflectMissing",
        "ReflectOnly",
        "Replaceable",
        "RuntimeEnabled",
        "SameObject",
        "SaveSameObject",
        "SecureContext",
        "Serializable",
        "Transferable",
        "URL",
        "Unscopable",
        "V8EnableIndexOf",
        "V8EnableIterableToList",
    }
)

# The name of an interface's constructor in the members that interfaces.gni names.
CONSTRUCTOR = "constructor"

# A value iterator's methods, which are Array.prototype's own (Web IDL's "define the iteration methods").
_ARRAY_INTRINSICS = {
    "entries": "v8::kArrayProto_entries",
    "keys": "v8::kArrayProto_keys",
    "values": "v8::kArrayProto_values",
    "forEach": "v8::kArrayProto_forEach",
}

# What limits a reflected attribute to its keywords, which bind_gen's make_reflect_process_keyword_state() follows.
_REFLECT_KEYWORDS = ("ReflectOnly", "ReflectMissing", "ReflectInvalid", "ReflectEmpty")

_BANNER = "// Written by the bindings generator in native/bindings from Blink's Web IDL\n// database. Do not edit.\n"


@dataclasses.dataclass(frozen=True)
class ImplementedInterface:
    """An interface that has a C++ class in the Runtime.

    Attributes:
        name: the interface's name, whose class is mitto::<name>.
        header: the header that declares the class.
        missing: the members whose behaviour the Runtime does not have yet, Known Gaps, when `implemented` is None.
            Their bindings are installed as Chrome's are, and throw when called.
        implemented: if not None, the only members whose behaviour the class has: every other member is a Known Gap,
            except a reflected attribute that the writer handles itself. "get x" names the getter of attribute x alone.
            An indexed or named property operation that is a Known Gap is not installed at all. One that the class has
            needs more of it: length() for an indexed getter, NamedPropertyEnumerator() and NamedPropertyQuery() for a
            named one, as Blink's classes have. "x/N" names the overload of operation x that takes N arguments alone:
            the class has it, and a call with more arguments goes to the Known Gap's callback, as if x were missing, for
            the overloads that take more, which must be all the others.
        made_by_known_gaps: whether a Known Gap may make an object of the class with nothing given, which its static
            CreateForKnownGap(const WrapperTypeInfo&) makes. Then "constructor" names the constructor in `missing` or
            `implemented` as any member, and a constructor that is a Known Gap makes the class's object that way.
            Without it, the class always has its constructor's behaviour.
    """

    name: str
    header: str
    missing: tuple[str, ...] = ()
    implemented: tuple[str, ...] | None = None
    made_by_known_gaps: bool = False

    def has_behaviour(self, member: str, accessor: str | None = None) -> bool:
        """Whether the class has the member's behaviour, or for `accessor` "get" its getter's."""
        if member == CONSTRUCTOR and not self.made_by_known_gaps:
            return True
        if self.implemented is None:
            return member not in self.missing
        if member in self.implemented:
            return True
        return accessor == "get" and f"get {member}" in self.implemented

    def overload_counts(self, member: str) -> frozenset[int]:
        """The argument counts that "x/N" entries name for operation `member`: the overloads that the class has, while
        its others stay Known Gaps. Empty when none names it."""
        if self.implemented is None:
            return frozenset()
        counts: set[int] = set()
        for entry in self.implemented:
            name, slash, count = entry.rpartition("/")
            if slash and name == member and count.isdigit():
                counts.add(int(count))
        return frozenset(counts)


def _check_written(where: str, extended: ExtendedAttributes) -> None:
    for key, _ in extended.entries:
        role = KNOWN[key][0]
        if role is not Role.NONE and key not in WRITTEN:
            raise UnhandledError(f"{where}: the C++ writer does not handle the extended attribute [{key}]")


# A call with a receiver makes the wrappers it returns in the receiver's relevant realm, as bind_gen converts a return
# value with the receiver's ScriptState (per_context_data.h).
_RECEIVER_REALM = ["const ReceiverRealmScope receiver_realm(isolate, info.This());"]
# A call that another origin may make, of a member that returns no wrapper of its own, has no receiver's realm to make
# any in, nor for the scripts that run within it, whose receiver may be a window of another origin. A constructor or a
# static member, which has no receiver, makes its wrappers and promises in the current realm too, as bind_gen gives it
# the current ScriptState, even while it runs within a call of another realm's receiver, as from a toString() that such
# a call's argument conversion runs.
_CURRENT_REALM = ["const ReceiverRealmScope current_realm(isolate);"]

# The interfaces whose objects give a caller of another origin their [CrossOrigin] members through the interceptors of
# their access check, as bind_gen's make_cross_origin_property_callbacks_and_install_node() writes them.
_CROSS_ORIGIN_INTERFACES = frozenset({"Window", "Location"})


def condition_test(condition: Condition, where: str) -> str | None:
    """The C++ test of whether a Page installs a construct, or None if it never does.

    A Page is a top-level window that is a secure context, as about:blank is, and is not an isolated context, and no
    embedder turns a context-enabled feature on for it, and so is each of its dedicated workers and worklets. Whether a
    context is cross-origin isolated is its own, which PerContextData holds. A feature that a context could turn on, such
    as one an origin trial can enable, is on if the Page's set has it, since a Page has no origin trials. The test of a
    construct exposed on the window or on workers alone tells a window's context from the others, so a member may not
    set a worklet apart from a worker (_check_worklet_members()).
    """
    if condition.alternatives:
        # The overloads of one operation whose conditions differ: Blink installs it if any of them holds.
        found = [condition_test(alternative, where) for alternative in condition.alternatives]
        alternatives = [test for test in found if test is not None]
        if not alternatives:
            return None
        if "true" in alternatives:
            return "true"
        return "(" + " || ".join(f"({test})" for test in alternatives) + ")"
    tests = [f"features.IsEnabled(RuntimeFeature::k{feature})" for feature in condition.features]
    for other in condition.other:
        if other == "SecureContext":
            tests.append("data->secure_context()")
        elif other.startswith("SecureContext="):
            names = other.removeprefix("SecureContext=").split(",")
            any_on = " || ".join(f"features.IsEnabled(RuntimeFeature::k{name})" for name in names)
            tests.append(f"(data->secure_context() || !({any_on}))")
        elif other.startswith("RuntimeEnabled=") and other.endswith(" in the context"):
            name = other.removeprefix("RuntimeEnabled=").removesuffix(" in the context")
            tests.append(f"features.IsEnabled(RuntimeFeature::k{name})")
        elif other.startswith("Exposed with "):
            names = other.removeprefix("Exposed with ").split(" or ")
            tests.append("(" + " || ".join(f"features.IsEnabled(RuntimeFeature::k{name})" for name in names) + ")")
        elif other.startswith("Exposed="):
            window_test = _exposure_test(other, frozenset({PAGE_GLOBAL_NAME}))
            worker_test = _exposure_test(other, WORKER_GLOBAL_NAMES)
            if window_test is None and worker_test is None:
                return None
            if window_test == "true" and worker_test == "true":
                continue
            parts: list[str] = []
            if window_test is not None:
                parts.append("data->is_window()" if window_test == "true" else f"(data->is_window() && {window_test})")
            if worker_test is not None:
                parts.append(
                    "!data->is_window()" if worker_test == "true" else f"(!data->is_window() && {worker_test})"
                )
            tests.append(parts[0] if len(parts) == 1 else "(" + " || ".join(parts) + ")")
        elif other == "CrossOriginIsolated":
            tests.append("data->cross_origin_isolated()")
        elif other.startswith("CrossOriginIsolatedOrRuntimeEnabled="):
            names = other.removeprefix("CrossOriginIsolatedOrRuntimeEnabled=").split(",")
            features_on = " || ".join(f"features.IsEnabled(RuntimeFeature::k{name})" for name in names)
            tests.append(f"(data->cross_origin_isolated() || {features_on})")
        elif other in ("IsolatedContext", "InjectionMitigated") or other.startswith("ContextEnabled="):
            return None
        else:
            raise UnhandledError(f"{where}: the C++ writer does not handle the condition {other}")
    return " && ".join(tests) if tests else "true"


def _exposure_test(exposed: str, names: frozenset[str]) -> str | None:
    """The test of a construct's exposure on the global object that [Exposed] calls `names`, from a condition such as
    "Exposed=Window,DedicatedWorker:Feature", where a name's feature is what its exposure needs: None if it is exposed on
    none of them, "true" if on one with no feature."""
    entries = [entry.partition(":") for entry in exposed.removeprefix("Exposed=").split(",")]
    features = [feature for name, _, feature in entries if name in names]
    if not features:
        return None
    if any(not feature for feature in features):
        return "true"
    return "(" + " || ".join(f"features.IsEnabled(RuntimeFeature::k{feature})" for feature in features) + ")"


def _check_worklet_members(interface: Interface) -> None:
    """Stops the build if a worklet would get other members of `interface` than bind_gen gives it: is_window() does not
    tell a worklet's context from a worker's, and a template that a window made is its worklets' too."""
    for property_ in plan_interface(interface):
        for condition in property_.condition.alternatives or (property_.condition,):
            for other in condition.other:
                if not other.startswith("Exposed="):
                    continue
                window, worker, worklet = (
                    _exposure_test(other, names)
                    for names in (frozenset({PAGE_GLOBAL_NAME}), WORKER_GLOBAL_NAMES, WORKLET_GLOBAL_NAMES)
                )
                if worklet != worker or (worklet != window and property_.phase is not Phase.CONTEXT):
                    raise UnhandledError(
                        f"{interface.name}.{property_.name}: the C++ writer does not tell a worklet apart for {other}"
                    )


@dataclasses.dataclass(frozen=True)
class Keywords:
    """The keywords that limit a reflected attribute, [ReflectOnly], and what it gives when its content attribute is
    missing, empty or another value, [ReflectMissing], [ReflectEmpty] and [ReflectInvalid], or None for none."""

    keywords: tuple[str, ...]
    missing: str | None
    invalid: str | None
    empty: str | None


def reflected_keywords(attribute: Attribute) -> Keywords | None:
    """The keywords of a reflected attribute that [ReflectOnly] limits, or None."""
    extended = attribute.extended_attributes
    if "ReflectOnly" not in extended:
        return None
    return Keywords(
        keywords=tuple(extended.values_of("ReflectOnly")),
        missing=extended.value_of("ReflectMissing") if "ReflectMissing" in extended else None,
        invalid=extended.value_of("ReflectInvalid") if "ReflectInvalid" in extended else None,
        empty=extended.value_of("ReflectEmpty") if "ReflectEmpty" in extended else None,
    )


class ReflectionKind(enum.Enum):
    """How the writer reads and writes a reflected attribute's content attribute: through which of the element's
    accessors, as bind_gen's _make_reflect_accessor_func_name() picks Blink's."""

    BOOLEAN = ("ReflectedBooleanAttribute", "SetReflectedBooleanAttribute")
    STRING = ("ReflectedStringAttribute", "SetReflectedStringAttribute")
    NULLABLE_STRING = ("ReflectedNullableStringAttribute", "SetReflectedNullableStringAttribute")
    URL = ("ReflectedURLAttribute", "SetReflectedStringAttribute")
    INTEGER = ("ReflectedIntegerAttribute", "SetReflectedIntegerAttribute")
    UNSIGNED_INTEGER = ("ReflectedUnsignedIntegerAttribute", "SetReflectedUnsignedIntegerAttribute")
    KEYWORDS = ("ReflectedKeywordAttribute", "SetReflectedStringAttribute")
    NULLABLE_KEYWORDS = ("ReflectedKeywordAttribute", "SetReflectedNullableStringAttribute")

    def __init__(self, getter: str, setter: str) -> None:
        self.getter = getter
        self.setter = setter


# The string types that a reflected attribute can have, and the annotation on them that the writer converts.
_REFLECTED_STRINGS = ("DOMString", "USVString")
_REFLECTED_ANNOTATIONS = ("LegacyNullToEmptyString",)


def reflection_kind(attribute: Attribute) -> ReflectionKind | None:
    """How the writer reflects `attribute` itself, or None if it does not: an Element, a list of values that
    [ReflectOnly] does not give, or a type annotation other than [LegacyNullToEmptyString] stay with the class."""
    extended = attribute.extended_attributes
    if "Reflect" not in extended:
        return None
    keywords = reflected_keywords(attribute)
    if keywords is None and any(key in extended for key in _REFLECT_KEYWORDS):
        return None
    idl_type = attribute.idl_type
    if any(key not in _REFLECTED_ANNOTATIONS for key, _ in idl_type.extended_attributes.entries):
        return None
    is_string = idl_type.kind is TypeKind.STRING and idl_type.name in _REFLECTED_STRINGS
    if keywords is not None:
        if not (is_string and idl_type.name == "DOMString"):
            return None
        return ReflectionKind.NULLABLE_KEYWORDS if idl_type.nullable else ReflectionKind.KEYWORDS
    if "URL" in extended:
        return ReflectionKind.URL if is_string and not idl_type.nullable else None
    if is_string:
        return ReflectionKind.NULLABLE_STRING if idl_type.nullable else ReflectionKind.STRING
    if idl_type.nullable:
        return None
    if idl_type.kind is TypeKind.BOOLEAN:
        return ReflectionKind.BOOLEAN
    if idl_type.kind is TypeKind.INTEGER and idl_type.name == "long":
        return ReflectionKind.INTEGER
    if idl_type.kind is TypeKind.INTEGER and idl_type.name == "unsigned long":
        return ReflectionKind.UNSIGNED_INTEGER
    return None


def reflected_attribute(attribute: Attribute) -> str | None:
    """The content attribute that the writer reflects for `attribute` itself, or None (reflection_kind())."""
    if reflection_kind(attribute) is None:
        return None
    # Blink's IDL files write a content attribute's "-" as "_", as in Reflect=http_equiv.
    return (attribute.extended_attributes.value_of("Reflect") or attribute.name.lower()).replace("_", "-")


# The extended attributes beside [CEReactions] and [Reflect] with which bind_gen's optimize_element_cereactions_reflect()
# still shares a reflected attribute's setter.
_SHARED_REFLECT_SETTER_KEYS = frozenset(
    {
        "Affects",
        "CrossOriginIsolated",
        "DeprecateAs",
        "Exposed",
        "InjectionMitigated",
        "IsolatedContext",
        "LogActivity",
        "LogAllWorlds",
        "Measure",
        "MeasureAs",
        "ReflectEmpty",
        "ReflectInvalid",
        "ReflectMissing",
        "ReflectOnly",
        "RuntimeCallStatsCounter",
        "RuntimeEnabled",
        "SecureContext",
        "URL",
        "Unscopable",
    }
)


def checks_setter_arguments(attribute: Attribute, of_element: bool) -> bool:
    """Whether a reflected attribute's setter throws when it is called with no argument, as the setter that bind_gen's
    optimize_element_cereactions_reflect() shares does: one of an element's interface, with [CEReactions] and [Reflect]
    and nothing else that has a side effect, of a boolean or a DOMString, nullable or with [LegacyNullToEmptyString].
    Every other setter converts the missing argument as undefined, since bind_gen leaves the check out to save size."""
    extended = attribute.extended_attributes
    if not of_element or "CEReactions" not in extended or "Reflect" not in extended:
        return False
    if any(key not in _SHARED_REFLECT_SETTER_KEYS | {"CEReactions", "Reflect"} for key, _ in extended.entries):
        return False
    idl_type = attribute.idl_type
    if idl_type.kind is TypeKind.BOOLEAN:
        return not idl_type.nullable
    return idl_type.kind is TypeKind.STRING and idl_type.name == "DOMString"


def _string_or_nullopt(value: str | None) -> str:
    return "std::nullopt" if value is None else f'u"{value}"'


def _quote(text: str) -> str:
    return '"' + text + '"'


def _result_type(return_type: str) -> str:
    """The type of the variable that holds what a class returned. A list of objects is of the type that the class gives,
    such as a HeapValueVector, which holds the objects while their wrappers are made, as no std::vector does."""
    return "const auto" if is_object_list(return_type) else return_type


def _indent(lines: list[str], prefix: str = "  ") -> list[str]:
    return [prefix + line if line else "" for line in lines]


class _InterfaceWriter:
    def __init__(
        self,
        interface: Interface,
        implemented: ImplementedInterface,
        types: TypeMapper,
        in_global_prototype_chain: bool,
        interface_object_parent: str | None,
        index: int,
        has_class: Callable[[str], bool],
        context: KnownGapContext,
        class_header: Callable[[str], str],
        implemented_of: Callable[[str], ImplementedInterface | None],
    ) -> None:
        self.interface = interface
        self.implemented = implemented
        self.types = types
        self.in_global_prototype_chain = in_global_prototype_chain
        self.interface_object_parent = interface_object_parent
        self.index = index
        self.has_class = has_class
        self.context = context
        self.class_header = class_header
        self.implemented_of = implemented_of
        self.constructs: list[ExposedConstruct] = []
        self.known_gap_rows: list[str] = []
        # Each property's index in known_gap_rows, as member_row() numbers a new row each time it is called.
        self.known_gap_indexes: dict[Property, int] = {}
        # The callback that installs each property of the instance template, a getter's for an attribute, by name.
        self.instance_callbacks: dict[str, tuple[str, Property]] = {}
        # The setters' callbacks of the attributes that the instance holds, by name.
        self.instance_setters: dict[str, str] = {}
        # kCrossOriginAttributeTable, kCrossOriginOperationTable and kCrossOriginProperties, after kKnownGapMembers.
        self.cross_origin_table: list[str] = []
        self.cls = f"mitto::{interface.name}"
        self.v8_class = f"V8{interface.name}"
        self.callbacks: list[str] = []
        self.callback_names: set[str] = set()
        # Whether a callback begins with a CEReactionsScope, whose header the source then includes.
        self.uses_ce_reactions = False

    def where(self, member: str) -> str:
        return f"{self.interface.name}.{member}"

    def method_name(self, member: Attribute | Operation) -> str:
        """The C++ method of a member: its name, or its [ImplementedAs]'s, with the first letter in upper case, and
        "ForBinding" after it when that is the class's own name, as Window's `window` would be."""
        name = function_name(member.extended_attributes.value_of("ImplementedAs") or member.name)
        return f"{name}ForBinding" if name == self.interface.name else name

    # The callbacks.

    def _receiver(self, member: Attribute | OperationGroup | None = None) -> list[str]:
        realm = _CURRENT_REALM if member is not None and self._has_no_receivers_realm(member) else _RECEIVER_REALM
        return [
            f"{self.cls}* const impl = ReceiverOf<{self.cls}>(info, {self.v8_class}::kWrapperTypeInfo);",
            "if (!impl) {",
            "  return;",
            "}",
            *realm,
        ]

    def _ce_reactions_scope(self, ce_reactions: bool) -> list[str]:
        """[CEReactions]: the scope that runs the custom element reactions that the call queues once it returns."""
        if not ce_reactions:
            return []
        self.uses_ce_reactions = True
        return ["CEReactionsScope ce_reactions_scope(isolate);"]

    def _node_wrap_in_own_context(
        self, member: Attribute | Operation, idl_type: IdlType, where: str
    ) -> tuple[list[str], list[str]]:
        """[NodeWrapInOwnContext]: what goes before the call of a member that returns a node and what goes before its
        result, `result`, is wrapped. Before the call, the realm of the receiver's root's document, where that is
        another window's, and null without calling the class where that realm has no context, as bind_gen finds the
        ScriptState of the root's execution context before its return value is defined; before the wrapping, the
        scope of that realm. Blink names the root root(), on TreeWalker and NodeIterator, the only interfaces that use
        it."""
        if "NodeWrapInOwnContext" not in member.extended_attributes:
            return [], []
        if self.types.reduce(idl_type).name != "Node":
            raise UnhandledError(f"{where}: [NodeWrapInOwnContext] on a member that does not return a Node")
        before_call = [
            "// [NodeWrapInOwnContext]",
            "v8::Local<v8::Context> node_context;",
            "if (!NodeWrapContext(isolate, *impl->Root(), ReceiverRealmScope::CreationContext(isolate))",
            "         .ToLocal(&node_context)) {",
            "  info.GetReturnValue().SetNull();",
            "  return;",
            "}",
        ]
        return before_call, ["const ReceiverRealmScope node_realm(isolate, node_context);"]

    def _lenient_receiver(self) -> list[str]:
        """[LegacyLenientThis]: with no signature, a receiver of another kind gets undefined and no error."""
        return [
            f"{self.cls}* const impl = ToWrappableOf<{self.cls}>(isolate, {self.v8_class}::kWrapperTypeInfo, info.This());",
            "if (!impl) {",
            "  return;",
            "}",
            *_RECEIVER_REALM,
        ]

    def _promise_receiver(self) -> list[str]:
        """An operation that returns a promise has no signature, and rejects for a receiver of another kind: bind_gen's
        make_check_receiver() throws in the call, so that the call's context goes in front of the message, and the
        promise scope around it turns that into the rejection."""
        return [
            f"{self.cls}* const impl = ToWrappableOf<{self.cls}>(isolate, {self.v8_class}::kWrapperTypeInfo, info.This());",
            "if (!impl) {",
            '  ThrowTypeError(isolate, "Illegal invocation");',
            "  return;",
            "}",
            *_RECEIVER_REALM,
        ]

    @staticmethod
    def returns_promise(group: OperationGroup) -> bool:
        return any(overload.return_type.kind is TypeKind.PROMISE for overload in group.overloads)

    @staticmethod
    def _exception_state() -> str:
        return "ExceptionState exception_state(isolate);"

    def _arguments(
        self, arguments: tuple[Argument, ...], where: str, check_length: bool = True
    ) -> tuple[list[str], list[str]]:
        """The statements that convert the arguments, and the expressions that pass them."""
        lines: list[str] = []
        passed: list[str] = []
        required = sum(1 for argument in arguments if not argument.is_optional and not argument.is_variadic)
        if required and check_length:
            lines += [
                f"if (info.Length() < {required}) {{",
                f"  exception_state.ThrowTypeError(ExceptionMessages::NotEnoughArguments({required}, info.Length()));",
                "  return;",
                "}",
            ]
        for index, argument in enumerate(arguments):
            argument_where = f"argument {argument.name} of {where}"
            target = f"arg{index + 1}_{member_name(argument.name)}"
            value = f"info[{index}]"
            if argument.is_variadic:
                if index != len(arguments) - 1:
                    raise UnhandledError(f"{argument_where}: a variadic argument that is not the last")
                cpp_type = self.types.value_type(argument.idl_type, argument_where)
                site = Site(fail="return;", argument_index_expression="i")
                converted = self.types.from_v8(argument.idl_type, "info[i]", "item", site, argument_where)
                lines += [
                    f"{declared_type(f'std::vector<{cpp_type}>')} {target};",
                    f"for (int i = {index}; i < info.Length(); ++i) {{",
                    *_indent(converted),
                    f"  {target}.push_back(std::move(item));",
                    "}",
                ]
                passed.append(target)
                continue
            site = Site(fail="return;", argument_index=index)
            # A dictionary converts undefined to its members' defaults, so an optional one whose default is {} converts
            # whatever it gets, as Blink's do.
            reduced = self.types.reduce(argument.idl_type)
            converts_undefined = reduced.kind is TypeKind.DICTIONARY and argument.default == "{}"
            # A [PassAsSpan] argument's bytes go to the class after every argument has converted, with Blink's check
            # that a page's script did not detach their buffer meanwhile.
            passed_value = f"SpanAtCall({target})" if self.types.is_byte_span(argument.idl_type) else target
            if not argument.is_optional or converts_undefined:
                lines += self.types.from_v8(argument.idl_type, value, target, site, argument_where)
                passed.append(passed_value)
                continue
            cpp_type = self.types.value_type(argument.idl_type, argument_where)
            converted = self.types.from_v8(argument.idl_type, value, f"{target}_value", site, argument_where)
            if argument.default is not None:
                default = self.types.default_value(argument.idl_type, argument.default, argument_where)
                lines.append(f"{declared_type(cpp_type)} {target} = {default};")
            else:
                lines.append(f"std::optional<{cpp_type}> {target};")
            # An optional any argument without a default that a later argument follows is left out only where it and
            # every argument after it are undefined, as bind_gen then calls the class without it, so that it is
            # undefined where a later argument is given, as in reduce(reducer, undefined, options). Any other optional
            # argument is left out for undefined: one of another type converts undefined to what the class takes for
            # none, as Blink's IDLOptional does, and the last one differs from bind_gen only for a call that gives more
            # arguments than the operation declares.
            given = (
                f"{index} < NonUndefinedArgumentLength(info)"
                if argument.default is None and reduced.kind is TypeKind.ANY and index < len(arguments) - 1
                else f"!{value}->IsUndefined()"
            )
            lines += [
                f"if ({given}) {{",
                *_indent(converted),
                f"  {target} = std::move({target}_value);",
            ]
            lines.append("}")
            passed.append(passed_value)
        return lines, passed

    def _add_callback(self, name: str, body: list[str]) -> str:
        if name in self.callback_names:
            raise UnhandledError(f"interface {self.interface.name}: two callbacks named {name}")
        self.callback_names.add(name)
        lines = [
            f"void {name}(const v8::FunctionCallbackInfo<v8::Value>& info) {{",
            # A value that the class makes, such as a frozen array, needs no isolate to return.
            "  [[maybe_unused]] v8::Isolate* const isolate = info.GetIsolate();",
        ]
        lines += _indent(body)
        lines.append("}")
        self.callbacks.append("\n".join(lines))
        return name

    def _stringifier(self) -> str:
        """A stringifier operation's toString(), which gives the class's ToString(), as Blink's gives its stringifier
        operation's. One with [RaisesException] passes the class an ExceptionState and gives nothing once it threw."""
        if not self.interface.stringifier_raises:
            body = [*self._receiver(), "info.GetReturnValue().Set(ToV8String(isolate, impl->ToString()));"]
            return self._add_callback("StringifierCallback", body)
        body = [
            *self._receiver(),
            self._exception_state(),
            "const std::u16string result = impl->ToString(exception_state);",
            "if (exception_state.HadException()) {",
            "  return;",
            "}",
            "info.GetReturnValue().Set(ToV8String(isolate, result));",
        ]
        return self._add_callback("StringifierCallback", body)

    def _missing(self, name: str, has_receiver: bool = True, lenient: bool = False) -> str:
        """A Known Gap's callback, which known_gap.h has for every member, with the member's MemberInfo as its data."""
        return {
            "AttributeGetCallback": "&KnownGapAttributeGetter",
            "AttributeSetCallback": "&KnownGapAttributeSetter",
        }.get(name[-len("AttributeGetCallback") :], "&KnownGapOperation")

    def _missing_promise(self, name: str, operation: str, has_receiver: bool) -> str:
        return "&KnownGapPromiseOperation"

    def _known_gap_index(self, property_: Property) -> int:
        """The index of a property's MemberInfo in this file's table of them, kKnownGapMembers."""
        if property_ in self.known_gap_indexes:
            return self.known_gap_indexes[property_]
        row = member_row(self.interface, property_, self.context)
        if row is None:
            raise UnhandledError(f"{self.where(property_.name)}: a Known Gap without a member")
        if row not in self.known_gap_rows:
            self.known_gap_rows.append(row)
        self.known_gap_indexes[property_] = self.known_gap_rows.index(row)
        return self.known_gap_indexes[property_]

    def _reads_its_member(self, group: OperationGroup, callback: str) -> bool:
        """Whether an operation's callback reads its member's table entry, as a Known Gap's does, and so does one whose
        overloads that no "x/N" names go to the Known Gap's callback."""
        return callback.startswith("&KnownGap") or bool(self.implemented.overload_counts(group.name))

    def _known_gap_data(self, property_: Property) -> str:
        """The data of a property's Known Gap callbacks: its MemberInfo, in this file's table of them."""
        return f"DataOfMember(isolate, kKnownGapMembers[{self._known_gap_index(property_)}])"

    def _has_length(self) -> bool:
        """Whether the class has the length that an indexed getter needs: the interface's own, or that of the nearest
        interface it inherits from that has one, such as HTMLCollection's for HTMLFormControlsCollection, whose class
        it inherits."""
        interface: Interface | None = self.interface
        while interface is not None:
            if any(attribute.name == "length" for attribute in interface.attributes):
                implemented = self.implemented_of(interface.name)
                return implemented is not None and implemented.has_behaviour("length", "get")
            interface = None if interface.parent is None else self.context.interfaces[interface.parent]
        return False

    def _is_element(self) -> bool:
        """Whether the interface is Element or inherits from it."""
        name: str | None = self.interface.name
        while name is not None:
            if name == "Element":
                return True
            name = self.context.interfaces[name].parent
        return False

    def _has_attribute_behaviour(self, attribute: Attribute, accessor: str | None) -> bool:
        """Whether the bindings have the behaviour of the attribute, or for `accessor` "get" its getter's."""
        if reflected_attribute(attribute) is not None:
            # The writer has it itself, unless the interface says it is missing.
            return attribute.name not in self.implemented.missing
        return self.implemented.has_behaviour(attribute.name, accessor)

    # A read-only maplike or setlike declaration with behaviour, or one that a page may change, whose iterators see the
    # changes.

    def _collection_with_behaviour(self) -> CollectionLike | None:
        """The interface's maplike or setlike declaration, when its class names it: the writer writes its members, which
        read the class's MaplikeEntries() or SetlikeValues(), as Blink's classes give their iteration source. Or its
        value async iterable or pair iterable declaration, unless the class lists it as missing or names only other
        members: the writer writes values(), which takes the iterator's source from the class's
        CreateAsyncIterationSource(), or a pair iterable's entries(), keys(), values() and forEach(), which take theirs
        from its CreateIterationSource()."""
        collection = self.interface.collection
        if collection is None:
            return None
        where = f"{collection.kind} of {self.interface.name}"
        if collection.kind == "async iterable":
            if not self.implemented.has_behaviour(collection.kind):
                return None
            if collection.key_type is not None:
                raise UnhandledError(f"{where}: the C++ writer handles the behaviour of value async iterables only")
            return collection
        if collection.kind == "iterable" and collection.key_type is not None:
            return collection if self.implemented.has_behaviour(collection.kind) else None
        if collection.kind not in (self.implemented.implemented or ()):
            return None
        if collection.kind not in ("maplike", "setlike") or collection.value_type is None:
            raise UnhandledError(f"{where}: the C++ writer handles maplike and setlike declarations only")
        # A setlike may have the add(), delete() and clear() that Web IDL gives one that is not read-only, or only the
        # delete() and clear(), as CustomStateSet, which defines add() itself; a maplike the set(), delete() and
        # clear() of one that is not read-only.
        foreign = ("set",) if collection.kind == "setlike" else ("add",)
        if any(group.name in foreign for group in collection.operation_groups):
            raise UnhandledError(f"{where}: the C++ writer handles the members that Web IDL gives a {collection.kind}")
        return collection

    @staticmethod
    def _is_writable_setlike(collection: CollectionLike) -> bool:
        """Whether it is a setlike with add(), delete() or clear(), whose items change while a page iterates them."""
        return collection.kind == "setlike" and any(
            group.name in ("add", "delete", "clear") for group in collection.operation_groups
        )

    @staticmethod
    def _is_writable_maplike(collection: CollectionLike) -> bool:
        """Whether it is a maplike with set(), delete() or clear(), whose entries change while a page iterates them."""
        return collection.kind == "maplike" and any(
            group.name in ("set", "delete", "clear") for group in collection.operation_groups
        )

    def _iterates_live(self, collection: CollectionLike) -> bool:
        """Whether its iterators go over the class's CreateIterationSource(), which sees the changes made meanwhile."""
        return (
            collection.kind == "iterable"
            or self._is_writable_setlike(collection)
            or self._is_writable_maplike(collection)
        )

    def _writable_maplike_member(
        self, collection: CollectionLike, name: str, member: Attribute | OperationGroup
    ) -> str:
        """The callback of one member of a maplike that a page may change, as bind_gen's: size, get() and has() read
        the class's size(), GetMapEntry() and Has(), set() calls its SetForBinding() and gives the maplike itself, as
        Web IDL's set() does, delete() and clear() call its DeleteForBinding() and ClearForBinding(), and entries(),
        keys(), values() and forEach() go over the class's CreateIterationSource(), which gives each entry in order and
        sees the changes made meanwhile, as Blink's maplike iterators do."""
        where = f"{collection.kind} of {self.interface.name}"
        assert collection.value_type is not None
        body = self._receiver()
        if isinstance(member, Attribute):
            size = self.types.to_v8(member.idl_type, "static_cast<uint32_t>(impl->size())")
            return self._add_callback(name, [*body, f"info.GetReturnValue().Set({size});"])
        if member.name in ("entries", "keys", "values"):
            kind = {"entries": "kKeyValue", "keys": "kKey", "values": "kValue"}[member.name]
            assert collection.iterator is not None
            body += [
                "const v8::Local<v8::Context> context = ReceiverRealmScope::CreationContext(isolate);",
                "v8::Local<v8::Value> iterator;",
                f"if (NewPairIterator(context, V8{collection.iterator}::kWrapperTypeInfo,",
                f"                    impl->CreateIterationSource(), PairIterationKind::{kind})",
                "        .ToLocal(&iterator)) {",
                "  info.GetReturnValue().Set(iterator);",
                "}",
            ]
            return self._add_callback(name, body)
        operation = member.only_overload(f"{where}: {member.name}()")
        body.append(self._exception_state())
        count = 2 if member.name == "set" else 1
        conversions, passed = self._arguments(operation.arguments[:count], f"operation {self.where(member.name)}")
        body += conversions
        if member.name == "forEach":
            body.append(f"impl->CreateIterationSource()->ForEach(isolate, {passed[0]}, info[1], info.This());")
        elif member.name == "get":
            value_type = collection.value_type
            body += [
                f"{self.types.return_type(value_type, where)} value{{}};",
                f"if (!impl->GetMapEntry({passed[0]}, value)) {{",
                "  return;",
                "}",
                f"info.GetReturnValue().Set({self.types.to_v8(value_type, 'value')});",
            ]
        elif member.name == "has":
            body.append(f"info.GetReturnValue().Set(impl->Has({passed[0]}));")
        elif member.name == "set":
            body += [
                f"impl->SetForBinding({passed[0]}, {passed[1]}, exception_state);",
                "if (exception_state.HadException()) {",
                "  return;",
                "}",
                "info.GetReturnValue().Set(info.This());",
            ]
        elif member.name == "delete":
            body.append(f"info.GetReturnValue().Set(impl->DeleteForBinding({passed[0]}));")
        elif member.name == "clear":
            body.append("impl->ClearForBinding();")
        else:
            raise UnhandledError(f"{where}: the C++ writer does not handle {member.name}()")
        return self._add_callback(name, body)

    def _writable_setlike_member(
        self, collection: CollectionLike, name: str, member: Attribute | OperationGroup
    ) -> str:
        """The callback of one member of a setlike with delete() and clear(), as bind_gen's: size and has() read the
        class's size() and Has(), add() calls its AddForBinding() and gives the setlike itself, as Web IDL's add()
        does, delete() and clear() call its DeleteForBinding() and ClearForBinding(), and
        entries(), keys(), values() and forEach() go over the class's CreateIterationSource(), which gives each value
        as its own key and sees the changes made meanwhile, as Blink's setlike iterators do."""
        where = f"{collection.kind} of {self.interface.name}"
        body = self._receiver()
        if isinstance(member, Attribute):
            size = self.types.to_v8(member.idl_type, "static_cast<uint32_t>(impl->size())")
            return self._add_callback(name, [*body, f"info.GetReturnValue().Set({size});"])
        if member.name in ("entries", "keys", "values"):
            kind = {"entries": "kKeyValue", "keys": "kKey", "values": "kValue"}[member.name]
            assert collection.iterator is not None
            body += [
                "const v8::Local<v8::Context> context = ReceiverRealmScope::CreationContext(isolate);",
                "v8::Local<v8::Value> iterator;",
                f"if (NewPairIterator(context, V8{collection.iterator}::kWrapperTypeInfo,",
                f"                    impl->CreateIterationSource(), PairIterationKind::{kind})",
                "        .ToLocal(&iterator)) {",
                "  info.GetReturnValue().Set(iterator);",
                "}",
            ]
            return self._add_callback(name, body)
        operation = member.only_overload(f"{where}: {member.name}()")
        body.append(self._exception_state())
        conversions, passed = self._arguments(operation.arguments[:1], f"operation {self.where(member.name)}")
        body += conversions
        if member.name == "forEach":
            body.append(f"impl->CreateIterationSource()->ForEach(isolate, {passed[0]}, info[1], info.This());")
        elif member.name == "has":
            body.append(f"info.GetReturnValue().Set(impl->Has({passed[0]}));")
        elif member.name == "add":
            body += [
                f"impl->AddForBinding({passed[0]}, exception_state);",
                "if (exception_state.HadException()) {",
                "  return;",
                "}",
                "info.GetReturnValue().Set(info.This());",
            ]
        elif member.name == "delete":
            body.append(f"info.GetReturnValue().Set(impl->DeleteForBinding({passed[0]}));")
        elif member.name == "clear":
            body.append("impl->ClearForBinding();")
        else:
            raise UnhandledError(f"{where}: the C++ writer does not handle {member.name}()")
        return self._add_callback(name, body)

    def _collection_items(self, collection: CollectionLike, where: str) -> tuple[str, list[str], str, str]:
        """The loop over the class's items, the statements that start it, and the V8 values of each item's key and
        value: a maplike's key and value, a setlike's value twice, as Web IDL's set iteration gives them."""
        assert collection.value_type is not None
        value_type = collection.value_type
        self.types.return_type(value_type, where)
        if collection.kind == "setlike":
            value = self.types.to_v8(value_type, "item")
            return "for (const auto& item : impl->SetlikeValues()) {", [], value, value
        assert collection.key_type is not None
        self.types.return_type(collection.key_type, where)
        key = self.types.to_v8(collection.key_type, "item.first")
        return "for (const auto& item : impl->MaplikeEntries()) {", [], key, self.types.to_v8(value_type, "item.second")

    def _async_iterable_member(self, collection: CollectionLike, name: str, member: OperationGroup) -> str:
        """The callback of values() of a value async iterable with behaviour, as bind_gen's valuesForBinding(): the
        class makes the iterator's source from the converted arguments, and the bindings make the iterator."""
        where = f"{collection.kind} of {self.interface.name}"
        operation = member.only_overload(f"{where}: {member.name}()")
        assert collection.iterator is not None
        body = [*self._receiver(), self._exception_state()]
        conversions, passed = self._arguments(operation.arguments, f"operation {self.where(member.name)}")
        body += conversions
        # The iterator is of the receiver's realm, as bind_gen makes it with the receiver's ScriptState, so that its
        # steps make their promises there too.
        body += [
            "const v8::Local<v8::Context> context = ReceiverRealmScope::CreationContext(isolate);",
            "AsyncIterationSourceBase* const source =",
            f"    impl->CreateAsyncIterationSource({', '.join([*passed, 'exception_state'])});",
            "if (exception_state.HadException()) {",
            "  return;",
            "}",
            "v8::Local<v8::Value> iterator;",
            f"if (NewAsyncIterator(context, V8{collection.iterator}::kWrapperTypeInfo, source).ToLocal(&iterator)) {{",
            "  info.GetReturnValue().Set(iterator);",
            "}",
        ]
        return self._add_callback(name, body)

    def _pair_iterable_member(self, collection: CollectionLike, name: str, member: OperationGroup) -> str:
        """The callback of one member of a pair iterable with behaviour, as bind_gen's entriesForBinding() and the
        others: the class makes the iteration source, and entries(), keys() and values() an iterator over it, while
        forEach() calls its callback with each pair that the source gives."""
        where = f"{collection.kind} of {self.interface.name}"
        assert collection.iterator is not None
        body = self._receiver()
        if member.name in ("entries", "keys", "values"):
            kind = {"entries": "kKeyValue", "keys": "kKey", "values": "kValue"}[member.name]
            # The iterator is of the receiver's realm, as bind_gen makes it with the receiver's ScriptState.
            body += [
                "const v8::Local<v8::Context> context = ReceiverRealmScope::CreationContext(isolate);",
                "v8::Local<v8::Value> iterator;",
                f"if (NewPairIterator(context, V8{collection.iterator}::kWrapperTypeInfo,",
                f"                    impl->CreateIterationSource(), PairIterationKind::{kind})",
                "        .ToLocal(&iterator)) {",
                "  info.GetReturnValue().Set(iterator);",
                "}",
            ]
            return self._add_callback(name, body)
        if member.name != "forEach":
            raise UnhandledError(f"{where}: the C++ writer does not handle {member.name}()")
        operation = member.only_overload(f"{where}: {member.name}()")
        body.append(self._exception_state())
        conversions, passed = self._arguments(operation.arguments[:1], f"operation {self.where(member.name)}")
        body += conversions
        body.append(f"impl->CreateIterationSource()->ForEach(isolate, {passed[0]}, info[1], info.This());")
        return self._add_callback(name, body)

    def _collection_member(self, collection: CollectionLike, name: str, member: Attribute | OperationGroup) -> str:
        """The callback of one member of a maplike or setlike declaration with behaviour, or of a value async
        iterable's or a pair iterable's."""
        where = f"{collection.kind} of {self.interface.name}"
        if collection.kind == "async iterable":
            assert isinstance(member, OperationGroup)
            return self._async_iterable_member(collection, name, member)
        if collection.kind == "iterable":
            assert isinstance(member, OperationGroup)
            return self._pair_iterable_member(collection, name, member)
        if self._is_writable_setlike(collection):
            return self._writable_setlike_member(collection, name, member)
        if self._is_writable_maplike(collection):
            return self._writable_maplike_member(collection, name, member)
        loop, _, key, value = self._collection_items(collection, where)
        if isinstance(member, Attribute):
            # size
            items = "impl->SetlikeValues()" if collection.kind == "setlike" else "impl->MaplikeEntries()"
            size = self.types.to_v8(member.idl_type, f"static_cast<uint32_t>({items}.size())")
            return self._add_callback(name, [*self._receiver(), f"info.GetReturnValue().Set({size});"])
        body = self._receiver()
        if member.name in ("entries", "keys", "values", "forEach"):
            body.append("const v8::Local<v8::Context> context = isolate->GetCurrentContext();")
        if member.name in ("entries", "keys", "values"):
            item = {"entries": "v8::Array::New(isolate, pair, 2)", "keys": "pair[0]", "values": "pair[1]"}[member.name]
            assert collection.iterator is not None
            body += [
                "std::vector<v8::Local<v8::Value>> items;",
                loop,
                f"  v8::Local<v8::Value> pair[] = {{{key}, {value}}};",
                f"  items.push_back({item});",
                "}",
                "v8::Local<v8::Value> iterator;",
                f"if (NewIteratorOverList(context, V8{collection.iterator}::kWrapperTypeInfo, items).ToLocal(&iterator)) {{",
                "  info.GetReturnValue().Set(iterator);",
                "}",
            ]
            return self._add_callback(name, body)
        operation = member.only_overload(f"{where}: {member.name}()")
        body.append(self._exception_state())
        conversions, passed = self._arguments(operation.arguments[:1], f"operation {self.where(member.name)}")
        body += conversions
        if member.name == "forEach":
            # Web IDL's forEach(): the callback with the value, the key and the object, for each item in order, while
            # it is still runnable, as Blink's generated callback checks it each time.
            body += [
                "const v8::Local<v8::Context> incumbent = isolate->GetIncumbentContext();",
                loop,
                f"  v8::Local<v8::Value> arguments[] = {{{value}, {key}, info.This()}};",
                f"  if (!CheckCallbackRunnable(isolate, {passed[0]}, incumbent) ||",
                f"      {passed[0]}->Call(context, info[1], 3, arguments).IsEmpty()) {{",
                "    return;",
                "  }",
                "}",
            ]
            return self._add_callback(name, body)
        found = "item" if collection.kind == "setlike" else "item.first"
        result = "v8::True(isolate)" if member.name == "has" else value
        missing = "v8::False(isolate)" if member.name == "has" else "v8::Undefined(isolate)"
        body += [
            loop,
            f"  if ({found} == {passed[0]}) {{",
            f"    info.GetReturnValue().Set({result});",
            "    return;",
            "  }",
            "}",
            f"info.GetReturnValue().Set({missing});",
        ]
        return self._add_callback(name, body)

    def attribute_getter(self, attribute: Attribute) -> str:
        where = f"attribute {self.where(attribute.name)}"
        name = f"{attribute_function_name(attribute.name)}AttributeGetCallback"
        collection = self._collection_with_behaviour()
        if collection is not None and attribute in collection.attributes:
            return self._collection_member(collection, name, attribute)
        reflected = reflected_attribute(attribute)
        lenient = "LegacyLenientThis" in attribute.extended_attributes
        if not self._has_attribute_behaviour(attribute, "get"):
            return self._missing(name, has_receiver=not attribute.is_static, lenient=lenient)
        _check_written(where, attribute.extended_attributes)
        if attribute.is_static:
            return self._static_attribute_getter(name, attribute, where)
        if reflected is not None:
            kind = reflection_kind(attribute)
            assert kind is not None
            keywords = reflected_keywords(attribute)
            if keywords is not None:
                # bind_gen's make_reflect_process_keyword_state().
                values = ", ".join(f'u"{keyword}"' for keyword in keywords.keywords)
                nullable = "true" if attribute.idl_type.nullable else "false"
                return self._add_callback(
                    name,
                    [
                        *self._receiver(),
                        f"static constexpr std::u16string_view kKeywords[] = {{{values}}};",
                        f'info.GetReturnValue().Set(ToV8NullableString(isolate, impl->ReflectedKeywordAttribute(u"'
                        f'{reflected}", kKeywords, {_string_or_nullopt(keywords.missing)}, '
                        f"{_string_or_nullopt(keywords.invalid)}, {_string_or_nullopt(keywords.empty)}, {nullable})));",
                    ],
                )
            call = f'impl->{kind.getter}(u"{reflected}")'
            return self._add_callback(
                name, [*self._receiver(), f"info.GetReturnValue().Set({self.types.to_v8(attribute.idl_type, call)});"]
            )
        cpp_name = self.method_name(attribute)
        return_type = self.types.return_type(attribute.idl_type, where)
        receiver = self._receiver(attribute)
        if self.types.reduce(attribute.idl_type).kind is TypeKind.PROMISE:
            # Web IDL: an error in the getter of a promise attribute rejects the promise it gives, as for an operation
            # that returns one, so a receiver of another kind gives a rejected promise, as bind_gen's getter does.
            receiver = ["ExceptionToRejectPromiseScope reject_promise_scope(info);", *self._promise_receiver()]
        raises = attribute.extended_attributes.values_of("RaisesException")
        before_call, before_wrap = self._node_wrap_in_own_context(attribute, attribute.idl_type, where)
        if "RaisesException" not in attribute.extended_attributes or (raises and "Getter" not in raises):
            call = f"impl->{cpp_name}()"
            if before_call:
                return self._add_callback(
                    name,
                    [
                        *receiver,
                        *before_call,
                        f"{_result_type(return_type)} result = {call};",
                        *before_wrap,
                        f"info.GetReturnValue().Set({self.types.to_v8(attribute.idl_type, 'result')});",
                    ],
                )
            return self._add_callback(
                name, [*receiver, f"info.GetReturnValue().Set({self.types.to_v8(attribute.idl_type, call)});"]
            )
        return self._add_callback(
            name,
            [
                *receiver,
                *before_call,
                self._exception_state(),
                f"{_result_type(return_type)} result = impl->{cpp_name}(exception_state);",
                "if (exception_state.HadException()) {",
                "  return;",
                "}",
                *before_wrap,
                f"info.GetReturnValue().Set({self.types.to_v8(attribute.idl_type, 'result')});",
            ],
        )

    def _static_attribute_getter(self, name: str, attribute: Attribute, where: str) -> str:
        """A static attribute's getter, which calls the class's static method. With [SaveSameObject], what it gives
        first is kept on the receiver, which for a static attribute is the interface object, and given again, as
        bind_gen's getter does."""
        if "RaisesException" in attribute.extended_attributes:
            raise UnhandledError(f"{where}: the C++ writer does not handle a static attribute that raises an exception")
        self.types.return_type(attribute.idl_type, where)
        value = self.types.to_v8(attribute.idl_type, f"{self.cls}::{self.method_name(attribute)}()")
        if "SaveSameObject" not in attribute.extended_attributes:
            return self._add_callback(name, [*_CURRENT_REALM, f"info.GetReturnValue().Set({value});"])
        key = f"mitto:{self.interface.name}.{attribute.name}"
        return self._add_callback(
            name,
            [
                *_CURRENT_REALM,
                "const v8::Local<v8::Context> context = isolate->GetCurrentContext();",
                "const v8::Local<v8::Private> key =",
                f'    v8::Private::ForApi(isolate, v8::String::NewFromUtf8Literal(isolate, "{key}"));',
                "v8::Local<v8::Value> value;",
                "if (!info.This()->GetPrivate(context, key).ToLocal(&value)) {",
                "  return;",
                "}",
                "if (value->IsUndefined()) {",
                f"  value = {value};",
                "  if (info.This()->SetPrivate(context, key, value).IsNothing()) {",
                "    return;",
                "  }",
                "}",
                "info.GetReturnValue().Set(value);",
            ],
        )

    def _stringifier_attribute(self) -> Attribute | None:
        """The attribute whose getter a stringifier gives, when the class has that getter's behaviour."""
        name = self.interface.stringifier
        if not name:
            return None
        attribute = next((attribute for attribute in self.interface.attributes if attribute.name == name), None)
        if attribute is None or not self._has_attribute_behaviour(attribute, "get"):
            return None
        return attribute

    def stringifier(self) -> str:
        """The callback of toString() for a stringifier attribute, which gives what the attribute's getter gives, as
        Blink's toString() is that getter."""
        attribute = self._stringifier_attribute()
        assert attribute is not None
        where = f"stringifier of {self.interface.name}"
        if reflected_attribute(attribute) is not None:
            raise UnhandledError(f"{where}: the C++ writer does not handle a reflected stringifier")
        self.types.return_type(attribute.idl_type, where)
        call = f"impl->{self.method_name(attribute)}()"
        return self._add_callback(
            "ToStringOperationCallback",
            [*self._receiver(), f"info.GetReturnValue().Set({self.types.to_v8(attribute.idl_type, call)});"],
        )

    def _put_forwards_setter(self, name: str, attribute: Attribute) -> str:
        """bind_gen's make_steps_of_put_forwards(): the setter sets the attribute that [PutForwards] names on what the
        getter gives, through V8, so that a page's own getters and setters run as in Chrome."""
        forward = attribute.extended_attributes.value_of("PutForwards")
        return self._add_callback(
            name,
            [
                "const v8::Local<v8::Context> context = isolate->GetCurrentContext();",
                "v8::Local<v8::Value> target;",
                f'if (!info.This()->Get(context, v8::String::NewFromUtf8Literal(isolate, "{attribute.name}"))',
                "         .ToLocal(&target)) {",
                "  return;",
                "}",
                "if (!target->IsObject()) {",
                '  ThrowTypeError(isolate, "The attribute value is not an object");',
                "  return;",
                "}",
                "bool did_set;",
                "std::ignore = target.As<v8::Object>()",
                f'                  ->Set(context, v8::String::NewFromUtf8Literal(isolate, "{forward}"), info[0])',
                "                  .To(&did_set);",
            ],
        )

    def attribute_setter(self, attribute: Attribute) -> str:
        where = f"attribute {self.where(attribute.name)}"
        name = f"{attribute_function_name(attribute.name)}AttributeSetCallback"
        reflected = reflected_attribute(attribute)
        lenient = "LegacyLenientThis" in attribute.extended_attributes
        if not self._has_attribute_behaviour(attribute, None):
            return self._missing(name, has_receiver=not attribute.is_static, lenient=lenient)
        extended = attribute.extended_attributes
        if "Replaceable" in extended:
            # Blink's make_steps_of_replaceable(): the page's value shadows the attribute on the receiver.
            return self._add_callback(
                name,
                [
                    "bool did_create;",
                    "if (!info.This()",
                    "         ->CreateDataProperty(isolate->GetCurrentContext(),",
                    f'                              v8::String::NewFromUtf8Literal(isolate, "{attribute.name}"),',
                    "                              info[0])",
                    "         .To(&did_create)) {",
                    "  return;",
                    "}",
                ],
            )
        if "PutForwards" in extended:
            return self._put_forwards_setter(name, attribute)
        if "LegacyLenientSetter" in extended:
            raise UnhandledError(f"{where}: the C++ writer does not handle the behaviour of [LegacyLenientSetter]")
        if attribute.is_readonly:
            raise UnhandledError(f"{where}: the C++ writer does not handle setters of read-only attributes")
        site = Site(fail="return;")
        body = [
            *self._ce_reactions_scope("CEReactions" in extended),
            *self._receiver(),
            self._exception_state(),
        ]
        if reflected is not None and checks_setter_arguments(attribute, self._is_element()):
            body += [
                "if (info.Length() < 1) {",
                "  exception_state.ThrowTypeError(ExceptionMessages::NotEnoughArguments(1, info.Length()));",
                "  return;",
                "}",
            ]
        reduced = self.types.reduce(attribute.idl_type)
        if reflected is None and reduced.kind is TypeKind.ENUMERATION and not reduced.nullable:
            # Web IDL's attribute setter returns for a string that is none of the enumeration's, as bind_gen's does.
            body += self.types.from_v8_enumeration_for_setter(reduced, "info[0]", "value", site, where)
        else:
            body += self.types.from_v8(attribute.idl_type, "info[0]", "value", site, where)
        if reflected is not None:
            kind = reflection_kind(attribute)
            assert kind is not None
            body.append(f'impl->{kind.setter}(u"{reflected}", value);')
            return self._add_callback(name, body)
        cpp_name = self.method_name(attribute)
        raises = extended.values_of("RaisesException")
        # The class may refuse an element of an observable array, whatever the IDL says of the attribute.
        if (
            "RaisesException" in extended and (not raises or "Setter" in raises)
        ) or reduced.kind is TypeKind.OBSERVABLE_ARRAY:
            body.append(f"impl->Set{cpp_name}(value, exception_state);")
        else:
            body.append(f"impl->Set{cpp_name}(value);")
        return self._add_callback(name, body)

    def _reachable_overloads(self, group: OperationGroup) -> list[Operation]:
        """The overloads that a call can choose: not one that needs an object of an interface without a class."""
        return _fold_trusted_overloads(
            [
                overload
                for overload in group.overloads
                if all(
                    argument.is_optional
                    or argument.is_variadic
                    or argument.idl_type.nullable
                    or self.types.can_hold_a_value(argument.idl_type)
                    for argument in overload.arguments
                )
            ]
        )

    def _overloads_by_type(
        self, overloads: list[Operation], where: str, count: int | None = None
    ) -> tuple[list[str], str, list[str], Operation, Operation] | None:
        """For two overloads that take the same arguments but one, which is a string in one and a callback function, as
        setTimeout() has, a dictionary, as CookieStore's get() has, a sequence, as PresentationRequest's constructor
        has, or an interface, as FormData's append() has, in the other, or a sequence in one and a dictionary in the
        other, as MessagePort's postMessage() has, or an interface in one and a dictionary in the other, as
        setHTMLUnsafe() has, or two interfaces, as URL's createObjectURL() has, or a callback function in one and a
        dictionary in the other, as startViewTransition() has, or a nullable number in one and a union of an object and
        a string in the other, as SubtleCrypto's supports() has: the
        statements before the test of Web IDL's overload resolution that chooses the other overload for the value given
        there, the test, the statements after the overload it chooses, and the two overloads, the one that the test
        chooses first. With `count`, only the first `count` arguments of each are compared, for a call given that
        many."""
        if len(overloads) != 2:
            return None
        first, second = overloads
        if count is None:
            if len(first.arguments) != len(second.arguments):
                return None
            count = len(first.arguments)
        if len(first.arguments) < count or len(second.arguments) < count:
            return None
        differing = [
            index
            for index, (a, b) in enumerate(zip(first.arguments[:count], second.arguments[:count], strict=True))
            if self.types.reduce(a.idl_type).syntax != self.types.reduce(b.idl_type).syntax
        ]
        if len(differing) != 1:
            return None
        index = differing[0]
        kinds = {self.types.reduce(overload.arguments[index].idl_type).kind for overload in overloads}
        before: list[str] = []
        after: list[str] = []
        if kinds == {TypeKind.CALLBACK_FUNCTION, TypeKind.STRING}:
            # A callable value chooses the callback function, and anything else the string, which every value
            # converts to.
            chosen_kind, test = TypeKind.CALLBACK_FUNCTION, f"info[{index}]->IsFunction()"
        elif kinds == {TypeKind.CALLBACK_FUNCTION, TypeKind.DICTIONARY}:
            # A callable value chooses the callback function, undefined, null and any other object the dictionary, and
            # nothing else either, which fails overload resolution, as bind_gen's dispatcher tests them.
            chosen_kind, test = TypeKind.CALLBACK_FUNCTION, f"info[{index}]->IsFunction()"
            after = [
                f"if (!info[{index}]->IsNullOrUndefined() && !info[{index}]->IsObject()) {{",
                '  exception_state.ThrowTypeError("Overload resolution failed.");',
                "  return;",
                "}",
            ]
        elif kinds == {TypeKind.DICTIONARY, TypeKind.STRING}:
            # undefined, null and any object choose the dictionary, and anything else the string.
            chosen_kind = TypeKind.DICTIONARY
            test = f"info[{index}]->IsUndefined() || info[{index}]->IsNull() || info[{index}]->IsObject()"
        elif kinds == {TypeKind.SEQUENCE, TypeKind.STRING}:
            # An object with an @@iterator chooses the sequence, as bind_gen's dispatcher tests it, an array first, and
            # anything else the string. Reading @@iterator may throw.
            chosen_kind = TypeKind.SEQUENCE
            before = ["bool iterator_threw = false;"]
            test = f"info[{index}]->IsArray() || IsIterableObject(isolate, info[{index}], &iterator_threw)"
            after = ["if (iterator_threw) {", "  return;", "}"]
        elif kinds == {TypeKind.SEQUENCE, TypeKind.DICTIONARY}:
            # An object with an @@iterator chooses the sequence, as above, undefined, null and any other object the
            # dictionary, and nothing else either, which fails overload resolution.
            chosen_kind = TypeKind.SEQUENCE
            before = ["bool iterator_threw = false;"]
            test = f"info[{index}]->IsArray() || IsIterableObject(isolate, info[{index}], &iterator_threw)"
            after = [
                "if (iterator_threw) {",
                "  return;",
                "}",
                f"if (!info[{index}]->IsNullOrUndefined() && !info[{index}]->IsObject()) {{",
                '  exception_state.ThrowTypeError("Overload resolution failed.");',
                "  return;",
                "}",
            ]
        elif kinds == {TypeKind.INTERFACE, TypeKind.STRING}:
            # An object of an interface that has a class chooses it, as FormData's append() takes a Blob, and anything
            # else, null among it, the string, which every value converts to.
            interface_type = next(
                self.types.reduce(overload.arguments[index].idl_type)
                for overload in overloads
                if self.types.reduce(overload.arguments[index].idl_type).kind is TypeKind.INTERFACE
            )
            if interface_type.nullable or not self.types.has_class(interface_type.name):
                return None
            self.types.used_interfaces.add(interface_type.name)
            chosen_kind, test = TypeKind.INTERFACE, f"V8{interface_type.name}::ToWrappable(isolate, info[{index}])"
        elif kinds == {TypeKind.INTERFACE, TypeKind.DICTIONARY}:
            # An object of an interface that has a class chooses it, as setHTMLUnsafe() takes a
            # TrustedHTMLParserOptions, undefined, null and any other object the dictionary, and nothing else either,
            # which fails overload resolution, as bind_gen's dispatcher tests them. An optional interface argument,
            # which undefined would choose, is not handled.
            interface_argument = next(
                overload.arguments[index]
                for overload in overloads
                if self.types.reduce(overload.arguments[index].idl_type).kind is TypeKind.INTERFACE
            )
            interface_type = self.types.reduce(interface_argument.idl_type)
            if (
                interface_argument.is_optional
                or interface_type.nullable
                or not self.types.has_class(interface_type.name)
            ):
                return None
            self.types.used_interfaces.add(interface_type.name)
            chosen_kind, test = TypeKind.INTERFACE, f"V8{interface_type.name}::ToWrappable(isolate, info[{index}])"
            after = [
                f"if (!info[{index}]->IsNullOrUndefined() && !info[{index}]->IsObject()) {{",
                '  exception_state.ThrowTypeError("Overload resolution failed.");',
                "  return;",
                "}",
            ]
        elif kinds == {TypeKind.INTERFACE}:
            # Two interfaces that have classes, as URL's createObjectURL() takes a Blob or a MediaSource: an object of
            # the first chooses the first, one of the second the second, and anything else, null among it, fails
            # overload resolution, as bind_gen's dispatcher tests them.
            first_type, second_type = (self.types.reduce(overload.arguments[index].idl_type) for overload in overloads)
            if any(t.nullable or not self.types.has_class(t.name) for t in (first_type, second_type)):
                return None
            self.types.used_interfaces |= {first_type.name, second_type.name}
            test = f"V8{first_type.name}::ToWrappable(isolate, info[{index}])"
            after = [
                f"if (!V8{second_type.name}::ToWrappable(isolate, info[{index}])) {{",
                '  exception_state.ThrowTypeError("Overload resolution failed.");',
                "  return;",
                "}",
            ]
            return before, test, after, first, second
        elif kinds == {TypeKind.INTEGER, TypeKind.UNION}:
            # undefined, null and a number choose the number, as bind_gen's dispatcher tests them, and anything else the
            # union, which every other value converts to.
            number, union = sorted(
                (self.types.reduce(overload.arguments[index].idl_type) for overload in overloads),
                key=lambda idl_type: idl_type.kind is TypeKind.UNION,
            )
            if (
                not number.nullable
                or union.nullable
                or {member.kind for member in union.members} != {TypeKind.OBJECT, TypeKind.STRING}
            ):
                return None
            chosen_kind, test = TypeKind.INTEGER, f"info[{index}]->IsNullOrUndefined() || info[{index}]->IsNumber()"
        else:
            return None
        if self.types.reduce(first.arguments[index].idl_type).kind is chosen_kind:
            return before, test, after, first, second
        return before, test, after, second, first

    def _call(self, operation: Operation, where: str, check_length: bool) -> list[str]:
        """The statements that convert an operation's arguments, call the class and set the result."""
        _check_written(where, operation.extended_attributes)
        cpp_name = self.method_name(operation)
        conversions, passed = self._arguments(operation.arguments, where, check_length)
        body = list(conversions)
        raises = "RaisesException" in operation.extended_attributes
        if raises:
            passed.append("exception_state")
        return_type = self.types.return_type(operation.return_type, f"{where} return type")
        receiver = f"{self.cls}::" if operation.is_static else "impl->"
        call = f"{receiver}{cpp_name}({', '.join(passed)})"
        if return_type == "void":
            body.append(f"{call};")
        else:
            before_call, before_wrap = self._node_wrap_in_own_context(operation, operation.return_type, where)
            body += before_call
            body.append(f"{_result_type(return_type)} result = {call};")
            if raises:
                body += ["if (exception_state.HadException()) {", "  return;", "}"]
            body += before_wrap
            body.append(f"info.GetReturnValue().Set({self.types.to_v8(operation.return_type, 'result')});")
        return body

    def operation(self, group: OperationGroup) -> str:
        where = f"operation {self.where(group.name)}"
        name = f"{function_name(group.name)}{'Static' if group.is_static else ''}OperationCallback"
        collection = self._collection_with_behaviour()
        if collection is not None and group in collection.operation_groups:
            return self._collection_member(collection, name, group)
        counts = self.implemented.overload_counts(group.name)
        if not counts and not self.implemented.has_behaviour(group.name):
            if self.returns_promise(group):
                return self._missing_promise(name, group.name, has_receiver=not group.is_static)
            return self._missing(name, has_receiver=not group.is_static)
        body: list[str] = self._ce_reactions_scope(
            any("CEReactions" in overload.extended_attributes for overload in group.overloads)
        )
        overloads = self._reachable_overloads(group)
        if counts:
            overloads, forward = self._named_overloads(group, overloads, counts, where)
            body += forward
        if not overloads:
            raise UnhandledError(f"{where}: no overload of {group.name}() can be called")
        # What goes after the check of how many arguments the call has, for overloads.
        deferred_receiver: list[str] = []
        if self.returns_promise(group):
            # Web IDL: an error before the operation returns rejects the promise it returns.
            body.append("ExceptionToRejectPromiseScope reject_promise_scope(info);")
            if not group.is_static and len(overloads) > 1:
                # bind_gen's overload dispatcher counts the arguments before the overload checks its receiver.
                deferred_receiver = self._promise_receiver()
            elif not group.is_static:
                body += self._promise_receiver()
            else:
                body += _CURRENT_REALM
        elif not group.is_static:
            body += self._receiver(group)
        else:
            body += _CURRENT_REALM
        body.append(self._exception_state())
        if len(overloads) == 1:
            body += self._call(overloads[0], where, check_length=True)
            return self._add_callback(name, body)
        body += self._dispatch(overloads, group.name, where, self._call, deferred_receiver)
        return self._add_callback(name, body)

    def _named_overloads(
        self, group: OperationGroup, overloads: list[Operation], counts: frozenset[int], where: str
    ) -> tuple[list[Operation], list[str]]:
        """For an operation whose "x/N" entries name some of its overloads: those overloads, and the statements that
        send a call with more arguments to the Known Gap's callback, which resolves the other overloads, all of which
        take more, as Web IDL's overload resolution would for that many."""
        named = [overload for overload in overloads if len(overload.arguments) in counts]
        others = [overload for overload in group.overloads if len(overload.arguments) not in counts]
        most = max(counts)
        if (
            len(named) != len(counts)
            or not others
            or any(
                argument.is_optional or argument.is_variadic for overload in named for argument in overload.arguments
            )
            # Each of the others needs more arguments than the named ones take, counting only what it requires.
            or any(
                sum(1 for argument in overload.arguments if not argument.is_optional and not argument.is_variadic)
                <= most
                for overload in others
            )
        ):
            raise UnhandledError(
                f"{where}: the overloads that {group.name}/N names must take fewer arguments than the rest"
            )
        callback = "KnownGapPromiseOperation" if self.returns_promise(group) else "KnownGapOperation"
        forward = [f"if (info.Length() > {most}) {{", f"  {callback}(info);", "  return;", "}"]
        return named, forward

    def _dispatch(
        self,
        overloads: list[Operation],
        name: str,
        where: str,
        call: Callable[[Operation, str, bool], list[str]],
        deferred_receiver: list[str],
    ) -> list[str]:
        """Web IDL's overload resolution among `overloads`, each of which `call` calls."""
        body: list[str] = []
        by_type = self._overloads_by_type(overloads, where)
        if by_type is not None:
            before, test, after, chosen_overload, other_overload = by_type
            required = min(
                sum(1 for argument in overload.arguments if not argument.is_optional and not argument.is_variadic)
                for overload in overloads
            )
            if required:
                body += [
                    f"if (info.Length() < {required}) {{",
                    f"  exception_state.ThrowTypeError(ExceptionMessages::NotEnoughArguments({required}, info.Length()));",
                    "  return;",
                    "}",
                ]
            body += deferred_receiver
            # Web IDL's overload resolution at the distinguishing argument.
            body += before
            body += [f"if ({test}) {{"]
            body += _indent(call(chosen_overload, where, False))
            body += ["  return;", "}"]
            body += after
            body += call(other_overload, where, False)
            return body
        by_count = self._dispatch_by_count(overloads, where, call, deferred_receiver)
        if by_count is not None:
            return by_count
        # Web IDL's overload resolution, for overloads with no optional arguments: those that take the most of the
        # arguments given, and of two that take as many, as setHTMLUnsafe()'s with options do, the one that the type at
        # their distinguishing argument chooses.
        if any(
            argument.is_optional or argument.is_variadic for overload in overloads for argument in overload.arguments
        ):
            raise UnhandledError(f"{where}: the C++ writer does not handle these overloads of {name}()")
        by_length: dict[int, list[Operation]] = {}
        for overload in overloads:
            by_length.setdefault(len(overload.arguments), []).append(overload)
        calls_by_length: dict[int, list[str]] = {}
        for length, takers in by_length.items():
            if len(takers) == 1:
                calls_by_length[length] = call(takers[0], where, False)
                continue
            by_type = self._overloads_by_type(takers, where)
            if by_type is None:
                raise UnhandledError(f"{where}: the C++ writer does not handle these overloads of {name}()")
            before, test, after, chosen_overload, other_overload = by_type
            calls_by_length[length] = [
                *before,
                f"if ({test}) {{",
                *_indent(call(chosen_overload, where, False)),
                "  return;",
                "}",
                *after,
                *call(other_overload, where, False),
            ]
        lengths = sorted(calls_by_length, reverse=True)
        fewest = lengths[-1]
        if fewest:
            body += [
                f"if (info.Length() < {fewest}) {{",
                f"  exception_state.ThrowTypeError(ExceptionMessages::NotEnoughArguments({fewest}, info.Length()));",
                "  return;",
                "}",
            ]
        body += deferred_receiver
        for length, next_length in itertools.pairwise(lengths):
            body += [f"if (info.Length() >= {length}) {{"]
            body += _indent(calls_by_length[length])
            body += ["  return;", "}"]
            if next_length < length - 1:
                # A count between the two, which no overload takes, as CSSRotate's 3 between its constructors of 1 and
                # of 4, fails overload resolution, as bind_gen's dispatcher falls through to it.
                body += [
                    f"if (info.Length() > {next_length}) {{",
                    '  exception_state.ThrowTypeError("Overload resolution failed.");',
                    "  return;",
                    "}",
                ]
        body += calls_by_length[fewest]
        return body

    def _dispatch_by_count(
        self,
        overloads: list[Operation],
        where: str,
        call: Callable[[Operation, str, bool], list[str]],
        deferred_receiver: list[str],
    ) -> list[str] | None:
        """Web IDL's overload resolution for two overloads with optional arguments whose numbers of arguments overlap, as
        Window's postMessage() has, or leave a number between them that neither takes, as setRangeText() has: by how
        many arguments the call gives, as the effective overload set has them, then by type at the distinguishing
        argument where both take that many, as bind_gen's dispatcher does. None for any other overloads."""
        if len(overloads) != 2 or any(
            argument.is_variadic for overload in overloads for argument in overload.arguments
        ):
            return None
        if not any(argument.is_optional for overload in overloads for argument in overload.arguments):
            return None

        def required(overload: Operation) -> int:
            return sum(1 for argument in overload.arguments if not argument.is_optional)

        fewest = min(required(overload) for overload in overloads)
        most = max(len(overload.arguments) for overload in overloads)
        body: list[str] = []
        if fewest:
            body += [
                f"if (info.Length() < {fewest}) {{",
                f"  exception_state.ThrowTypeError(ExceptionMessages::NotEnoughArguments({fewest}, info.Length()));",
                "  return;",
                "}",
            ]
        body += deferred_receiver
        for count in range(most, fewest - 1, -1):
            takers = [overload for overload in overloads if required(overload) <= count <= len(overload.arguments)]
            if not takers:
                # A count that neither takes, as setRangeText()'s 2 between its overloads of 1 and of 3 or 4, fails
                # overload resolution, as bind_gen's dispatcher falls through to "Overload resolution failed.".
                body += [
                    f"if (info.Length() == {count}) {{",
                    '  exception_state.ThrowTypeError("Overload resolution failed.");',
                    "  return;",
                    "}",
                ]
                continue
            if len(takers) == 1:
                calls = call(takers[0], where, False)
            else:
                by_type = self._overloads_by_type(takers, where, count)
                if by_type is None:
                    return None
                before, test, after, chosen_overload, other_overload = by_type
                calls = [*before, f"if ({test}) {{", *_indent(call(chosen_overload, where, False)), "  return;", "}"]
                calls += [*after, *call(other_overload, where, False)]
            if count == fewest:
                body += calls
            else:
                comparison = ">=" if count == most else "=="
                body += [f"if (info.Length() {comparison} {count}) {{", *_indent(calls), "  return;", "}"]
        return body

    def constructor(self) -> str:
        group = self.interface.constructor_group
        name = "ConstructorCallback"
        body = [
            "if (!info.IsConstructCall()) {",
            "  ThrowTypeError(isolate, ExceptionMessages::ConstructorCalledAsFunction());",
            "  return;",
            "}",
        ]
        if group is None:
            # V8ObjectConstructor::IsValidConstructorMode(), whatever the call.
            return self._add_callback(name, ['ThrowTypeError(isolate, "Illegal constructor");'])
        where = f"constructor of {self.interface.name}"
        if not self.implemented.has_behaviour(CONSTRUCTOR):
            # A Known Gap, as a table's constructor is, which makes the class's object with nothing given.
            overloads = self.context.types.operation(group, where)
            number = self.context.gaps.number()
            return self._add_callback(
                name,
                [f"KnownGapConstructorOfClass(info, {self.v8_class}::kWrapperTypeInfo, *{overloads}, {number});"],
            )
        overloads = self._reachable_overloads(group)
        if not overloads:
            raise UnhandledError(f"{where}: no overload of the constructor can be called")
        if len(overloads) == 1 and "HTMLConstructor" in overloads[0].extended_attributes:
            _check_written(where, overloads[0].extended_attributes)
            # V8HTMLConstructor::HtmlConstructor(), which the DOM's custom elements answer (interface_table.h).
            body += [*_CURRENT_REALM, f"RunHTMLConstructor(info, {self.v8_class}::kWrapperTypeInfo);"]
            return self._add_callback(name, body)
        body += _CURRENT_REALM
        body.append(self._exception_state())
        if len(overloads) == 1:
            body += self._construct(overloads[0], where, True)
        else:
            body += self._dispatch(overloads, "constructor", where, self._construct, [])
        return self._add_callback(name, body)

    def _install_constructor(self) -> list[str]:
        constructor = self.constructor()
        group = self.interface.constructor_group
        if group is None:
            return [f"InstallIllegalConstructor(interface_template, {constructor});"]
        install = f"InstallConstructor(interface_template, {constructor}, {group.length});"
        if group.condition.context_dependent or not group.condition.features:
            return [install]
        # bind_gen installs one behind a feature only if the feature is on, and Chrome's interface object has a length
        # of 0 without it.
        test = condition_test(group.condition, f"constructor of {self.interface.name}")
        illegal = self._add_callback("IllegalConstructorCallback", ['ThrowTypeError(isolate, "Illegal constructor");'])
        return [
            f"if ({test}) {{",
            f"  {install}",
            "} else {",
            f"  InstallIllegalConstructor(interface_template, {illegal});",
            "}",
        ]

    def _construct(
        self,
        operation: Operation,
        where: str,
        check_length: bool,
        create: str = "Create",
        raises: str = "RaisesException",
    ) -> list[str]:
        """The statements that convert a constructor's arguments, make the class's object with its static `create`,
        and wrap it."""
        _check_written(where, operation.extended_attributes)
        conversions, passed = self._arguments(operation.arguments, where, check_length)
        body = list(conversions)
        if raises in operation.extended_attributes:
            passed.append("exception_state")
        body.append(f"{self.cls}* const impl = {self.cls}::{create}({', '.join(passed)});")
        if raises in operation.extended_attributes:
            body += ["if (exception_state.HadException()) {", "  return;", "}"]
        body += ["impl->AssociateWithWrapper(isolate, info.This());", "info.GetReturnValue().Set(info.This());"]
        return body

    def _factory_functions_with_behaviour(self) -> list[OperationGroup]:
        """The [LegacyFactoryFunction]s, such as Image, whose behaviour the class has: interfaces.gni names each."""
        return [
            group for group in self.interface.legacy_factory_functions if self.implemented.has_behaviour(group.name)
        ]

    def legacy_factory_function(self, group: OperationGroup) -> str:
        """The callback of a [LegacyFactoryFunction], as bind_gen's make_constructor_function() writes it for one: it
        must be called with `new`, converts its arguments, and wraps the object that the class's static
        CreateForJSConstructor() makes in the current window's document, as Blink's [LegacyFactoryFunction_CallWith=
        Document] passes it, on the object that `new` made from the factory function's template."""
        where = f"factory function {group.name}"
        body = [
            "if (!info.IsConstructCall()) {",
            "  ThrowTypeError(isolate, ExceptionMessages::ConstructorCalledAsFunction());",
            "  return;",
            "}",
            *_CURRENT_REALM,
            self._exception_state(),
        ]

        def construct(operation: Operation, where: str, check_length: bool) -> list[str]:
            return self._construct(
                operation, where, check_length, "CreateForJSConstructor", "LegacyFactoryFunction_RaisesException"
            )

        overloads = self._reachable_overloads(group)
        if len(overloads) == 1:
            body += construct(overloads[0], where, True)
        else:
            body += self._dispatch(overloads, "constructor", where, construct, [])
        return self._add_callback(f"{group.name}LegacyFactoryFunction", body)

    # The indexed and named properties.

    def _special_with_behaviour(self, kind: str) -> SpecialOperation | None:
        special = self.interface.special_operation(kind)
        if special is None or not self.implemented.has_behaviour(kind):
            return None
        return special

    def _getter_call(self, special: SpecialOperation, key: str) -> tuple[IdlType, str]:
        """The return type of an indexed or named property getter, and the C++ expression that calls the class's.

        A getter that raises an exception takes an `exception_state` that the caller declares: an indexed one, as the
        length that the interceptor checks first keeps it to the supported indices, where it does not throw, and a
        named one, as Storage's getItem() does, whose exception the interceptor leaves pending."""
        where = f"{special.kind} of {self.interface.name}"
        operation = special.operation
        _check_written(where, operation.extended_attributes)
        arguments = key
        if "RaisesException" in operation.extended_attributes:
            arguments += ", exception_state"
        # Blink's classes name a getter without an identifier AnonymousIndexedGetter() or AnonymousNamedGetter().
        method = self.method_name(operation) if operation.name else f"Anonymous{special.kind.title().replace(' ', '')}"
        self.types.return_type(operation.return_type, f"{where} return type")
        return operation.return_type, f"HolderOf(isolate, holder)->{method}({arguments})"

    def named_properties_object(self) -> bool:
        """Writes kNamedPropertiesObject, the named getter of Web IDL's named properties object, which Blink calls
        WindowProperties, and says whether the interface is that one with a getter that the class has. bind_gen puts
        its interceptors on the prototype template, whose object it is, and asks the window of that object's realm,
        whose global proxy is the `holder` that the getter gets."""
        if self.interface.name != "WindowProperties":
            return False
        named = self._special_with_behaviour("named getter")
        if named is None:
            return False
        where = f"named getter of {self.interface.name}"
        return_type, call = self._getter_call(named, "name")
        if self.types.reduce(return_type).kind is not TypeKind.OBJECT:
            raise UnhandledError(f"{where}: the C++ writer expects it to return an object")
        self.callbacks.append(
            "\n".join(
                [
                    f"// `holder` is the global proxy of a window, which is one of {self.interface.name}'s objects.",
                    f"{self.cls}* HolderOf(v8::Isolate* isolate, v8::Local<v8::Object> holder) {{",
                    f"  return ToWrappableOf<{self.cls}>(isolate, {self.v8_class}::kWrapperTypeInfo, holder);",
                    "}",
                    "",
                    "v8::Local<v8::Value> NamedPropertyGetter(v8::Isolate* isolate, v8::Local<v8::Object> holder,",
                    "                                         const std::u16string& name) {",
                    f"  return {call};",
                    "}",
                    "",
                    "constexpr NamedPropertiesObject kNamedPropertiesObject = {&NamedPropertyGetter};",
                ]
            )
        )
        return True

    def indexed_and_named_properties(self) -> bool:
        """Writes the functions of the interface's IndexedAndNamedProperties, kIndexedAndNamedProperties, which read
        its class, and says whether it has one: when the class has an indexed or a named property getter."""
        interface = self.interface
        indexed = self._special_with_behaviour("indexed getter")
        named = self._special_with_behaviour("named getter")
        indexed_setter = self._special_with_behaviour("indexed setter")
        if indexed_setter is not None and indexed is None:
            raise UnhandledError(f"interface {interface.name}: an indexed setter needs the indexed getter")
        named_setter = self._special_with_behaviour("named setter")
        named_deleter = self._special_with_behaviour("named deleter")
        if (named_setter or named_deleter) and named is None:
            raise UnhandledError(f"interface {interface.name}: a named setter or deleter needs the named getter")
        if indexed is None and named is None:
            return False
        # A global object's named properties are its named properties object's (WindowProperties). Its indexed ones,
        # Window's child frames, are on the global object's template, as bind_gen puts them on its instance template.
        if ("Global" in interface.extended_attributes and named is not None) or interface.name == "WindowProperties":
            raise UnhandledError(
                f"interface {interface.name}: the C++ writer does not handle the named properties of a global object"
            )
        holder = [
            f"// The interceptors are on the instance template, so `holder` is one of {interface.name}'s objects.",
            f"{self.cls}* HolderOf(v8::Isolate* isolate, v8::Local<v8::Object> holder) {{",
            f"  return ToWrappableOf<{self.cls}>(isolate, {self.v8_class}::kWrapperTypeInfo, holder);",
            "}",
        ]
        self.callbacks.append("\n".join(holder))
        fields = ["nullptr", "nullptr", "nullptr", "nullptr", "nullptr"]
        flags: list[str] = []
        if indexed is not None:
            if not self._has_length():
                raise UnhandledError(f"indexed getter of {interface.name}: the C++ writer needs the class's length")
            return_type, call = self._getter_call(indexed, "index")
            self.callbacks.append(
                "\n".join(
                    [
                        "uint32_t IndexedPropertyLength(v8::Isolate* isolate, v8::Local<v8::Object> holder) {",
                        "  return HolderOf(isolate, holder)->Length();",
                        "}",
                    ]
                )
            )
            if "RaisesException" in indexed.operation.extended_attributes:
                getter_body = [
                    "  ExceptionState exception_state(isolate);",
                    f"  const auto result = {call};",
                    "  if (exception_state.HadException()) {",
                    "    return v8::Local<v8::Value>();",
                    "  }",
                    f"  return {self.types.to_v8(return_type, 'result')};",
                ]
            else:
                getter_body = [f"  return {self.types.to_v8(return_type, call)};"]
            self.callbacks.append(
                "\n".join(
                    [
                        "v8::Local<v8::Value> IndexedPropertyGetter(v8::Isolate* isolate, v8::Local<v8::Object> holder,",
                        "                                           uint32_t index) {",
                        *getter_body,
                        "}",
                    ]
                )
            )
            fields[0:2] = ["&IndexedPropertyLength", "&IndexedPropertyGetter"]
            if indexed.operation.extended_attributes.value_of("Affects") == "Everything":
                flags.append("kIndexedGetterHasSideEffects")
        if named is not None:
            where = f"named getter of {interface.name}"
            # A [NotEnumerable] named getter gives no names: bind_gen writes no query or enumerator for it.
            not_enumerable = "NotEnumerable" in named.operation.extended_attributes
            return_type, call = self._getter_call(named, "name")
            reduced = self.types.reduce(return_type)
            # Blink's test of whether the class has the named property: what its getter gives says so.
            value = "result"
            if (
                reduced.kind is TypeKind.INTERFACE
                or (reduced.kind is TypeKind.STRING and reduced.nullable)
                or (reduced.kind is TypeKind.UNION and reduced.nullable)
                # Blink's getter gives an empty Ret for none, as HTMLFormElement's (RadioNodeList or Element) does; the
                # class gives null.
                or self.types.is_union_of_classes(reduced)
            ):
                not_found = "!result"
            elif reduced.kind is TypeKind.STRING:
                # Blink's getter gives a null String for none; the class gives an empty std::optional.
                not_found = "!result"
                value = "*result"
            elif reduced.kind in (TypeKind.ANY, TypeKind.OBJECT):
                not_found = "result.IsEmpty()"
            else:
                raise UnhandledError(f"{where}: the C++ writer cannot tell when {reduced.syntax} names no property")
            # A getter that throws leaves its exception pending and names no property, as bind_gen's interceptor does.
            raises = "RaisesException" in named.operation.extended_attributes
            self.callbacks.append(
                "\n".join(
                    [
                        "v8::Local<v8::Value> NamedPropertyGetter(v8::Isolate* isolate, v8::Local<v8::Object> holder,",
                        "                                         const std::u16string& name) {",
                        *(["  ExceptionState exception_state(isolate);"] if raises else []),
                        f"  const auto result = {call};",
                        *(
                            ["  if (exception_state.HadException()) {", "    return v8::Local<v8::Value>();", "  }"]
                            if raises
                            else []
                        ),
                        f"  if ({not_found}) {{",
                        "    return v8::Local<v8::Value>();",
                        "  }",
                        f"  return {self.types.to_v8(return_type, value)};",
                        "}",
                    ]
                )
            )
            names = [
                "std::vector<std::u16string> NamedPropertyNames(v8::Isolate* isolate, v8::Local<v8::Object> holder) {",
                "  return HolderOf(isolate, holder)->NamedPropertyEnumerator();",
                "}",
                "",
            ]
            self.callbacks.append(
                "\n".join(
                    [
                        *([] if not_enumerable else names),
                        "bool NamedPropertyQuery(v8::Isolate* isolate, v8::Local<v8::Object> holder, const std::u16string& name) {",
                        "  return HolderOf(isolate, holder)->NamedPropertyQuery(name);",
                        "}",
                    ]
                )
            )
            fields[2:5] = [
                "&NamedPropertyGetter",
                "nullptr" if not_enumerable else "&NamedPropertyNames",
                "&NamedPropertyQuery",
            ]
            # Blink's is_named_property_enumerable: neither [LegacyUnenumerableNamedProperties] nor a [NotEnumerable]
            # getter.
            if "LegacyUnenumerableNamedProperties" in interface.extended_attributes or not_enumerable:
                flags.append("kNamedPropertiesUnenumerable")
            if "LegacyOverrideBuiltIns" in interface.extended_attributes:
                flags.append("kNamedPropertiesOverrideBuiltIns")
            if named.operation.extended_attributes.value_of("Affects") == "Everything":
                flags.append("kNamedGetterHasSideEffects")
        setter_fields = ["nullptr", "nullptr", "nullptr"]
        if named_setter is not None:
            setter_fields[0] = self._named_setter(named_setter)
            # bind_gen's make_named_property_definer_callback(): the definer of an interface that abuses named
            # properties intercepts no definition.
            if interface.name in _ABUSING_NAMED_PROPERTIES:
                flags.append("kNamedPropertiesAbused")
        if named_deleter is not None:
            setter_fields[1] = self._named_deleter(named_deleter)
        if indexed_setter is not None:
            setter_fields[2] = self._indexed_setter(indexed_setter)
        flag_value = " | ".join(flags) if flags else "0"
        self.callbacks.append(
            "\n".join(
                [
                    "constexpr IndexedAndNamedProperties kIndexedAndNamedProperties = {",
                    *(f"    {field}," for field in fields),
                    f"    {flag_value},",
                    *(f"    {field}," for field in setter_fields),
                    "};",
                ]
            )
        )
        return True

    def _special_method(self, special: SpecialOperation) -> str:
        """The class's method of an indexed or named property operation, named after its identifier, or Blink's
        Anonymous<Kind>() for one without."""
        operation = special.operation
        if operation.name:
            return self.method_name(operation)
        return "Anonymous" + special.kind.title().replace(" ", "")

    def _named_setter(self, special: SpecialOperation) -> str:
        """The function that converts a named property setter's value and calls the class's setter, as bind_gen's
        make_named_property_setter_callback() does: an error converting or setting stays pending.

        It says whether it set the property, which another interface's setter than one that abuses named properties
        always did. One of those leaves a name that is none of its properties to an ordinary [[Set]]."""
        where = f"named setter of {self.interface.name}"
        operation = special.operation
        _check_written(where, operation.extended_attributes)
        value_argument = operation.arguments[1]
        site = Site(fail="return true;")
        conversion = self.types.from_v8(value_argument.idl_type, "value", "property_value", site, where)
        passed = ["name", "property_value"]
        if "RaisesException" in operation.extended_attributes:
            passed.append("exception_state")
        scope = self._ce_reactions_scope("CEReactions" in operation.extended_attributes)
        call = f"HolderOf(isolate, holder)->{self._special_method(special)}({', '.join(passed)});"
        body = (
            [f"  return {call}"]
            if self.interface.name in _ABUSING_NAMED_PROPERTIES
            else [f"  {call}", "  return true;"]
        )
        self.callbacks.append(
            "\n".join(
                [
                    "bool NamedPropertySetter(v8::Isolate* isolate, v8::Local<v8::Object> holder,",
                    "                         const std::u16string& name, v8::Local<v8::Value> value) {",
                    *_indent(scope),
                    "  ExceptionState exception_state(isolate);",
                    *_indent(conversion),
                    *body,
                    "}",
                ]
            )
        )
        return "&NamedPropertySetter"

    def _indexed_setter(self, special: SpecialOperation) -> str:
        """The function that converts an indexed property setter's value and calls the class's setter, as bind_gen's
        make_indexed_property_setter_callback() does: an error converting or setting stays pending."""
        where = f"indexed setter of {self.interface.name}"
        operation = special.operation
        _check_written(where, operation.extended_attributes)
        value_argument = operation.arguments[1]
        site = Site(fail="return;", argument_index=1)
        conversion = self.types.from_v8(value_argument.idl_type, "value", "property_value", site, where)
        passed = ["index", "property_value"]
        if "RaisesException" in operation.extended_attributes:
            passed.append("exception_state")
        scope = self._ce_reactions_scope("CEReactions" in operation.extended_attributes)
        self.callbacks.append(
            "\n".join(
                [
                    "void IndexedPropertySetter(v8::Isolate* isolate, v8::Local<v8::Object> holder,",
                    "                           uint32_t index, v8::Local<v8::Value> value) {",
                    *_indent(scope),
                    "  ExceptionState exception_state(isolate);",
                    *_indent(conversion),
                    f"  HolderOf(isolate, holder)->{self._special_method(special)}({', '.join(passed)});",
                    "}",
                ]
            )
        )
        return "&IndexedPropertySetter"

    def _named_deleter(self, special: SpecialOperation) -> str:
        """The function that calls the class's named property deleter, which says whether it deleted the property.

        One that raises an exception, as Storage's removeItem() does, takes an ExceptionState and leaves the exception
        pending, having deleted nothing."""
        where = f"named deleter of {self.interface.name}"
        _check_written(where, special.operation.extended_attributes)
        raises = "RaisesException" in special.operation.extended_attributes
        call = f"HolderOf(isolate, holder)->{self._special_method(special)}"
        body = (
            [
                "  ExceptionState exception_state(isolate);",
                f"  const bool deleted = {call}(name, exception_state);",
                "  return deleted && !exception_state.HadException();",
            ]
            if raises
            else [f"  return {call}(name);"]
        )
        scope = self._ce_reactions_scope("CEReactions" in special.operation.extended_attributes)
        self.callbacks.append(
            "\n".join(
                [
                    "bool NamedPropertyDeleter(v8::Isolate* isolate, v8::Local<v8::Object> holder,",
                    "                          const std::u16string& name) {",
                    *_indent(scope),
                    *body,
                    "}",
                ]
            )
        )
        return "&NamedPropertyDeleter"

    # The install functions.

    def _member_where(self, property_: Property) -> str:
        member = property_.member
        if isinstance(member, ExposedConstruct):
            return f"exposed construct {self.where(member.name)}"
        if isinstance(member, Attribute):
            return f"attribute {self.where(member.name)}"
        if isinstance(member, Constant):
            return f"constant {self.where(member.name)}"
        return f"operation {self.where(property_.name)}"

    def _check_member(self, property_: Property) -> None:
        member = property_.member
        where = self._member_where(property_)
        if isinstance(member, Attribute):
            behaviour = self._has_attribute_behaviour(member, "get")
        elif isinstance(member, OperationGroup):
            behaviour = self.implemented.has_behaviour(member.name) or bool(
                self.implemented.overload_counts(member.name)
            )
        else:
            behaviour = True
        if member is not None and not isinstance(member, ExposedConstruct) and behaviour:
            _check_written(where, member.extended_attributes)

    def _install(self, property_: Property, on_objects: bool) -> list[str]:
        """The statements that install one property, on a template or, for what a context decides, on an object."""
        target = f"{property_.target}_object" if on_objects else f"{property_.target}_template"
        member = property_.member
        no_signature = property_.target == "interface"
        if isinstance(member, Attribute) and "LegacyLenientThis" in member.extended_attributes:
            no_signature = True
        if isinstance(member, OperationGroup) and self.returns_promise(member):
            no_signature = True
        signature = "v8::Local<v8::Signature>()" if no_signature else "signature"
        if property_.name == "@@toStringTag":
            return []  # SetupInterfaceTemplate() installs it.
        if property_.name == "constructor":
            return []  # V8 adds it.
        if property_.name == "@@iterator" and not on_objects and self.interface.special_operation("indexed getter"):
            # Blink's install function: %Array.prototype.values%, which reads `length` and the indexed properties.
            return [
                "prototype_template->SetIntrinsicDataProperty(v8::Symbol::GetIterator(isolate), v8::kArrayProto_values,",
                f"                                             {self._attributes(property_)});",
            ]
        if member is None and property_.name in _ARRAY_INTRINSICS and property_.kind == "method" and not on_objects:
            # A value iterator's methods, which are Array.prototype's own, as Blink installs them.
            return [
                f'prototype_template->SetIntrinsicDataProperty(v8::String::NewFromUtf8Literal(isolate, "{property_.name}"),',
                f"                                             {_ARRAY_INTRINSICS[property_.name]}, {self._attributes(property_)});",
            ]
        if property_.name in ("@@iterator", "@@asyncIterator"):
            collection = self.interface.collection
            if not on_objects or collection is None or collection.iterator_operation is None:
                raise UnhandledError(
                    f"{self.where(property_.name)}: the C++ writer installs {property_.name} of iterables only"
                )
            symbol = "GetIterator" if property_.name == "@@iterator" else "GetAsyncIterator"
            # Blink's _make_install_prototype_object(): the same function as the operation it is, such as entries().
            return [
                "{",
                "  v8::Local<v8::Value> iterator_function;",
                "  if (prototype_object",
                f'          ->Get(context, v8::String::NewFromUtf8Literal(isolate, "{collection.iterator_operation}"))',
                "          .ToLocal(&iterator_function)) {",
                f"    std::ignore = prototype_object->DefineOwnProperty(context, v8::Symbol::{symbol}(isolate),",
                "                                                      iterator_function, v8::DontEnum);",
                "  }",
                "}",
            ]
        if member is None and property_.name == "toString" and self.interface.stringifier is not None:
            # A stringifier attribute's getter, or a stringifier operation's ToString().
            callback = self.stringifier() if self.interface.stringifier else self._stringifier()
            install = "InstallOperationOnObject" if on_objects else "InstallOperation"
            first = "isolate, context" if on_objects else "isolate"
            return [
                f"{install}({first}, {target}, {signature}, {_quote(property_.name)}, kInterfaceName, "
                f"{callback}, 0, {self._attributes(property_)}, v8::SideEffectType::kHasSideEffect, "
                f"{self._receiver_check(property_)});"
            ]
        if isinstance(member, ExposedConstruct):
            if member not in self.constructs:
                self.constructs.append(member)
            construct = f"kExposedConstructs[{self.constructs.index(member)}]"
            if on_objects:
                return [f"InstallExposedConstructOnObject(isolate, context, instance_object, {construct});"]
            return [f"InstallExposedConstruct(isolate, instance_template, {construct});"]
        if property_.name == "@@unscopables":
            if not on_objects:
                raise UnhandledError(f"{self.where(property_.name)}: @@unscopables on a template")
            names = ", ".join(_quote(name) for name in self.interface.unscopables)
            return [
                "{",
                f"  static constexpr const char* kUnscopablePropertyNames[] = {{{names}}};",
                "  InstallUnscopablePropertyNames(isolate, context, prototype_object, kUnscopablePropertyNames);",
                "}",
            ]
        self._check_member(property_)
        if isinstance(member, Attribute):
            getter = self.attribute_getter(member)
            setter = self.attribute_setter(member) if property_.setter else "nullptr"
            attributes = self._attributes(property_)
            side_effect = "v8::SideEffectType::kHasNoSideEffect"
            install = "InstallAttributeOnObject" if on_objects else "InstallAttribute"
            first = "isolate, context" if on_objects else "isolate"
            data = ""
            if getter.startswith("&KnownGap") or setter.startswith("&KnownGap"):
                data = f", {self._known_gap_data(property_)}"
            if self.types.reduce(member.idl_type).kind is TypeKind.PROMISE:
                # As for an operation that returns a promise: no signature, so that the getter, a Known Gap's or the
                # class's, rejects for a receiver of another kind, as bind_gen's make_check_receiver() and its promise
                # scope do.
                signature = "v8::Local<v8::Signature>()"
            if member.extended_attributes.value_of("CachedAccessor") == "kWindowProxy":
                if on_objects or data:
                    raise UnhandledError(
                        f"{self._member_where(property_)}: [CachedAccessor=kWindowProxy] per context or as a Known Gap"
                    )
                install = "InstallWindowProxyCachedAttribute"
            if property_.target == "instance" and not on_objects:
                self.instance_callbacks[member.name] = (getter, property_)
                if property_.setter:
                    self.instance_setters[member.name] = setter
            return [
                f"{install}({first}, {target}, {signature}, {_quote(member.name)}, kInterfaceName, {getter}, "
                f"{setter}, {attributes}, {side_effect}, {self._receiver_check(property_)}, "
                f"{self._setter_check(property_)}{data});"
            ]
        if isinstance(member, Constant):
            if on_objects:
                raise UnhandledError(
                    f"{self._member_where(property_)}: the C++ writer installs no constant per context"
                )
            if isinstance(member.value, bool) or not isinstance(member.value, int):
                raise UnhandledError(f"{self._member_where(property_)}: the C++ writer handles integer constants only")
            return [f"InstallConstant(isolate, {target}, {_quote(member.name)}, {member.value});"]
        if isinstance(member, OperationGroup):
            callback = self.operation(member)
            if property_.target == "instance" and not on_objects:
                self.instance_callbacks[member.name] = (callback, property_)
            install = "InstallOperationOnObject" if on_objects else "InstallOperation"
            first = "isolate, context" if on_objects else "isolate"
            data = f", {self._known_gap_data(property_)}" if self._reads_its_member(member, callback) else ""
            if counts := self.implemented.overload_counts(member.name):
                # The listing says which overloads the class has.
                key = (self.interface.name, property_.target, property_.name)
                taken = ", ".join(str(count) for count in sorted(counts))
                self.context.marks[key] += f", but with {taken} argument{'s' if counts != frozenset({1}) else ''}"
            return [
                f"{install}({first}, {target}, {signature}, {_quote(property_.name)}, kInterfaceName, {callback}, "
                f"{property_.length}, {self._attributes(property_)}, v8::SideEffectType::kHasSideEffect, "
                f"{self._receiver_check(property_)}{data});"
            ]
        raise UnhandledError(f"{self.where(property_.name)}: the C++ writer does not install this kind of property")

    def _receiver_check(self, property_: Property) -> str:
        """Whether V8 checks the access to the receiver of an attribute's getter or an operation, as bind_gen's
        cross_origin_check says: not for a static member, or for one that [CrossOrigin] lets another origin reach."""
        member = property_.member
        unchecked = property_.target == "interface"
        if isinstance(member, (Attribute, OperationGroup)):
            unchecked |= self._is_reached_across_origins(member)
        return f"CrossOriginCheck::{'kDoNotCheck' if unchecked else 'kCheck'}"

    def _setter_check(self, property_: Property) -> str:
        """Whether V8 checks the access to the receiver of an attribute's setter, as bind_gen's cross_origin_check says
        for one: not for a static attribute, or for one that [CrossOrigin=Setter] lets another origin set."""
        member = property_.member
        unchecked = property_.target == "interface" or (
            isinstance(member, Attribute) and self._is_set_across_origins(member)
        )
        return f"CrossOriginCheck::{'kDoNotCheck' if unchecked else 'kCheck'}"

    def _is_reached_across_origins(self, member: Attribute | OperationGroup) -> bool:
        """Whether [CrossOrigin] lets a caller of another origin call an attribute's getter or an operation."""
        if isinstance(member, OperationGroup):
            return any("CrossOrigin" in overload.extended_attributes for overload in member.overloads)
        values = member.extended_attributes.values_of("CrossOrigin")
        return "CrossOrigin" in member.extended_attributes and (not values or "Getter" in values)

    @staticmethod
    def _is_set_across_origins(attribute: Attribute) -> bool:
        """Whether [CrossOrigin=Setter] lets a caller of another origin set an attribute."""
        return "Setter" in attribute.extended_attributes.values_of("CrossOrigin")

    @staticmethod
    def _wraps_in_receivers_realm(member: Attribute | OperationGroup) -> bool:
        """Whether a member that another origin may reach gives what it returns in its receiver's relevant realm all the
        same: a window's Location, which bind_gen's V8SetReturnValue() of kMaybeCrossOrigin wraps in the creation
        context of the window, so that it is of the window's realm whoever reads it first, and V8 asks its access check
        of each caller of another origin."""
        return (
            isinstance(member, Attribute)
            and member.idl_type.kind is TypeKind.INTERFACE
            and member.idl_type.name == "Location"
        )

    def _has_no_receivers_realm(self, member: Attribute | OperationGroup) -> bool:
        """Whether a call of a member has no realm of its receiver's, which may be a window of another origin: one that
        another origin may reach, but for one that wraps in its receiver's realm all the same."""
        return self._is_reached_across_origins(member) and not self._wraps_in_receivers_realm(member)

    def _cross_origin_getter(self, attribute: Attribute) -> str:
        """bind_gen's attribute getter named "...CrossOrigin": what a caller of another origin's read of the property
        calls, as a named property getter of the access check's interceptors, with the object that holds the property
        as its receiver. It makes its wrappers in the current realm, as the getter that the caller may call does, but a
        window's Location, in the holder's (_wraps_in_receivers_realm())."""
        where = f"attribute {self.where(attribute.name)}"
        name = f"{attribute_function_name(attribute.name)}AttributeGetCallbackCrossOrigin"
        raises = attribute.extended_attributes.values_of("RaisesException")
        if (
            not self._has_attribute_behaviour(attribute, "get")
            or reflected_attribute(attribute) is not None
            or self.types.reduce(attribute.idl_type).kind is TypeKind.PROMISE
            or "NodeWrapInOwnContext" in attribute.extended_attributes
            or ("RaisesException" in attribute.extended_attributes and (not raises or "Getter" in raises))
        ):
            raise UnhandledError(f"{where}: the C++ writer reads only a plain getter of the class across origins")
        if name in self.callback_names:
            raise UnhandledError(f"interface {self.interface.name}: two callbacks named {name}")
        self.callback_names.add(name)
        call = f"impl->{self.method_name(attribute)}()"
        realm = (
            ["const ReceiverRealmScope receiver_realm(isolate, info.Holder());"]
            if self._wraps_in_receivers_realm(attribute)
            else _CURRENT_REALM
        )
        self.callbacks.append(
            "\n".join(
                [
                    f"v8::Intercepted {name}(v8::Local<v8::Name> property,",
                    f"{' ' * (len(name) + 17)}const v8::PropertyCallbackInfo<v8::Value>& info) {{",
                    "  [[maybe_unused]] v8::Isolate* const isolate = info.GetIsolate();",
                    f"  {self.cls}* const impl =",
                    f"      ToWrappableOf<{self.cls}>(isolate, {self.v8_class}::kWrapperTypeInfo, info.Holder());",
                    "  if (!impl) {",
                    "    return v8::Intercepted::kNo;",
                    "  }",
                    *_indent(realm),
                    f"  info.GetReturnValue().Set({self.types.to_v8(attribute.idl_type, call)});",
                    "  return v8::Intercepted::kYes;",
                    "}",
                ]
            )
        )
        return name

    def _cross_origin_setter(self, attribute: Attribute) -> str:
        """bind_gen's attribute setter named "...CrossOrigin": what a caller of another origin's write of the property
        calls, as a named property setter of the access check's interceptors, with the object that holds the property
        as its receiver: [PutForwards]'s steps (make_steps_of_put_forwards()), which set the forwarded attribute
        through V8, or the class's setter of the value converted in the current realm."""
        where = f"attribute {self.where(attribute.name)}"
        name = f"{attribute_function_name(attribute.name)}AttributeSetCallbackCrossOrigin"
        extended = attribute.extended_attributes
        if name in self.callback_names:
            raise UnhandledError(f"interface {self.interface.name}: two callbacks named {name}")
        if "PutForwards" in extended:
            forward = extended.value_of("PutForwards")
            body = [
                "const v8::Local<v8::Context> context = isolate->GetCurrentContext();",
                "v8::Local<v8::Value> target;",
                f'if (!info.Holder()->Get(context, v8::String::NewFromUtf8Literal(isolate, "{attribute.name}"))',
                "         .ToLocal(&target)) {",
                "  return v8::Intercepted::kYes;",
                "}",
                "if (!target->IsObject()) {",
                '  ThrowTypeError(isolate, "The attribute value is not an object");',
                "  return v8::Intercepted::kYes;",
                "}",
                "bool did_set;",
                "std::ignore = target.As<v8::Object>()",
                f'                  ->Set(context, v8::String::NewFromUtf8Literal(isolate, "{forward}"), v8_value)',
                "                  .To(&did_set);",
            ]
        else:
            if (
                not self._has_attribute_behaviour(attribute, None)
                or attribute.is_readonly
                or reflected_attribute(attribute) is not None
                or any(
                    key in extended
                    for key in ("Replaceable", "LegacyLenientSetter", "LegacyLenientThis", "CEReactions")
                )
                or self.types.reduce(attribute.idl_type).kind is TypeKind.ENUMERATION
            ):
                raise UnhandledError(f"{where}: the C++ writer sets only a plain setter of the class across origins")
            site = Site(fail="return v8::Intercepted::kYes;")
            raises = extended.values_of("RaisesException")
            call_arguments = (
                "value, exception_state"
                if "RaisesException" in extended and (not raises or "Setter" in raises)
                else "value"
            )
            body = [
                f"{self.cls}* const impl =",
                f"    ToWrappableOf<{self.cls}>(isolate, {self.v8_class}::kWrapperTypeInfo, info.Holder());",
                "if (!impl) {",
                "  return v8::Intercepted::kNo;",
                "}",
                *_CURRENT_REALM,
                self._exception_state(),
                *self.types.from_v8(attribute.idl_type, "v8_value", "value", site, where),
                f"impl->Set{self.method_name(attribute)}({call_arguments});",
            ]
        self.callback_names.add(name)
        self.callbacks.append(
            "\n".join(
                [
                    f"v8::Intercepted {name}(v8::Local<v8::Name> property,",
                    f"{' ' * (len(name) + 17)}v8::Local<v8::Value> v8_value,",
                    f"{' ' * (len(name) + 17)}const v8::PropertyCallbackInfo<v8::Boolean>& info) {{",
                    "  [[maybe_unused]] v8::Isolate* const isolate = info.GetIsolate();",
                    *_indent(body),
                    "  return v8::Intercepted::kYes;",
                    "}",
                ]
            )
        )
        return name

    def cross_origin_properties(self) -> None:
        """Writes kCrossOriginProperties, which the access check's interceptors read, as bind_gen's
        make_cross_origin_property_callbacks_and_install_node() writes its tables: the attributes with [CrossOrigin]
        in the order of the interface, each with the callbacks of the getter and the setter that another origin may
        reach and the "...CrossOrigin" ones that a read and a write call, the operations by name, and a window's
        children, which its indexed and named getters give."""
        interface = self.interface
        attributes: list[str] = []
        for attribute in interface.attributes:
            if "CrossOrigin" not in attribute.extended_attributes:
                continue
            where = f"attribute {self.where(attribute.name)}"
            if attribute.name not in self.instance_callbacks:
                raise UnhandledError(f"{where}: a [CrossOrigin] member that the instance does not hold")
            getter, _ = self.instance_callbacks[attribute.name]
            setter = self.instance_setters.get(attribute.name, "nullptr")
            get_function = get_value = set_function = set_value = "nullptr"
            if self._is_reached_across_origins(attribute):
                if getter.startswith("&KnownGap"):
                    raise UnhandledError(f"{where}: a Known Gap's getter across origins")
                get_function, get_value = getter, self._cross_origin_getter(attribute)
            if self._is_set_across_origins(attribute):
                if setter == "nullptr" or setter.startswith("&KnownGap"):
                    raise UnhandledError(f"{where}: a Known Gap's setter, or none, across origins")
                set_function, set_value = setter, self._cross_origin_setter(attribute)
            attributes.append(f'    {{"{attribute.name}", {get_function}, {set_function}, {get_value}, {set_value}}},')
        operations: list[str] = []
        for group in sorted(interface.operation_groups, key=lambda group: group.name):
            if not self._is_reached_across_origins(group):
                continue
            if group.name not in self.instance_callbacks:
                raise UnhandledError(
                    f"operation {self.where(group.name)}: a [CrossOrigin] member that the instance does not hold"
                )
            callback, property_ = self.instance_callbacks[group.name]
            known_gap = (
                f"&kKnownGapMembers[{self._known_gap_index(property_)}]"
                if self._reads_its_member(group, callback)
                else "nullptr"
            )
            operations.append(f'    {{"{group.name}", {callback}, {property_.length}, {known_gap}}},')
        children = ["nullptr", "nullptr", "nullptr"]
        # A window's children: its indexed getter's, and the child frames of its named properties object's getter.
        if interface.name == "Window" and self._special_with_behaviour("indexed getter") is not None:
            self.callbacks.append(
                "\n".join(
                    [
                        "// The window's document-tree child navigable target name property set, which a caller of",
                        "// another origin reaches.",
                        "v8::Local<v8::Value> CrossOriginNamedGetter(v8::Isolate* isolate, v8::Local<v8::Object> holder,",
                        "                                            const std::u16string& name) {",
                        "  return HolderOf(isolate, holder)->ChildFrameNamed(name);",
                        "}",
                    ]
                )
            )
            children = ["&IndexedPropertyLength", "&IndexedPropertyGetter", "&CrossOriginNamedGetter"]
        # C++ has no array of no entries: an empty table is an empty span.
        tables: list[str] = []
        fields: list[str] = []
        for entry, table, rows in (
            ("CrossOriginAttributeTableEntry", "kCrossOriginAttributeTable", attributes),
            ("CrossOriginOperationTableEntry", "kCrossOriginOperationTable", operations),
        ):
            if rows:
                tables += [f"constexpr {entry} {table}[] = {{", *rows, "};", ""]
            fields.append(f"    {table}," if rows else "    {},")
        self.cross_origin_table = [
            *tables,
            "constexpr CrossOriginProperties kCrossOriginProperties = {",
            f"    &{self.v8_class}::kWrapperTypeInfo,",
            *fields,
            f"    &{self.cls}::FailedAccessCheckFor,",
            *[f"    {child}," for child in children],
            "};",
            "",
        ]

    @staticmethod
    def _attributes(property_: Property) -> str:
        flags: list[str] = []
        if not property_.enumerable:
            flags.append("v8::DontEnum")
        if not property_.configurable:
            flags.append("v8::DontDelete")
        if property_.writable is False and property_.kind != "value":
            flags.append("v8::ReadOnly")
        if not flags:
            return "v8::None"
        return f"static_cast<v8::PropertyAttribute>({' | '.join(flags)})"

    def _install_properties(self, properties: list[Property], on_objects: bool) -> list[str]:
        """Installs the properties in order, each under the test of its condition, with those of one test together."""
        lines: list[str] = []
        current: str | None = None
        for property_ in properties:
            test = "true"
            # A stringifier is Blink's own, but has the condition of its declaration, such as DOMMatrixReadOnly's,
            # which [Exposed] puts on a window alone.
            if property_.member is not None or not property_.condition.is_always:
                found = condition_test(property_.condition, self.where(property_.name))
                if found is None:
                    continue
                test = found
            if property_.target == "instance" and on_objects and "Global" not in self.interface.extended_attributes:
                raise UnhandledError(
                    f"{self.where(property_.name)}: the C++ writer installs instance members per context only on a "
                    "global object"
                )
            if test != current:
                if current is not None and current != "true":
                    lines.append("}")
                if test != "true":
                    lines.append(f"if ({test}) {{")
                current = test
            statements = self._install(property_, on_objects)
            if property_.target == "instance" and on_objects:
                statements = ["if (!instance_object.IsEmpty()) {", *_indent(statements), "}"]
            lines += _indent(statements) if current != "true" else statements
        if current is not None and current != "true":
            lines.append("}")
        return lines

    def install_function(self, plan: list[Property]) -> list[str]:
        interface = self.interface
        if interface.kind == "namespace":
            return self._namespace_install_function(plan)
        parent = "nullptr" if interface.parent is None else f"&V8{interface.parent}::kWrapperTypeInfo"
        lines = [
            "void InstallInterfaceTemplate(v8::Isolate* isolate, v8::Local<v8::Template> construct_template,",
            "                              const WrapperTypeInfo& info) {",
            "  const v8::Local<v8::FunctionTemplate> interface_template =",
            "      construct_template.As<v8::FunctionTemplate>();",
            "  [[maybe_unused]] PerIsolateData* const data = PerIsolateData::From(isolate);",
            "  [[maybe_unused]] const RuntimeFeatureSet& features = data->features();",
            "  [[maybe_unused]] const v8::Local<v8::ObjectTemplate> instance_template =",
            "      interface_template->InstanceTemplate();",
            "  [[maybe_unused]] const v8::Local<v8::ObjectTemplate> prototype_template =",
            "      interface_template->PrototypeTemplate();",
            "  [[maybe_unused]] const v8::Local<v8::Signature> signature =",
            "      v8::Signature::New(isolate, interface_template);",
            f"  SetUpInterfaceTemplate(isolate, interface_template, {parent}, kInterfaceName);",
        ]
        if interface.name == "DOMException":
            lines.append("  InheritFromErrorPrototype(isolate, interface_template);")
        if interface.name == "Location":
            # Location's specialness, from the HTML standard's "create a Location object", as a table installs it.
            lines += [
                "  instance_template->SetIntrinsicDataProperty(",
                '      v8::String::NewFromUtf8Literal(isolate, "valueOf"), v8::kObjProto_valueOf,',
                "      static_cast<v8::PropertyAttribute>(v8::ReadOnly | v8::DontEnum | v8::DontDelete));",
                "  instance_template->Set(",
                "      v8::Symbol::GetToPrimitive(isolate), v8::Undefined(isolate),",
                "      static_cast<v8::PropertyAttribute>(v8::ReadOnly | v8::DontEnum | v8::DontDelete));",
                "  instance_template->SetImmutableProto();",
                "  prototype_template->SetImmutableProto();",
            ]
        if interface.name in _CROSS_ORIGIN_INTERFACES:
            # As bind_gen's V8Window and V8Location have it: V8 asks for each access to an object whose creation
            # context's security token is another, and gives a caller that it refuses the object's [CrossOrigin]
            # members through the interceptors.
            lines.append(
                f"  InstallCrossOriginProperties(isolate, instance_template, &{self.cls}::AccessCheckCallback, "
                "kCrossOriginProperties);"
            )
        if "Global" in interface.extended_attributes:
            # Web IDL's [[SetPrototypeOf]] of a global object and of the prototypes on its chain.
            lines += ["  instance_template->SetImmutableProto();", "  prototype_template->SetImmutableProto();"]
        elif self.in_global_prototype_chain:
            lines.append("  prototype_template->SetImmutableProto();")
        lines += _indent(self._install_constructor())
        template_properties = [property_ for property_ in plan if property_.phase is Phase.TEMPLATE]
        lines += _indent(self._install_properties(template_properties, on_objects=False))
        if self.named_properties_object():
            lines.append("  InstallNamedPropertiesObject(isolate, prototype_template, kNamedPropertiesObject);")
        elif self.indexed_and_named_properties():
            lines.append("  InstallIndexedAndNamedProperties(isolate, instance_template, kIndexedAndNamedProperties);")
        if "IsCodeLike" in interface.extended_attributes:
            # bind_gen marks the instance code-like only under TrustedTypesUseCodeLike, as a table's does.
            lines += [
                "  if (features.IsEnabled(RuntimeFeature::kTrustedTypesUseCodeLike)) {",
                "    instance_template->SetCodeLike();",
                "  }",
            ]
        if interface.name in _CROSS_ORIGIN_INTERFACES:
            self.cross_origin_properties()
        if interface.name == "HTMLAllCollection":
            # document.all: undetectable, and calling it calls item(), as a table installs it.
            item = next(property_ for property_ in template_properties if property_.name == "item")
            if self.implemented.has_behaviour("item"):
                callback, data = f"&{function_name('item')}OperationCallback", ""
            else:
                callback, data = "&KnownGapOperation", f", {self._known_gap_data(item)}"
            lines += [
                f"  instance_template->SetCallAsFunctionHandler({callback}{data});",
                "  instance_template->MarkAsUndetectable();",
            ]
        lines.append("}")
        return lines

    def _namespace_install_function(self, plan: list[Property]) -> list[str]:
        """A namespace's install function, as Blink's SetupIDLNamespaceTemplate() and the install function of its
        bindings: @@toStringTag, then its members on the namespace object's template. A namespace has no prototype and
        no instances, and each of its members is static, so none of them checks a receiver."""
        lines = [
            "void InstallInterfaceTemplate(v8::Isolate* isolate, v8::Local<v8::Template> construct_template,",
            "                              const WrapperTypeInfo& info) {",
            "  const v8::Local<v8::ObjectTemplate> interface_template =",
            "      construct_template.As<v8::ObjectTemplate>();",
            "  [[maybe_unused]] PerIsolateData* const data = PerIsolateData::From(isolate);",
            "  [[maybe_unused]] const RuntimeFeatureSet& features = data->features();",
            "  interface_template->Set(",
            "      v8::Symbol::GetToStringTag(isolate), v8::String::NewFromUtf8Literal(isolate, kInterfaceName),",
            "      static_cast<v8::PropertyAttribute>(v8::ReadOnly | v8::DontEnum));",
        ]
        template_properties = [property_ for property_ in plan if property_.phase is Phase.TEMPLATE]
        lines += _indent(self._install_properties(template_properties, on_objects=False))
        lines.append("}")
        return lines

    def context_function(self, plan: list[Property]) -> list[str]:
        """The function that installs what each context decides, on the objects that the context made."""
        # A namespace's members are static, and take no signature.
        signature = (
            ["  [[maybe_unused]] const v8::Local<v8::Signature> signature;"]
            if self.interface.kind == "namespace"
            else [
                "  [[maybe_unused]] const v8::Local<v8::Signature> signature = v8::Signature::New(",
                f"      isolate, data->InterfaceTemplate(isolate, &{self.v8_class}::kWrapperTypeInfo));",
            ]
        )
        lines = [
            "void InstallContextDependentProperties(v8::Local<v8::Context> context,",
            "                                       v8::Local<v8::Object> interface_object,",
            "                                       v8::Local<v8::Object> prototype_object,",
            "                                       v8::Local<v8::Object> instance_object,",
            "                                       const WrapperTypeInfo& info) {",
            "  [[maybe_unused]] v8::Isolate* const isolate = v8::Isolate::GetCurrent();",
            "  [[maybe_unused]] PerIsolateData* const data = PerIsolateData::From(isolate);",
            "  [[maybe_unused]] const RuntimeFeatureSet& features = data->features();",
            *signature,
        ]
        if "Global" in self.interface.extended_attributes:
            # As bind_gen's per-context install functions of a [Global] interface: the global object, behind the
            # global proxy, whatever object the call names.
            lines += ["  if (instance_object.IsEmpty()) {", "    instance_object = context->Global();", "  }"]
        if "LegacyNoInterfaceObject" in self.interface.extended_attributes:
            # V8 defines `constructor` on every prototype that a template makes.
            lines.append("  DeleteConstructorProperty(isolate, context, prototype_object);")
        context_properties = [property_ for property_ in plan if property_.phase is Phase.CONTEXT]
        lines += _indent(self._install_properties(context_properties, on_objects=True))
        lines.append("}")
        return lines

    def _construct_table(self) -> list[str]:
        """The exposed constructs that the install functions name, in the order they name them."""
        if not self.constructs:
            return []
        kinds = {
            "interface": "kInterfaceObject",
            "callback interface": "kInterfaceObject",
            "alias": "kInterfaceObject",
            "namespace": "kNamespaceObject",
            "factory function": "kFactoryFunction",
        }
        lines = ["constexpr ExposedConstructInfo kExposedConstructs[] = {"]
        for construct in self.constructs:
            operation, number, refused, callback = "nullptr", "0", "false", "nullptr"
            if construct.kind == "factory function":
                target = self.implemented_of(construct.target)
                if target is not None and target.has_behaviour(construct.name):
                    callback = f"&V8{construct.target}::{construct.name}LegacyFactoryFunctionCallback"
                else:
                    group = self.context.factory_functions[construct.name]
                    operation = self.context.types.operation(group, f"factory function {construct.name}")
                    number = str(self.context.gaps.number())
                    refused = "true" if not self.context.gaps.object_is_safe(construct.target) else "false"
            lines.append(
                f'    {{"{construct.name}", &V8{construct.target}::kWrapperTypeInfo, '
                f"ExposedConstructInfo::Kind::{kinds[construct.kind]}, {construct.length}, {operation}, {number}, "
                f"{refused}, {callback}}},"
            )
        return [*lines, "};", ""]

    def _known_gap_table(self) -> list[str]:
        """The MemberInfo of each Known Gap, which its callbacks get as their data."""
        if not self.known_gap_rows:
            return []
        return ["constexpr MemberInfo kKnownGapMembers[] = {", *self.known_gap_rows, "};", ""]

    def write(self) -> tuple[str, str]:
        interface = self.interface
        base = f"v8_{file_name(interface.name)}"
        guard = f"MITTO_BINDINGS_{base.upper()}_H_"
        # A namespace object wraps nothing.
        is_namespace = interface.kind == "namespace"
        to_wrappable = (
            []
            if is_namespace
            else [
                "",
                f"  // Returns the {interface.name} that `value` wraps, or null if it wraps none.",
                f"  static {self.cls}* ToWrappable(v8::Isolate* isolate, v8::Local<v8::Value> value);",
            ]
        )
        header = "\n".join(
            [
                _BANNER,
                f"#ifndef {guard}",
                f"#define {guard}",
                "",
                '#include "mitto/bindings/wrapper_type_info.h"',
                '#include "v8/include/v8-forward.h"',
                "",
                "namespace mitto {",
                f"class {interface.name};",
                "}  // namespace mitto",
                "",
                "namespace mitto::bindings {",
                "",
                f"class {self.v8_class} final {{",
                " public:",
                "  static const WrapperTypeInfo kWrapperTypeInfo;",
                *to_wrappable,
                *[
                    f"  // The [LegacyFactoryFunction] {group.name}, which the global object's bindings install.\n"
                    f"  static void {group.name}LegacyFactoryFunctionCallback("
                    "const v8::FunctionCallbackInfo<v8::Value>& info);"
                    for group in self._factory_functions_with_behaviour()
                ],
                "};",
                "",
                "}  // namespace mitto::bindings",
                "",
                f"#endif  // {guard}",
                "",
            ]
        )
        _check_written(f"interface {interface.name}", interface.extended_attributes)
        factory_functions = [self.legacy_factory_function(group) for group in self._factory_functions_with_behaviour()]
        if interface.stringifier and self._stringifier_attribute() is None:
            raise UnhandledError(f"interface {interface.name}: the C++ writer does not handle its stringifier")
        if interface.collection is not None and self._collection_with_behaviour() is None:
            collection_members = [attribute.name for attribute in interface.collection.attributes]
            collection_members += [group.name for group in interface.collection.operation_groups]
            if any(self.implemented.has_behaviour(member) for member in collection_members):
                raise UnhandledError(
                    f"interface {interface.name}: the C++ writer does not handle the behaviour of its "
                    f"{interface.collection.kind}"
                )
        plan = plan_interface(interface)
        install = self.install_function(plan)
        context = self.context_function(plan)
        includes = {
            f"mitto/bindings/{base}.h",
            "mitto/bindings/dictionaries.h",
            "mitto/bindings/exception_messages.h",
            "mitto/bindings/exception_state.h",
            "mitto/bindings/idl_member_installer.h",
            f"mitto/bindings/{TYPES_HEADER}",
            "mitto/bindings/indexed_and_named_properties.h",
            "mitto/bindings/interface_table.h",
            "mitto/bindings/known_gap.h",
            "mitto/bindings/observable_array.h",
            "mitto/bindings/per_context_data.h",
            "mitto/bindings/per_isolate_data.h",
            "mitto/bindings/runtime_feature_set.h",
            "mitto/bindings/runtime_features.h",
            "mitto/bindings/script_wrappable.h",
            "mitto/bindings/trusted_string.h",
            "mitto/bindings/v8_conversions.h",
            self.implemented.header,
        }
        if self.uses_ce_reactions:
            includes.add("mitto/dom/custom_element_reactions.h")
        if self.cross_origin_table:
            includes.add("mitto/bindings/cross_origin_properties.h")
        includes |= {header_of(name) for name in self.types.used_interfaces}
        includes |= {self.class_header(name) for name in self.types.used_interfaces}
        if interface.parent is not None:
            includes.add(header_of(interface.parent))
        if self.interface_object_parent is not None:
            includes.add(header_of(self.interface_object_parent))
        for construct in self.constructs:
            includes.add(
                header_of(construct.target) if self.has_class(construct.target) else f"mitto/bindings/{TABLES_HEADER}"
            )
        collection = self._collection_with_behaviour()
        if collection is not None:
            # Its iterator's WrapperTypeInfo.
            includes.add(f"mitto/bindings/{TABLES_HEADER}")
            if collection.kind == "async iterable":
                includes.add("mitto/bindings/async_iterable.h")
            elif self._iterates_live(collection):
                includes.add("mitto/bindings/pair_iterable.h")
        source = [
            _BANNER,
            f'#include "mitto/bindings/{base}.h"',
            "",
            "#include <optional>",
            "#include <string>",
            "#include <utility>",
            "#include <vector>",
            "",
        ]
        source += [f'#include "{path}"' for path in sorted(includes - {f"mitto/bindings/{base}.h"})]
        source += [
            '#include "v8/include/cppgc/macros.h"',
            '#include "v8/include/v8-array-buffer.h"',
            '#include "v8/include/v8-container.h"',
            '#include "v8/include/v8-context.h"',
            '#include "v8/include/v8-exception.h"',
            '#include "v8/include/v8-function-callback.h"',
            '#include "v8/include/v8-isolate.h"',
            '#include "v8/include/v8-object.h"',
            '#include "v8/include/v8-primitive.h"',
            '#include "v8/include/v8-template.h"',
            '#include "v8/include/v8-typed-array.h"',
            "",
            "namespace mitto::bindings {",
            "",
            "namespace {",
            "",
            f'constexpr char kInterfaceName[] = "{interface.name}";',
            "",
        ]
        for callback in self.callbacks:
            source += [callback, ""]
        if self.implemented.made_by_known_gaps:
            source += [
                "ScriptWrappable* CreateForKnownGap(const WrapperTypeInfo& info) {",
                f"  return {self.cls}::CreateForKnownGap(info);",
                "}",
                "",
            ]
        source += self._construct_table()
        source += self._known_gap_table()
        source += self.cross_origin_table
        source += [*install, "", *context, "", "}  // namespace", ""]
        source += [
            f"const WrapperTypeInfo {self.v8_class}::kWrapperTypeInfo = {{",
            f"    {{{interface.tag}}},",
            "    kInterfaceName,",
            f"    {'nullptr' if interface.parent is None else f'&V8{interface.parent}::kWrapperTypeInfo'},",
            f"    static_cast<v8::CppHeapPointerTag>({interface.tag}),",
            f"    static_cast<v8::CppHeapPointerTag>({interface.max_subclass_tag}),",
            "    &InstallInterfaceTemplate,",
            f"    {'nullptr' if self.interface_object_parent is None else f'&V8{self.interface_object_parent}::kWrapperTypeInfo'},",
            "    &InstallContextDependentProperties,",
            f"    WrapperTypeInfo::Kind::{'kNamespace' if is_namespace else 'kInterface'},",
            f"    {self.index},",
            "    nullptr,",
            f"    {'&CreateForKnownGap' if self.implemented.made_by_known_gaps else 'nullptr'},",
            "};",
            "",
        ]
        if not is_namespace:
            source += [
                f"{self.cls}* {self.v8_class}::ToWrappable(v8::Isolate* isolate, v8::Local<v8::Value> value) {{",
                f"  return ToWrappableOf<{self.cls}>(isolate, kWrapperTypeInfo, value);",
                "}",
                "",
            ]
        for callback in factory_functions:
            source += [
                f"void {self.v8_class}::{callback}Callback(const v8::FunctionCallbackInfo<v8::Value>& info) {{",
                f"  {callback}(info);",
                "}",
                "",
            ]
        source += ["}  // namespace mitto::bindings", ""]
        return header, "\n".join(source)


def _dictionary_chain(name: str, dictionaries: dict[str, Dictionary]) -> list[Dictionary]:
    chain: list[Dictionary] = []
    current: str | None = name
    while current is not None:
        chain.insert(0, dictionaries[current])
        current = dictionaries[current].parent
    return chain


def _fold_trusted_overloads(overloads: list[Operation]) -> list[Operation]:
    """The overloads with an overload that takes only trusted types at an argument folded into the one that takes a
    string there, as Element's setAttribute(name, TrustedType value) into setAttribute(name, DOMString value).

    Blink chooses the first for an object of a trusted type, which gives its data, and the second for anything else,
    which converts to a string. So the string's argument becomes a union of both, which converts to a
    bindings::TrustedString, as TypeMapper.from_v8() converts a sink of Trusted Types, so that the class knows which
    trusted type came, as Blink's attribute check asks.
    """

    def members_of(idl_type: IdlType) -> list[IdlType]:
        return flat_members(idl_type) if idl_type.kind is TypeKind.UNION else [idl_type]

    def trusted_only(idl_type: IdlType) -> bool:
        return not idl_type.nullable and all(
            member.kind is TypeKind.INTERFACE and member.name in TRUSTED_STRING_TYPES for member in members_of(idl_type)
        )

    def folded(string_overload: Operation, trusted: Operation) -> Operation | None:
        """The string's overload with the trusted one folded in, or None if the two differ but at one argument."""
        if len(string_overload.arguments) != len(trusted.arguments):
            return None
        pairs = list(zip(string_overload.arguments, trusted.arguments, strict=True))
        differing = [index for index, (mine, theirs) in enumerate(pairs) if mine != theirs]
        if len(differing) != 1:
            return None
        index = differing[0]
        string, trusted_type = pairs[index][0].idl_type, pairs[index][1].idl_type
        if string.kind is not TypeKind.STRING or not trusted_only(trusted_type):
            return None
        members = (*members_of(trusted_type), string)
        union = IdlType(TypeKind.UNION, " or ".join(member.syntax for member in members), members=members)
        arguments = list(string_overload.arguments)
        arguments[index] = dataclasses.replace(arguments[index], idl_type=union)
        return dataclasses.replace(string_overload, arguments=tuple(arguments))

    result = list(overloads)
    for trusted in overloads:
        for position, other in enumerate(result):
            if other is trusted:
                continue
            fold = folded(other, trusted)
            if fold is not None:
                result[position] = fold
                result.remove(trusted)
                break
    return result


def _union_name_in_idl(union: IdlType) -> str:
    """The union as bind_gen's UnionNameInIDL() writes it for its errors: its members' names, sorted."""
    names = " or ".join(sorted(member.syntax for member in union.members))
    return f"({names}){'?' if union.nullable else ''}"


def _write_union(name: str, union: IdlType, types: TypeMapper) -> tuple[list[str], list[str]]:
    """The declaration of a union and its converter, which converts a value as Web IDL converts it to a union.

    Web IDL tries the union's members in a fixed order: a dictionary for undefined and null, then an object of each
    interface, then an ArrayBuffer and a view, then a callback function for a callable object, then a dictionary for
    any other object, or the object itself for `object`, then a boolean for a boolean, a number for a Number, and then,
    for what is left, a string, or else a number, or else a boolean. The number is the union's one numeric member, an
    integer or a floating point one, which converts as its own type does.
    """
    alternatives = ", ".join(types.union_alternative(member) for member in union.members)
    signature = (
        f"bool {union_converter(union)}(v8::Isolate* isolate, v8::Local<v8::Value> value, "
        f"ExceptionState& exception_state, {name}* result)"
    )
    header = [
        f"// {union.syntax}",
        f"using {name} = std::variant<{alternatives}>;",
        "",
        "// Converts `value` to the union, as Web IDL converts a value to a union. Returns",
        "// false if that threw.",
        f"{signature};",
        "",
    ]
    dictionary = next((member for member in union.members if member.kind is TypeKind.DICTIONARY), None)
    interfaces = [member for member in union.members if member.kind is TypeKind.INTERFACE]
    sequence = next((member for member in union.members if member.kind is TypeKind.SEQUENCE), None)
    record = next((member for member in union.members if member.kind is TypeKind.RECORD), None)
    has_boolean = any(member.kind is TypeKind.BOOLEAN for member in union.members)
    number = next(
        (member for member in union.members if member.kind in (TypeKind.FLOATING_POINT, TypeKind.INTEGER)), None
    )
    string = next((member for member in union.members if member.kind in (TypeKind.STRING, TypeKind.ENUMERATION)), None)
    convert_dictionary = [
        f"  {dictionary.name if dictionary else ''} dictionary;",
        "  if (!FromV8(isolate, value, exception_state, &dictionary)) {",
        "    return false;",
        "  }",
        "  *result = std::move(dictionary);",
        "  return true;",
    ]
    source = [f"{signature} {{"]
    if dictionary is not None:
        source += ["  if (value->IsNullOrUndefined()) {", *_indent(convert_dictionary), "  }"]
    for interface in interfaces:
        source += [
            f"  if (mitto::{interface.name}* const object = V8{interface.name}::ToWrappable(isolate, value)) {{",
            "    *result = object;",
            "    return true;",
            "  }",
        ]
    buffer_sources = {member.name for member in union.members if member.kind is TypeKind.BUFFER_SOURCE}
    # bind_gen's union.py gives a SharedArrayBuffer to the ArrayBuffer member too, whose conversion refuses it.
    for buffer_source, test in (
        ("ArrayBuffer", "value->IsArrayBuffer() || value->IsSharedArrayBuffer()"),
        ("ArrayBufferView", "value->IsArrayBufferView()"),
    ):
        if buffer_source in buffer_sources:
            source += [
                f"  if ({test}) {{",
                f"    v8::Local<v8::{buffer_source}> buffer_source;",
                f"    if (!FromV8{buffer_source}Member(value, exception_state, &buffer_source)) {{",
                "      return false;",
                "    }",
                "    *result = buffer_source;",
                "    return true;",
                "  }",
            ]
    if any(member.kind is TypeKind.CALLBACK_FUNCTION for member in union.members):
        # bind_gen's union.py takes a callable object as the callback function, before a sequence or a dictionary, as
        # subscribe()'s (ObserverCallback or Observer) takes a function.
        source += [
            "  if (value->IsFunction()) {",
            "    *result = value.As<v8::Function>();",
            "    return true;",
            "  }",
        ]
    if sequence is not None or record is not None:
        # Web IDL: an object with an @@iterator converts to the sequence, and any other object to the record.
        source.append("  if (value->IsObject()) {")
        if sequence is not None:
            element_type = types.value_type(sequence.members[0], f"union {union.syntax}")
            inner = types.from_v8(
                sequence.members[0], "item", "element", Site(fail="return false;"), f"union {union.syntax}"
            )
            capacity = types.sequence_capacity(sequence.members[0], f"union {union.syntax}")
            convert_items = [
                *["            " + line for line in inner],
                "            items.push_back(std::move(element));",
                "            return true;",
            ]
            # bind_gen's union.py takes an array by its indices, as IterateSequence() does, before any @@iterator.
            source += [
                "    if (value->IsArray()) {",
                f"      {declared_type(f'std::vector<{element_type}>')} items;",
                f"      if (!IterateSequence(isolate, value, exception_state, {capacity},",
                "                           [&](v8::Local<v8::Value> item) {",
                *convert_items,
                "          })) {",
                "        return false;",
                "      }",
                "      *result = std::move(items);",
                "      return true;",
                "    }",
            ]
            source += [
                "    v8::Local<v8::Function> method;",
                "    if (!GetIteratorMethod(isolate, value.As<v8::Object>(), &method)) {",
                "      return false;",
                "    }",
                "    if (!method.IsEmpty()) {",
                f"      {declared_type(f'std::vector<{element_type}>')} items;",
                "      if (!IterateSequenceWithMethod(isolate, value.As<v8::Object>(), method,",
                "                                     [&](v8::Local<v8::Value> item) {",
                *convert_items,
                "          })) {",
                "        return false;",
                "      }",
                "      *result = std::move(items);",
                "      return true;",
                "    }",
            ]
        if record is not None:
            converted = types.from_v8(record, "value", "entries", Site(fail="return false;"), f"union {union.syntax}")
            source += [*_indent(converted, "    "), "    *result = std::move(entries);", "    return true;"]
        source.append("  }")
    if dictionary is not None:
        source += ["  if (value->IsObject()) {", *_indent(convert_dictionary), "  }"]
    if any(member.kind is TypeKind.OBJECT for member in union.members):
        # WebCrypto's AlgorithmIdentifier, (object or DOMString), whose class reads the object's members itself.
        source += [
            "  if (value->IsObject()) {",
            "    *result = value.As<v8::Object>();",
            "    return true;",
            "  }",
        ]
    if has_boolean:
        source += [
            "  if (value->IsBoolean()) {",
            "    *result = value->BooleanValue(isolate);",
            "    return true;",
            "  }",
        ]
    convert_number: list[str] = []
    if number is not None:
        # bind_gen's union.py converts a Number with the member's own NativeValueTraits, whose message names it.
        converted = types.from_v8(number, "value", "number", Site(fail="return false;"), f"union {union.syntax}")
        convert_number = [*_indent(converted), "  *result = number;", "  return true;"]
        source += ["  if (value->IsNumber()) {", *_indent(convert_number), "  }"]
    if string is not None and string.kind is TypeKind.ENUMERATION:
        # bind_gen's union.py converts to the enumeration with its own Create(), whose TypeError names it.
        values = ", ".join(f'u"{item}"' for item in types.enumeration_values(string, f"union {union.syntax}"))
        source += [
            f"  static constexpr std::u16string_view kEnumerationValues[] = {{{values}}};",
            "  std::u16string string;",
            f'  if (!FromV8Enumeration(isolate, value, kEnumerationValues, "{string.name}", &string)) {{',
            "    return false;",
            "  }",
            "  *result = std::move(string);",
            "  return true;",
        ]
    elif string is not None:
        cpp_string, convert = {
            "ByteString": ("std::string", "FromV8ByteString"),
            "USVString": ("std::u16string", "FromV8USVString"),
        }.get(string.name, ("std::u16string", "FromV8String"))
        source += [
            f"  {cpp_string} string;",
            f"  if (!{convert}(isolate, value, &string)) {{",
            "    return false;",
            "  }",
            "  *result = std::move(string);",
            "  return true;",
        ]
    elif number is not None:
        source += convert_number
    elif has_boolean:
        source += ["  *result = value->BooleanValue(isolate);", "  return true;"]
    else:
        source += [
            f'  exception_state.ThrowTypeError(ExceptionMessages::ValueNotOfType("{_union_name_in_idl(union)}"));',
            "  return false;",
        ]
    source += ["}", ""]
    return header, source


def _write_dictionaries(definitions: Definitions, types: TypeMapper) -> tuple[str, str]:
    """dictionaries.h and .cc: a struct for each dictionary the bindings use, and a converter for it and each union."""
    with_objects = _dictionaries_with_objects(definitions, types)
    # Converting a dictionary may use more dictionaries, and a struct needs its parent's first.
    ordered: list[str] = []
    pending = list(types.used_dictionaries)
    bodies: dict[str, tuple[list[str], list[str]]] = {}
    while pending:
        name = pending.pop(0)
        if name in bodies:
            continue
        for ancestor in _dictionary_chain(name, definitions.dictionaries)[:-1]:
            if ancestor.name not in bodies and ancestor.name not in pending:
                pending.insert(0, ancestor.name)
        if any(a.name not in bodies for a in _dictionary_chain(name, definitions.dictionaries)[:-1]):
            pending.append(name)
            continue
        chain = _dictionary_chain(name, definitions.dictionaries)
        has_required = any(member.is_required for level in chain for member in level.own_members)
        bodies[name] = _write_dictionary(definitions.dictionaries[name], types, has_required, name in with_objects)
        ordered.append(name)
        pending += [n for n in types.used_dictionaries if n not in bodies and n not in pending]

    # The classes that the unions and the dictionaries' members name, which the header declares.
    union_interfaces = sorted(
        {
            member.name
            for union in types.used_unions.values()
            for member in union.members
            if member.kind is TypeKind.INTERFACE
        }
        | {
            name
            for dictionary in ordered
            for member in definitions.dictionaries[dictionary].own_members
            for name in _interfaces_in(member.idl_type)
            if types.can_hold_a_value(IdlType(TypeKind.INTERFACE, name))
        }
    )
    header = [
        _BANNER,
        "#ifndef MITTO_BINDINGS_DICTIONARIES_H_",
        "#define MITTO_BINDINGS_DICTIONARIES_H_",
        "",
        "#include <optional>",
        "#include <string>",
        "#include <utility>",
        "#include <variant>",
        "#include <vector>",
        "",
        '#include "v8/include/cppgc/macros.h"',
        '#include "v8/include/v8-function.h"',
        '#include "v8/include/v8-local-handle.h"',
        '#include "v8/include/v8-forward.h"',
        "",
    ]
    if union_interfaces:
        header += ["namespace mitto {", *[f"class {name};" for name in union_interfaces], "}  // namespace mitto", ""]
    header += [
        "namespace mitto::bindings {",
        "",
        "class ExceptionState;",
        # The items of a sequence of an interface without a class, such as GetHTMLOptions' shadowRoots.
        "class ScriptWrappable;",
        "",
    ]
    source = [
        _BANNER,
        '#include "mitto/bindings/dictionaries.h"',
        "",
        "#include <utility>",
        "",
        '#include "mitto/bindings/exception_context.h"',
        '#include "mitto/bindings/exception_messages.h"',
        '#include "mitto/bindings/exception_state.h"',
        '#include "mitto/bindings/per_isolate_data.h"',
        '#include "mitto/bindings/runtime_feature_set.h"',
        '#include "mitto/bindings/runtime_features.h"',
        '#include "mitto/bindings/v8_conversions.h"',
        *[f'#include "{header_of(name)}"' for name in union_interfaces],
        '#include "v8/include/v8-array-buffer.h"',
        '#include "v8/include/v8-context.h"',
        '#include "v8/include/v8-isolate.h"',
        '#include "v8/include/v8-object.h"',
        '#include "v8/include/v8-primitive.h"',
        "",
        "namespace mitto::bindings {",
        "",
    ]
    union_bodies = {name: _write_union(name, union, types) for name, union in types.used_unions.items()}
    # A struct or a union needs the complete types of the dictionaries and unions it holds before it.
    for name in _declaration_order(ordered, definitions, types):
        part_header, part_source = bodies[name] if name in bodies else union_bodies[name]
        header += part_header
        source += part_source
    header += ["}  // namespace mitto::bindings", "", "#endif  // MITTO_BINDINGS_DICTIONARIES_H_", ""]
    source += ["}  // namespace mitto::bindings", ""]
    return "\n".join(header), "\n".join(source)


def _dictionaries_with_objects(definitions: Definitions, types: TypeMapper) -> frozenset[str]:
    """The dictionaries that point to an object of the C++ heap, themselves or through what they inherit or hold."""
    found: set[str] = set()

    def points_to_objects(idl_type: IdlType) -> bool:
        reduced = types.reduce(idl_type)
        return (
            reduced.kind is TypeKind.INTERFACE
            or (reduced.kind is TypeKind.DICTIONARY and reduced.name in found)
            or any(points_to_objects(member) for member in reduced.members)
        )

    while True:
        more = {
            name
            for name, dictionary in definitions.dictionaries.items()
            if name not in found
            and (
                dictionary.parent in found
                or any(
                    types.can_hold_a_value(member.idl_type) and points_to_objects(member.idl_type)
                    for member in dictionary.own_members
                )
            )
        }
        if not more:
            return frozenset(found)
        found |= more


def _held_types(idl_type: IdlType, types: TypeMapper) -> list[str]:
    """The dictionaries and unions whose complete types a value of the type needs."""
    reduced = types.reduce(idl_type)
    if reduced.kind is TypeKind.DICTIONARY:
        return [reduced.name]
    if reduced.kind is TypeKind.UNION:
        return [union_name(reduced)]
    if reduced.kind in (TypeKind.SEQUENCE, TypeKind.RECORD):
        return [name for member in reduced.members for name in _held_types(member, types)]
    return []


def _declaration_order(dictionaries: list[str], definitions: Definitions, types: TypeMapper) -> list[str]:
    """The dictionaries and unions in an order where each comes after those it holds and its parent."""
    needs: dict[str, list[str]] = {}
    for name in dictionaries:
        dictionary = definitions.dictionaries[name]
        held = [dictionary.parent] if dictionary.parent else []
        for member in dictionary.own_members:
            if types.can_hold_a_value(member.idl_type):
                held += _held_types(member.idl_type, types)
        needs[name] = held
    for name, union in types.used_unions.items():
        needs[name] = [held for member in union.members for held in _held_types(member, types)]
    order: list[str] = []
    visiting: set[str] = set()

    def visit(name: str) -> None:
        if name in order or name not in needs:
            return
        if name in visiting:
            raise UnhandledError(f"{name} holds itself, which a C++ struct cannot")
        visiting.add(name)
        for held in needs[name]:
            visit(held)
        visiting.discard(name)
        order.append(name)

    for name in [*dictionaries, *types.used_unions]:
        visit(name)
    return order


def _write_dictionary(
    dictionary: Dictionary, types: TypeMapper, has_required: bool = False, points_to_objects: bool = False
) -> tuple[list[str], list[str]]:
    """The struct of a dictionary and its conversion. One with a required member, its own or inherited, takes no
    undefined or null, as bind_gen's conversion of it throws that the value is not of its type. One that points to
    objects of the C++ heap is for the stack alone."""
    where = f"dictionary {dictionary.name}"
    _check_written(where, dictionary.extended_attributes)
    parent = f" : {dictionary.parent}" if dictionary.parent else ""
    struct = [f"struct {dictionary.name}{parent} {{"]
    fill = [
        f"bool Fill{dictionary.name}(v8::Isolate* isolate, v8::Local<v8::Object> object, ExceptionState& exception_state, "
        f"{dictionary.name}* dictionary) {{",
        "  const v8::Local<v8::Context> context = isolate->GetCurrentContext();",
    ]
    if dictionary.parent:
        fill += [
            f"  if (!Fill{dictionary.parent}(isolate, object, exception_state, dictionary)) {{",
            "    return false;",
            "  }",
        ]
    if dictionary.own_members:
        fill.append(f'  DictionaryConversionScope scope(isolate, "{dictionary.name}");')
    defaults: list[str] = []
    uses_features = False
    for member in dictionary.own_members:
        member_where = f"dictionary member {dictionary.name}.{member.name}"
        _check_written(member_where, member.extended_attributes)
        # A member behind a condition is read only where the Page has it, as Blink's conversion checks each feature.
        test = condition_test(member.condition, member_where)
        if test is None:
            continue
        # Named after its [ImplementedAs], as Blink's is, so that SanitizerElementNamespace's member "namespace" has
        # a field that is no C++ keyword.
        field = member_name(member.extended_attributes.value_of("ImplementedAs") or member.name)
        has_class = types.can_hold_a_value(member.idl_type)
        if has_class:
            cpp_type = types.value_type(member.idl_type, member_where)
            if member.default is None:
                struct.append(f"  std::optional<{cpp_type}> {field};")
            elif member.idl_type.kind is TypeKind.ANY:
                struct.append(f"  {cpp_type} {field};  // Null by default.")
                defaults.append(
                    f"  dictionary->{field} = {types.default_value(member.idl_type, member.default, member_where)};"
                )
            else:
                default = types.default_value(member.idl_type, member.default, member_where)
                struct.append(f"  {declared_type(cpp_type)} {field} = {default};")
        member_fill = [
            "{",
            f'  scope.SetCurrentPropertyName("{member.name}");',
            "  v8::Local<v8::Value> value;",
            f'  if (!object->Get(context, v8::String::NewFromUtf8Literal(isolate, "{member.name}")).ToLocal(&value)) {{',
            "    return false;",
            "  }",
        ]
        if member.is_required:
            member_fill += [
                "  if (value->IsUndefined()) {",
                '    exception_state.ThrowTypeError("Required member is undefined.");',
                "    return false;",
                "  }",
            ]
        member_fill.append("  if (!value->IsUndefined()) {")
        site = Site(fail="return false;", dictionary=dictionary.name, member=member.name)
        converted = types.from_v8(member.idl_type, "value", "converted", site, member_where)
        member_fill += ["    " + line for line in converted]
        if has_class:
            member_fill.append(f"    dictionary->{field} = std::move(converted);")
        member_fill += ["  }", "}"]
        if test != "true":
            member_fill = [f"if ({test}) {{", *_indent(member_fill), "}"]
            uses_features = True
        fill += _indent(member_fill)
    if points_to_objects:
        # The collector finds what a dictionary on the stack points to, but nothing traces one that an object keeps.
        struct += ["", "  CPPGC_STACK_ALLOCATED();"]
    struct += ["};", ""]
    if uses_features:
        fill[2:2] = [
            "  [[maybe_unused]] PerIsolateData* const data = PerIsolateData::From(isolate);",
            "  [[maybe_unused]] const RuntimeFeatureSet& features = data->features();",
        ]
    fill += ["  return true;", "}", ""]
    public = [
        f"// Converts `value` to {dictionary.name}. Returns false if that threw.",
        f"bool FromV8(v8::Isolate* isolate, v8::Local<v8::Value> value, ExceptionState& exception_state, "
        f"{dictionary.name}* dictionary);",
        "",
    ]
    functions = [
        *fill,
        f"bool FromV8(v8::Isolate* isolate, v8::Local<v8::Value> value, ExceptionState& exception_state, "
        f"{dictionary.name}* dictionary) {{",
        *defaults,
        *(
            []
            if has_required
            else [
                "  if (value->IsNullOrUndefined()) {",
                "    return true;",
                "  }",
            ]
        ),
        "  if (!value->IsObject()) {",
        f'    exception_state.ThrowTypeError(ExceptionMessages::ValueNotOfType("{dictionary.name}"));',
        "    return false;",
        "  }",
        f"  return Fill{dictionary.name}(isolate, value.As<v8::Object>(), exception_state, dictionary);",
        "}",
        "",
    ]
    return struct + public, ["namespace {", "", *fill, "}  // namespace", "", *functions[len(fill) :]]


def _page_globals(implemented: dict[str, ImplementedInterface]) -> list[GlobalObject]:
    """The kinds of global object of a Page's contexts whose interface has a C++ class: the window's, and each other
    once it has one."""
    if PAGE_GLOBAL_NAME not in implemented:
        raise UnhandledError(f"{PAGE_GLOBAL_NAME}, the global interface of a Page, has no C++ class")
    return [global_ for global_ in PAGE_GLOBALS if global_.interface in implemented]


def _write_interface_objects(definitions: Definitions, implemented: dict[str, ImplementedInterface]) -> tuple[str, str]:
    """The functions that set up a context's global object once the context exists: each makes the interface object of
    the global interface, such as Window's or a dedicated worker's, which installs on the global object what the context
    decides, its exposed constructs among them, as Blink's LocalWindowProxy::InstallConditionalFeatures() and
    WorkerOrWorkletScriptController::Initialize() ask for it."""
    globals_ = _page_globals(implemented)
    exposed = {name for global_ in globals_ for name in definitions.interfaces[global_.interface].exposed_constructs}
    not_exposed = set(implemented) - exposed
    # An interface without [Exposed], as CSSFontFeatureValuesMap is, has an interface object, which only the prototype
    # object's "constructor" gives.
    hidden = {
        name
        for name in not_exposed
        if "LegacyNoInterfaceObject" in definitions.interfaces[name].extended_attributes
        or "Exposed" not in definitions.interfaces[name].extended_attributes
    }
    if not_exposed - hidden:
        raise UnhandledError(
            f"interfaces not exposed on {' or '.join(global_.interface for global_ in globals_)}: "
            f"{', '.join(sorted(not_exposed - hidden))}"
        )
    header = [
        _BANNER,
        "#ifndef MITTO_BINDINGS_INTERFACE_OBJECTS_H_",
        "#define MITTO_BINDINGS_INTERFACE_OBJECTS_H_",
        "",
        '#include "v8/include/v8-forward.h"',
        "",
        "namespace mitto::bindings {",
        "",
        f"// Sets up the global object of `context`, a {PAGE_GLOBAL_NAME}, as Chrome does",
        "// once a window's context exists: makes its interface object, and so",
        "// installs on the global object what the context decides, among it the",
        "// interface objects and namespaces that the context exposes. The others are",
        "// on the global object's template.",
        "void InstallInterfaceObjects(v8::Local<v8::Context> context);",
        "",
    ]
    for global_ in globals_[1:]:
        header += [
            f"// The same for a context whose global object is a {global_.interface},",
            f"// once {global_.context}'s context exists.",
            f"void {global_.installer}(v8::Local<v8::Context> context);",
            "",
        ]
    header += [
        "}  // namespace mitto::bindings",
        "",
        "#endif  // MITTO_BINDINGS_INTERFACE_OBJECTS_H_",
        "",
    ]
    source = [
        _BANNER,
        '#include "mitto/bindings/interface_objects.h"',
        "",
        "#include <tuple>",
        "",
        '#include "mitto/bindings/idl_member_installer.h"',
        *sorted(f'#include "{header_of(global_.interface)}"' for global_ in globals_),
        '#include "v8/include/v8-context.h"',
        "",
        "namespace mitto::bindings {",
        "",
    ]
    for global_ in globals_:
        source += [
            f"void {global_.installer}(v8::Local<v8::Context> context) {{",
            f"  std::ignore = InterfaceObject(context, V8{global_.interface}::kWrapperTypeInfo);",
            "}",
            "",
        ]
    source += [
        "}  // namespace mitto::bindings",
        "",
    ]
    return "\n".join(header), "\n".join(source)


def _global_prototype_chains(definitions: Definitions) -> set[str]:
    """The interfaces whose prototypes are on a global object's chain: the ancestors of each [Global] interface."""
    ancestors: set[str] = set()
    for interface in definitions.interfaces.values():
        if "Global" not in interface.extended_attributes:
            continue
        parent = interface.parent
        while parent is not None:
            ancestors.add(parent)
            parent = definitions.interfaces[parent].parent
    return ancestors


def _interface_object_parent(name: str, definitions: Definitions) -> str | None:
    """The nearest ancestor that has an interface object, whose interface object is the prototype of this one's."""
    parent = definitions.interfaces[name].parent
    while parent is not None and "LegacyNoInterfaceObject" in definitions.interfaces[parent].extended_attributes:
        parent = definitions.interfaces[parent].parent
    return parent


def _check_named_members(name: str, interface: Interface, implemented: ImplementedInterface) -> None:
    attributes = {attribute.name for attribute in interface.attributes}
    members = attributes | {group.name for group in interface.operation_groups}
    members |= {special.kind for special in interface.special_operations}
    # A [LegacyFactoryFunction], such as Image, by its name.
    members |= {group.name for group in interface.legacy_factory_functions}
    if implemented.made_by_known_gaps and interface.constructor_group is not None:
        members.add(CONSTRUCTOR)
    if interface.collection is not None:
        members.add(interface.collection.kind)
    for missing in implemented.missing:
        if missing not in members:
            raise UnhandledError(f"{name} has no member {missing}")
    operations = {group.name: group for group in interface.operation_groups}
    for member in implemented.implemented or ():
        operation, slash, count = member.rpartition("/")
        if member.startswith("get "):
            if member.removeprefix("get ") not in attributes:
                raise UnhandledError(f"{name} has no attribute {member.removeprefix('get ')}")
        elif slash:
            # "x/N": an overload of operation x that takes N arguments.
            group = operations.get(operation)
            if group is None or not count.isdigit():
                raise UnhandledError(f"{name} has no operation {operation} for {member}")
            if all(len(overload.arguments) != int(count) for overload in group.overloads):
                raise UnhandledError(f"{name}.{operation} has no overload that takes {count} arguments")
        elif member not in members:
            raise UnhandledError(f"{name} has no member {member}")


def _interfaces_in(idl_type: IdlType) -> list[str]:
    """The interfaces that a type names, inside unions, sequences, records and promises too."""
    if idl_type.kind is TypeKind.INTERFACE:
        return [idl_type.name]
    return [name for member in idl_type.members for name in _interfaces_in(member)]


# The interfaces that bind_gen says abuse named properties, whose named setter runs for each assignment and says
# whether it intercepted it, and whose definer intercepts nothing.
_ABUSING_NAMED_PROPERTIES = frozenset({"CSSStyleDeclaration", "HTMLEmbedElement", "HTMLObjectElement"})


# The intrinsic that an iterator's prototype inherits from, by the kind of declaration, as bind_gen's
# SetupIDLIteratorTemplate() takes it.
_ITERATOR_PROTOTYPES = {
    "iterable": "v8::kIteratorPrototype",
    "async iterable": "v8::kAsyncIteratorPrototype",
    "maplike": "v8::kMapIteratorPrototype",
    "setlike": "v8::kSetIteratorPrototype",
}


def _iterators(definitions: Definitions, names: list[str]) -> dict[str, tuple[Interface, str, str]]:
    """The iterator of each interface with bindings whose iterable, maplike, setlike or async iterable declaration
    gives one, by its identifier: an interface of its own with next(), and return() for an async iterator with
    [HasAsyncIteratorReturnAlgorithm], with the name a page sees and the intrinsic its prototype inherits from.

    A Known Gap gives one that is done at once, an iterator over nothing.
    """
    iterators: dict[str, tuple[Interface, str, str]] = {}
    for name in names:
        collection = definitions.interfaces[name].collection
        if collection is None or collection.iterator is None:
            continue
        asynchronous = collection.kind == "async iterable"
        operations = [_iterator_operation("next", ())]
        if asynchronous and collection.has_return:
            value = Argument("value", IdlType(TypeKind.ANY, "any"), True, False, None)
            operations.append(_iterator_operation("return", (value,)))
        iterator = Interface(
            kind="async iterator" if asynchronous else "sync iterator",
            name=collection.iterator,
            parent=None,
            tag=0,
            max_subclass_tag=0,
            exposure=(),
            condition=ALWAYS,
            extended_attributes=ExtendedAttributes(),
            attributes=(),
            constants=(),
            constructor_group=None,
            legacy_factory_functions=(),
            operation_groups=tuple(operations),
            stringifier=None,
            collection=None,
            special_operations=(),
            legacy_window_aliases=(),
            exposed_constructs=(),
            unscopables=(),
        )
        display = f"{name} {'AsyncIterator' if asynchronous else 'Iterator'}"
        iterators[collection.iterator] = (iterator, display, _ITERATOR_PROTOTYPES[collection.kind])
    return iterators


def _iterator_operation(name: str, arguments: tuple[Argument, ...]) -> OperationGroup:
    operation = Operation(name, arguments, IdlType(TypeKind.ANY, "any"), False, ExtendedAttributes(), ALWAYS)
    return OperationGroup(name, (operation,), False, 0, ExtendedAttributes(), ALWAYS)


def _constructs_with_tables(definitions: Definitions, implemented: dict[str, ImplementedInterface]) -> list[str]:
    """The constructs that get tables, sorted by name: each that has no C++ class and that a global object of a Page
    exposes, the window's or another whose interface has a class, with or without an interface object,
    each ancestor of one, and each interface that their attributes and operations give, such as StyleMedia, which has
    no [Exposed] and whose objects a page still gets, but not one exposed only on other global objects, such as a
    shared worker's."""
    globals_ = _page_globals(implemented)
    pending = [
        name
        for global_ in globals_
        for name in definitions.interfaces[global_.interface].exposed_constructs
        if definitions.interfaces[name].kind != "callback interface"
        or definitions.interfaces[name].has_interface_object
    ]
    names: set[str] = set()
    while pending:
        name = pending.pop()
        if name in names or name not in definitions.interfaces:
            continue
        interface = definitions.interfaces[name]
        if interface.exposure and not _is_exposed_on_a_page(interface, globals_):
            continue
        names.add(name)
        if interface.parent is not None:
            pending.append(interface.parent)
        given = [attribute.idl_type for attribute in interface.attributes]
        given += [overload.return_type for group in interface.operation_groups for overload in group.overloads]
        pending += [found for idl_type in given for found in _interfaces_in(idl_type)]
    return sorted(names - set(implemented))


def _is_exposed_on_a_page(interface: Interface, globals_: list[GlobalObject]) -> bool:
    """Whether the interface is exposed on one of the global objects of a Page."""
    return any(interface.is_exposed_on(name) for global_ in globals_ for name in global_.names)


def write_bindings(
    definitions: Definitions,
    implemented: Iterable[ImplementedInterface],
    table_shards: int = 1,
    marks: dict[tuple[str, str, str], str] | None = None,
    dictionaries: Iterable[str] = (),
) -> dict[str, str]:
    """Returns each file the bindings need, by its name in the output directory.

    Args:
        definitions: everything the reader took from the database.
        implemented: the interfaces that have a C++ class.
        table_shards: how many files hold the tables of the constructs that have no class.
        marks: filled with what the listing says of each property that has no behaviour (listing.write_listing()).
        dictionaries: those that a class converts itself, besides the ones that the interfaces' members take.

    Raises:
        UnhandledError: if an implemented interface uses anything the writer does not handle.
    """
    by_name = {interface.name: interface for interface in implemented}
    for name, interface in by_name.items():
        if name not in definitions.interfaces or definitions.interfaces[name].kind not in ("interface", "namespace"):
            raise UnhandledError(f"{name} is not an interface or a namespace of the database")
        parent = definitions.interfaces[name].parent
        if parent is not None and parent not in by_name:
            raise UnhandledError(f"{name} has a C++ class but its parent {parent} has none")
        _check_named_members(name, definitions.interfaces[name], interface)
    for global_ in _page_globals(by_name):
        if global_.names == WORKLET_GLOBAL_NAMES:
            for name in definitions.interfaces[global_.interface].exposed_constructs:
                _check_worklet_members(definitions.interfaces[name])
    types = TypeMapper(frozenset(by_name), frozenset(definitions.dictionaries), definitions.enumerations)
    for name in dictionaries:
        if name not in definitions.dictionaries:
            raise UnhandledError(f"{name} is not a dictionary of the database")
        types.use_dictionary(name)
    chains = _global_prototype_chains(definitions)
    with_tables = _constructs_with_tables(definitions, by_name)
    iterators = _iterators(definitions, [*by_name, *with_tables])
    # Every construct with bindings has a number of its own, by name.
    indexes = {name: index for index, name in enumerate(sorted([*by_name, *with_tables, *iterators]))}
    named_classes: set[str] = set()

    def info_of(name: str) -> str | None:
        if name not in indexes:
            return None
        if name in by_name:
            named_classes.add(name)
        return f"&V8{name}::kWrapperTypeInfo"

    context = KnownGapContext(
        types=TypeTables(
            definitions.dictionaries,
            definitions.enumerations,
            definitions.non_object_as_null_callbacks,
            info_of,
            condition_test,
        ),
        gaps=KnownGaps(
            {name: interface.parent for name, interface in definitions.interfaces.items()},
            by_name.__contains__,
            indexes.__contains__,
            lambda name: name in by_name and by_name[name].made_by_known_gaps,
        ),
        factory_functions={
            group.name: group
            for interface in definitions.interfaces.values()
            for group in interface.legacy_factory_functions
        },
        marks={} if marks is None else marks,
        interfaces=definitions.interfaces,
        dictionaries=definitions.dictionaries,
    )
    files: dict[str, str] = {}
    for name, interface in sorted(by_name.items()):
        writer = _InterfaceWriter(
            definitions.interfaces[name],
            interface,
            types,
            name in chains,
            _interface_object_parent(name, definitions),
            indexes[name],
            by_name.__contains__,
            context,
            lambda name: by_name[name].header,
            by_name.get,
        )
        header, source = writer.write()
        base = f"v8_{file_name(name)}"
        files[f"{base}.h"] = header
        files[f"{base}.cc"] = source
    constructs = [
        Construct(
            definitions.interfaces[name], indexes[name], _interface_object_parent(name, definitions), name in chains
        )
        for name in with_tables
    ]
    constructs += [
        Construct(iterator, indexes[name], None, False, display, intrinsic)
        for name, (iterator, display, intrinsic) in iterators.items()
    ]
    constructs.sort(key=lambda construct: construct.interface.name)
    files.update(write_tables(constructs, table_shards, by_name.__contains__, condition_test, context))
    type_includes = {header_of(name) for name in named_classes} | {f"mitto/bindings/{TABLES_HEADER}"}
    files[TYPES_HEADER], files[TYPES_SOURCE] = context.types.write(type_includes)
    files["dictionaries.h"], files["dictionaries.cc"] = _write_dictionaries(definitions, types)
    files["interface_objects.h"], files["interface_objects.cc"] = _write_interface_objects(definitions, by_name)
    return files
