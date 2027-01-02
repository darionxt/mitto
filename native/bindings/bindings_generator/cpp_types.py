# Copyright 2017 The Chromium Authors
# Copyright 2021 The Chromium Authors
# Copyright 2016 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.
#
# Copyright (C) 2013 Google Inc. All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are
# met:
#
#     * Redistributions of source code must retain the above copyright
# notice, this list of conditions and the following disclaimer.
#     * Redistributions in binary form must reproduce the above
# copyright notice, this list of conditions and the following disclaimer
# in the documentation and/or other materials provided with the
# distribution.
#     * Neither the name of Google Inc. nor the names of its
# contributors may be used to endorse or promote products derived from
# this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
# "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
# LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
# A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
# OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
# LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
# DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
# THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
# (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

"""The C++ type of each Web IDL type, and the code that converts a value between V8 and C++.

Conversions follow the Web IDL standard's JavaScript binding as Blink implements it: NativeValueTraits and ToV8Traits
for each type, and the messages of ExceptionMessages when a value does not convert. The writer handles the types that
the interfaces it writes use, and refuses the others, naming them.

No value can be an object of an interface that has no class in the Runtime, so a union loses such members before it
converts, and an overload that needs such an object can never be chosen. A union also loses the trusted types beside a
string with other members, such as (Node or DOMString or TrustedScript), which converts as DOMString does after an object
of a trusted type gives its data, as Blink's union takes the trusted type's member. A sink of Trusted Types, a union of
trusted types beside a string alone, such as (TrustedHTML or DOMString), converts to a bindings::TrustedString: the
string or the trusted type's data, and which trusted type it was, as Blink's sinks hold Trusted Types to a string but
not to an object of the type they take.
"""

# Upstream: third_party/blink/renderer/bindings/core/v8/native_value_traits_impl.h
# Upstream: third_party/blink/renderer/bindings/core/v8/to_v8_traits.h
# Upstream: third_party/blink/renderer/bindings/core/v8/generated_code_helper.h
# Upstream: third_party/blink/renderer/platform/bindings/exception_messages.cc

import dataclasses
import re

from bindings_generator.cpp_names import file_name
from bindings_generator.errors import UnhandledError
from bindings_generator.model import IdlType, TypeKind
from bindings_generator.type_tables import idl_type_kind

__all__ = [
    "TRUSTED_STRING_TYPES",
    "Site",
    "TypeMapper",
    "declared_type",
    "flat_members",
    "header_of",
    "is_object_list",
    "union_converter",
    "union_name",
]

_INTEGERS = {
    "byte": "int8_t",
    "octet": "uint8_t",
    "short": "int16_t",
    "unsigned short": "uint16_t",
    "long": "int32_t",
    "unsigned long": "uint32_t",
    "long long": "int64_t",
    "unsigned long long": "uint64_t",
}

# The integer types whose conversion from a JavaScript value the writer handles: ToInt32 or ToUint32 and then, for the
# narrower ones, the low bits, which is what Web IDL's ConvertToInt() gives without [EnforceRange] or [Clamp].
_CONVERTED_INTEGERS = frozenset(
    {"byte", "octet", "short", "unsigned short", "long", "unsigned long", "long long", "unsigned long long"}
)

# The integer types that a page reads as a Number rather than a V8 Integer, which holds 32 bits.
_64_BIT_INTEGERS = frozenset({"long long", "unsigned long long"})

# The conversion annotations on a type that the writer follows, and the kind of type each goes on.
_ANNOTATIONS = {"LegacyNullToEmptyString": TypeKind.STRING, "Clamp": TypeKind.INTEGER}

# The views that the writer converts as Blink's NotShared<T> does, each held by V8's class of its name: one whose buffer
# is neither shared nor resizable.
_VIEW_TYPES = frozenset(
    {
        "ArrayBufferView",
        "BigInt64Array",
        "BigUint64Array",
        "DataView",
        "Float16Array",
        "Float32Array",
        "Float64Array",
        "Int16Array",
        "Int32Array",
        "Int8Array",
        "Uint16Array",
        "Uint32Array",
        "Uint8Array",
        "Uint8ClampedArray",
    }
)

# The kinds of type whose values are objects, which a union cannot hold beside `object`.
_KINDS_OF_OBJECTS = frozenset(
    {
        TypeKind.BUFFER_SOURCE,
        TypeKind.CALLBACK_FUNCTION,
        TypeKind.DICTIONARY,
        TypeKind.INTERFACE,
        TypeKind.RECORD,
        TypeKind.SEQUENCE,
    }
)

# The buffer sources that a [PassAsSpan] union may hold, as BufferSource does.
_SPAN_MEMBERS = frozenset({"ArrayBuffer", "ArrayBufferView"})


def _is_byte_span(idl_type: IdlType) -> bool:
    """Whether the type is a [PassAsSpan] BufferSource, which a class takes as its bytes."""
    return (
        idl_type.kind is TypeKind.UNION
        and not idl_type.nullable
        and [key for key, _ in idl_type.extended_attributes.entries] == ["PassAsSpan"]
        and all(
            member.kind is TypeKind.BUFFER_SOURCE and member.name in _SPAN_MEMBERS and not member.nullable
            for member in idl_type.members
        )
    )


def _is_enforce_range(idl_type: IdlType) -> bool:
    """Whether the type is an [EnforceRange] integer, nullable or not, which converts with Web IDL's range checks."""
    return idl_type.kind is TypeKind.INTEGER and [key for key, _ in idl_type.extended_attributes.entries] == [
        "EnforceRange"
    ]


# The trusted types of Trusted Types that a union beside a string loses, each giving its data (reduce()).
TRUSTED_STRING_TYPES = frozenset({"TrustedHTML", "TrustedScript", "TrustedScriptURL"})
# The member of bindings::TrustedString::Type for each.
_TRUSTED_STRING_TYPE = {"TrustedHTML": "kHTML", "TrustedScript": "kScript", "TrustedScriptURL": "kScriptURL"}


def is_object_list(cpp_type: str) -> bool:
    """Whether the C++ type is a std::vector of pointers to objects of the C++ heap, or of pairs with one."""
    return cpp_type.startswith("std::vector<") and "*>" in cpp_type


def declared_type(cpp_type: str) -> str:
    """The C++ type of a converted value as the declaration of a variable or a field has it.

    A list of objects gets an exception from blink-gc-plugin's check of lists, which is there because the collector does
    not look into a std::vector's buffer. Only a conversion fills such a list, whose items each come in a handle of the
    call's HandleScope, as v8_conversions.h opens none of its own. C++ that has the objects gives them to the class
    another way than in a dictionary.
    """
    if not is_object_list(cpp_type):
        return cpp_type
    if "bindings::ScriptWrappable*" in cpp_type:
        reason = "Always empty, as no object is of an interface without a class."
    else:
        reason = "Each item came in a v8::Local, which holds it until the binding's call returns."
    return f'CPPGC_PLUGIN_IGNORE("{reason}") {cpp_type}'


def flat_members(idl_type: IdlType) -> list[IdlType]:
    """The members of a union, with those of the unions in it."""
    members: list[IdlType] = []
    for member in idl_type.members:
        members += flat_members(member) if member.kind is TypeKind.UNION else [member]
    return members


