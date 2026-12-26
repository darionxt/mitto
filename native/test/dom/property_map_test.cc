// The order of the properties of a keyframe and of the transitions that start
// together, which is that of a WTF HashMap.

#include "mitto/dom/animation/property_map.h"

#include <vector>

#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The hash of a longhand is its ID.
CssPropertyName NameOf(int id) {
  return CssPropertyName(static_cast<CssPropertyId>(id));
}

std::vector<int> IdsOf(const PropertySet& properties) {
  std::vector<int> ids;
  for (const auto* const entry : properties.InOrder()) {
    ids.push_back(static_cast<int>(entry->name.id()));
  }
  return ids;
}

}  // namespace

TEST(PropertyMapTest, Values) {
  PropertyMap<int> values;
  EXPECT_TRUE(values.empty());
  EXPECT_FALSE(values.Contains(NameOf(10)));
  values.Erase(NameOf(10));
  values.Set({NameOf(10), 1});
  values.Set({NameOf(10), 2});
  EXPECT_TRUE(values.Contains(NameOf(10)));
  EXPECT_FALSE(values.Contains(NameOf(18)));
  EXPECT_EQ(values.InOrder().size(), 1u);
  EXPECT_EQ(values.InOrder().front()->value, 2);
  values.Erase(NameOf(10));
  EXPECT_TRUE(values.empty());
  EXPECT_FALSE(values.Contains(NameOf(10)));
}

TEST(PropertyMapTest, CustomProperties) {
  PropertySet properties;
  properties.Set({CssPropertyName(u"--a")});
  EXPECT_TRUE(properties.Contains(CssPropertyName(u"--a")));
  EXPECT_FALSE(properties.Contains(CssPropertyName(u"--b")));
}

TEST(PropertyMapTest, Order) {
  PropertySet properties;
  for (const int id : {12, 10, 17}) {
    properties.Set({NameOf(id)});
  }
  // Of 8 buckets.
  EXPECT_TRUE(IdsOf(properties) == std::vector<int>({17, 10, 12}));
  properties.Set({NameOf(23)});
  // Of 16 from now on.
  EXPECT_TRUE(IdsOf(properties) == std::vector<int>({17, 23, 10, 12}));
  // The bucket of 17 is taken.
  properties.Set({NameOf(33)});
  EXPECT_TRUE(IdsOf(properties) == std::vector<int>({17, 33, 23, 10, 12}));
  properties.Erase(NameOf(17));
  EXPECT_TRUE(properties.Contains(NameOf(33)));
  // It is free again.
  properties.Set({NameOf(49)});
  EXPECT_TRUE(IdsOf(properties) == std::vector<int>({49, 33, 23, 10, 12}));
}

}  // namespace mitto
