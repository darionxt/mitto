// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include "mitto/css/css_grid_parsing.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_grid_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_initial_value.h"
#include "mitto/css/css_parser_idioms.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_value_list.h"

namespace mitto {

namespace {

using css_parsing_utils::AddProperty;
using css_parsing_utils::AtDelimiter;
using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeIdent;
using css_parsing_utils::ConsumeSlashIncludingWhitespace;
using css_parsing_utils::IsImplicitProperty;

using Values = CssValueList::Values;

enum class TrackListType {
  // Of grid-auto-columns and grid-auto-rows.
  kAuto,
  kTemplate,
  // Beside the strings of grid-template-areas.
  kTemplateNoRepeat,
  kTemplateSubgrid,
};

// The values of the longhands of grid-template.
struct GridTemplate {
  scoped_refptr<const CssValue> rows;
  scoped_refptr<const CssValue> columns;
  scoped_refptr<const CssValue> areas;
};

scoped_refptr<const CssIdentifierValue> Keyword(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

// Whether the stream is at the end of the value, or at its `!important`.
bool AtEndOfValue(CssTokenStream& stream) {
  return stream.AtEnd() || AtDelimiter(stream.Peek(), '!');
}

// <track-breadth>
scoped_refptr<const CssValue> ConsumeTrackBreadth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kAuto, CssValueId::kMinContent,
                       CssValueId::kMaxContent>(stream)) {
    return keyword;
  }
  const CssToken& token = stream.Peek();
  if (token.type == CssTokenType::kDimension && token.unit == CssUnit::kFlex) {
    if (token.numeric_value < 0) {
      return nullptr;
    }
    return CssNumericLiteralValue::Create(
        stream.ConsumeIncludingWhitespace().numeric_value, CssUnit::kFlex);
  }
  return css_parsing_utils::ConsumeLengthOrPercent(
      stream, context, local_context, CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ConsumeFitContent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  Values arguments;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    arguments.push_back(css_parsing_utils::ConsumeLengthOrPercent(
        stream, context, local_context, CssValueRange::kNonNegative,
        css_parsing_utils::UnitlessQuirk::kAllow));
    if (!arguments[0] || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssFunctionValue>(CssValueId::kFitContent,
                                                CssValueList::Separator::kComma,
                                                std::move(arguments));
}

bool IsFlexible(const CssValue& breadth) {
  const auto* literal = DynamicTo<CssNumericLiteralValue>(&breadth);
  return literal && literal->unit() == CssUnit::kFlex;
}

scoped_refptr<const CssValue> ConsumeMinmax(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  Values arguments;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    arguments.push_back(ConsumeTrackBreadth(stream, context, local_context));
    if (!arguments[0] || IsFlexible(*arguments[0]) ||
        !ConsumeCommaIncludingWhitespace(stream)) {
      return nullptr;
    }
    arguments.push_back(ConsumeTrackBreadth(stream, context, local_context));
    if (!arguments[1] || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssFunctionValue>(CssValueId::kMinmax,
                                                CssValueList::Separator::kComma,
                                                std::move(arguments));
}

// <track-size>
scoped_refptr<const CssValue> ConsumeTrackSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  switch (stream.Peek().FunctionId()) {
    case CssValueId::kMinmax:
      return ConsumeMinmax(stream, context, local_context);
    case CssValueId::kFitContent:
      return ConsumeFitContent(stream, context, local_context);
    default:
      return ConsumeTrackBreadth(stream, context, local_context);
  }
}

// Whether a <track-size> is a <fixed-size>, which can stand beside one that
// repeats automatically.
bool IsFixedSize(const CssValue& track_size) {
  const auto is_fixed = [](const CssValue& breadth) {
    return IsA<CssPrimitiveValue>(breadth) && !IsFlexible(breadth);
  };
  const auto* function = DynamicTo<CssFunctionValue>(&track_size);
  if (!function) {
    return is_fixed(track_size);
  }
  return function->FunctionType() == CssValueId::kMinmax &&
         std::ranges::any_of(*function, [&](const auto& breadth) {
           return is_fixed(*breadth);
         });
}

// The name of a line, which no keyword of grid-row and its kin is.
scoped_refptr<const CssCustomIdentValue> ConsumeLineName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssValueId id = stream.Peek().Id();
  if (id == CssValueId::kAuto || id == CssValueId::kSpan) {
    return nullptr;
  }
  return css_parsing_utils::ConsumeCustomIdent(stream, context, local_context);
}

// Consumes <line-names> and adds the names to `names`. Returns false, with the
// stream where it was, if there is no such block.
bool ConsumeLineNames(CssTokenStream& stream,
                      const CssParserContext& context,
                      CssParserLocalContext& local_context,
                      Values& names) {
  if (stream.Peek().type != CssTokenType::kLeftBracket) {
    return false;
  }
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    while (scoped_refptr<const CssCustomIdentValue> name =
               ConsumeLineName(stream, context, local_context)) {
      names.push_back(std::move(name));
    }
    if (!guard.Release()) {
      return false;
    }
  }
  stream.ConsumeWhitespace();
  return true;
}

// The same, which adds them to `values` as one, if there are any or `values`
// are a subgrid's, which count each block.
bool AppendLineNames(CssTokenStream& stream,
                     const CssParserContext& context,
                     CssParserLocalContext& local_context,
                     bool is_subgrid,
                     Values& values) {
  Values names;
  if (!ConsumeLineNames(stream, context, local_context, names) ||
      (names.empty() && !is_subgrid)) {
    return false;
  }
  values.push_back(
      base::MakeRefCounted<CssGridLineNamesValue>(std::move(names)));
  return true;
}

// repeat(), or null with the stream anywhere. Takes back
// `all_tracks_are_fixed` if one of its tracks is not.
scoped_refptr<const CssValue> ConsumeTrackRepeat(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    bool is_subgrid,
    bool& is_auto_repeat,
    bool& all_tracks_are_fixed) {
  DCHECK_EQ(stream.Peek().type, CssTokenType::kFunction);
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kRepeat, local_context);
  CssTokenStream::BlockGuard guard(stream);
  stream.ConsumeWhitespace();