def _union_member_name(member: IdlType) -> str:
    if member.kind is TypeKind.SEQUENCE:
        return f"{_union_member_name(member.members[0])}Sequence"
    if member.kind is TypeKind.RECORD:
        return f"{_union_member_name(member.members[0])}{_union_member_name(member.members[1])}Record"
    # Each word of a name such as "unrestricted double" starts a word of the C++ name.
    return "".join(word[0].upper() + word[1:] for word in member.name.split())


def union_name(idl_type: IdlType) -> str:
    """The C++ name of a union, as Blink's union_name_mapper.py names it, such as AddEventListenerOptionsOrBoolean."""
    return "Or".join(_union_member_name(member) for member in idl_type.members)


def union_converter(idl_type: IdlType) -> str:
    """The C++ function that converts a value to the union.

    It has the union's name, as two unions may be the same std::variant and convert in different ways, such as
    (CompositeOperationOrAuto or sequence<CompositeOperationOrAuto>), which refuses other strings, and
    (DOMString or sequence<DOMString>).
    """
    return f"FromV8{union_name(idl_type)}"


@dataclasses.dataclass(frozen=True)
class Site:
    """Where a value converts, which decides the message when it does not.

    Attributes:
        fail: the statement that leaves after an exception, such as "return;".
        argument_index: the argument's index, for an argument.
        argument_index_expression: the C++ expression of the index, for a variadic argument.
        dictionary: the dictionary, for a dictionary member.
        member: the member's name, for a dictionary member.
        element: whether it is an item of a sequence or a record, which Blink converts with NativeValue().
    """

    fail: str
    argument_index: int | None = None
    argument_index_expression: str | None = None
    dictionary: str | None = None
    member: str | None = None
    element: bool = False

    def not_of_type(self, type_name: str) -> str:
        """The expression of the message for a value that is not of the type."""
        if self.argument_index_expression is not None:
            return f"ExceptionMessages::ArgumentNotOfType({self.argument_index_expression}, {_quote(type_name)})"
        if self.argument_index is not None:
            return f"ExceptionMessages::ArgumentNotOfType({self.argument_index}, {_quote(type_name)})"
        if self.dictionary is not None or self.element:
            # The member's context goes in front when the error leaves the call (exception_context.h). An item has
            # NativeValue()'s message, as Blink's IDLSequence and IDLRecord convert each.
            return f"ExceptionMessages::FailedToConvertJSValue({_quote(type_name)})"
        return f"ExceptionMessages::ValueNotOfType({_quote(type_name)})"

    def interface_not_of_type(self, type_name: str) -> str:
        """The message for a value that is no object of an interface, as Blink's NativeValueTraitsInterfaceNotOfType()
        gives it, or no object at all, as NativeValueTraits<IDLObject> gives it: an attribute's setter gives
        NativeValue()'s, as a member does, and an argument ArgumentValue()'s."""
        if self.argument_index is None and self.argument_index_expression is None:
            return f"ExceptionMessages::FailedToConvertJSValue({_quote(type_name)})"
        return self.not_of_type(type_name)


def _quote(text: str) -> str:
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


