"""Blink's CSS data, read as Blink's own generators read it: its model of the properties, and the json5 files beside it.

Each json5 file declares the parameters its entries may have, and Blink's reader refuses an entry with any other. The
generator knows each file's parameters, and refuses a file that declares one it does not know, or no longer declares
one it does: a new Engine Release that changes them stops the build until someone decides what the change means for
the Runtime and updates KNOWN_PARAMETERS, and the writers that it concerns.
"""

# Upstream: third_party/blink/renderer/build/scripts/core/css/make_css_value_keywords.py

import dataclasses
import importlib
from collections.abc import Iterable, Mapping
from pathlib import Path
from typing import Any

from style_generator.errors import UnhandledError
from style_generator.shared_parsers import check_shared_parsers

__all__ = [
    "KNOWN_METADATA",
    "KNOWN_PARAMETERS",
    "AtRuleDescriptor",
    "DataFiles",
    "StyleModel",
    "ValueKeyword",
    "check_names",
    "keyword_mode",
    "read_model",
]


@dataclasses.dataclass(frozen=True)
class DataFiles:
    """The json5 files of the Engine Release that the generator reads, as GN names them."""

    css_properties: Path
    computed_style_field_aliases: Path
    runtime_enabled_features: Path
    computed_style_extra_fields: Path
    css_value_keywords: Path
    at_rule_names: Path
    media_feature_names: Path
    css_property_methods: Path
    css_group_config: Path
    css_primitive_value_units: Path


@dataclasses.dataclass(frozen=True)
class ValueKeyword:
    """A value keyword of css_value_keywords.json5.

    Attributes:
        name: the keyword, such as "inherit" or "-internal-auto-base".
        mode: the parser modes that may use it, such as "UASheet", or None for every mode.
        enum_key: the enumerator that Blink gives it, such as "kInherit" or "kNegativeInfinity".
    """

    name: str
    mode: str | None
    enum_key: str


@dataclasses.dataclass(frozen=True)
class AtRuleDescriptor:
    """A descriptor of at_rule_names.json5: a name on the left of a declaration in an at-rule, such as "src".

    Attributes:
        name: the descriptor.
        alias: another name for it, such as "font-width" for "font-stretch", or "" for none.
    """

    name: str
    alias: str


@dataclasses.dataclass(frozen=True)
class StyleModel:
    """What the writers read.

    Attributes:
        properties: Blink's CSSProperties, from core/css/css_properties.py: the longhands, the shorthands with their
            longhands and the aliases, each with its ID in Blink's order and every parameter of css_properties.json5;
            the extra fields of ComputedStyle; and `computable`, the properties that getComputedStyle() lists, in its
            order, before runtime-enabled features filter them.
        computed_style: Blink's ComputedStyleBaseWriter, from core/style/make_computed_style_base.py, made and not
            run: ComputedStyle's fields as Blink's generator lays them out, in groups from `_root_group`, with the
            enums of its keyword fields in `_generated_enums`.
        value_keywords: the value keywords, in the order of css_value_keywords.json5, which is that of CSSValueID.
        at_rule_descriptors: the descriptors of at-rules, in the order of at_rule_names.json5.
        media_features: the names of media features, in the order of media_feature_names.json5.
        unparsed_properties: the names of the properties that native/css/properties.gni leaves out, as
            their features are off.
    """

    properties: Any
    computed_style: Any
    value_keywords: tuple[ValueKeyword, ...]
    at_rule_descriptors: tuple[AtRuleDescriptor, ...]
    media_features: tuple[str, ...]
    unparsed_properties: tuple[str, ...] = ()


# The parameters that each file declares in the Engine Release. css_properties.json5's are also those of
# computed_style_extra_fields.json5, which adds its own. The writers say which of them they take; those that no writer
# names decide nothing in the Runtime yet.
KNOWN_PARAMETERS: Mapping[str, frozenset[str]] = {
    "css_properties": frozenset(
        {
            "accepts_numeric_literal",
            "affected_by_all",
            "affected_by_zoom",
            "alias_for",
            "alternative_of",
            "anchor_mode",
            "compositable",
            "computable",
            "computed_style_custom_functions",
            "computed_style_protected_functions",
            "converter",
            "default_value",
            "derived_from",
            "devtools_keywords",
            "field_group",
            "field_size",
            "field_template",
            "font",
            "getter",
            "highlight_style_comes_from_originating_element",
            "idempotent",
            "include_paths",
            "includes_currentcolor",
            "independent",
            "inherited",
            "initial",
            "interpolable",
            "invalidate",
            "is_animation_affecting",
            "is_animation_property",
            "is_background",
            "is_border",
            "is_border_radius",
            "is_descriptor",
            "is_highlight_colors",
            "is_property",
            "is_visited_highlight_colors",
            "keywords",
            "layout_dependent",
            "legacy_overlapping",
            "logical_property_group",
            "longhands",
            "name_for_methods",
            "overlapping",
            "parse_helper",
            "percentages_depend_on_used_value",
            "priority",
            "property_methods",
            "runtime_flag",
            "semi_independent_variable",
            "separator",
            "setter",
            "stored_on_extra_field",
            "style_builder_custom_functions",
            "style_builder_template",
            "style_builder_template_args",
            "supports_incremental_style",
            "surrogate_for",
            "tracks_animated_source",
            "type_name",
            "typedom_custom_ident",
            "typedom_keywords",
            "typedom_types",
            "valid_for_cue",
            "valid_for_first_letter",
            "valid_for_first_line",
            "valid_for_highlight",
            "valid_for_keyframe",
            "valid_for_marker",
            "valid_for_page_context",
            "valid_for_permission_element",
            "valid_for_permission_icon",
            "valid_for_position_try",
            "visited_property_for",
            "wrapper_pointer_name",
        }
    ),
    "computed_style_extra_fields": frozenset({"custom_compare", "mutable", "reset_on_new_style"}),
    "computed_style_field_aliases": frozenset(),
    "css_value_keywords": frozenset({"mode"}),
    "at_rule_names": frozenset({"alias"}),
    "media_feature_names": frozenset(),
    "css_property_methods": frozenset({"parameters", "return_type"}),
    "css_group_config": frozenset(),
    "css_primitive_value_units": frozenset({"unit_type"}),
}