  // <name-repeat> has no auto-fit.
  const scoped_refptr<const CssIdentifierValue> auto_repeat =
      is_subgrid
          ? ConsumeIdent<CssValueId::kAutoFill>(stream)
          : ConsumeIdent<CssValueId::kAutoFill, CssValueId::kAutoFit>(stream);
  is_auto_repeat = auto_repeat != nullptr;
  scoped_refptr<const CssPrimitiveValue> repetitions;
  if (!auto_repeat) {
    repetitions = css_parsing_utils::ConsumePositiveInteger(stream, context,
                                                            local_context);
    if (!repetitions) {
      return nullptr;
    }
  }
  if (!ConsumeCommaIncludingWhitespace(stream)) {
    return nullptr;
  }

  Values values;
  size_t name_count =
      AppendLineNames(stream, context, local_context, is_subgrid, values) ? 1
                                                                          : 0;
  size_t track_count = 0;
  while (!stream.AtEnd()) {
    if (is_subgrid) {
      if (name_count == 0 || !AppendLineNames(stream, context, local_context,
                                              is_subgrid, values)) {
        return nullptr;
      }
      ++name_count;
      continue;
    }
    scoped_refptr<const CssValue> size =
        ConsumeTrackSize(stream, context, local_context);
    if (!size) {
      return nullptr;
    }
    all_tracks_are_fixed = all_tracks_are_fixed && IsFixedSize(*size);
    values.push_back(std::move(size));
    ++track_count;
    AppendLineNames(stream, context, local_context, is_subgrid, values);
  }
  const size_t count = is_subgrid ? name_count : track_count;
  if (count == 0) {
    return nullptr;
  }
  if (auto_repeat) {
    return base::MakeRefCounted<CssGridAutoRepeatValue>(auto_repeat->value_id(),
                                                        std::move(values));
  }
  return base::MakeRefCounted<CssGridIntegerRepeatValue>(
      std::move(repetitions), kGridMaxTracks / count, std::move(values));
}

