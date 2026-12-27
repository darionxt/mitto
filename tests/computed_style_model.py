"""Stand-ins for Blink's model of ComputedStyle, from core/style/computed_style_fields.py, for the tests of what the
style generator makes of it."""

from collections.abc import Sequence
from types import SimpleNamespace
from typing import Any

from style_generator.computed_style_keyword_writer import ALIASES, OTHER_ENUMS
from style_generator.computed_style_writer import LEFT_OUT, TYPES, WITHOUT_PORT
from style_generator.model import ValueKeyword


def _upper_camel_case(name: str) -> str:
    return "".join(word[:1].upper() + word[1:] for word in name.replace("-", "_").split("_"))


def field(property_name: str, type_name: str = "int", default: str = "0", **changes: Any) -> SimpleNamespace:
    """A field that is not inherited, of no bit field and with no function written by hand, but for `changes`."""
    method = _upper_camel_case(property_name)
    defaults: dict[str, Any] = {
        "name": f"{property_name.strip('-').replace('-', '_')}_",
        "field_template": "external",
        "size": None,
        "wrapper_pointer_name": None,
        "mutable": False,
        "reset_on_new_style": False,
        "custom_compare": False,
        "invalidate": [],
        "computed_style_custom_functions": [],
        "highlight_style_comes_from_originating_element": False,
        "is_inherited": False,
        "is_inherited_flag": False,
        "is_independent": False,
        "is_semi_independent_variable": False,
        "getter_method_name": method,
        "internal_getter_method_name": f"{method}Internal",
        "internal_mutable_method_name": f"Mutable{method}Internal",
        "setter_method_name": f"Set{method}",
        "internal_setter_method_name": f"Set{method}Internal",
        "resetter_method_name": f"Reset{method}",
    }
    return SimpleNamespace(
        property_name=property_name, type_name=type_name, default_value=default, **(defaults | changes)
    )


def group(
    name: str | None, fields: Sequence[SimpleNamespace], subgroups: Sequence[SimpleNamespace] = ()
) -> SimpleNamespace:
    """A group of fields, or the root if it has no name."""
    return SimpleNamespace(
        name=name,
        type_name=f"Style{_upper_camel_case(name or '')}Data",
        member_name=f"{name}_data_" if name else "data_",
        fields=list(fields),
        subgroups=list(subgroups),
        all_fields=[*(item for subgroup in subgroups for item in subgroup.all_fields), *fields],
    )


def enum(type_name: str, values: Sequence[str], set_type: str | None = None) -> SimpleNamespace:
    """An enum that Blink's generator writes."""
    return SimpleNamespace(type_name=type_name, values=list(values), set_type=set_type)


def field_of_every_type() -> list[SimpleNamespace]:
    """A field for each type and each property that the generator knows by name, as it refuses one that Blink dropped."""
    types = sorted({*TYPES, *WITHOUT_PORT})
    return [
        *(field(f"type-{index}", type_name, f"{type_name}()") for index, type_name in enumerate(types)),
        *(field(name) for name in sorted(LEFT_OUT)),
    ]


def computed_style(
    fields: Sequence[SimpleNamespace] = (),
    subgroups: Sequence[SimpleNamespace] = (),
    enums: Sequence[SimpleNamespace] = (),
) -> SimpleNamespace:
    """Blink's ComputedStyle with these fields and groups at its root, and a group of a field of every type."""
    root = group(None, fields, [*subgroups, group("every-type", field_of_every_type())])
    return SimpleNamespace(_root_group=root, _generated_enums=list(enums))


def enums_with_aliases() -> list[str]:
    """The enums of a property's keywords that the generator knows aliases of, as it refuses one that Blink dropped."""
    return sorted(ALIASES.keys() - OTHER_ENUMS.keys())


def value_keywords(*others: str) -> tuple[ValueKeyword, ...]:
    """The keywords that the generator knows by name, and `others`."""
    names = {
        *others,
        *(keyword for listed in OTHER_ENUMS.values() for keyword in listed.split()),
        *(keyword for aliases in ALIASES.values() for keyword in aliases),
    }
    return tuple(
        ValueKeyword(name, None, f"k{''.join(word.capitalize() for word in name.split('-'))}") for name in sorted(names)
    )
