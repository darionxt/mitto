"""A listing of what the generator reads of Blink's CSS data, one item a line, for review.

The release routine compares the listing of the old Engine Release with the new one's, as it compares the bindings'
listing, so that the run's pull request shows which properties, value keywords, descriptors and media features a page
gains or loses, in which order, and which features they are behind, and how ComputedStyle's fields change.
"""

from typing import Any

from style_generator.model import StyleModel

__all__ = ["OUTPUTS", "describe_field", "describe_property", "write"]

OUTPUTS: tuple[str, ...] = ("css_properties_listing.txt",)


def _name(property_or_name: Any) -> str:
    """The name of a property that Blink's model gives either as a property or by its name."""
    return property_or_name if isinstance(property_or_name, str) else property_or_name.name.original


def describe_property(property_: Any) -> str:
    """One line for a property of Blink's model: its name, what it is, and the flags that decide what a page sees."""
    if property_.alias_for:
        parts = [f"alias of {_name(property_.alias_for)}"]
    elif property_.longhands:
        parts = [f"shorthand of {' '.join(_name(longhand) for longhand in property_.longhands)}"]
    else:
        parts = ["longhand"]
        if property_.inherited:
            parts.append("inherited")
    if not property_.is_property:
        parts.append("descriptor only")
    elif property_.is_descriptor:
        parts.append("descriptor too")
    if property_.alternative_of:
        parts.append(f"alternative of {_name(property_.alternative_of)}")
    if property_.surrogate_for:
        parts.append(f"surrogate for {_name(property_.surrogate_for)}")
    if property_.visited_property_for:
        parts.append(f"visited of {_name(property_.visited_property_for)}")
    if property_.logical_property_group:
        group = property_.logical_property_group
        parts.append(f"logical group {group['name']}{' resolver' if group.get('is_logical') else ''}")
    if property_.runtime_flag:
        parts.append(f"behind {property_.runtime_flag}")
    return f"{property_.name.original}: {', '.join(parts)}"


def describe_field(field: Any) -> str:
    """One line for a field of ComputedStyle in Blink's model: its name, its template and how it inherits."""
    parts = [field.field_template]
    # Blink's flags of inheritance, which it makes for independent properties, have no property of their own.
    for flag, text in (
        ("is_inherited", "inherited"),
        ("is_independent", "independent"),
        ("is_extra_field", "extra field"),
    ):
        if getattr(field, flag, False):
            parts.append(text)
    return f"{field.name}: {', '.join(parts)}"


def _field_lines(group: Any, path: str) -> list[str]:
    """The fields of a group of Blink's ComputedStyle and of its subgroups, each after the path of its group."""
    path = f"{path}/{group.name}" if group.name else path
    lines = [f"{path or '/'} {describe_field(field)}" for field in group.fields]
    for subgroup in group.subgroups:
        lines += _field_lines(subgroup, path)
    return lines


def _lines(model: StyleModel) -> list[str]:
    lines = ["# Properties and aliases, in the order of their IDs"]
    lines += [describe_property(property_) for property_ in model.properties.properties_including_aliases]
    lines.append("# getComputedStyle(), in its order")
    lines += [
        property_.name.original + (f": behind {property_.runtime_flag}" if property_.runtime_flag else "")
        for property_ in model.properties.computable
    ]
    lines.append("# ComputedStyle's fields, by group")
    lines += _field_lines(model.computed_style._root_group, "")
    lines.append("# Value keywords, in the order of their IDs")
    lines += [keyword.name + (f": {keyword.mode}" if keyword.mode else "") for keyword in model.value_keywords]
    lines.append("# Descriptors of at-rules")
    for descriptor in model.at_rule_descriptors:
        lines.append(descriptor.name)
        if descriptor.alias:
            lines.append(f"{descriptor.alias}: alias of {descriptor.name}")
    lines.append("# Media features")
    lines += list(model.media_features)
    return lines


def write(model: StyleModel) -> dict[str, str]:
    """The listing, by its file name."""
    return {OUTPUTS[0]: "\n".join(_lines(model)) + "\n"}
