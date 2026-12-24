#include "mitto/fonts/layout_tables.h"

#include <algorithm>
#include <map>
#include <string_view>
#include <utility>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "base/numerics/byte_conversions.h"
#include "base/numerics/safe_conversions.h"

namespace mitto::fonts {

namespace {

// make_font_data.py's `NO_PAIR`.
constexpr int32_t kNoPair = -(1 << 15);

// The types of OpenType's lookups.
constexpr uint32_t kSingleSubstitution = 1;
constexpr uint32_t kLigatureSubstitution = 4;
constexpr uint32_t kSubstitutionExtension = 7;
constexpr uint32_t kSinglePositioning = 1;
constexpr uint32_t kPairPositioning = 2;
constexpr uint32_t kPositioningExtension = 9;

// The flag of a lookup that passes over the marks, and their class in GDEF.
constexpr uint32_t kIgnoreMarks = 0x8;
constexpr uint32_t kMarkClass = 3;

// The bits of a value's format for a change of the advance, from left to right
// and from top to bottom.
constexpr uint32_t kXAdvance = 0x4;
constexpr uint32_t kYAdvance = 0x8;

// The most bytes of a subtable's pairs, after which its other parts stand,
// whose places have 16 bits.
constexpr size_t kMaxPairBytes = 40000;

constexpr uint32_t Tag(std::string_view text) {
  uint32_t tag = 0;
  for (const char letter : text) {
    tag = tag << 8 | static_cast<uint8_t>(letter);
  }
  return tag;
}

// The structures of make_font_data.py's functions of the same names.
struct Kerning {
  TableList scripts;
  TableList lookups;
  TableList table;
};

struct Rows {
  uint32_t starts;
  // The values that the rows' bytes are indices into, or 0 if the rows hold the
  // values themselves.
  uint32_t palette;
};

struct Pairs {
  uint32_t flag;
  TableList first;
  TableList second;
  uint32_t first_classes;
  uint32_t second_classes;
  Rows values;
  Rows second_values;
  uint32_t skips;
};

struct Substitutions {
  TableList scripts;
  TableList lookups;
};

struct SubstitutionLookup {
  uint32_t ignores_marks;
  TableList ligatures;
  TableList swaps;
};

struct LigatureSet {
  uint32_t first;
  TableList ligatures;
};

struct Ligature {
  TableList rest;
  uint32_t glyph;
};

struct Swap {
  uint32_t from;
  uint32_t to;
};

struct TaggedList {
  uint32_t tag;
  TableList list;
};

// Numbers with the first byte the highest, as OpenType has them.
class TableWriter {
 public:
  size_t size() const { return bytes_.size(); }

  void Add16(size_t value) {
    Add(base::U16ToBigEndian(base::checked_cast<uint16_t>(value)));
  }

  void AddSigned16(int32_t value) {
    Add(base::I16ToBigEndian(base::checked_cast<int16_t>(value)));
  }

  void Add32(uint32_t value) { Add(base::U32ToBigEndian(value)); }

  void Add(base::span<const uint8_t> bytes) {
    bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
  }

  // Writes how far the end is from `start` at `place`, as a number of 16 bits
  // that was added as 0.
  void PointToEnd(size_t place, size_t start = 0) {
    base::span(bytes_).subspan(place).first<2>().copy_from(base::U16ToBigEndian(
        base::checked_cast<uint16_t>(bytes_.size() - start)));
  }

  void PointToEnd32(size_t place, size_t start) {
    base::span(bytes_).subspan(place).first<4>().copy_from(base::U32ToBigEndian(
        base::checked_cast<uint32_t>(bytes_.size() - start)));
  }

  std::vector<uint8_t> Take() { return std::move(bytes_); }

