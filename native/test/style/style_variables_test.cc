// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of a style's custom properties, which are Blink's, with their own
// for how a style shares them with the one that it starts from.
//
// Upstream: third_party/blink/renderer/core/style/style_variables_test.cc

#include "mitto/style/style_variables.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

scoped_refptr<const CssVariableData> CreateVariableData(
    std::u16string_view text) {
  return CssVariableData::Create(text, false, false, false);
}

scoped_refptr<const CssValue> CreateCustomIdent(std::u16string_view name) {
  return base::MakeRefCounted<CssCustomIdentValue>(std::u16string(name));
}

std::u16string PropertyName(int number) {
  return base::StrCat({u"--prop-", base::NumberToString16(number)});
}

std::u16string PropertyText(int number) {
  return base::StrCat({u"value", base::NumberToString16(number)});
}

}  // namespace

TEST(StyleVariablesTest, EmptyEqual) {
  StyleVariables vars1;
  StyleVariables vars2;
  EXPECT_TRUE(vars1 == vars1);
  EXPECT_TRUE(vars2 == vars2);
  EXPECT_TRUE(vars1 == vars2);
}

TEST(StyleVariablesTest, Copy) {
  const auto foo_data = CreateVariableData(u"foo");
  const scoped_refptr<const CssValue> foo_value = CreateCustomIdent(u"foo");

  StyleVariables vars1;
  vars1.SetData(u"--x", foo_data);
  vars1.SetValue(u"--x", foo_value);

  StyleVariables vars2(vars1);
  EXPECT_EQ(foo_data, vars2.GetData(u"--x").value_or(nullptr));
  EXPECT_EQ(foo_value, vars2.GetValue(u"--x").value_or(nullptr));
  EXPECT_TRUE(vars1 == vars2);
}

TEST(StyleVariablesTest, Assignment) {
  const auto foo_data = CreateVariableData(u"foo");
  const scoped_refptr<const CssValue> foo_value = CreateCustomIdent(u"foo");

  StyleVariables vars1;
  vars1.SetData(u"--x", foo_data);
  vars1.SetValue(u"--x", foo_value);
  EXPECT_EQ(foo_data, vars1.GetData(u"--x").value_or(nullptr));
  EXPECT_EQ(foo_value, vars1.GetValue(u"--x").value_or(nullptr));

  StyleVariables vars2;
  EXPECT_FALSE(vars2.GetData(u"--x").has_value());
  EXPECT_FALSE(vars2.GetValue(u"--x").has_value());

  vars2.SetData(u"--y", foo_data);
  vars2.SetValue(u"--y", foo_value);
  EXPECT_EQ(foo_data, vars2.GetData(u"--y").value_or(nullptr));
  EXPECT_EQ(foo_value, vars2.GetValue(u"--y").value_or(nullptr));

  vars2 = vars1;
  EXPECT_TRUE(vars2.GetData(u"--x").has_value());
  EXPECT_TRUE(vars2.GetValue(u"--x").has_value());
  EXPECT_FALSE(vars2.GetData(u"--y").has_value());
  EXPECT_FALSE(vars2.GetValue(u"--y").has_value());
  EXPECT_TRUE(vars1 == vars2);

  vars2.SetData(u"--z", foo_data);
  vars2.SetValue(u"--z", foo_value);
  EXPECT_EQ(foo_data, vars2.GetData(u"--z").value_or(nullptr));
  EXPECT_EQ(foo_value, vars2.GetValue(u"--z").value_or(nullptr));

  // Should not affect vars1:
  EXPECT_FALSE(vars1.GetData(u"--y").has_value());
  EXPECT_FALSE(vars1.GetValue(u"--y").has_value());
  EXPECT_FALSE(vars1.GetData(u"--z").has_value());
  EXPECT_FALSE(vars1.GetValue(u"--z").has_value());
}

// CSSVariableData

