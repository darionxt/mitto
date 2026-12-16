#include "mitto/fonts/font_face.h"

#include <algorithm>
#include <utility>

#include "base/containers/span.h"

namespace mitto::fonts {

namespace {

// make_font_data.py's `NONE` and `NO_PAIR`.
constexpr uint32_t kNone = ~0u;
constexpr int32_t kNoPair = -(1 << 15);

// The bit of a lookup's flag that has it pass over the marks.
constexpr uint32_t kIgnoreMarks = 0x8;

// Where a symbol font has its characters, beside those of ASCII.
constexpr uint32_t kSymbolArea = 0xF000;
constexpr uint32_t kLastOfSymbolArea = 0xF0FF;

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
  Rows values;
  Rows second_values;
  uint32_t skips;
};

struct ClassRange {
  uint32_t first;
  uint32_t last;
  uint32_t index;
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
  int32_t advance;
  Glyph glyph;
};

struct Swap {
  Glyph from;
  int32_t advance;
  Glyph glyph;
};

struct Trim {
  uint32_t is_contextual;
  TableList ink;
  TableList changes;
};

struct InkOfCharacter {
  uint32_t character;
  FontFace::Ink ink;
};

uint32_t TagOf(std::string_view text) {
  uint32_t tag = 0;
  for (const char letter : text) {
    tag = tag << 8 | static_cast<uint8_t>(letter);
  }
  return tag;
}

std::optional<uint32_t> FindClass(const FontTable& table,
                                  TableList ranges,
                                  Glyph glyph) {
  const std::optional<ClassRange> found = FindLastNotAfter<ClassRange>(
      table, ranges,
      [glyph](const auto& range) { return range.first > glyph; });
  if (!found || glyph > found->last) {
    return std::nullopt;
  }
  return found->index;
}

// The value of a row at a column, or `missing` beyond the row's end.
int32_t FindValue(const FontTable& table,
                  Rows rows,
                  uint32_t row,
                  uint32_t column,
                  int32_t missing) {
  if (rows.starts == 0) {
    return missing;
  }
  const TableList values =
      table.Read<TableList>(rows.starts + row * uint32_t{sizeof(TableList)});
  if (column >= values.length) {
    return missing;
  }
  if (rows.palette == 0) {
    return table.Read<int16_t>(values.offset + column * 2);
  }
  return table.Read<int16_t>(rows.palette +
                             table.Read<uint8_t>(values.offset + column) * 2);
}

// The place of the next glyph of `run` from `index` on that a lookup of kerning
// sees.
size_t SkipForKerning(const std::vector<RunGlyph>& run,
                      size_t index,
                      bool ignore_marks) {
  while (index < run.size() &&
         (run[index].is_hidden || (ignore_marks && run[index].is_mark))) {
    ++index;
  }
  return index;
}

// The places of the glyphs that `ligature` takes after the one at `first`, or
// an empty list if they are not there.
std::vector<size_t> FindLigature(const FontTable& table,
                                 const Ligature& ligature,
                                 const std::vector<RunGlyph>& run,
                                 size_t first,
                                 bool ignore_marks) {
  std::vector<size_t> found;
  size_t at = first;
  for (uint32_t i = 0; i < ligature.rest.length; ++i) {
    const Glyph wanted = table.At<Glyph>(ligature.rest, i);
    do {
      ++at;
    } while (at < run.size() &&
             ((ignore_marks && run[at].is_mark) ||
              (run[at].is_optional && run[at].glyph != wanted)));
    if (at >= run.size() || run[at].glyph != wanted) {
      return {};
    }
    found.push_back(at);
  }
  return found;
}

void ApplySwaps(const FontTable& table,
                TableList swaps,
                std::vector<RunGlyph>& run) {
  if (swaps.length == 0) {
    return;
  }
  for (RunGlyph& glyph : run) {
    const std::optional<Swap> swap = FindLastNotAfter<Swap>(
        table, swaps,
        [&glyph](const Swap& entry) { return entry.from > glyph.glyph; });
    if (swap && swap->from == glyph.glyph) {
      glyph.glyph = swap->glyph;
      glyph.advance = glyph.is_mark ? 0 : swap->advance;
      glyph.is_hidden = glyph.is_optional = false;
    }
  }
}

// Applies the first of a set's ligatures whose glyphs stand at `index` of
// `run`, and adds the glyphs up to its last to `out`. Gives the place after
// that, or `index` if none applies.
size_t ApplyLigature(const FontTable& table,
                     const LigatureSet& set,
                     const std::vector<RunGlyph>& run,
                     size_t index,
                     bool ignore_marks,
                     std::vector<RunGlyph>& out) {
  // The font's order decides: "ffi" stands before "ff".
  for (uint32_t i = 0; i < set.ligatures.length; ++i) {
    const Ligature ligature = table.At<Ligature>(set.ligatures, i);
    const std::vector<size_t> rest =
        FindLigature(table, ligature, run, index, ignore_marks);
    if (rest.empty()) {
      continue;
    }
    RunGlyph glyph = run[index];
    glyph.glyph = ligature.glyph;
    glyph.advance = ligature.advance;
    glyph.is_hidden = glyph.is_optional = false;
    const RunGlyph& last = run[rest.back()];
    glyph.cluster_length = last.cluster + last.cluster_length - glyph.cluster;
    out.push_back(glyph);
    // What stands between the ligature's glyphs stays, such as a mark.
    for (size_t at = index + 1; at < rest.back(); ++at) {
      if (!std::ranges::binary_search(rest, at)) {
        out.push_back(run[at]);
      }
    }
    return rest.back() + 1;
  }
  return index;
}

void ApplyLigatures(const FontTable& table,
                    const SubstitutionLookup& lookup,
                    std::vector<RunGlyph>& run) {
  if (lookup.ligatures.length == 0) {
    return;
  }
  std::vector<RunGlyph> out;
  out.reserve(run.size());
  for (size_t i = 0; i < run.size();) {
    const std::optional<LigatureSet> set = FindLastNotAfter<LigatureSet>(
        table, lookup.ligatures,
        [&](const LigatureSet& entry) { return entry.first > run[i].glyph; });
    const size_t next =
        set && set->first == run[i].glyph
            ? ApplyLigature(table, *set, run, i, lookup.ignores_marks != 0, out)
            : i;
    if (next == i) {
      out.push_back(run[i]);
      ++i;
    } else {
      i = next;
    }
  }
  run = std::move(out);
}

}  // namespace

