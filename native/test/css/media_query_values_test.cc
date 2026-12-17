// The tests of math functions as the values of media features.
// media_query_test has Blink's own tests of media queries.

#include <string_view>

#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/media_query.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_query_parser.h"
#include "mitto/css/media_values.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

bool Matches(std::u16string_view query, const MediaQueryFeatures& features) {
  MediaValues values;
  values.viewport_width = 200;
  values.viewport_height = 100;
  return MediaQueryEvaluator(values).Eval(*ParseMediaQuerySet(query, features));
}

TEST(MediaQueryValuesTest, FeaturesOfThePage) {
  const std::u16string_view query =
      u"(min-width: calc(100px * progress(1, 0, 2)))";
  bindings::RuntimeFeatureSet features = bindings::RuntimeFeatureSet::Stable();
  EXPECT_TRUE(Matches(query, MediaQueryFeatures::From(features)));
  EXPECT_FALSE(features.Disable("CSSProgressNotation"));
  EXPECT_FALSE(Matches(query, MediaQueryFeatures::From(features)));
}

// There is no element whose siblings it could count.
TEST(MediaQueryValuesTest, RatioOfSiblings) {
  for (const std::u16string_view query :
       {u"(min-aspect-ratio: 1 / sibling-count())",
        u"(max-aspect-ratio: 1 / sibling-count())",
        u"(min-aspect-ratio: sibling-index() / 1)",
        u"(max-aspect-ratio: sibling-index() / 1)"}) {
    SCOPED_TRACE(query);
    EXPECT_FALSE(Matches(query, MediaQueryFeatures()));
  }
  EXPECT_TRUE(Matches(u"(min-aspect-ratio: 1 / 1)", MediaQueryFeatures()));
}

}  // namespace

}  // namespace mitto
