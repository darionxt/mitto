// The rules of a style sheet as text, to compare with those that Chrome's CSSOM
// shows of the same sheet.

#ifndef MITTO_TEST_CSS_STYLE_SHEET_TEXT_H_
#define MITTO_TEST_CSS_STYLE_SHEET_TEXT_H_

#include <string>

#include "mitto/css/style_rule.h"
#include "mitto/css/style_sheet_rules.h"

namespace mitto {

// `rule` as CSS: what cssText gives for a rule without a block, and for one
// with a block its prelude, each of its declarations, with no shorthand put
// together, and its child rules. What CSSNestedDeclarations holds is in braces
// of its own. A rule that the parser reads only the prelude of is its name.
std::u16string StyleRuleText(const StyleRuleBase& rule);

// Every rule, in the order of CSSStyleSheet.cssRules, with a space between two.
std::u16string StyleSheetText(const StyleSheetRules& rules);

}  // namespace mitto

#endif  // MITTO_TEST_CSS_STYLE_SHEET_TEXT_H_