FontFace::FontFace(const FontTable& table, uint32_t face)
    : table_(table), index_(face), numbers_(table.Face(face)) {}

std::optional<Glyph> FontFace::GlyphForCharacter(uint32_t character) const {
  if (table_->FindInSegments(numbers_.advances, character)) {
    return character;
  }
  const uint32_t symbol = kSymbolArea + character;
  if (numbers_.symbol && symbol <= kLastOfSymbolArea &&
      table_->FindInSegments(numbers_.advances, symbol)) {
    return symbol;
  }
  return std::nullopt;
}

int32_t FontFace::GetAdvance(Glyph glyph) const {
  if (IsMark(glyph)) {
    return 0;
  }
  return static_cast<int32_t>(
      table_->FindInSegments(numbers_.advances, glyph).value_or(0));
}

bool FontFace::IsMark(Glyph glyph) const {
  return table_->IsInRanges(numbers_.marks, glyph);
}

bool FontFace::has_contextual_half_widths() const {
  return has_half_widths() &&
         table_->Read<Trim>(numbers_.trim).is_contextual != 0;
}

FontFace::Ink FontFace::GetInk(uint32_t character) const {
  if (!has_half_widths()) {
    return Ink::kOther;
  }
  const auto found = FindLastNotAfter<InkOfCharacter>(
      *table_, table_->Read<Trim>(numbers_.trim).ink,
      [character](const InkOfCharacter& entry) {
        return entry.character > character;
      });
  return found && found->character == character ? found->ink : Ink::kOther;
}

int32_t FontFace::GetHalfWidthChange(Glyph glyph) const {
  if (!has_half_widths()) {
    return 0;
  }
  // The changes are numbers with a sign, in the place of a range's class.
  return static_cast<int32_t>(
      FindClass(*table_, table_->Read<Trim>(numbers_.trim).changes, glyph)
          .value_or(0));
}

