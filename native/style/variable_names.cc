// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h

#include "mitto/style/variable_names.h"

#include <stddef.h>

#include <utility>

#include "mitto/string_hasher.h"

namespace mitto {

namespace {

// Null for a bucket without a name.
using Buckets = std::vector<const std::u16string*>;

void Insert(const std::u16string& name, Buckets& buckets) {
  const size_t mask = buckets.size() - 1;
  size_t index = HashWideString24(name) & mask;
  for (size_t probe_count = 1; buckets[index]; ++probe_count) {
    index = (index + probe_count) & mask;
  }
  buckets[index] = &name;
}

}  // namespace

std::vector<std::u16string> InHashTableOrder(
    const std::set<std::u16string>& names) {
  // KeyTraits::kMinimumTableSize, and twice as many once half of them are full.
  Buckets buckets(8);
  size_t count = 0;
  for (const std::u16string& name : names) {
    Insert(name, buckets);
    if (++count * 2 >= buckets.size()) {
      Buckets larger(buckets.size() * 2);
      for (const std::u16string* const moved : buckets) {
        if (moved) {
          Insert(*moved, larger);
        }
      }
      buckets = std::move(larger);
    }
  }
  std::vector<std::u16string> ordered;
  ordered.reserve(names.size());
  for (const std::u16string* const name : buckets) {
    if (name) {
      ordered.push_back(*name);
    }
  }
  return ordered;
}

}  // namespace mitto