class TypeMapper:
    """Maps Web IDL types to C++, for the interfaces that have a C++ class.

    Args:
        implemented: the interfaces that have a C++ class, which bindings can convert to and from.
        dictionaries: the dictionaries that the database holds.
    """

    def __init__(
        self,
        implemented: frozenset[str],
        dictionaries: frozenset[str],
        enumerations: dict[str, tuple[str, ...]] | None = None,
    ) -> None:
        self._implemented = implemented
        self._dictionaries = dictionaries
        self._enumerations = enumerations or {}
        self._names = 0
        self.used_dictionaries: list[str] = []
        self.used_unions: dict[str, IdlType] = {}
        self.used_interfaces: set[str] = set()

    def has_class(self, interface: str) -> bool:
        """Whether the interface has a C++ class."""
        return interface in self._implemented

    def can_hold_a_value(self, idl_type: IdlType) -> bool:
        """Whether a value other than null converts to the type: not for an interface without a class."""
        reduced = self.reduce(idl_type)
        if reduced.kind is TypeKind.INTERFACE:
            return reduced.name in self._implemented
        if reduced.kind is TypeKind.UNION:
            return bool(reduced.members) or reduced.nullable
        return True

    def reduce(self, idl_type: IdlType) -> IdlType:
        """The type without the members of a union that no value can be, those of interfaces without a class.

        A union left with one member is that member, nullable if the union was. A union with a nullable one among its
        members is nullable, as BasePropertyIndexedKeyframe's offset is.
        """
        if idl_type.kind is not TypeKind.UNION:
            return idl_type
        beside_a_string = any(member.kind is TypeKind.STRING for member in flat_members(idl_type))
        flattened: list[IdlType] = []
        nullable = idl_type.nullable
        for member in idl_type.members:
            flat = self.reduce(member)
            if flat.kind is TypeKind.UNION:
                flattened += flat.members
                nullable = nullable or flat.nullable
            else:
                flattened.append(flat)
        members = [
            member
            for member in flattened
            if not (
                member.kind is TypeKind.INTERFACE
                and (
                    member.name not in self._implemented
                    # Converts to its data first (trusted_members_beside_a_string()), in a union nested in this one too.
                    or (beside_a_string and member.name in TRUSTED_STRING_TYPES)
                )
            )
        ]
        if len(members) == 1:
            only = members[0]
            return dataclasses.replace(only, nullable=only.nullable or nullable)
        return dataclasses.replace(
            idl_type,
            members=tuple(members),
            name=" or ".join(member.syntax for member in members),
            nullable=nullable,
        )

    def enumeration_values(self, idl_type: IdlType, where: str) -> tuple[str, ...]:
        """The strings of an enumeration."""
        if idl_type.name not in self._enumerations:
            raise UnhandledError(f"{where}: the enumeration {idl_type.name} is not in the database")
        return self._enumerations[idl_type.name]

    def _name(self, base: str) -> str:
        """A new C++ name, for the variables of a conversion nested in another."""
        self._names += 1
        return f"{base}{self._names}"

    def _refuse(self, idl_type: IdlType, where: str, use: str) -> UnhandledError:
        return UnhandledError(f"{where}: the C++ writer does not handle {use} of type {idl_type.syntax}")

    def _check_annotations(self, idl_type: IdlType, where: str) -> None:
        if _is_enforce_range(idl_type) or _is_byte_span(idl_type):
            return
        for key, _ in idl_type.extended_attributes.entries:
            if _ANNOTATIONS.get(key) is not idl_type.kind:
                raise UnhandledError(f"{where}: the C++ writer does not handle [{key}] on the type {idl_type.syntax}")

    def use_dictionary(self, name: str) -> None:
        """Has dictionaries.h declare the dictionary, and its FromV8()."""
        if name not in self.used_dictionaries:
            self.used_dictionaries.append(name)

    def trusted_string(self, idl_type: IdlType) -> tuple[IdlType, list[str]] | None:
        """The string and the trusted types of a sink of Trusted Types, a union of trusted types beside a string alone,
        such as (TrustedHTML or [LegacyNullToEmptyString] DOMString), (TrustedScriptURL or USVString) or the union that
        setAttribute()'s overloads fold into, which converts to a bindings::TrustedString, or a nullable one, such as
        Node's textContent, (DOMString or TrustedScript)?, to a std::optional of it; None for any other type, and for a
        union with a trusted type that has no class, which converts as its string does."""
        if idl_type.kind is not TypeKind.UNION:
            return None
        members = flat_members(idl_type)
        strings = [member for member in members if member.kind is TypeKind.STRING]
        others = [member for member in members if member.kind is not TypeKind.STRING]
        if (
            len(strings) != 1
            or strings[0].nullable
            or strings[0].name not in ("DOMString", "USVString")
            or not others
            or any(
                member.kind is not TypeKind.INTERFACE
                or member.nullable
                or member.name not in TRUSTED_STRING_TYPES
                or member.name not in self._implemented
                for member in others
            )
        ):
            return None
        return strings[0], [member.name for member in others]

    def argument_type(self, idl_type: IdlType, where: str) -> str:
        """The C++ type that a class's method takes for a value of the type."""
        trusted_string = self.trusted_string(idl_type)
        if trusted_string is not None:
            self.used_interfaces.update(trusted_string[1])
            if idl_type.nullable:
                return "const std::optional<bindings::TrustedString>&"
            return "const bindings::TrustedString&"
        idl_type = self.reduce(idl_type)
        self._check_annotations(idl_type, where)
        kind = idl_type.kind
        if kind is TypeKind.BOOLEAN and not idl_type.nullable:
            return "bool"
        if kind is TypeKind.INTEGER and idl_type.name in _CONVERTED_INTEGERS:
            # Empty for null.
            return f"std::optional<{_INTEGERS[idl_type.name]}>" if idl_type.nullable else _INTEGERS[idl_type.name]
        if _is_enforce_range(idl_type):
            return _INTEGERS[idl_type.name]
        if kind is TypeKind.FLOATING_POINT:
            cpp_type = "float" if idl_type.name.endswith("float") else "double"
            # Empty for null.
            return f"std::optional<{cpp_type}>" if idl_type.nullable else cpp_type
        if kind is TypeKind.STRING and idl_type.name in ("DOMString", "USVString"):
            if idl_type.nullable:
                return "const std::optional<std::u16string>&"
            return "const std::u16string&"
        if kind is TypeKind.STRING and idl_type.name == "ByteString" and not idl_type.nullable:
            # Its code units are bytes, so a std::string holds it, as Latin-1.
            return "const std::string&"
        if kind is TypeKind.ENUMERATION and not idl_type.nullable:
            # One of the enumeration's strings, as a page wrote it.
            self.enumeration_values(idl_type, where)
            return "const std::u16string&"
        if kind is TypeKind.ANY:
            return "v8::Local<v8::Value>"
        if kind is TypeKind.INTERFACE and idl_type.name in self._implemented:
            self.used_interfaces.add(idl_type.name)
            return f"mitto::{idl_type.name}*"
        if kind is TypeKind.CALLBACK_INTERFACE or kind is TypeKind.OBJECT:
            # Empty for null, when the type is nullable.
            return "v8::Local<v8::Object>"
        if kind is TypeKind.PROMISE and not idl_type.nullable:
            # The promise itself, or one resolved with the value, as Blink's NativeValueTraits<IDLPromise<T>> give.
            return "v8::Local<v8::Promise>"
        if kind is TypeKind.BUFFER_SOURCE and idl_type.name in _VIEW_TYPES and not idl_type.nullable:
            # A view whose buffer is neither shared nor resizable, as NotShared<T> holds one.
            return f"v8::Local<v8::{idl_type.name}>"
        if _is_byte_span(idl_type):
            # The bytes of an ArrayBuffer or a view, as [PassAsSpan] gives them to Blink's class, valid while no script
            # runs.
            return "base::span<const uint8_t>"
        if kind is TypeKind.CALLBACK_FUNCTION:
            # Empty for null, when the type is nullable.
            return "v8::Local<v8::Function>"
        if (
            kind in (TypeKind.FROZEN_ARRAY, TypeKind.SEQUENCE)
            and idl_type.nullable
            and not self._holds_no_object(idl_type.members[0])
        ):
            # Empty for null and undefined, as Blink's IDLNullable<IDLArray<T>> takes them, such as for the frozen
            # arrays of elements that reflect ARIA's relationships, and its IDLNullable<IDLSequence<T>>, such as for
            # ViewTransitionOptions' types.
            element = self.value_type(idl_type.members[0], where)
            return f"const std::optional<std::vector<{element}>>&"
        if kind in (TypeKind.SEQUENCE, TypeKind.OBSERVABLE_ARRAY) and not idl_type.nullable:
            # Web IDL's setter of an observable array takes a sequence of its elements.
            if self._holds_no_object(idl_type.members[0]):
                # Always empty: no object is of an interface without a class, as no ShadowRoot is for
                # GetHTMLOptions' shadowRoots.
                return "const std::vector<bindings::ScriptWrappable*>&"
            element = self.value_type(idl_type.members[0], where)
            return f"const std::vector<{element}>&"
        if kind is TypeKind.RECORD and not idl_type.nullable:
            key = self.value_type(idl_type.members[0], where)
            value = self.value_type(idl_type.members[1], where)
            return f"const std::vector<std::pair<{key}, {value}>>&"
        if kind is TypeKind.DICTIONARY and not idl_type.nullable:
            self.use_dictionary(idl_type.name)
            return f"const {idl_type.name}&"
        if kind is TypeKind.UNION and not idl_type.nullable:
            self._register_union(idl_type, where)
            return f"const {union_name(idl_type)}&"
        if kind is TypeKind.UNION:
            # Empty for null, and for undefined, which Web IDL converts to null for a nullable union, as HTMLElement's
            # hidden takes them. A dictionary among the members does not change that, as in BaseKeyframe's offset.
            self._register_union(dataclasses.replace(idl_type, nullable=False), where)
            return f"const std::optional<{union_name(idl_type)}>&"
        raise self._refuse(idl_type, where, "an argument")

    def value_type(self, idl_type: IdlType, where: str) -> str:
        """The C++ type that holds a converted value of the type."""
        argument_type = self.argument_type(idl_type, where)
        if _is_byte_span(self.reduce(idl_type)):
            # The bytes until the call, which checks their buffer then (SpanAtCall()).
            return "ByteSpanArgument"
        return argument_type.removeprefix("const ").removesuffix("&")

    def is_byte_span(self, idl_type: IdlType) -> bool:
        """Whether the type is a [PassAsSpan] BufferSource, which goes to the class through SpanAtCall()."""
        return _is_byte_span(self.reduce(idl_type))

    def return_type(self, idl_type: IdlType, where: str) -> str:
        """The C++ type that a class's method returns for the type."""
        idl_type = self.reduce(idl_type)
        kind = idl_type.kind
        # The class gives null as a value of its own for a nullable frozen array.
        nullable_ok = (
            kind
            in (
                TypeKind.INTERFACE,
                TypeKind.ANY,
                TypeKind.STRING,
                TypeKind.FROZEN_ARRAY,
                TypeKind.FLOATING_POINT,
                TypeKind.INTEGER,
                TypeKind.CALLBACK_INTERFACE,
                TypeKind.OBJECT,
                TypeKind.DICTIONARY,
            )
            or (kind is TypeKind.BUFFER_SOURCE and idl_type.name in _VIEW_TYPES)
            or self._is_union_of_classes(idl_type)
            or self._is_union_of_values(idl_type)
        )
        if idl_type.nullable and not nullable_ok:
            raise self._refuse(idl_type, where, "a return value")
        if kind is TypeKind.UNDEFINED:
            return "void"
        if kind is TypeKind.BOOLEAN:
            return "bool"
        if kind is TypeKind.INTEGER:
            # Empty for null, as IDBVersionChangeEvent's newVersion gives it.
            return f"std::optional<{_INTEGERS[idl_type.name]}>" if idl_type.nullable else _INTEGERS[idl_type.name]
        if kind is TypeKind.FLOATING_POINT:
            cpp_type = "float" if idl_type.name.endswith("float") else "double"
            return f"std::optional<{cpp_type}>" if idl_type.nullable else cpp_type
        if kind is TypeKind.STRING and idl_type.name in ("DOMString", "USVString"):
            return "std::optional<std::u16string>" if idl_type.nullable else "std::u16string"
        if kind is TypeKind.STRING and idl_type.name == "ByteString":
            return "std::optional<std::string>" if idl_type.nullable else "std::string"
        if kind is TypeKind.PROMISE:
            # The class settles it; an error before it returns rejects it.
            return "v8::Local<v8::Promise>"
        if kind is TypeKind.FROZEN_ARRAY:
            # The class makes the frozen array, as Blink's ToV8Traits<IDLArray> do, and keeps it where Blink keeps the
            # one that a page reads again, such as for [CachedAttribute].
            return "v8::Local<v8::Value>"
        if kind is TypeKind.OBSERVABLE_ARRAY:
            # The class derives from it, and keeps the elements.
            return "bindings::ObservableArray*"
        if kind is TypeKind.OBJECT and idl_type.nullable:
            # The object, or null, which the class makes, as File's lastModifiedDate gives a Date.
            return "v8::Local<v8::Value>"
        if kind is TypeKind.OBJECT:
            # The class makes the object, as Blink's class makes a ScriptObject.
            return "v8::Local<v8::Object>"
        if kind is TypeKind.DICTIONARY:
            # The class makes the object, with the members that it has, in the order of Blink's ToV8 of the dictionary:
            # the inherited ones first, each dictionary's in order of their names. Empty for null, as RTCRtpSender's
            # getCapabilities() gives it.
            return "v8::Local<v8::Object>"
        if kind is TypeKind.BUFFER_SOURCE and idl_type.name in _VIEW_TYPES:
            # The view, which the class makes or took, as Blink returns a NotShared<T>, and empty for null, as
            # ReadableStreamBYOBRequest's view gives it.
            return f"v8::Local<v8::{idl_type.name}>"
        if kind is TypeKind.BUFFER_SOURCE and idl_type.name == "ArrayBuffer" and not idl_type.nullable:
            # The buffer, which the class makes, as FileReaderSync's readAsArrayBuffer() gives a DOMArrayBuffer.
            return "v8::Local<v8::ArrayBuffer>"
        if kind is TypeKind.ENUMERATION:
            # The value as a page sees it, one of the enumeration's strings, where Blink returns its V8 enum class.
            return "std::u16string"
        if kind is TypeKind.ANY:
            return "v8::Local<v8::Value>"
        if kind is TypeKind.CALLBACK_INTERFACE:
            # The object that a page gave, empty for null, as Blink's class gives back its V8 callback interface.
            return "v8::Local<v8::Object>"
        if self._is_union_of_classes(idl_type):
            # One of the members' objects, or null, as HTMLAllCollection's item() gives an Element or an
            # HTMLCollection.
            for member in idl_type.members:
                self.used_interfaces.add(member.name)
            return "bindings::ScriptWrappable*"
        if self._is_union_of_values(idl_type):
            # The value of one of its members, or null, which the class makes, as Blink's class makes the union's Ret
            # for HTMLElement's hidden, FileReader's result, a string or an ArrayBuffer, or FormData's get(), a File or
            # a string.
            for member in idl_type.members:
                if member.kind is TypeKind.INTERFACE:
                    self.used_interfaces.add(member.name)
            return "v8::Local<v8::Value>"
        if kind is TypeKind.INTERFACE and idl_type.name in self._implemented:
            self.used_interfaces.add(idl_type.name)
            return f"mitto::{idl_type.name}*"
        if kind is TypeKind.INTERFACE:
            # No object can be of an interface without a class, so the class can only give null, which Blink's classes
            # also give for a type that the IDL does not make nullable, as Document's rootElement does in an HTML
            # document.
            return "bindings::ScriptWrappable*"
        if kind is TypeKind.SEQUENCE:
            element = idl_type.members[0]
            if element.kind is TypeKind.INTERFACE and element.name in self._implemented and not element.nullable:
                self.used_interfaces.add(element.name)
                return f"std::vector<mitto::{element.name}*>"
            if element.kind is TypeKind.INTERFACE and element.nullable:
                # Null or an object, as navigator.getGamepads() gives nulls for a gamepad that is not there.
                return "std::vector<bindings::ScriptWrappable*>"
            if element.kind is TypeKind.STRING and element.name in ("DOMString", "USVString") and not element.nullable:
                return "std::vector<std::u16string>"
            if element.kind is TypeKind.STRING and element.name == "ByteString" and not element.nullable:
                return "std::vector<std::string>"
            reduced = self.reduce(element)
            if reduced.kind is TypeKind.DICTIONARY:
                # The object of each, which the class makes as it makes a dictionary that it returns, as
                # HighlightRegistry's highlightsFromPoint() gives HighlightHitResults.
                return "std::vector<v8::Local<v8::Value>>"
            if self._is_union_of_values(reduced) and not self._is_union_of_classes(reduced) and not reduced.nullable:
                # The value of each, which the class makes, as FormData's getAll() gives Files and strings.
                for member in reduced.members:
                    if member.kind is TypeKind.INTERFACE:
                        self.used_interfaces.add(member.name)
                return "std::vector<v8::Local<v8::Value>>"
            if reduced.kind in (TypeKind.DICTIONARY, TypeKind.INTEGER, TypeKind.OBJECT) and not reduced.nullable:
                # The object or number of each, which the class makes, as CSSFunctionRule's getParameters() and
                # KeyframeEffect's getKeyframes() give objects and CSSFontFeatureValuesMap's get() numbers.
                return "std::vector<v8::Local<v8::Value>>"
        raise self._refuse(idl_type, where, "a return value")

    def to_v8(self, idl_type: IdlType, expression: str) -> str:
        """The expression that converts a C++ value, which return_type() accepted, to V8."""
        idl_type = self.reduce(idl_type)
        kind = idl_type.kind
        if kind is TypeKind.BOOLEAN:
            return f"v8::Boolean::New(isolate, {expression})"
        if kind is TypeKind.INTEGER:
            if idl_type.nullable:
                return f"ToV8NullableInteger(isolate, {expression})"
            if idl_type.name in _64_BIT_INTEGERS:
                # ToV8Traits<IDLLongLong> and ToV8Traits<IDLUnsignedLongLong> give a Number.
                return f"v8::Number::New(isolate, static_cast<double>({expression}))"
            if _INTEGERS[idl_type.name].startswith("u"):
                return f"v8::Integer::NewFromUnsigned(isolate, {expression})"
            return f"v8::Integer::New(isolate, {expression})"
        if kind is TypeKind.FLOATING_POINT:
            if idl_type.nullable:
                return f"ToV8NullableNumber(isolate, {expression})"
            return f"v8::Number::New(isolate, {expression})"
        if kind is TypeKind.STRING and idl_type.name == "ByteString":
            if idl_type.nullable:
                return f"ToV8NullableByteString(isolate, {expression})"
            return f"ToV8ByteString(isolate, {expression})"
        if kind is TypeKind.STRING:
            if idl_type.nullable:
                return f"ToV8NullableString(isolate, {expression})"
            return f"ToV8String(isolate, {expression})"
        if kind in (TypeKind.BUFFER_SOURCE, TypeKind.DICTIONARY) and idl_type.nullable:
            return f"ToV8NullableObject(isolate, {expression})"
        if kind in (
            TypeKind.PROMISE,
            TypeKind.FROZEN_ARRAY,
            TypeKind.OBJECT,
            TypeKind.DICTIONARY,
            TypeKind.BUFFER_SOURCE,
        ):
            return expression
        if kind is TypeKind.ENUMERATION:
            return f"ToV8String(isolate, {expression})"
        if kind is TypeKind.ANY:
            return expression
        if kind is TypeKind.INTERFACE or self._is_union_of_classes(idl_type):
            return f"ToV8(isolate, {expression})"
        if kind is TypeKind.OBSERVABLE_ARRAY:
            return f"{expression}->ToV8(isolate)"
        if self._is_union_of_values(idl_type):
            return expression
        if kind is TypeKind.CALLBACK_INTERFACE:
            return f"ToV8NullableObject(isolate, {expression})"
        if kind is TypeKind.SEQUENCE:
            if idl_type.members[0].kind is TypeKind.STRING and idl_type.members[0].name == "ByteString":
                return f"ToV8ByteStringArray(isolate, {expression})"
            if idl_type.members[0].kind is TypeKind.STRING:
                return f"ToV8StringArray(isolate, {expression})"
            return f"ToV8Array(isolate, {expression})"
        raise AssertionError(idl_type.syntax)

    def is_union_of_classes(self, idl_type: IdlType) -> bool:
        """Whether the type is a union whose members are all interfaces with a class, which the class gives as one of
        their objects or null."""
        return self._is_union_of_classes(idl_type)

    def _is_union_of_classes(self, idl_type: IdlType) -> bool:
        """Whether the type is a union whose members are all interfaces with a class."""
        return idl_type.kind is TypeKind.UNION and all(
            member.kind is TypeKind.INTERFACE and member.name in self._implemented and not member.nullable
            for member in idl_type.members
        )

    def _holds_no_object(self, idl_type: IdlType) -> bool:
        """Whether the type is an interface without a class, which no value converts to."""
        reduced = self.reduce(idl_type)
        return reduced.kind is TypeKind.INTERFACE and not reduced.nullable and reduced.name not in self._implemented

    def _is_union_of_values(self, idl_type: IdlType) -> bool:
        """Whether the type is a union whose members are all booleans, numbers, strings, buffer sources, dictionaries,
        undefined or interfaces with a class, as FormData's (File or USVString) and Animation's (TimelineRangeOffset or
        DOMString) are."""
        return idl_type.kind is TypeKind.UNION and all(
            (
                member.kind
                in (
                    TypeKind.BOOLEAN,
                    TypeKind.INTEGER,
                    TypeKind.FLOATING_POINT,
                    TypeKind.STRING,
                    TypeKind.BUFFER_SOURCE,
                    TypeKind.DICTIONARY,
                    TypeKind.UNDEFINED,
                )
                or (member.kind is TypeKind.INTERFACE and member.name in self._implemented)
            )
            and not member.nullable
            for member in idl_type.members
        )

    def _register_union(self, idl_type: IdlType, where: str) -> None:
        handled = (
            TypeKind.BOOLEAN,
            TypeKind.CALLBACK_FUNCTION,
            TypeKind.DICTIONARY,
            TypeKind.FLOATING_POINT,
            TypeKind.INTEGER,
            TypeKind.STRING,
            TypeKind.INTERFACE,
            TypeKind.SEQUENCE,
            TypeKind.RECORD,
            TypeKind.BUFFER_SOURCE,
            TypeKind.ENUMERATION,
            TypeKind.OBJECT,
        )
        for member in idl_type.members:
            if member.kind not in handled or member.nullable or member.extended_attributes.entries:
                raise self._refuse(idl_type, where, "a union")
            if member.kind is TypeKind.ENUMERATION:
                # Checks that the database has its strings.
                self.enumeration_values(member, where)
            if member.kind is TypeKind.BUFFER_SOURCE and member.name not in _SPAN_MEMBERS:
                # Of the buffer sources, those of BufferSource.
                raise self._refuse(idl_type, where, "a union")
            if member.kind is TypeKind.INTEGER and member.name not in _CONVERTED_INTEGERS:
                raise self._refuse(idl_type, where, "a union")
            if member.kind in (TypeKind.SEQUENCE, TypeKind.RECORD):
                # Checks that its elements convert.
                self.value_type(member, where)
        # Interfaces with a class can be any number. Of the others, Web IDL's conversion takes the first that fits, so
        # the writer allows one of each, one numeric type, an integer or a floating point one, and one string type, a
        # string or an enumeration, which Web IDL counts among its string types.
        kinds = [
            (member.kind, member.name)
            if member.kind is TypeKind.BUFFER_SOURCE
            else TypeKind.FLOATING_POINT
            if member.kind is TypeKind.INTEGER
            else TypeKind.STRING
            if member.kind is TypeKind.ENUMERATION
            else member.kind
            for member in idl_type.members
            if member.kind is not TypeKind.INTERFACE
        ]
        if len(set(kinds)) != len(kinds):
            raise self._refuse(idl_type, where, "a union")
        if TypeKind.OBJECT in kinds and any(member.kind in _KINDS_OF_OBJECTS for member in idl_type.members):
            # Web IDL tells object apart from no other type whose values are objects.
            raise self._refuse(idl_type, where, "a union")
        for member in idl_type.members:
            if member.kind is TypeKind.DICTIONARY:
                self.use_dictionary(member.name)
            if member.kind is TypeKind.INTERFACE:
                self.used_interfaces.add(member.name)
        self.used_unions.setdefault(union_name(idl_type), idl_type)

    def union_alternative(self, member: IdlType) -> str:
        """The C++ type of a member of a union, in its std::variant."""
        if member.kind is TypeKind.BOOLEAN:
            return "bool"
        if member.kind is TypeKind.FLOATING_POINT:
            return "float" if member.name.endswith("float") else "double"
        if member.kind is TypeKind.INTEGER:
            return _INTEGERS[member.name]
        if member.kind is TypeKind.STRING and member.name == "ByteString":
            return "std::string"
        if member.kind in (TypeKind.STRING, TypeKind.ENUMERATION):
            # An enumeration's value is one of its strings, as a page wrote it.
            return "std::u16string"
        if member.kind is TypeKind.INTERFACE:
            return f"mitto::{member.name}*"
        if member.kind is TypeKind.BUFFER_SOURCE:
            # The buffer or the view, as the call reads it.
            return f"v8::Local<v8::{member.name}>"
        if member.kind is TypeKind.CALLBACK_FUNCTION:
            # The function that a page gave, as Blink's union holds its callback function's object.
            return "v8::Local<v8::Function>"
        if member.kind is TypeKind.OBJECT:
            # The object as a page gave it, as Blink's union holds a ScriptObject.
            return "v8::Local<v8::Object>"
        if member.kind in (TypeKind.SEQUENCE, TypeKind.RECORD):
            return self.value_type(member, "a union")
        return member.name

    def sequence_capacity(self, item: IdlType, where: str) -> str:
        """The expression of the most items that Blink's Vector of a sequence of `item` holds, which an array of
        more fails with Blink's RangeError before any item converts."""
        kind = idl_type_kind(item)
        if kind is None:
            raise self._refuse(item, where, "an item")
        return f"SequenceCapacity(IdlTypeKind::{kind}, {'true' if item.nullable else 'false'})"

    def from_v8_enumeration_for_setter(
        self, idl_type: IdlType, value: str, target: str, site: Site, where: str
    ) -> list[str]:
        """The statements of an attribute's setter that convert `value` to one of the strings of the enumeration of
        `idl_type`, as bind_gen's do: a string that is none of them adds Blink's warning to the console, and the setter
        does nothing."""
        values = ", ".join(f'u"{item}"' for item in self.enumeration_values(idl_type, where))
        table = self._name("kEnumerationValues")
        return [
            f"static constexpr std::u16string_view {table}[] = {{{values}}};",
            f"std::u16string {target};",
            f'if (!FromV8EnumerationForSetter(isolate, {value}, {table}, "{idl_type.name}", &{target})) {{',
            f"  {site.fail}",
            "}",
        ]

    def trusted_members_beside_a_string(self, idl_type: IdlType) -> list[str]:
        """The trusted types with a class that a union loses beside a string (reduce()), whose objects give their data
        to the string's conversion."""
        if idl_type.kind is not TypeKind.UNION:
            return []
        members = flat_members(idl_type)
        if not any(member.kind is TypeKind.STRING for member in members):
            return []
        return [
            member.name
            for member in members
            if member.kind is TypeKind.INTERFACE
            and member.name in TRUSTED_STRING_TYPES
            and member.name in self._implemented
        ]

    def from_v8(self, idl_type: IdlType, value: str, target: str, site: Site, where: str) -> list[str]:
        """The statements that convert `value` to a new variable `target`, and leave with site.fail if that throws."""
        trusted_string = self.trusted_string(idl_type)
        if trusted_string is not None and idl_type.nullable:
            # A nullable union is null for null and undefined, as Blink's is.
            converted = self._name("trusted_string")
            return [
                f"std::optional<bindings::TrustedString> {target};",
                f"if (!{value}->IsNullOrUndefined()) {{",
                *[
                    "  " + line
                    for line in self.from_v8(
                        dataclasses.replace(idl_type, nullable=False), value, converted, site, where
                    )
                ],
                f"  {target} = std::move({converted});",
                "}",
            ]
        if trusted_string is not None:
            # Blink's union takes an object of a trusted type as that member, whose data its sink takes as it is, and
            # converts anything else to the string, with the string's extended attributes.
            string_member, names = trusted_string
            string = self._name("trusted_string")
            lines = [f"bindings::TrustedString {target};"]
            for index, name in enumerate(names):
                self.used_interfaces.add(name)
                keyword = "if" if index == 0 else "} else if"
                # Each condition's variable lives through the whole chain, so each has a name of its own.
                trusted = "trusted" if len(names) == 1 else self._name("trusted")
                lines += [
                    f"{keyword} (mitto::{name}* const {trusted} = V8{name}::ToWrappable(isolate, {value})) {{",
                    f"  {target}.value = {trusted}->Data();",
                    f"  {target}.is_trusted = true;",
                    f"  {target}.type = bindings::TrustedString::Type::{_TRUSTED_STRING_TYPE[name]};",
                ]
            return [
                *lines,
                "} else {",
                *["  " + line for line in self.from_v8(string_member, value, string, site, where)],
                f"  {target}.value = std::move({string});",
                "}",
            ]
        trusted = self.trusted_members_beside_a_string(idl_type)
        if trusted:
            # Blink's union takes an object of a trusted type as that member, which gives its data, whatever its
            # toString() says, and converts anything else to the string, with that member's extended attributes.
            unwrapped = self._name("trusted_or_value")
            lines = [f"v8::Local<v8::Value> {unwrapped} = {value};"]
            for name in trusted:
                self.used_interfaces.add(name)
                lines += [
                    f"if (mitto::{name}* const trusted = V8{name}::ToWrappable(isolate, {value})) {{",
                    f"  {unwrapped} = ToV8String(isolate, trusted->Data());",
                    "}",
                ]
            return lines + self.from_v8(self.reduce(idl_type), unwrapped, target, site, where)
        idl_type = self.reduce(idl_type)
        kind = idl_type.kind
        if not self.can_hold_a_value(idl_type):
            # Nothing can be an instance of an interface without a class, so any value but null fails to convert.
            if site.dictionary is None:
                raise self._refuse(idl_type, where, "an argument")
            fail = [f"exception_state.ThrowTypeError({site.not_of_type(idl_type.name)});", site.fail]
            if idl_type.nullable:
                return [f"if (!{value}->IsNull()) {{", *["  " + line for line in fail], "}"]
            return fail
        cpp_type = self.value_type(idl_type, where)
        if kind is TypeKind.BOOLEAN:
            return [f"const bool {target} = {value}->BooleanValue(isolate);"]
        if _is_enforce_range(idl_type) and idl_type.nullable:
            # Web IDL: null and undefined convert to null, and anything else as the type does, with its range checks,
            # as WebTransportOptions' anticipatedConcurrentIncomingUnidirectionalStreams does.
            element = cpp_type.removeprefix("std::optional<").removesuffix(">")
            return [
                f"{cpp_type} {target};",
                f"if (!{value}->IsNullOrUndefined()) {{",
                f"  {element} {target}_value;",
                f'  if (!FromV8IntegerEnforceRange(isolate, {value}, "{idl_type.name}", exception_state, '
                f"&{target}_value)) {{",
                f"    {site.fail}",
                "  }",
                f"  {target} = {target}_value;",
                "}",
            ]
        if _is_enforce_range(idl_type):
            # Web IDL's ConvertToInt() with [EnforceRange], as Blink's EnforceRange conversions do.
            return [
                f"{cpp_type} {target};",
                f'if (!FromV8IntegerEnforceRange(isolate, {value}, "{idl_type.name}", exception_state, &{target})) {{',
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.INTEGER and idl_type.nullable:
            # Web IDL: null and undefined convert to null, and anything else as the type does.
            element = cpp_type.removeprefix("std::optional<").removesuffix(">")
            return [
                f"{cpp_type} {target};",
                f"if (!{value}->IsNullOrUndefined()) {{",
                f"  {element} {target}_value;",
                f"  if (!FromV8Integer(isolate, {value}, &{target}_value)) {{",
                f"    {site.fail}",
                "  }",
                f"  {target} = {target}_value;",
                "}",
            ]
        if kind is TypeKind.INTEGER:
            function = "FromV8ClampedInteger" if "Clamp" in idl_type.extended_attributes else "FromV8Integer"
            return [
                f"{cpp_type} {target};",
                f"if (!{function}(isolate, {value}, &{target})) {{",
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.STRING and idl_type.name == "ByteString":
            if idl_type.nullable:
                raise self._refuse(idl_type, where, "a value")
            return [
                f"std::string {target};",
                f"if (!FromV8ByteString(isolate, {value}, &{target})) {{",
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.ENUMERATION:
            if idl_type.nullable:
                raise self._refuse(idl_type, where, "a value")
            values = ", ".join(f'u"{item}"' for item in self.enumeration_values(idl_type, where))
            table = self._name("kEnumerationValues")
            return [
                f"static constexpr std::u16string_view {table}[] = {{{values}}};",
                f"std::u16string {target};",
                f'if (!FromV8Enumeration(isolate, {value}, {table}, "{idl_type.name}", &{target})) {{',
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.CALLBACK_FUNCTION:
            if site.argument_index is not None or site.argument_index_expression is not None:
                message = site.not_of_type("Function")
            else:
                message = '"The given value is not a function."'
            lines = [
                f"v8::Local<v8::Function> {target};",
                f"if ({value}->IsFunction()) {{",
                f"  {target} = {value}.As<v8::Function>();",
            ]
            if idl_type.nullable:
                lines.append(f"}} else if (!{value}->IsNullOrUndefined()) {{")
            else:
                lines.append("} else {")
            lines += [f"  exception_state.ThrowTypeError({message});", f"  {site.fail}", "}"]
            return lines
        if kind is TypeKind.FROZEN_ARRAY or (kind is TypeKind.SEQUENCE and idl_type.nullable):
            # A nullable frozen array or sequence, which argument_type() allows: none for null and undefined, else a
            # sequence.
            element_type = idl_type.members[0]
            element = self._name("element")
            item = self._name("item")
            items = self._name("items")
            inner = self.from_v8(element_type, item, element, Site(fail="return false;", element=True), where)
            return [
                f"{cpp_type} {target};",
                f"if (!{value}->IsNullOrUndefined()) {{",
                f"  {declared_type(cpp_type.removeprefix('std::optional<').removesuffix('>'))} {items};",
                f"  if (!IterateSequence(isolate, {value}, exception_state, {self.sequence_capacity(element_type, where)},",
                f"                       [&](v8::Local<v8::Value> {item}) {{",
                *["        " + line for line in inner],
                f"        {items}.push_back(std::move({element}));",
                "        return true;",
                "      })) {",
                f"    {site.fail}",
                "  }",
                f"  {target} = std::move({items});",
                "}",
            ]
        if kind in (TypeKind.SEQUENCE, TypeKind.OBSERVABLE_ARRAY):
            if idl_type.nullable:
                raise self._refuse(idl_type, where, "a value")
            element_type = idl_type.members[0]
            if self._holds_no_object(element_type):
                # Any item fails to convert, with NativeValue()'s message, as an item does.
                not_of_type = Site(fail="", element=True).not_of_type(self.reduce(element_type).name)
                return [
                    f"{declared_type(cpp_type)} {target};",
                    f"if (!IterateSequence(isolate, {value}, exception_state, {self.sequence_capacity(element_type, where)},",
                    "                     [&](v8::Local<v8::Value>) {",
                    f"      exception_state.ThrowTypeError({not_of_type});",
                    "      return false;",
                    "    })) {",
                    f"  {site.fail}",
                    "}",
                ]
            element = self._name("element")
            item = self._name("item")
            inner = self.from_v8(element_type, item, element, Site(fail="return false;", element=True), where)
            return [
                f"{declared_type(cpp_type)} {target};",
                f"if (!IterateSequence(isolate, {value}, exception_state, {self.sequence_capacity(element_type, where)},",
                f"                     [&](v8::Local<v8::Value> {item}) {{",
                *["      " + line for line in inner],
                f"      {target}.push_back(std::move({element}));",
                "      return true;",
                "    })) {",
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.RECORD:
            if idl_type.nullable:
                raise self._refuse(idl_type, where, "a value")
            key = self._name("key")
            key_value = self._name("key_value")
            item = self._name("item")
            item_value = self._name("item_value")
            get_item = self._name("get_item")
            item_site = Site(fail="return false;", element=True)
            converted_key = self.from_v8(idl_type.members[0], key_value, key, item_site, where)
            converted_item = self.from_v8(idl_type.members[1], item_value, item, item_site, where)
            return [
                f"{declared_type(cpp_type)} {target};",
                f"if (!IterateRecord(isolate, {value}, exception_state, {_quote(idl_type.syntax)},",
                f"                   [&](v8::Local<v8::Value> {key_value}, RecordValueGetter {get_item}) {{",
                *["      " + line for line in converted_key],
                f"      v8::Local<v8::Value> {item_value};",
                f"      if (!{get_item}(&{item_value})) {{",
                "        return false;",
                "      }",
                *["      " + line for line in converted_item],
                f"      {target}.emplace_back(std::move({key}), std::move({item}));",
                "      return true;",
                "    })) {",
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.STRING:
            if "LegacyNullToEmptyString" in idl_type.extended_attributes:
                function = "FromV8StringNullToEmpty"
            elif idl_type.nullable:
                function = "FromV8NullableUSVString" if idl_type.name == "USVString" else "FromV8NullableString"
            else:
                function = "FromV8USVString" if idl_type.name == "USVString" else "FromV8String"
            return [
                f"{cpp_type} {target};",
                f"if (!{function}(isolate, {value}, &{target})) {{",
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.FLOATING_POINT:
            restricted = "false" if idl_type.name.startswith("unrestricted") else "true"
            name = idl_type.name.removeprefix("unrestricted ")
            convert = [
                f"double {target}_double;",
                f'if (!FromV8Double(isolate, {value}, {restricted}, "{name}", &{target}_double)) {{',
                f"  {site.fail}",
                "}",
            ]
            if idl_type.nullable:
                # Web IDL: null and undefined convert to null, and anything else as the type does.
                element = cpp_type.removeprefix("std::optional<").removesuffix(">")
                return [
                    f"{cpp_type} {target};",
                    f"if (!{value}->IsNullOrUndefined()) {{",
                    *["  " + line for line in convert],
                    f"  {target} = static_cast<{element}>({target}_double);",
                    "}",
                ]
            return [*convert, f"const {cpp_type} {target} = static_cast<{cpp_type}>({target}_double);"]
        if kind is TypeKind.ANY:
            return [f"const v8::Local<v8::Value> {target} = {value};"]
        if kind is TypeKind.BUFFER_SOURCE and idl_type.name in _VIEW_TYPES and not idl_type.nullable:
            # NativeValueTraits<NotShared<T>>: a view of the type, then neither shared nor resizable.
            return [
                f"if (!{value}->Is{idl_type.name}()) {{",
                f"  exception_state.ThrowTypeError({site.not_of_type(idl_type.name)});",
                f"  {site.fail}",
                "}",
                f"const v8::Local<v8::{idl_type.name}> {target} = {value}.As<v8::{idl_type.name}>();",
                f'if (!CheckArrayBufferViewNotShared({target}, "{idl_type.name}", exception_state)) {{',
                f"  {site.fail}",
                "}",
            ]
        if _is_byte_span(idl_type):
            # [PassAsSpan] applies to an argument alone.
            if site.argument_index is None:
                raise self._refuse(idl_type, where, "a value")
            return [
                f"ByteSpanArgument {target};",
                f"if (!FromV8ByteSpan({value}, {site.argument_index}, exception_state, &{target})) {{",
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.INTERFACE:
            check = f"!{target}"
            if idl_type.nullable:
                check += f" && !{value}->IsNullOrUndefined()"
            return [
                f"{cpp_type} const {target} = V8{idl_type.name}::ToWrappable(isolate, {value});",
                f"if ({check}) {{",
                f"  exception_state.ThrowTypeError({site.interface_not_of_type(idl_type.name)});",
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.OBJECT and idl_type.nullable:
            # NativeValueTraits<IDLNullable<IDLObject>>: empty for null or undefined, an object, or a TypeError, as
            # XPathEvaluator's evaluate() takes its inResult.
            return [
                f"v8::Local<v8::Object> {target};",
                f"if ({value}->IsObject()) {{",
                f"  {target} = {value}.As<v8::Object>();",
                f"}} else if (!{value}->IsNullOrUndefined()) {{",
                f"  exception_state.ThrowTypeError({site.interface_not_of_type('object')});",
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.OBJECT:
            # NativeValueTraits<IDLObject>: an object, or a TypeError.
            return [
                f"if (!{value}->IsObject()) {{",
                f"  exception_state.ThrowTypeError({site.interface_not_of_type('object')});",
                f"  {site.fail}",
                "}",
                f"const v8::Local<v8::Object> {target} = {value}.As<v8::Object>();",
            ]
        if kind is TypeKind.PROMISE:
            return [
                f"v8::Local<v8::Promise> {target};",
                f"if (!FromV8Promise(isolate, {value}, &{target})) {{",
                f"  {site.fail}",
                "}",
            ]
        if kind is TypeKind.CALLBACK_INTERFACE:
            lines = [
                f"v8::Local<v8::Object> {target};",
                f"if ({value}->IsObject()) {{",
                f"  {target} = {value}.As<v8::Object>();",
            ]
            if idl_type.nullable:
                lines.append(f"}} else if (!{value}->IsNullOrUndefined()) {{")
            else:
                lines.append("} else {")
            lines += [f"  exception_state.ThrowTypeError({site.not_of_type('Object')});", f"  {site.fail}", "}"]
            return lines
        if kind is TypeKind.UNION and idl_type.nullable:
            return [
                f"{cpp_type} {target};",
                f"if (!{value}->IsNullOrUndefined() &&",
                f"    !{union_converter(idl_type)}(isolate, {value}, exception_state, &{target}.emplace())) {{",
                f"  {site.fail}",
                "}",
            ]
        if kind in (TypeKind.DICTIONARY, TypeKind.UNION):
            converter = union_converter(idl_type) if kind is TypeKind.UNION else "FromV8"
            return [
                f"{cpp_type} {target};",
                f"if (!{converter}(isolate, {value}, exception_state, &{target})) {{",
                f"  {site.fail}",
                "}",
            ]
        raise self._refuse(idl_type, where, "a value")

    def default_value(self, idl_type: IdlType, literal: str, where: str) -> str:
        """The C++ expression of a default value, as the IDL file writes it."""
        if self.trusted_string(idl_type) is not None and literal.startswith('"'):
            # The string of a sink of Trusted Types, such as execCommand()'s value = "".
            return f"bindings::TrustedString{{.value = u{literal}}}"
        idl_type = self.reduce(idl_type)
        kind = idl_type.kind
        if kind is TypeKind.BOOLEAN and literal in ("true", "false"):
            return literal
        if kind is TypeKind.INTEGER and literal.lstrip("-").isdigit():
            return literal
        if kind is TypeKind.INTEGER and literal.lower().startswith("0x"):
            # A hexadecimal literal, such as PositionOptions' timeout of 0xFFFFFFFF, which C++ reads as written.
            int(literal, 16)
            return literal
        if kind is TypeKind.FLOATING_POINT:
            try:
                float(literal)
            except ValueError:
                pass
            else:
                return literal if "." in literal or "e" in literal.lower() else f"{literal}.0"
        if kind is TypeKind.ENUMERATION and literal.startswith('"'):
            return "u" + literal
        if kind is TypeKind.STRING and literal.startswith('"'):
            return literal if idl_type.name == "ByteString" else "u" + literal
        if (
            kind in (TypeKind.STRING, TypeKind.FLOATING_POINT, TypeKind.INTEGER, TypeKind.SEQUENCE)
            and idl_type.nullable
            and literal == "null"
        ):
            return "std::nullopt"
        if kind is TypeKind.UNION and idl_type.nullable and literal == "null":
            # No value, as IDBObjectStoreParameters' keyPath has by default.
            self._register_union(dataclasses.replace(idl_type, nullable=False), where)
            return "std::nullopt"
        if kind is TypeKind.DICTIONARY and literal == "{}":
            return f"{idl_type.name}()"
        if kind is TypeKind.SEQUENCE and not idl_type.nullable and literal == "[]":
            # An empty list, such as the transports of OTPCredentialRequestOptions.
            self.value_type(idl_type, where)
            return "{}"
        if kind is TypeKind.UNION and literal == "[]":
            # An empty list, such as BasePropertyIndexedKeyframe's easing.
            sequence = next((member for member in idl_type.members if member.kind is TypeKind.SEQUENCE), None)
            if sequence is not None:
                self._register_union(dataclasses.replace(idl_type, nullable=False), where)
                return f"{union_name(idl_type)}({self.value_type(sequence, where)}())"
        if kind is TypeKind.UNION and literal == "{}":
            # Web IDL: {} is the default of a union only through its dictionary.
            dictionary = next((member for member in idl_type.members if member.kind is TypeKind.DICTIONARY), None)
            if dictionary is not None:
                self._register_union(idl_type, where)
                return f"{union_name(idl_type)}({dictionary.name}())"
        if (
            kind is TypeKind.UNION
            and literal in ("true", "false")
            and any(member.kind is TypeKind.BOOLEAN for member in idl_type.members)
        ):
            # A boolean default of a union with a boolean member, such as importNode()'s options = false.
            self._register_union(idl_type, where)
            return f"{union_name(idl_type)}({literal})"
        number = next((member for member in idl_type.members if member.kind is TypeKind.FLOATING_POINT), None)
        if kind is TypeKind.UNION and number is not None and re.fullmatch(r"-?\d+(\.\d+)?", literal):
            # A number for the default of a union with a floating point member, such as EffectTiming's delay = 0.
            self._register_union(idl_type, where)
            return f"{union_name(idl_type)}({self.default_value(number, literal, where)})"
        string = next(
            (member for member in idl_type.members if member.kind in (TypeKind.STRING, TypeKind.ENUMERATION)), None
        )
        if kind is TypeKind.UNION and literal.startswith('"') and string is not None:
            # A string default of a union with a string member, such as URLSearchParams' init = "", or with an
            # enumeration, which must have it, such as SetHTMLOptions' sanitizer = "default".
            self._register_union(idl_type, where)
            if string.kind is TypeKind.ENUMERATION and literal.strip('"') not in self.enumeration_values(string, where):
                raise self._refuse(idl_type, where, f"the default {literal}")
            if string.name == "ByteString":
                return f"{union_name(idl_type)}(std::string({literal}))"
            return f"{union_name(idl_type)}(std::u16string(u{literal}))"
        if kind is TypeKind.ANY and literal == "null":
            return "v8::Null(isolate)"
        if (
            kind is TypeKind.INTERFACE
            and idl_type.nullable
            and literal == "null"
            and idl_type.name in self._implemented
        ):
            # No object, as MessageEventInit's source has by default.
            self.used_interfaces.add(idl_type.name)
            return "nullptr"
        if kind is TypeKind.CALLBACK_FUNCTION and idl_type.nullable and literal == "null":
            # Empty for null, as a nullable callback that a page gave as null converts.
            return "v8::Local<v8::Function>()"
        if kind in (TypeKind.CALLBACK_INTERFACE, TypeKind.OBJECT) and idl_type.nullable and literal == "null":
            # The same for a callback interface's object, or an object.
            return "v8::Local<v8::Object>()"
        raise UnhandledError(
            f"{where}: the C++ writer does not handle the default value {literal} of {idl_type.syntax}"
        )


def header_of(interface: str) -> str:
    """The generated header of an interface's bindings."""
    return f"mitto/bindings/v8_{file_name(interface)}.h"