# The metadata that a file may have, which Blink's reader refuses unless its caller names it.
KNOWN_METADATA: Mapping[str, frozenset[str]] = {
    "media_feature_names": frozenset({"export", "namespace"}),
}


def check_names(file: Path, kind: str, declared: Iterable[str], known: Iterable[str]) -> None:
    """Refuses a file that declares names of a kind, parameters or metadata, other than those the generator knows.

    Raises:
        UnhandledError: naming each name that the file declares and the generator does not know, and each that the
            generator knows and the file no longer declares.
    """
    declared_set = set(declared)
    known_set = set(known)
    problems: list[str] = []
    if unknown := sorted(declared_set - known_set):
        problems.append(f"declares {kind} that the generator does not know: {', '.join(unknown)}")
    if gone := sorted(known_set - declared_set):
        problems.append(f"no longer declares {kind} that the generator knows: {', '.join(gone)}")
    if problems:
        raise UnhandledError(
            f"{file.name} {'; '.join(problems)}. Decide what this means for the Runtime, then update "
            "KNOWN_PARAMETERS or KNOWN_METADATA in native/css/style_generator/model.py"
        )


def _blink(module: str) -> Any:
    """A module of Blink's scripts, which the caller has put on the import path, and which has no types."""
    return importlib.import_module(module)


def _load(path: Path, key: str, default_parameters: Mapping[str, Any] | None = None) -> Any:
    """Loads a json5 file with Blink's reader, and checks the parameters it declares."""
    metadata = KNOWN_METADATA.get(key, frozenset())
    try:
        loaded = _blink("json5_generator").Json5File.load_from_files(
            [str(path)],
            default_metadata=dict.fromkeys(metadata, "") or None,
            default_parameters=default_parameters,
        )
    except Exception as error:
        # Blink's reader raises a plain Exception for metadata or a parameter of an entry that it does not know.
        raise UnhandledError(f"{path.name}: {error}") from error
    own: set[str] = set(loaded.parameters) - set(default_parameters or {})
    check_names(path, "parameters", own, KNOWN_PARAMETERS[key])
    return loaded


def keyword_mode(name: str, mode: str | None) -> str | None:
    """The mode that Blink's make_css_value_keywords.py gives a keyword of css_value_keywords.json5.

    Only the user agent style sheets may use a keyword that starts with "-internal-". The file leaves that mode out, and
    Blink's script refuses one that has it written.

    Raises:
        UnhandledError: if the file writes a mode that Blink's script refuses.
    """
    internal = name.startswith("-internal-")
    if mode == "UASheet" or (internal and mode is not None):
        raise UnhandledError(f"css_value_keywords.json5 gives {name} the mode {mode}, which Blink's own script refuses")
    return "UASheet" if internal else mode


def read_model(files: DataFiles, unparsed_properties: tuple[str, ...] = ()) -> StyleModel:
    """Reads Blink's CSS data with Blink's own scripts, which the caller has put on the import path.

    Args:
        files: the data.
        unparsed_properties: StyleModel's, which no data file has.

    Raises:
        UnhandledError: if a file declares a parameter or metadata that the generator does not know, or a property of
            shared_parsers.py no longer parses as it says.
    """
    properties_file = _load(files.css_properties, "css_properties")
    _load(files.computed_style_extra_fields, "computed_style_extra_fields", properties_file.parameters)
    _load(files.computed_style_field_aliases, "computed_style_field_aliases")
    keywords = _load(files.css_value_keywords, "css_value_keywords")
    descriptors = _load(files.at_rule_names, "at_rule_names")
    media_features = _load(files.media_feature_names, "media_feature_names")
    for path, key in (
        (files.css_property_methods, "css_property_methods"),
        (files.css_group_config, "css_group_config"),
        (files.css_primitive_value_units, "css_primitive_value_units"),
    ):
        _load(path, key)
    model_files = [
        str(files.css_properties),
        str(files.computed_style_field_aliases),
        str(files.runtime_enabled_features),
        str(files.computed_style_extra_fields),
    ]
    # Blink's writer reads the files again, with the keywords and the groups' configuration, and lays the fields out
    # as it makes itself; it writes nothing until its templates run, which they never do here.
    computed_style = _blink("core.style.make_computed_style_base").ComputedStyleBaseWriter(
        [*model_files, str(files.css_value_keywords), str(files.css_group_config)], output_dir=""
    )
    enum_key = _blink("name_utilities").enum_key_for_css_keyword
    properties = _blink("core.css.css_properties").CSSProperties(model_files)
    check_shared_parsers(item for item in properties.properties_including_aliases if not item.alias_for)
    return StyleModel(
        properties=properties,
        computed_style=computed_style,
        value_keywords=tuple(
            ValueKeyword(
                name=entry["name"].original,
                mode=keyword_mode(entry["name"].original, entry["mode"]),
                enum_key=enum_key(entry["name"]),
            )
            for entry in keywords.name_dictionaries
        ),
        at_rule_descriptors=tuple(
            AtRuleDescriptor(name=entry["name"].original, alias=entry["alias"])
            for entry in descriptors.name_dictionaries
        ),
        media_features=tuple(entry["name"].original for entry in media_features.name_dictionaries),
        unparsed_properties=unparsed_properties,
    )