 private:
  std::vector<uint8_t> bytes_;
};

using Subtable = std::vector<uint8_t>;

struct Lookup {
  uint32_t type = 0;
  uint32_t flag = 0;
  std::vector<Subtable> subtables;
};

// The lookups of a script's features, by the features' tags.
using Features = std::map<uint32_t, std::vector<uint32_t>>;

template <typename T>
std::vector<T> ReadList(const FontTable& table, TableList list) {
  std::vector<T> out;
  out.reserve(list.length);
  for (uint32_t i = 0; i < list.length; ++i) {
    out.push_back(table.At<T>(list, i));
  }
  return out;
}

std::map<uint32_t, Features> ReadScripts(const FontTable& table,
                                         TableList scripts) {
  std::map<uint32_t, Features> out;
  for (const auto& script : ReadList<TaggedList>(table, scripts)) {
    Features& features = out[script.tag];
    for (const auto& feature : ReadList<TaggedList>(table, script.list)) {
      features[feature.tag] = ReadList<uint32_t>(table, feature.list);
    }
  }
  return out;
}

// Adds a Coverage table of ranges that are in order.
void AddCoverage(TableWriter& writer, base::span<const TableRange> ranges) {
  writer.Add16(2);
  writer.Add16(ranges.size());
  uint32_t index = 0;
  for (const TableRange& range : ranges) {
    writer.Add16(range.first);
    writer.Add16(range.last);
    writer.Add16(index);
    index += range.last - range.first + 1;
  }
}

// Adds a Coverage table of glyphs that are in order.
void AddCoverage(TableWriter& writer, const std::vector<uint32_t>& glyphs) {
  std::vector<TableRange> ranges;
  for (const uint32_t glyph : glyphs) {
    if (!ranges.empty() && ranges.back().last == glyph - 1) {
      ranges.back().last = glyph;
    } else {
      ranges.push_back({glyph, glyph, 0});
    }
  }
  AddCoverage(writer, ranges);
}

// Adds a ClassDef table. A range of class 0 may be left out.
void AddClasses(TableWriter& writer, base::span<const TableRange> ranges) {
  writer.Add16(2);
  writer.Add16(ranges.size());
  for (const TableRange& range : ranges) {
    writer.Add16(range.first);
    writer.Add16(range.last);
    writer.Add16(static_cast<uint32_t>(range.value));
  }
}

// GSUB or GPOS of these scripts and lookups. Each lookup's subtables stand
// behind those of `extension`, which can point further than 64 KB.
std::vector<uint8_t> MakeTable(const std::map<uint32_t, Features>& scripts,
                               base::span<const Lookup> lookups,
                               uint32_t extension) {
  TableWriter writer;
  writer.Add16(1);
  writer.Add16(0);
  for (int i = 0; i < 3; ++i) {
    writer.Add16(0);
  }

  writer.PointToEnd(4);
  const size_t script_list = writer.size();
  writer.Add16(scripts.size());
  for (const auto& [tag, features] : scripts) {
    writer.Add32(tag);
    writer.Add16(0);
  }
  size_t place = script_list + 6;
  uint32_t feature_count = 0;
  for (const auto& [tag, features] : scripts) {
    writer.PointToEnd(place, script_list);
    place += 6;
    // A Script with nothing but a default LangSys, right after it.
    writer.Add16(4);
    writer.Add16(0);
    writer.Add16(0);
    writer.Add16(0xFFFF);
    writer.Add16(features.size());
    for (size_t i = 0; i < features.size(); ++i) {
      writer.Add16(feature_count++);
    }
  }

  writer.PointToEnd(6);
  const size_t feature_list = writer.size();
  writer.Add16(feature_count);
  for (const auto& [script, features] : scripts) {
    for (const auto& [tag, places] : features) {
      writer.Add32(tag);
      writer.Add16(0);
    }
  }
  place = feature_list + 6;
  for (const auto& [script, features] : scripts) {
    for (const auto& [tag, places] : features) {
      writer.PointToEnd(place, feature_list);
      place += 6;
      writer.Add16(0);
      writer.Add16(places.size());
      for (const uint32_t lookup : places) {
        writer.Add16(lookup);
      }
    }
  }

  writer.PointToEnd(8);
  const size_t lookup_list = writer.size();
  writer.Add16(lookups.size());
  for (size_t i = 0; i < lookups.size(); ++i) {
    writer.Add16(0);
  }
  place = lookup_list + 2;
  std::vector<size_t> extensions;
  for (const Lookup& lookup : lookups) {
    writer.PointToEnd(place, lookup_list);
    place += 2;
    const size_t start = writer.size();
    writer.Add16(extension);
    writer.Add16(lookup.flag);
    writer.Add16(lookup.subtables.size());
    for (size_t i = 0; i < lookup.subtables.size(); ++i) {
      writer.Add16(0);
    }
    for (size_t i = 0; i < lookup.subtables.size(); ++i) {
      writer.PointToEnd(start + 6 + 2 * i, start);
      extensions.push_back(writer.size());
      writer.Add16(1);
      writer.Add16(lookup.type);
      writer.Add32(0);
    }
  }
  auto next = extensions.begin();
  for (const Lookup& lookup : lookups) {
    for (const Subtable& subtable : lookup.subtables) {
      writer.PointToEnd32(*next + 4, *next);
      ++next;
      writer.Add(subtable);
    }
  }
  return writer.Take();
}

Subtable MakeSingleSubstitution(const FontTable& table, TableList swaps) {
  std::vector<uint32_t> from;
  std::vector<uint32_t> to;
  for (const Swap& swap : ReadList<Swap>(table, swaps)) {
    from.push_back(swap.from);
    to.push_back(swap.to);
  }
  TableWriter writer;
  writer.Add16(2);
  writer.Add16(0);
  writer.Add16(to.size());
  for (const uint32_t glyph : to) {
    writer.Add16(glyph);
  }
  writer.PointToEnd(2);
  AddCoverage(writer, from);
  return writer.Take();
}

Subtable MakeLigatures(const FontTable& table, TableList list) {
  const std::vector<LigatureSet> sets = ReadList<LigatureSet>(table, list);
  TableWriter writer;
  writer.Add16(1);
  writer.Add16(0);
  writer.Add16(sets.size());
  for (size_t i = 0; i < sets.size(); ++i) {
    writer.Add16(0);
  }
  std::vector<uint32_t> firsts;
  for (const LigatureSet& set : sets) {
    writer.PointToEnd(6 + 2 * firsts.size());
    firsts.push_back(set.first);
    const size_t start = writer.size();
    writer.Add16(set.ligatures.length);
    for (uint32_t i = 0; i < set.ligatures.length; ++i) {
      writer.Add16(0);
    }
    for (uint32_t i = 0; i < set.ligatures.length; ++i) {
      const auto ligature = table.At<Ligature>(set.ligatures, i);
      writer.PointToEnd(start + 2 + 2 * i, start);
      writer.Add16(ligature.glyph);
      writer.Add16(ligature.rest.length + 1);
      for (const uint16_t glyph : ReadList<uint16_t>(table, ligature.rest)) {
        writer.Add16(glyph);
      }
    }
  }
  writer.PointToEnd(2);
  AddCoverage(writer, firsts);
  return writer.Take();
}

// A lookup's pairs by the classes of their glyphs, as `Pairs` has them.
class PairClasses {
 public:
  PairClasses(const FontTable& table, const Pairs& pairs)
      : table_(table),
        pairs_(pairs),
        first_(ReadList<TableRange>(table, pairs.first)),
        second_(ReadList<TableRange>(table, pairs.second)) {}