void FontFace::Substitute(std::vector<RunGlyph>& run,
                          std::string_view script) const {
  if (numbers_.substitutions == 0) {
    return;
  }
  const auto substitutions =
      table_->Read<Substitutions>(numbers_.substitutions);
  const std::optional<TableList> places =
      FindScript(substitutions.scripts, script);
  for (uint32_t i = 0; places && i < places->length; ++i) {
    const auto lookup = table_->At<SubstitutionLookup>(
        substitutions.lookups, table_->At<uint32_t>(*places, i));
    ApplySwaps(*table_, lookup.swaps, run);
    ApplyLigatures(*table_, lookup, run);
  }
}

std::vector<FontFace::Adjustment> FontFace::GetKerning(
    const std::vector<RunGlyph>& run,
    std::string_view script) const {
  std::vector<Adjustment> out;
  if (numbers_.kerning == 0) {
    return out;
  }
  const auto kerning = table_->Read<Kerning>(numbers_.kerning);
  const std::optional<TableList> places = FindScript(kerning.scripts, script);
  // HarfBuzz reads the old `kern` table where GPOS has no kerning for the
  // script, and passes over the marks there.
  if (!places || places->length == 0 || places->length == kNone) {
    for (uint32_t i = 0; i < kerning.table.length; ++i) {
      AddKerning(run, table_->At<uint32_t>(kerning.table, i), true, out);
    }
    return out;
  }
  for (uint32_t i = 0; i < places->length; ++i) {
    const auto lookup =
        table_->At<uint32_t>(kerning.lookups, table_->At<uint32_t>(*places, i));
    AddKerning(run, lookup,
               (table_->Read<Pairs>(lookup).flag & kIgnoreMarks) != 0, out);
  }
  return out;
}

void FontFace::AddKerning(const std::vector<RunGlyph>& run,
                          uint32_t lookup,
                          bool ignore_marks,
                          std::vector<Adjustment>& out) const {
  size_t first = SkipForKerning(run, 0, ignore_marks);
  while (first < run.size()) {
    const size_t second = SkipForKerning(run, first + 1, ignore_marks);
    if (second >= run.size()) {
      return;
    }
    const std::optional<PairValue> pair =
        FindPair(lookup, run[first].glyph, run[second].glyph);
    if (pair && pair->first != 0) {
      out.push_back({static_cast<uint32_t>(first), pair->first});
    }
    if (pair && pair->second != 0) {
      out.push_back({static_cast<uint32_t>(second), pair->second});
    }
    first = pair && pair->skips_second
                ? SkipForKerning(run, second + 1, ignore_marks)
                : second;
  }
}

std::optional<TableList> FontFace::FindScript(TableList scripts,
                                              std::string_view script) const {
  // HarfBuzz's hb_ot_layout_table_select_script().
  for (const std::string_view name :
       {script, std::string_view("DFLT"), std::string_view("dflt"),
        std::string_view("latn")}) {
    const uint32_t tag = TagOf(name);
    const std::optional<Script> found = FindLastNotAfter<Script>(
        *table_, scripts,
        [tag](const Script& entry) { return entry.tag > tag; });
    if (found && found->tag == tag) {
      return found->lookups;
    }
  }
  return std::nullopt;
}

std::optional<FontFace::PairValue> FontFace::FindPair(uint32_t lookup,
                                                      Glyph first,
                                                      Glyph second) const {
  const auto pairs = table_->Read<Pairs>(lookup);
  const std::optional<uint32_t> row = FindClass(*table_, pairs.first, first);
  if (!row) {
    return std::nullopt;
  }
  const std::optional<uint32_t> column =
      FindClass(*table_, pairs.second, second);
  // Where pairs skip their second glyph, a row says whether it has a pair with
  // every glyph, even one of no class, or only with those that it names.
  const bool skips = pairs.skips != 0;
  const int32_t missing =
      skips && table_->Read<uint8_t>(pairs.skips + *row) == 0 ? kNoPair : 0;
  if (!column) {
    if (!skips || missing == kNoPair) {
      return std::nullopt;
    }
    return PairValue{0, 0, true};
  }
  const int32_t value =
      FindValue(*table_, pairs.values, *row, *column, missing);
  if (value == kNoPair) {
    return std::nullopt;
  }
  return PairValue{
      value, FindValue(*table_, pairs.second_values, *row, *column, 0), skips};
}

}  // namespace mitto::fonts