// A list of tracks, or of a subgrid's names, up to the end of the value or a
// delimiter. Null with the stream anywhere.
scoped_refptr<const CssValue> ConsumeTrackList(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    TrackListType type) {
  const bool allow_names = type != TrackListType::kAuto;
  if (!allow_names && stream.Peek().type == CssTokenType::kLeftBracket) {
    return nullptr;
  }
  const bool is_subgrid = type == TrackListType::kTemplateSubgrid;
  Values values;
  if (is_subgrid) {
    values.push_back(ConsumeIdent<CssValueId::kSubgrid>(stream));
    if (!values[0]) {
      return nullptr;
    }
  }
  AppendLineNames(stream, context, local_context, is_subgrid, values);

  const bool allow_repeat = is_subgrid || type == TrackListType::kTemplate;
  bool seen_auto_repeat = false;
  bool all_tracks_are_fixed = true;
  const auto at_end = [&stream] {
    return stream.AtEnd() || stream.Peek().type == CssTokenType::kDelimiter;
  };
  do {
    if (stream.Peek().FunctionId() == CssValueId::kRepeat) {
      bool is_auto_repeat = false;
      scoped_refptr<const CssValue> repeat =
          allow_repeat
              ? ConsumeTrackRepeat(stream, context, local_context, is_subgrid,
                                   is_auto_repeat, all_tracks_are_fixed)
              : nullptr;
      if (!repeat) {
        return nullptr;
      }
      stream.ConsumeWhitespace();
      values.push_back(std::move(repeat));
      if (is_auto_repeat && seen_auto_repeat) {
        return nullptr;
      }
      seen_auto_repeat = seen_auto_repeat || is_auto_repeat;
    } else if (scoped_refptr<const CssValue> size =
                   ConsumeTrackSize(stream, context, local_context)) {
      if (is_subgrid) {
        return nullptr;
      }
      all_tracks_are_fixed = all_tracks_are_fixed && IsFixedSize(*size);
      values.push_back(std::move(size));
    } else if (!is_subgrid) {
      return nullptr;
    }
    if (seen_auto_repeat && !all_tracks_are_fixed) {
      return nullptr;
    }
    if (!allow_names && stream.Peek().type == CssTokenType::kLeftBracket) {
      return nullptr;
    }
    const bool has_names =
        AppendLineNames(stream, context, local_context, is_subgrid, values);
    if (is_subgrid && !has_names &&
        stream.Peek().FunctionId() != CssValueId::kRepeat && !at_end()) {
      return nullptr;
    }
  } while (!at_end());
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

}  // namespace

namespace css_parsing_utils {

scoped_refptr<const CssValue> ConsumeGridTemplatesRowsOrColumns(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> none =
          ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  return ConsumeTrackList(stream, context, local_context,
                          stream.Peek().Id() == CssValueId::kSubgrid
                              ? TrackListType::kTemplateSubgrid
                              : TrackListType::kTemplate);
}

}  // namespace css_parsing_utils

namespace {

using css_parsing_utils::ConsumeGridTemplatesRowsOrColumns;

// The names of a row's cells, with "." for any number of dots together. Empty
// if a character is in none.
std::vector<std::u16string_view> AreaNamesOfRow(std::u16string_view row) {
  std::vector<std::u16string_view> names;
  size_t i = 0;
  while (i < row.size()) {
    if (IsCssSpace(row[i])) {
      ++i;
      continue;
    }
    const size_t start = i;
    if (row[i] == '.') {
      while (i < row.size() && row[i] == '.') {
        ++i;
      }
      names.push_back(row.substr(start, 1));
      continue;
    }
    while (i < row.size() && IsNameCodePoint(row[i])) {
      ++i;
    }
    if (i == start) {
      return {};
    }
    names.push_back(row.substr(start, i - start));
  }
  return names;
}

// The areas that the strings of grid-template-areas tell.
class AreaParser {
 public:
  // Takes the next row's string. Returns false if the value is not valid.
  bool ParseRow(std::u16string_view row) {
    const std::vector<std::u16string_view> names = AreaNamesOfRow(row);
    if (names.empty() || (row_count_ > 0 && names.size() != column_count_)) {
      return false;
    }
    column_count_ = names.size();
    size_t column = 0;
    while (column < names.size()) {
      const std::u16string_view name = names[column];
      const size_t start = column++;
      if (name == u".") {
        continue;
      }
      while (column < names.size() && names[column] == name) {
        ++column;
      }
      const auto area = areas_.find(name);
      if (area == areas_.end()) {
        areas_.emplace(
            name, CssGridArea{
                      .rows = CssGridSpan::Clamped(row_count_, row_count_ + 1),
                      .columns = CssGridSpan::Clamped(start, column)});
        continue;
      }
      // Only a rectangle is an area, and one that goes past the limit of tracks
      // in its first row fits none after it.
      if (area->second.rows.end != row_count_ ||
          area->second.columns != CssGridSpan{start, column}) {
        return false;
      }
      area->second.rows =
          CssGridSpan::Clamped(area->second.rows.start, row_count_ + 1);
    }
    ++row_count_;
    return true;
  }