TEST(StyleVariablesTest, IsEmptyData) {
  StyleVariables vars;
  EXPECT_TRUE(vars.IsEmpty());
  vars.SetData(u"--x", CreateVariableData(u"foo"));
  EXPECT_FALSE(vars.IsEmpty());
}

TEST(StyleVariablesTest, SetData) {
  StyleVariables vars;

  const auto foo = CreateVariableData(u"foo");
  const auto bar = CreateVariableData(u"bar");

  EXPECT_FALSE(vars.GetData(u"--x").has_value());

  vars.SetData(u"--x", foo);
  EXPECT_EQ(foo, vars.GetData(u"--x").value_or(nullptr));

  vars.SetData(u"--x", bar);
  EXPECT_EQ(bar, vars.GetData(u"--x").value_or(nullptr));
}

TEST(StyleVariablesTest, SetNullData) {
  StyleVariables vars;
  EXPECT_FALSE(vars.GetData(u"--x").has_value());
  vars.SetData(u"--x", nullptr);
  auto data = vars.GetData(u"--x");
  ASSERT_TRUE(data.has_value());
  EXPECT_EQ(nullptr, data.value());
}

TEST(StyleVariablesTest, SingleDataSamePointer) {
  const auto data = CreateVariableData(u"foo");
  StyleVariables vars1;
  StyleVariables vars2;
  vars1.SetData(u"--x", data);
  vars2.SetData(u"--x", data);
  EXPECT_TRUE(vars1 == vars2);
}

TEST(StyleVariablesTest, SingleDataSameContent) {
  StyleVariables vars1;
  StyleVariables vars2;
  vars1.SetData(u"--x", CreateVariableData(u"foo"));
  vars2.SetData(u"--x", CreateVariableData(u"foo"));
  EXPECT_TRUE(vars1 == vars2);
}

TEST(StyleVariablesTest, SingleDataContentNotEqual) {
  StyleVariables vars1;
  StyleVariables vars2;
  vars1.SetData(u"--x", CreateVariableData(u"foo"));
  vars2.SetData(u"--x", CreateVariableData(u"bar"));
  EXPECT_FALSE(vars1 == vars2);
}

TEST(StyleVariablesTest, DifferentDataSize) {
  StyleVariables vars1;
  StyleVariables vars2;
  vars1.SetData(u"--x", CreateVariableData(u"foo"));
  vars2.SetData(u"--x", CreateVariableData(u"bar"));
  vars2.SetData(u"--y", CreateVariableData(u"foz"));
  EXPECT_FALSE(vars1 == vars2);
}

// Add enough values that we cannot keep all of them in the root trie node.
// CSSValue

TEST(StyleVariablesTest, IsEmptyValue) {
  StyleVariables vars;
  EXPECT_TRUE(vars.IsEmpty());
  vars.SetValue(u"--x", CreateCustomIdent(u"foo"));
  EXPECT_FALSE(vars.IsEmpty());
}

TEST(StyleVariablesTest, SetValue) {
  StyleVariables vars;

  const scoped_refptr<const CssValue> foo = CreateCustomIdent(u"foo");
  const scoped_refptr<const CssValue> bar = CreateCustomIdent(u"bar");

  EXPECT_FALSE(vars.GetValue(u"--x").has_value());

  vars.SetValue(u"--x", foo);
  EXPECT_EQ(foo, vars.GetValue(u"--x").value_or(nullptr));

  vars.SetValue(u"--x", bar);
  EXPECT_EQ(bar, vars.GetValue(u"--x").value_or(nullptr));
}

TEST(StyleVariablesTest, SetNullValue) {
  StyleVariables vars;
  EXPECT_FALSE(vars.GetValue(u"--x").has_value());
  vars.SetValue(u"--x", nullptr);
  auto value = vars.GetValue(u"--x");
  ASSERT_TRUE(value.has_value());
  EXPECT_EQ(nullptr, value.value());
}

