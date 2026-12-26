// A map from strings in the order of Blink's hash table, as WTF's
// HashMap<String, Value> has them (hash_map.h).

#ifndef MITTO_STRING_HASH_MAP_H_
#define MITTO_STRING_HASH_MAP_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/hash_map.h"
#include "mitto/string_hasher.h"

namespace mitto {

struct StringHashTraits {
  using KeyView = std::u16string_view;
  static uint32_t Hash(std::u16string_view key) {
    return HashWideString24(key);
  }
};

template <typename Value>
using StringHashMap = HashMap<std::u16string, Value, StringHashTraits>;

}  // namespace mitto

#endif  // MITTO_STRING_HASH_MAP_H_
