// The HTML Standard's microsyntaxes that the DOM's classes read their content
// attributes with.
//
// Upstream: third_party/blink/renderer/core/html/parser/html_parser_idioms.h
// Upstream: third_party/blink/renderer/core/html/parser/html_parser_idioms.cc

#ifndef MITTO_DOM_HTML_PARSER_IDIOMS_H_
#define MITTO_DOM_HTML_PARSER_IDIOMS_H_

#include <stdint.h>

#include <limits>
#include <optional>
#include <string>
#include <string_view>

#include "mitto/dom/decimal.h"

namespace mitto {

// ASCII whitespace, Blink's IsHTMLSpace().
bool IsHTMLSpace(char16_t c);

// `value` without its leading and trailing HTML spaces, Blink's
// StripLeadingAndTrailingHtmlSpaces().
std::u16string_view StripHTMLSpaces(std::u16string_view value);

// Blink's ParseHTMLInteger(): the rules for parsing integers, with what
// follows the digits ignored, and nothing for no digits or a value beyond an
// int.
std::optional<int32_t> ParseHTMLInteger(std::u16string_view value);

// Blink's ParseHTMLNonNegativeInteger(): the rules for parsing non-negative
// integers up to 4294967295, which take "-0" and ignore what follows the
// digits.
std::optional<uint32_t> ParseHTMLNonNegativeInteger(std::u16string_view value);

// Blink's ParseHTMLClampedNonNegativeInteger(): the same, clamped to `min`
// and `max`, with `max` for a value beyond 4294967295.
std::optional<uint32_t> ParseHTMLClampedNonNegativeInteger(
    std::u16string_view value,
    uint32_t min,
    uint32_t max);

// Blink's ParseHTMLFloatingPointNumber(), which meter and progress read their
// numbers with: leading HTML spaces skipped, then the longest number that
// begins the rest, a "+" and what follows it allowed, and nothing for none or
// an infinite one. -0 is 0.
std::optional<double> ParseHTMLFloatingPointNumber(std::u16string_view value);

// Blink's SerializeForNumberType(const Decimal&), the number and range types'
// conversion of a number to a string: Decimal::ToString(), but "0" or "-0"
// for a zero, which ToString() writes with its exponent, such as "0e-18".
std::u16string SerializeForNumberType(const Decimal& number);

// Blink's SerializeForNumberType(), String::NumberToStringECMAScript(): a
// number as JavaScript's Number#toString() writes it, and -0 as "0".
std::u16string SerializeForNumberType(double value);

// Blink's ParseToDecimalForNumberType(), the number and range types' rules
// for parsing floating-point number values: Decimal::FromString() of the
// whole string, which must begin with "-", "." or a digit, or
// `fallback_value` for anything else, such as a leading "+" or HTML space, a
// trailing ".", an empty string or a number beyond a double's range. -0 is 0.
Decimal ParseToDecimalForNumberType(
    std::u16string_view string,
    const Decimal& fallback_value = Decimal::Nan());

// Blink's ParseToDoubleForNumberType(): the same rules for a double, read as
// WTF's StringToDouble() reads it: the whole string, which must begin with
// "-", "." or a digit and must not end with ".", or `fallback_value` for
// anything else and for an infinite or out-of-range number. -0 is 0.
double ParseToDoubleForNumberType(
    std::u16string_view string,
    double fallback_value = std::numeric_limits<double>::quiet_NaN());

}  // namespace mitto

#endif  // MITTO_DOM_HTML_PARSER_IDIOMS_H_