TEST(StyleVariablesTest, SingleValueSamePointer) {
  const scoped_refptr<const CssValue> foo = CreateCustomIdent(u"foo");
  StyleVariables vars1;
  StyleVariables vars2;
  vars1.SetValue(u"--x", foo);
  vars2.SetValue(u"--x", foo);
  EXPECT_TRUE(vars1 == vars2);
}

TEST(StyleVariablesTest, SingleValueSameContent) {
  StyleVariables vars1;
  StyleVariables vars2;
  vars1.SetValue(u"--x", CreateCustomIdent(u"foo"));
  vars2.SetValue(u"--x", CreateCustomIdent(u"foo"));
  EXPECT_TRUE(vars1 == vars2);
}

TEST(StyleVariablesTest, SingleValueContentNotEqual) {
  StyleVariables vars1;
  StyleVariables vars2;
  vars1.SetValue(u"--x", CreateCustomIdent(u"foo"));
  vars2.SetValue(u"--x", CreateCustomIdent(u"bar"));
  EXPECT_FALSE(vars1 == vars2);
}

TEST(StyleVariablesTest, DifferentValueSize) {
  StyleVariables vars1;
  StyleVariables vars2;
  vars1.SetValue(u"--x", CreateCustomIdent(u"foo"));
  vars2.SetValue(u"--x", CreateCustomIdent(u"bar"));
  vars2.SetValue(u"--y", CreateCustomIdent(u"foz"));
  EXPECT_FALSE(vars1 == vars2);
}

TEST(StyleVariablesTest, ManyValues) {
  StyleVariables vars1;
  for (int i = 0; i < 100; ++i) {
    vars1.SetData(PropertyName(i), CreateVariableData(PropertyText(i)));
  }
  StyleVariables vars2(vars1);
  for (int i = 100; i < 200; ++i) {
    vars2.SetData(PropertyName(i), CreateVariableData(PropertyText(i)));
  }
  EXPECT_FALSE(vars1 == vars2);

  for (int i = 0; i < 200; ++i) {
    const std::u16string name = PropertyName(i);
    if (i < 100) {
      ASSERT_TRUE(vars1.GetData(name).has_value());
      EXPECT_EQ((*vars1.GetData(name))->OriginalText(), PropertyText(i));
    } else {
      EXPECT_FALSE(vars1.GetData(name).has_value());
    }
    ASSERT_TRUE(vars2.GetData(name).has_value());
    EXPECT_EQ((*vars2.GetData(name))->OriginalText(), PropertyText(i));
  }
}

// As for a chain of elements that each set a property: every style keeps what
// the ones before it have, and none sees what a later one sets.
TEST(StyleVariablesTest, LongChain) {
  constexpr int kLength = 40;
  std::vector<StyleVariables> chain(1);
  for (int i = 0; i < kLength; ++i) {
    StyleVariables next = chain.back();
    next.SetData(PropertyName(i), CreateVariableData(PropertyText(i)));
    next.SetData(u"--depth", CreateVariableData(PropertyText(i)));
    chain.push_back(next);
  }
  for (int i = 1; i <= kLength; ++i) {
    EXPECT_EQ((*chain[i].GetData(u"--depth"))->OriginalText(),
              PropertyText(i - 1));
    EXPECT_EQ((*chain[i].GetData(PropertyName(0)))->OriginalText(),
              PropertyText(0));
    EXPECT_EQ((*chain[i].GetData(PropertyName(i - 1)))->OriginalText(),
              PropertyText(i - 1));
    EXPECT_FALSE(chain[i].GetData(PropertyName(i)).has_value());
    EXPECT_FALSE(chain[i] == chain[i - 1]);
  }

  // The same properties, whatever styles they were set in.
  StyleVariables at_once;
  for (int i = 0; i < kLength; ++i) {
    at_once.SetData(PropertyName(i), CreateVariableData(PropertyText(i)));
  }
  at_once.SetData(u"--depth", CreateVariableData(PropertyText(kLength - 1)));
  EXPECT_TRUE(at_once == chain.back());
}