  // Null if there was no row.
  scoped_refptr<const CssValue> Finish() && {
    return row_count_ > 0 ? base::MakeRefCounted<CssGridTemplateAreasValue>(
                                std::move(areas_), row_count_, column_count_)
                          : nullptr;
  }

 private:
  CssNamedGridAreaMap areas_;
  size_t row_count_ = 0;
  size_t column_count_ = 0;
};

// [ <line-names>? <string> <track-size>? <line-names>? ]+
// [ / <explicit-track-list> ]?
// Nullopt with the stream anywhere.
std::optional<GridTemplate> ConsumeTemplateWithAreas(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  AreaParser area_parser;
  Values rows;
  // The names after one row and those before the next are the same line's.
  Values names;
  const auto append_names = [&] {
    if (!names.empty()) {
      rows.push_back(base::MakeRefCounted<CssGridLineNamesValue>(
          std::exchange(names, {})));
    }
  };
  do {
    ConsumeLineNames(stream, context, local_context, names);
    append_names();
    if (stream.Peek().type != CssTokenType::kString ||
        !area_parser.ParseRow(stream.ConsumeIncludingWhitespace().value)) {
      return std::nullopt;
    }
    scoped_refptr<const CssValue> size =
        ConsumeTrackSize(stream, context, local_context);
    rows.push_back(size ? std::move(size) : Keyword(CssValueId::kAuto));
    ConsumeLineNames(stream, context, local_context, names);
  } while (!AtEndOfValue(stream) && !AtDelimiter(stream.Peek(), '/'));
  append_names();

  scoped_refptr<const CssValue> columns = Keyword(CssValueId::kNone);
  if (ConsumeSlashIncludingWhitespace(stream)) {
    columns = ConsumeTrackList(stream, context, local_context,
                               TrackListType::kTemplateNoRepeat);
    if (!columns || !AtEndOfValue(stream)) {
      return std::nullopt;
    }
  }
  return GridTemplate{.rows = base::MakeRefCounted<CssValueList>(
                          CssValueList::Separator::kSpace, std::move(rows)),
                      .columns = std::move(columns),
                      .areas = std::move(area_parser).Finish()};
}

// The value of grid-template. Nullopt with the stream anywhere.
std::optional<GridTemplate> ConsumeTemplate(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  // <grid-template-rows> / <grid-template-columns>
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  local_context.SetUnresolvedProperty(
      CssPropertyName(CssPropertyId::kGridTemplateRows));
  if (scoped_refptr<const CssValue> rows =
          ConsumeGridTemplatesRowsOrColumns(stream, context, local_context);
      rows && ConsumeSlashIncludingWhitespace(stream)) {
    local_context.SetUnresolvedProperty(
        CssPropertyName(CssPropertyId::kGridTemplateColumns));
    if (scoped_refptr<const CssValue> columns =
            ConsumeGridTemplatesRowsOrColumns(stream, context, local_context)) {
      return GridTemplate{.rows = std::move(rows),
                          .columns = std::move(columns),
                          .areas = Keyword(CssValueId::kNone)};
    }
  }
  stream.Restore(state);

  if (std::optional<GridTemplate> result =
          ConsumeTemplateWithAreas(stream, context, local_context)) {
    return result;
  }
  stream.Restore(state);

  if (scoped_refptr<const CssValue> none =
          ConsumeIdent<CssValueId::kNone>(stream)) {
    return GridTemplate{.rows = none, .columns = none, .areas = none};
  }
  return std::nullopt;
}

// [ auto-flow && dense? ], as the value of grid-auto-flow with `direction`, or
// null with the stream anywhere.
scoped_refptr<const CssValue> ConsumeImplicitAutoFlow(CssTokenStream& stream,
                                                      CssValueId direction) {
  scoped_refptr<const CssValue> dense =
      ConsumeIdent<CssValueId::kDense>(stream);
  if (!ConsumeIdent<CssValueId::kAutoFlow>(stream)) {
    return nullptr;
  }
  if (!dense) {
    dense = ConsumeIdent<CssValueId::kDense>(stream);
  }
  Values values;
  if (direction == CssValueId::kColumn || !dense) {
    values.push_back(Keyword(direction));
  }
  if (dense) {
    values.push_back(std::move(dense));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

// Parses <integer> && <custom-ident>? in any order, and leaves each null that
// is not there.
void ConsumeNumberAndName(CssTokenStream& stream,
                          const CssParserContext& context,
                          CssParserLocalContext& local_context,
                          CssValueRange range,
                          scoped_refptr<const CssPrimitiveValue>& number,
                          scoped_refptr<const CssCustomIdentValue>& name) {
  do {
    if (!number && (number = css_parsing_utils::ConsumeInteger(
                        stream, context, local_context, range))) {
      continue;
    }
    if (!name && (name = ConsumeLineName(stream, context, local_context))) {
      continue;
    }
    break;
  } while (!stream.AtEnd());
}

}  // namespace

namespace css_parsing_utils {

scoped_refptr<const CssValue> ConsumeGridLine(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kAuto>(stream)) {
    return keyword;
  }
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  {
    scoped_refptr<const CssValue> span =
        ConsumeIdent<CssValueId::kSpan>(stream);
    scoped_refptr<const CssPrimitiveValue> count;
    scoped_refptr<const CssCustomIdentValue> name;
    ConsumeNumberAndName(stream, context, local_context,
                         CssValueRange::kPositiveInteger, count, name);
    if (!span) {
      span = ConsumeIdent<CssValueId::kSpan>(stream);
    }
    if (span) {
      if (!count && !name) {
        stream.Restore(state);
        return nullptr;
      }
      Values values = {std::move(span)};
      // A count of 1 says nothing beside a name.
      if (count && (!name || count->GetValueIfKnown() != 1.0)) {
        values.push_back(std::move(count));
      }
      if (name) {
        values.push_back(std::move(name));
      }
      return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                                std::move(values));
    }
  }
  stream.Restore(state);

  scoped_refptr<const CssPrimitiveValue> line;
  scoped_refptr<const CssCustomIdentValue> name;
  ConsumeNumberAndName(stream, context, local_context, CssValueRange::kInteger,
                       line, name);
  if (!line) {
    if (!name) {
      stream.Restore(state);
    }
    return name;
  }
  if (line->GetValueIfKnown() == 0.0) {
    stream.Restore(state);
    return nullptr;
  }
  Values values = {std::move(line)};
  if (name) {
    values.push_back(std::move(name));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

}  // namespace css_parsing_utils

namespace {

using css_parsing_utils::ConsumeGridLine;

// What a line is that a shorthand leaves out, after the one before it.
scoped_refptr<const CssValue> OppositeLine(
    const scoped_refptr<const CssValue>& line) {
  return IsA<CssCustomIdentValue>(*line) ? line : Keyword(CssValueId::kAuto);
}

// grid-row or grid-column, of which `start` and `end` are the longhands.
bool ConsumeItemPosition(CssPropertyId shorthand,
                         CssPropertyId start,
                         CssPropertyId end,
                         bool important,
                         CssTokenStream& stream,
                         const CssParserContext& context,
                         CssParserLocalContext& local_context,
                         std::vector<CssPropertyValue>& properties) {
  scoped_refptr<const CssValue> start_line =
      ConsumeGridLine(stream, context, local_context);
  if (!start_line) {
    return false;
  }
  scoped_refptr<const CssValue> end_line =
      ConsumeSlashIncludingWhitespace(stream)
          ? ConsumeGridLine(stream, context, local_context)
          : OppositeLine(start_line);
  if (!end_line) {
    return false;
  }
  AddProperty(start, shorthand, std::move(start_line), important,
              IsImplicitProperty::kNotImplicit, properties);
  AddProperty(end, shorthand, std::move(end_line), important,
              IsImplicitProperty::kNotImplicit, properties);
  return true;
}

}  // namespace

namespace css_property_parsers {

bool ParseGrid(bool important,
               CssTokenStream& stream,
               const CssParserContext& context,
               CssParserLocalContext& local_context,
               std::vector<CssPropertyValue>& properties) {
  const auto add = [&](CssPropertyId property,
                       scoped_refptr<const CssValue> value,
                       IsImplicitProperty implicit) {
    AddProperty(property, CssPropertyId::kGrid, std::move(value), important,
                implicit, properties);
  };
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  std::optional<GridTemplate> grid_template =
      ConsumeTemplate(stream, context, local_context);
  stream.ConsumeWhitespace();
  if (grid_template && AtEndOfValue(stream)) {
    add(CssPropertyId::kGridTemplateRows, std::move(grid_template->rows),
        IsImplicitProperty::kNotImplicit);
    add(CssPropertyId::kGridTemplateColumns, std::move(grid_template->columns),
        IsImplicitProperty::kNotImplicit);
    add(CssPropertyId::kGridTemplateAreas, std::move(grid_template->areas),
        IsImplicitProperty::kNotImplicit);
    for (const CssPropertyId property :
         {CssPropertyId::kGridAutoFlow, CssPropertyId::kGridAutoColumns,
          CssPropertyId::kGridAutoRows}) {
      add(property, InitialCssValue(property), IsImplicitProperty::kImplicit);
    }
    return true;
  }
  stream.Restore(state);

  scoped_refptr<const CssValue> rows = Keyword(CssValueId::kNone);
  scoped_refptr<const CssValue> columns = Keyword(CssValueId::kNone);
  scoped_refptr<const CssValue> auto_flow;
  scoped_refptr<const CssValue> auto_columns =
      InitialCssValue(CssPropertyId::kGridAutoColumns);
  scoped_refptr<const CssValue> auto_rows =
      InitialCssValue(CssPropertyId::kGridAutoRows);
  const CssValueId id = stream.Peek().Id();
  if (id == CssValueId::kDense || id == CssValueId::kAutoFlow) {
    // [ auto-flow && dense? ] <grid-auto-rows>? / <grid-template-columns>
    auto_flow = ConsumeImplicitAutoFlow(stream, CssValueId::kRow);
    if (!auto_flow) {
      return false;
    }
    if (!ConsumeSlashIncludingWhitespace(stream)) {
      auto_rows = ConsumeTrackList(stream, context, local_context,
                                   TrackListType::kAuto);
      if (!auto_rows || !ConsumeSlashIncludingWhitespace(stream)) {
        return false;
      }
    }
    columns = ConsumeGridTemplatesRowsOrColumns(stream, context, local_context);
    if (!columns) {
      return false;
    }
  } else {
    // <grid-template-rows> / [ auto-flow && dense? ] <grid-auto-columns>?
    rows = ConsumeGridTemplatesRowsOrColumns(stream, context, local_context);
    if (!rows || !ConsumeSlashIncludingWhitespace(stream)) {
      return false;
    }
    auto_flow = ConsumeImplicitAutoFlow(stream, CssValueId::kColumn);
    if (!auto_flow) {
      return false;
    }
    if (scoped_refptr<const CssValue> tracks = ConsumeTrackList(
            stream, context, local_context, TrackListType::kAuto)) {
      auto_columns = std::move(tracks);
    }
  }
  add(CssPropertyId::kGridTemplateColumns, std::move(columns),
      IsImplicitProperty::kNotImplicit);
  add(CssPropertyId::kGridTemplateRows, std::move(rows),
      IsImplicitProperty::kNotImplicit);
  add(CssPropertyId::kGridTemplateAreas,
      InitialCssValue(CssPropertyId::kGridTemplateAreas),
      IsImplicitProperty::kNotImplicit);
  add(CssPropertyId::kGridAutoFlow, std::move(auto_flow),
      IsImplicitProperty::kImplicit);
  add(CssPropertyId::kGridAutoColumns, std::move(auto_columns),
      IsImplicitProperty::kImplicit);
  add(CssPropertyId::kGridAutoRows, std::move(auto_rows),
      IsImplicitProperty::kImplicit);
  return true;
}

bool ParseGridArea(bool important,
                   CssTokenStream& stream,
                   const CssParserContext& context,
                   CssParserLocalContext& local_context,
                   std::vector<CssPropertyValue>& properties) {
  // The starts of the row and the column, and then their ends.
  Values lines;
  do {
    lines.push_back(ConsumeGridLine(stream, context, local_context));
    if (!lines.back()) {
      return false;
    }
  } while (lines.size() < 4 && ConsumeSlashIncludingWhitespace(stream));
  while (lines.size() < 4) {
    // The column's start and the row's end go by the row's start, and the
    // column's end by the column's start.
    lines.push_back(OppositeLine(lines[lines.size() == 3 ? 1 : 0]));
  }
  constexpr auto kLonghands = std::to_array(
      {CssPropertyId::kGridRowStart, CssPropertyId::kGridColumnStart,
       CssPropertyId::kGridRowEnd, CssPropertyId::kGridColumnEnd});
  for (size_t i = 0; i < lines.size(); ++i) {
    AddProperty(kLonghands[i], CssPropertyId::kGridArea, std::move(lines[i]),
                important, IsImplicitProperty::kNotImplicit, properties);
  }
  return true;
}

scoped_refptr<const CssValue> ParseGridAutoColumns(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeTrackList(stream, context, local_context, TrackListType::kAuto);
}

scoped_refptr<const CssValue> ParseGridAutoFlow(CssTokenStream& stream,
                                                const CssParserContext&,
                                                CssParserLocalContext&) {
  scoped_refptr<const CssIdentifierValue> direction =
      ConsumeIdent<CssValueId::kRow, CssValueId::kColumn>(stream);
  scoped_refptr<const CssIdentifierValue> dense =
      ConsumeIdent<CssValueId::kDense>(stream);
  if (!direction) {
    direction = ConsumeIdent<CssValueId::kRow, CssValueId::kColumn>(stream);
    if (!direction && !dense) {
      return nullptr;
    }
  }
  Values values;
  if (direction && (direction->value_id() == CssValueId::kColumn || !dense)) {
    values.push_back(std::move(direction));
  }
  if (dense) {
    values.push_back(std::move(dense));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

scoped_refptr<const CssValue> ParseGridAutoRows(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeTrackList(stream, context, local_context, TrackListType::kAuto);
}

bool ParseGridColumn(bool important,
                     CssTokenStream& stream,
                     const CssParserContext& context,
                     CssParserLocalContext& local_context,
                     std::vector<CssPropertyValue>& properties) {
  return ConsumeItemPosition(CssPropertyId::kGridColumn,
                             CssPropertyId::kGridColumnStart,
                             CssPropertyId::kGridColumnEnd, important, stream,
                             context, local_context, properties);
}

bool ParseGridRow(bool important,
                  CssTokenStream& stream,
                  const CssParserContext& context,
                  CssParserLocalContext& local_context,
                  std::vector<CssPropertyValue>& properties) {
  return ConsumeItemPosition(CssPropertyId::kGridRow,
                             CssPropertyId::kGridRowStart,
                             CssPropertyId::kGridRowEnd, important, stream,
                             context, local_context, properties);
}

bool ParseGridTemplate(bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  std::optional<GridTemplate> value =
      ConsumeTemplate(stream, context, local_context);
  if (!value) {
    return false;
  }
  AddProperty(CssPropertyId::kGridTemplateRows, CssPropertyId::kGridTemplate,
              std::move(value->rows), important,
              IsImplicitProperty::kNotImplicit, properties);
  AddProperty(CssPropertyId::kGridTemplateColumns, CssPropertyId::kGridTemplate,
              std::move(value->columns), important,
              IsImplicitProperty::kNotImplicit, properties);
  AddProperty(CssPropertyId::kGridTemplateAreas, CssPropertyId::kGridTemplate,
              std::move(value->areas), important,
              IsImplicitProperty::kNotImplicit, properties);
  return true;
}

scoped_refptr<const CssValue> ParseGridTemplateAreas(CssTokenStream& stream,
                                                     const CssParserContext&,
                                                     CssParserLocalContext&) {
  if (scoped_refptr<const CssValue> none =
          ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  AreaParser parser;
  while (stream.Peek().type == CssTokenType::kString) {
    if (!parser.ParseRow(stream.ConsumeIncludingWhitespace().value)) {
      return nullptr;
    }
  }
  return std::move(parser).Finish();
}

}  // namespace css_property_parsers

}  // namespace mitto
