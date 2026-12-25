// The tables of a font, for the tests and the fuzz target of web fonts, which
// check what OTS wrote with other code than OTS's.

#ifndef MITTO_TEST_SFNT_TABLES_H_
#define MITTO_TEST_SFNT_TABLES_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <optional>
#include <string>

#include "base/containers/span.h"

namespace mitto {

// By their tags, such as "OS/2".
using SfntTables = std::map<std::string, base::span<const uint8_t>>;

// Those of the sfnt whose table directory starts at `offset` of a file, or
// nullopt if there is none, if a table lies outside the file or is empty, or if
// two have the same tag.
std::optional<SfntTables> ReadSfntTables(base::span<const uint8_t> file,
                                         size_t offset = 0);

}  // namespace mitto

#endif  // MITTO_TEST_SFNT_TABLES_H_