// The children of an element that is deep in a chain.
TEST(StyleVariablesTest, SiblingsInLongChain) {
  for (int depth = 1; depth <= 20; ++depth) {
    SCOPED_TRACE(base::NumberToString(depth));
    StyleVariables parent;
    StyleVariables before;
    for (int i = 0; i < depth; ++i) {
      before = parent;
      parent.SetData(PropertyName(i), CreateVariableData(PropertyText(i)));
    }
    StyleVariables one = parent;
    one.SetData(u"--child", CreateVariableData(u"one"));
    StyleVariables two = parent;
    two.SetData(u"--child", CreateVariableData(u"two"));

    EXPECT_FALSE(one == two);
    EXPECT_FALSE(one == parent);
    two.SetData(u"--child", CreateVariableData(u"one"));
    EXPECT_TRUE(one == two);
    for (int i = 0; i < depth; ++i) {
      ASSERT_TRUE(one.GetData(PropertyName(i)).has_value());
      EXPECT_EQ(*one.GetData(PropertyName(i)),
                *parent.GetData(PropertyName(i)));
    }
    EXPECT_FALSE(before.GetData(u"--child").has_value());

    // What the parent gets later is for its later children alone.
    parent.SetData(u"--late", CreateVariableData(u"late"));
    StyleVariables late = parent;
    late.SetData(u"--child", CreateVariableData(u"one"));
    EXPECT_TRUE(late.GetData(u"--late").has_value());
    EXPECT_FALSE(one.GetData(u"--late").has_value());
    EXPECT_FALSE(late == one);
  }
}

// As for the children of one element, which may set what it has or more.
TEST(StyleVariablesTest, Siblings) {
  StyleVariables parent;
  for (int i = 0; i < 10; ++i) {
    parent.SetData(PropertyName(i), CreateVariableData(PropertyText(i)));
  }
  const auto child = [&](std::u16string_view name, std::u16string_view text) {
    StyleVariables variables = parent;
    variables.SetData(name, CreateVariableData(text));
    return variables;
  };
  const StyleVariables same = child(u"--prop-1", u"value1");
  const StyleVariables other = child(u"--prop-1", u"other");
  const StyleVariables more = child(u"--more", u"value");
  EXPECT_TRUE(same == parent);
  EXPECT_TRUE(parent == same);
  EXPECT_TRUE(other == child(u"--prop-1", u"other"));
  EXPECT_TRUE(more == child(u"--more", u"value"));
  EXPECT_FALSE(other == parent);
  EXPECT_FALSE(parent == other);
  EXPECT_FALSE(other == same);
  EXPECT_FALSE(more == parent);
  EXPECT_FALSE(parent == more);
  EXPECT_FALSE(more == other);

  // The values are set apart from the data.
  StyleVariables with_value = parent;
  with_value.SetValue(u"--prop-1", CreateCustomIdent(u"value1"));
  EXPECT_FALSE(with_value == parent);
  EXPECT_FALSE(parent == with_value);

  // A grandchild that sets back what its parent changed.
  StyleVariables grandchild = other;
  grandchild.SetData(u"--prop-1", CreateVariableData(u"value1"));
  EXPECT_TRUE(grandchild == parent);
  EXPECT_FALSE(grandchild == other);
}

// A property that is invalid at computed-value time differs from an unset one.
TEST(StyleVariablesTest, InvalidIsNotUnset) {
  StyleVariables vars1;
  vars1.SetData(u"--x", nullptr);
  vars1.SetData(u"--y", nullptr);
  const StyleVariables vars2;
  EXPECT_FALSE(vars1 == vars2);
  EXPECT_FALSE(vars2 == vars1);
}

}  // namespace mitto
