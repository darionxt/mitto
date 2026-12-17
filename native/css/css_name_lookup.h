// Finds a CSS name, such as a property's or a keyword's, in a table that the
// style generator wrote in the order of the names.

#ifndef MITTO_CSS_CSS_NAME_LOOKUP_H_
#define MITTO_CSS_CSS_NAME_LOOKUP_H_

#include <stddef.h>

#include <algorithm>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/strings/string_util.h"

namespace mitto {

// The entry whose `name` is `name` in any case, or null. `longest` is the
// length of the table's longest name. Every name in the table is lower case.
template <typename Entry>
const Entry* FindCssName(base::span<const Entry> table,
                         std::u16string_view name,
                         size_t longest) {
  if (name.empty() || name.size() > longest) {
    return nullptr;
  }
  std::string lower;
  lower.reserve(name.size());
  for (const char16_t c : name) {
    if (c == 0 || c >= 0x80) {
      return nullptr;
    }
    lower.push_back(base::ToLowerASCII(static_cast<char>(c)));
  }
  const auto found =
      std::ranges::lower_bound(table, std::string_view(lower), {},
                               [](const Entry& entry) { return entry.name; });
  return found != table.end() && found->name == lower ? &*found : nullptr;
}

}  // namespace mitto

#endif  // MITTO_CSS_CSS_NAME_LOOKUP_H_
