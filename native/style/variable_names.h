// The order in which a page sees the names of custom properties.
//
// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h

#ifndef MITTO_STYLE_VARIABLE_NAMES_H_
#define MITTO_STYLE_VARIABLE_NAMES_H_

#include <set>
#include <string>
#include <vector>

namespace mitto {

// `names` in the order of Blink's hash table of them, which
// ComputedStyle::GetVariableNames() collects them in: the one of their hashes,
// but for names that meet in it. Blink's table gets those by their addresses,
// so their order changes from one load of a page to the next.
std::vector<std::u16string> InHashTableOrder(
    const std::set<std::u16string>& names);

}  // namespace mitto

#endif  // MITTO_STYLE_VARIABLE_NAMES_H_
