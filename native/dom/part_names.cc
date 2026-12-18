// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/part_names.h"

#include <stddef.h>

#include <algorithm>
#include <utility>

namespace mitto {

namespace {

constexpr std::u16string_view kSpaces = u" \t\n\r\f";
constexpr std::u16string_view kSpacesAndComma = u" \t\n\r\f,";
constexpr std::u16string_view kSpacesCommaAndColon = u" \t\n\r\f,:";

}  // namespace

PartNames::PartNames(std::u16string_view part) {
  while (true) {
    const size_t start = part.find_first_not_of(kSpaces);
    if (start == part.npos) {
      return;
    }
    part.remove_prefix(start);
    const std::u16string_view name =
        part.substr(0, part.find_first_of(kSpaces));
    names_.emplace(name);
    part.remove_prefix(name.size());
  }
}

PartNames::~PartNames() = default;

// NamesMap::Set(), whose states are the places in this loop: each entry is a
// name, or two with a colon between them, and up to the next comma an entry
// that is neither maps nothing.
void PartNames::ExportThrough(std::u16string_view names_map) {
  std::set<std::u16string, std::less<>> exported;
  size_t position = 0;
  const auto skip_spaces = [&] {
    position = std::min(names_map.find_first_not_of(kSpaces, position),
                        names_map.size());
  };
  const auto at_end_of_entry = [&] {
    return position == names_map.size() || names_map[position] == ',';
  };
  const auto consume_name = [&] {
    const size_t start = position;
    position = std::min(names_map.find_first_of(kSpacesCommaAndColon, start),
                        names_map.size());
    return names_map.substr(start, position - start);
  };
  while (true) {
    position = names_map.find_first_not_of(kSpacesAndComma, position);
    if (position == names_map.npos) {
      break;
    }
    const std::u16string_view from = consume_name();
    std::u16string_view to = from;
    bool is_valid = !from.empty();
    skip_spaces();
    if (is_valid && !at_end_of_entry()) {
      is_valid = names_map[position] == ':';
      if (is_valid) {
        ++position;
        skip_spaces();
        to = consume_name();
        is_valid = !to.empty();
        if (position < names_map.size() && names_map[position] == ':') {
          // Blink takes a colon right after the second name as its end.
          ++position;
        }
        skip_spaces();
        is_valid = is_valid && at_end_of_entry();
      }
    }
    if (is_valid && Contains(from)) {
      exported.emplace(to);
    }
    position = std::min(names_map.find(u',', position), names_map.size());
  }
  names_ = std::move(exported);
}

bool PartNames::Contains(std::u16string_view name) const {
  return names_.contains(name);
}

}  // namespace mitto