  base::span<const TableRange> first() const { return first_; }
  base::span<const TableRange> second() const { return second_; }
  uint32_t rows() const { return pairs_.first_classes; }
  uint32_t columns() const { return pairs_.second_classes; }

  // Whether the next pair starts after the second glyph, not at it, and whether
  // a row has a pair with every second glyph then, even one of no class.
  bool skips() const { return pairs_.skips != 0; }
  bool HasEveryPair(uint32_t row) const {
    return !skips() || table_->Read<uint8_t>(pairs_.skips + row) != 0;
  }

  // The change of the first glyph's advance, `kNoPair` for a pair that is not
  // there, and that of the second one's.
  int32_t Value(uint32_t row, uint32_t column) const {
    return Find(pairs_.values, row, column, HasEveryPair(row) ? 0 : kNoPair);
  }
  int32_t SecondValue(uint32_t row, uint32_t column) const {
    return Find(pairs_.second_values, row, column, 0);
  }

 private:
  int32_t Find(Rows rows,
               uint32_t row,
               uint32_t column,
               int32_t missing) const {
    if (rows.starts == 0) {
      return missing;
    }
    const auto values = table_->Read<TableList>(
        rows.starts + row * uint32_t{sizeof(TableList)});
    if (column >= values.length) {
      return missing;
    }
    if (rows.palette == 0) {
      return table_->Read<int16_t>(values.offset + column * 2);
    }
    return table_->Read<int16_t>(
        rows.palette + table_->Read<uint8_t>(values.offset + column) * 2);
  }

