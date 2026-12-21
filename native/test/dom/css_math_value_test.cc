// The tree of a calculation of the Typed OM: the fold of its operands, and one
// that a page nests as deep as it likes, which Chrome 157 takes: setting a loop
// of `new CSSMathSum(sum, CSS.deg(1))` of 100,000 for offset-rotate gives
// calc(100000deg).

#include "mitto/dom/cssom/css_math_value.h"

#include <memory>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_token.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/cssom/css_unit_value.h"
#include "mitto/test/dom/dom_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// Lets the tests call the fold of a sum's or a product's operands.
class FoldOf : public CSSMathVariadic {
 public:
  using CSSMathVariadic::ArithmeticNodeOf;
};

// A step of the fold that CSS does not take, such as 1px + 1deg, ends it, and
// the calculation has no node.
TEST(CSSMathValueTest, FoldEndsAtAStepThatFails) {
  EXPECT_FALSE(FoldOf::ArithmeticNodeOf(
      CssMathOperator::kAdd, {CreateMathLiteral(1, CssUnit::kPixels),
                              CreateMathLiteral(1, CssUnit::kDegrees),
                              CreateMathLiteral(1, CssUnit::kPixels)}));
}

// The node of the calculation is made, and released, with stacks of their own,
// and not the thread's.
TEST(CSSMathValueTest, NodeOfDeeplyNestedSums) {
  constexpr int kDepth = 100000;
  const TestIsolate isolate;
  cppgc::Persistent<CSSNumericValue> sum =
      CSSUnitValue::Create(1, CssUnit::kDegrees);
  for (int i = 1; i < kDepth; ++i) {
    const cppgc::Persistent<CSSUnitValue> one =
        CSSUnitValue::Create(1, CssUnit::kDegrees);
    const cppgc::Persistent<CSSNumericArray> values =
        bindings::MakeGarbageCollected<CSSNumericArray>();
    values->Append(sum.Get());
    values->Append(one.Get());
    sum = CSSMathSum::Create(values.Get());
    ASSERT_TRUE(sum);
  }
  const std::shared_ptr<const CssMathNode> simplified =
      SimplifyCalculationTree(sum->ToMathNode());
  ASSERT_TRUE(simplified);
  EXPECT_EQ(CssMathNode::Kind::kLiteral, simplified->kind);
  EXPECT_EQ(CssUnit::kDegrees, simplified->unit);
  EXPECT_EQ(kDepth, simplified->value);
}

}  // namespace

}  // namespace mitto
