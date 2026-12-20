#ifndef MITTO_CSS_WIND_RULE_H_
#define MITTO_CSS_WIND_RULE_H_

#include <stdint.h>

namespace mitto {

// Which parts of a shape that crosses itself are inside it.
enum class WindRule : uint8_t { kNonZero, kEvenOdd };

}  // namespace mitto

#endif  // MITTO_CSS_WIND_RULE_H_