  const raw_ref<const FontTable> table_;
  const Pairs pairs_;
  const std::vector<TableRange> first_;
  const std::vector<TableRange> second_;
};

// The pairs of `rows`, which have one with every second glyph, by classes.
Subtable MakeClassPairs(const PairClasses& pairs,
                        base::span<const uint32_t> rows) {
  // Class 0 of the second glyphs holds those that the lookup does not name.
  TableWriter writer;
  writer.Add16(2);
  writer.Add16(0);
  writer.Add16(kXAdvance);
  writer.Add16(pairs.skips() ? kXAdvance : 0);
  writer.Add16(0);
  writer.Add16(0);
  writer.Add16(rows.size());
  writer.Add16(pairs.columns() + 1);
  const auto add = [&](int32_t value, int32_t second_value) {
    writer.AddSigned16(value);
    if (pairs.skips()) {
      writer.AddSigned16(second_value);
    }
  };
  for (const uint32_t row : rows) {
    add(0, 0);
    for (uint32_t column = 0; column < pairs.columns(); ++column) {
      add(pairs.Value(row, column), pairs.SecondValue(row, column));
    }
  }

  std::vector<TableRange> first;
  for (const TableRange& range : pairs.first()) {
    const auto row =
        std::ranges::lower_bound(rows, static_cast<uint32_t>(range.value));
    if (row != rows.end() && *row == static_cast<uint32_t>(range.value)) {
      first.push_back(
          {range.first, range.last, static_cast<int32_t>(row - rows.begin())});
    }
  }
  writer.PointToEnd(2);
  AddCoverage(writer, first);
  writer.PointToEnd(8);
  AddClasses(writer, first);
  std::vector<TableRange> second(pairs.second().begin(), pairs.second().end());
  for (TableRange& range : second) {
    ++range.value;
  }
  writer.PointToEnd(10);
  AddClasses(writer, second);
  return writer.Take();
}

// The pairs of `rows`, which have one only with the glyphs that they name.
Subtable MakeNamedPairs(const PairClasses& pairs,
                        base::span<const uint32_t> rows) {
  std::map<uint32_t, uint32_t> firsts;
  for (const TableRange& range : pairs.first()) {
    if (std::ranges::binary_search(rows, static_cast<uint32_t>(range.value))) {
      for (uint32_t glyph = range.first; glyph <= range.last; ++glyph) {
        firsts[glyph] = static_cast<uint32_t>(range.value);
      }
    }
  }
  TableWriter writer;
  writer.Add16(1);
  writer.Add16(0);
  writer.Add16(kXAdvance);
  writer.Add16(kXAdvance);
  writer.Add16(firsts.size());
  for (size_t i = 0; i < firsts.size(); ++i) {
    writer.Add16(0);
  }
  std::vector<uint32_t> glyphs;
  for (const auto& [first, row] : firsts) {
    writer.PointToEnd(10 + 2 * glyphs.size());
    glyphs.push_back(first);
    const size_t count_place = writer.size();
    uint32_t count = 0;
    TableWriter set;
    for (const TableRange& range : pairs.second()) {
      const auto column = static_cast<uint32_t>(range.value);
      const int32_t value = pairs.Value(row, column);
      if (value == kNoPair) {
        continue;
      }
      for (uint32_t second = range.first; second <= range.last; ++second) {
        set.Add16(second);
        set.AddSigned16(value);
        set.AddSigned16(pairs.SecondValue(row, column));
        ++count;
      }
    }
    CHECK_EQ(writer.size(), count_place);
    writer.Add16(count);
    writer.Add(set.Take());
  }
  writer.PointToEnd(2);
  AddCoverage(writer, glyphs);
  return writer.Take();
}

Lookup MakePairLookup(const FontTable& table, const Pairs& numbers) {
  const PairClasses pairs(table, numbers);
  std::vector<uint32_t> with_every;
  std::vector<uint32_t> with_named;
  for (uint32_t row = 0; row < pairs.rows(); ++row) {
    (pairs.HasEveryPair(row) ? with_every : with_named).push_back(row);
  }
  Lookup lookup{.type = kPairPositioning, .flag = numbers.flag};
  const size_t row_bytes = (pairs.columns() + 1) * (pairs.skips() ? 4 : 2);
  const size_t rows_each = std::max<size_t>(1, kMaxPairBytes / row_bytes);
  base::span<const uint32_t> left = with_every;
  while (!left.empty()) {
    const auto [rows, rest] = left.split_at(std::min(rows_each, left.size()));
    lookup.subtables.push_back(MakeClassPairs(pairs, rows));
    left = rest;
  }
  if (!with_named.empty()) {
    lookup.subtables.push_back(MakeNamedPairs(pairs, with_named));
  }
  return lookup;
}

// The lookup of `halt` or `vhal`, by which full-width punctuation takes half of
// its width or height. `advance` is the bit of what it changes.
Lookup MakeHalfWidthLookup(const FontTable& table,
                           const TrimNumbers& trim,
                           uint32_t advance) {
  const std::vector<TableRange> changes =
      ReadList<TableRange>(table, trim.changes);
  TableWriter writer;
  writer.Add16(2);
  writer.Add16(0);
  writer.Add16(advance);
  const size_t count_place = writer.size();
  uint32_t count = 0;
  for (const TableRange& change : changes) {
    count += change.last - change.first + 1;
  }
  writer.Add16(count);
  for (const TableRange& change : changes) {
    for (uint32_t glyph = change.first; glyph <= change.last; ++glyph) {
      writer.AddSigned16(change.value);
    }
  }
  CHECK_EQ(writer.size(), count_place + 2 + 2 * count);
  writer.PointToEnd(2);
  AddCoverage(writer, changes);
  return {.type = kSinglePositioning, .subtables = {writer.Take()}};
}

std::vector<uint8_t> MakeGsub(const FontTable& table, const FaceNumbers& face) {
  if (face.substitutions == 0) {
    return {};
  }
  const auto numbers = table.Read<Substitutions>(face.substitutions);
  std::vector<Lookup> lookups;
  for (const auto& each :
       ReadList<SubstitutionLookup>(table, numbers.lookups)) {
    Lookup lookup{.flag = each.ignores_marks ? kIgnoreMarks : 0};
    if (each.ligatures.length != 0) {
      lookup.type = kLigatureSubstitution;
      lookup.subtables.push_back(MakeLigatures(table, each.ligatures));
    } else {
      lookup.type = kSingleSubstitution;
      if (each.swaps.length != 0) {
        lookup.subtables.push_back(MakeSingleSubstitution(table, each.swaps));
      }
    }
    lookups.push_back(std::move(lookup));
  }
  return MakeTable(ReadScripts(table, numbers.scripts), lookups,
                   kSubstitutionExtension);
}

std::vector<uint8_t> MakeGpos(const FontTable& table, const FaceNumbers& face) {
  std::map<uint32_t, Features> scripts;
  std::vector<Lookup> lookups;
  if (face.kerning != 0) {
    const auto numbers = table.Read<Kerning>(face.kerning);
    scripts = ReadScripts(table, numbers.scripts);
    for (const uint32_t pairs : ReadList<uint32_t>(table, numbers.lookups)) {
      lookups.push_back(MakePairLookup(table, table.Read<Pairs>(pairs)));
    }
  }
  const auto add_half_widths = [&](uint32_t trim, uint32_t feature,
                                   uint32_t advance) {
    if (trim == 0) {
      return;
    }
    if (scripts.empty()) {
      scripts[Tag("DFLT")] = {};
    }
    for (auto& [tag, features] : scripts) {
      features[feature] = {static_cast<uint32_t>(lookups.size())};
    }
    lookups.push_back(
        MakeHalfWidthLookup(table, table.Read<TrimNumbers>(trim), advance));
  };
  add_half_widths(face.trim, Tag("halt"), kXAdvance);
  add_half_widths(face.vertical_trim, Tag("vhal"), kYAdvance);
  // Even without any of these the table is there, as HarfBuzz would otherwise
  // place the marks by itself, for which it asks what the glyphs look like.
  return MakeTable(scripts, lookups, kPositioningExtension);
}

std::vector<uint8_t> MakeGdef(const FontTable& table, const FaceNumbers& face) {
  // Without the classes of the glyphs HarfBuzz takes those of Unicode.
  if (face.glyph_classes == 0) {
    return {};
  }
  struct Range {
    uint32_t first;
    uint32_t last;
  };
  std::vector<TableRange> marks;
  for (const Range& range : ReadList<Range>(table, face.marks)) {
    marks.push_back({range.first, range.last, kMarkClass});
  }
  TableWriter writer;
  writer.Add16(1);
  writer.Add16(0);
  writer.Add16(12);
  writer.Add16(0);
  writer.Add16(0);
  writer.Add16(0);
  AddClasses(writer, marks);
  return writer.Take();
}

std::vector<uint8_t> MakeKern(const FontTable& table, const FaceNumbers& face) {
  if (face.kerning == 0) {
    return {};
  }
  const std::vector<uint32_t> subtables =
      ReadList<uint32_t>(table, table.Read<Kerning>(face.kerning).table);
  if (subtables.empty()) {
    return {};
  }
  TableWriter writer;
  writer.Add16(0);
  writer.Add16(subtables.size());
  for (const uint32_t subtable : subtables) {
    const PairClasses pairs(table, table.Read<Pairs>(subtable));
    std::map<std::pair<uint32_t, uint32_t>, int32_t> values;
    for (const TableRange& first : pairs.first()) {
      for (const TableRange& second : pairs.second()) {
        const int32_t value = pairs.Value(static_cast<uint32_t>(first.value),
                                          static_cast<uint32_t>(second.value));
        if (value == 0) {
          continue;
        }
        for (uint32_t left = first.first; left <= first.last; ++left) {
          for (uint32_t right = second.first; right <= second.last; ++right) {
            values[{left, right}] = value;
          }
        }
      }
    }
    // Version 0, the length, and format 0 of horizontal kerning. Then the
    // number of the pairs, and three numbers to look them up with, which
    // HarfBuzz does not read.
    writer.Add16(0);
    writer.Add16(14 + 6 * values.size());
    writer.Add16(1);
    writer.Add16(values.size());
    writer.Add16(0);
    writer.Add16(0);
    writer.Add16(0);
    for (const auto& [glyphs, value] : values) {
      writer.Add16(glyphs.first);
      writer.Add16(glyphs.second);
      writer.AddSigned16(value);
    }
  }
  return writer.Take();
}

}  // namespace

std::vector<uint8_t> MakeLayoutTable(const FontTable& table,
                                     const FaceNumbers& face,
                                     uint32_t tag) {
  switch (tag) {
    case Tag("GDEF"):
      return MakeGdef(table, face);
    case Tag("GSUB"):
      return MakeGsub(table, face);
    case Tag("GPOS"):
      return MakeGpos(table, face);
    case Tag("kern"):
      return MakeKern(table, face);
    default:
      return {};
  }
}

}  // namespace mitto::fonts
