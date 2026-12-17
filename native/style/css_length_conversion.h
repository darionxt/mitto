// What a CSS value computes to: pixels, a percentage, or a calculation that
// waits for what its percentages are of.
//
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.h
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.cc
// Upstream: third_party/blink/renderer/core/css/css_numeric_literal_value.cc
// Upstream: third_party/blink/renderer/core/css/css_math_function_value.cc
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc

#ifndef MITTO_STYLE_CSS_LENGTH_CONVERSION_H_
#define MITTO_STYLE_CSS_LENGTH_CONVERSION_H_

#include "mitto/css/css_primitive_value.h"
#include "mitto/style/length.h"

namespace mitto {

class CssLengthResolver;

// Whether what a value's percentages are of may be less than zero, as it is for
// background-position, where a calculated percentage stays a calculation.
enum class PercentageBase { kNonNegative, kAny };

// Whether an anchor() or anchor-size() in `value` has nothing to stand for it,
// which makes the property invalid at computed-value time. Only layout knows
// where an anchor is, so each one goes by its fallback.
bool HasInvalidAnchorFunctions(const CssPrimitiveValue& value);

// `value` is a length, a percentage or a calculation of both, whose anchor
// functions are valid.
Length ConvertToLength(
    const CssPrimitiveValue& value,
    const CssLengthResolver& resolver,
    PercentageBase percentage_base = PercentageBase::kNonNegative);

// `value`, a length that does not wait for layout, in pixels: as a fixed
// Length, a float or a double, or as an integer, 0 if it is out of T's range.
template <typename T>
T ComputeLength(const CssPrimitiveValue& value,
                const CssLengthResolver& resolver);
extern template Length ComputeLength(const CssPrimitiveValue& value,
                                     const CssLengthResolver& resolver);
extern template float ComputeLength(const CssPrimitiveValue& value,
                                    const CssLengthResolver& resolver);
extern template double ComputeLength(const CssPrimitiveValue& value,
                                     const CssLengthResolver& resolver);
extern template int ComputeLength(const CssPrimitiveValue& value,
                                  const CssLengthResolver& resolver);
extern template unsigned ComputeLength(const CssPrimitiveValue& value,
                                       const CssLengthResolver& resolver);
extern template int16_t ComputeLength(const CssPrimitiveValue& value,
                                      const CssLengthResolver& resolver);
extern template uint16_t ComputeLength(const CssPrimitiveValue& value,
                                       const CssLengthResolver& resolver);
extern template uint8_t ComputeLength(const CssPrimitiveValue& value,
                                      const CssLengthResolver& resolver);

int ComputeInteger(const CssPrimitiveValue& value,
                   const CssLengthResolver& resolver);
// Of a number, or of a percentage, whose 100% is 1.
double ComputeNumber(const CssPrimitiveValue& value,
                     const CssLengthResolver& resolver);
// 100 for 100%.
double ComputePercentage(const CssPrimitiveValue& value,
                         const CssLengthResolver& resolver);
double ComputeDegrees(const CssPrimitiveValue& value,
                      const CssLengthResolver& resolver);
double ComputeSeconds(const CssPrimitiveValue& value,
                      const CssLengthResolver& resolver);
double ComputeDotsPerPixel(const CssPrimitiveValue& value,
                           const CssLengthResolver& resolver);

}  // namespace mitto

#endif  // MITTO_STYLE_CSS_LENGTH_CONVERSION_H_
