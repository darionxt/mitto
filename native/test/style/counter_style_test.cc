// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's own tests of what counter styles write, with others for the names
// that a map knows. Those of `speak-as`, and of `prefix` and `suffix`, are left
// out.
//
// Upstream: third_party/blink/renderer/core/css/counter_style_map_test.cc
// Upstream: third_party/blink/renderer/core/css/counter_style_test.cc

#include "mitto/style/counter_style.h"

#include <array>
#include <limits>
#include <memory>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_value.h"
#include "mitto/css/style_rule.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/style/counter_style_map.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The counter styles that a sheet alone defines, in the tree of a document or
// of a shadow root in that of `outer`.
class Styles {
 public:
  explicit Styles(std::u16string_view sheet = {},
                  const Styles* outer = nullptr) {
    CounterStyleMap::Rules rules;
    const std::unique_ptr<StyleSheetRules> parsed =
        ParseStyleSheet(sheet, MakeTestParserContext());
    for (const scoped_refptr<const StyleRuleBase>& rule : parsed->child_rules) {
      const auto& counter_style = To<StyleRuleCounterStyle>(*rule);
      if (CounterStyle::HasValidSymbols(counter_style)) {
        rules.push_back(base::WrapRefCounted(&counter_style));
      }
    }
    map_ = base::MakeRefCounted<CounterStyleMap>(
        rules, outer ? outer->map_
                     : base::MakeRefCounted<CounterStyleMap>(
                           bindings::RuntimeFeatureSet::Stable()));
  }

  std::string Write(std::u16string_view name, int value) const {
    return base::UTF16ToUTF8(map_->Find(name).GenerateRepresentation(value));
  }

 private:
  scoped_refptr<const CounterStyleMap> map_;
};

// What the style that `symbols` describes writes.
std::string WriteWith(std::u16string_view symbols, int value) {
  const scoped_refptr<const CssValue> style = ParseTestValue(
      CssPropertyId::kListStyleType, symbols, *MakeTestParserContext());
  return base::UTF16ToUTF8(
      CounterStyle::CreateAnonymous(To<CssSymbolsValue>(*style))
          ->GenerateRepresentation(value));
}

}  // namespace

TEST(CounterStyleTest, NumericAlgorithm) {
  const Styles styles;
  EXPECT_EQ(styles.Write(u"decimal", -123), "-123");
  EXPECT_EQ(styles.Write(u"decimal", 0), "0");
  EXPECT_EQ(styles.Write(u"decimal", 456), "456");
}

TEST(CounterStyleTest, AdditiveAlgorithm) {
  const Styles styles;
  EXPECT_EQ(styles.Write(u"upper-roman", 1), "I");
  EXPECT_EQ(styles.Write(u"upper-roman", 444), "CDXLIV");
  EXPECT_EQ(styles.Write(u"upper-roman", 3999), "MMMCMXCIX");

  // Can't represent 0. Fallback to 'decimal'.
  EXPECT_EQ(styles.Write(u"upper-roman", 0), "0");
}

TEST(CounterStyleTest, ExtendsAdditive) {
  const Styles styles(
      uR"CSS(
    @counter-style foo { system: extends upper-roman; }
  )CSS");
  EXPECT_EQ(styles.Write(u"foo", 1), "I");
  EXPECT_EQ(styles.Write(u"foo", 444), "CDXLIV");
  EXPECT_EQ(styles.Write(u"foo", 3999), "MMMCMXCIX");

  // Can't represent 0. Fallback to 'decimal'.
  EXPECT_EQ(styles.Write(u"foo", 0), "0");
}

TEST(CounterStyleTest, SymbolsFunction) {
  // The default system is 'symbolic'.
  EXPECT_EQ(WriteWith(u"symbols('a' 'b' 'c')", 1), "a");
  EXPECT_EQ(WriteWith(u"symbols('a' 'b' 'c')", 3), "c");
  EXPECT_EQ(WriteWith(u"symbols('a' 'b' 'c')", 4), "aa");
  // Out-of-range values fall back to 'decimal'.
  EXPECT_EQ(WriteWith(u"symbols('a' 'b' 'c')", 0), "0");
  EXPECT_EQ(WriteWith(u"symbols('a' 'b' 'c')", -2), "-2");

  EXPECT_EQ(WriteWith(u"symbols(cyclic 'a' 'b')", 1), "a");
  EXPECT_EQ(WriteWith(u"symbols(cyclic 'a' 'b')", 2), "b");
  EXPECT_EQ(WriteWith(u"symbols(cyclic 'a' 'b')", 3), "a");

  EXPECT_EQ(WriteWith(u"symbols(numeric '0' '1')", 0), "0");
  EXPECT_EQ(WriteWith(u"symbols(numeric '0' '1')", 1), "1");
  EXPECT_EQ(WriteWith(u"symbols(numeric '0' '1')", 2), "10");

  EXPECT_EQ(WriteWith(u"symbols(alphabetic 'a' 'b')", 1), "a");
  EXPECT_EQ(WriteWith(u"symbols(alphabetic 'a' 'b')", 2), "b");
  EXPECT_EQ(WriteWith(u"symbols(alphabetic 'a' 'b')", 3), "aa");

  // The 'fixed' system always starts at 1; out-of-range values fall back to
  // 'decimal'.
  EXPECT_EQ(WriteWith(u"symbols(fixed 'a' 'b')", 1), "a");
  EXPECT_EQ(WriteWith(u"symbols(fixed 'a' 'b')", 2), "b");
  EXPECT_EQ(WriteWith(u"symbols(fixed 'a' 'b')", 3), "3");
  EXPECT_EQ(WriteWith(u"symbols(fixed 'a' 'b')", 0), "0");
}

TEST(CounterStyleTest, AdditiveLengthLimit) {
  const Styles styles(
      uR"CSS(
    @counter-style foo { system: additive; additive-symbols: 1 I; }
  )CSS");
  EXPECT_EQ(styles.Write(u"foo", 1), "I");
  EXPECT_EQ(styles.Write(u"foo", 2), "II");
  EXPECT_EQ(styles.Write(u"foo", 3), "III");

  // Length limit exceeded. Fallback to 'decimal'.
  EXPECT_EQ(styles.Write(u"foo", 1000000), "1000000");
}

TEST(CounterStyleTest, AdditiveWithZero) {
  const Styles styles(
      uR"CSS(
    @counter-style foo { system: additive; additive-symbols: 1 I, 0 O; }
  )CSS");
  EXPECT_EQ(styles.Write(u"foo", 0), "O");
  EXPECT_EQ(styles.Write(u"foo", 1), "I");
  EXPECT_EQ(styles.Write(u"foo", 2), "II");
  EXPECT_EQ(styles.Write(u"foo", 3), "III");
}

TEST(CounterStyleTest, AlphabeticAlgorithm) {
  const Styles styles;
  EXPECT_EQ(styles.Write(u"lower-alpha", 1), "a");
  EXPECT_EQ(styles.Write(u"lower-alpha", 28), "ab");
  EXPECT_EQ(styles.Write(u"lower-alpha", 26 + 26 * 26 * 3 + 2), "cab");
}

TEST(CounterStyleTest, CyclicAlgorithm) {
  const Styles styles(
      uR"CSS(
    @counter-style foo { system: cyclic; symbols: A B C; }
  )CSS");
  EXPECT_EQ(styles.Write(u"foo", -100), "B");
  EXPECT_EQ(styles.Write(u"foo", -1), "B");
  EXPECT_EQ(styles.Write(u"foo", 0), "C");
  EXPECT_EQ(styles.Write(u"foo", 1), "A");
  EXPECT_EQ(styles.Write(u"foo", 2), "B");
  EXPECT_EQ(styles.Write(u"foo", 3), "C");
  EXPECT_EQ(styles.Write(u"foo", 4), "A");
  EXPECT_EQ(styles.Write(u"foo", 100), "A");
}

TEST(CounterStyleTest, FixedAlgorithm) {
  const Styles styles;
  EXPECT_EQ(styles.Write(u"cjk-earthly-branch", 1), "\u5B50");
  EXPECT_EQ(styles.Write(u"cjk-earthly-branch", 12), "\u4EA5");

  // Fallback to cjk-decimal
  EXPECT_EQ(styles.Write(u"cjk-earthly-branch", -1), "-1");
  EXPECT_EQ(styles.Write(u"cjk-earthly-branch", 0), "\u3007");
}

TEST(CounterStyleTest, SymbolicAlgorithm) {
  const Styles styles(
      uR"CSS(
    @counter-style upper-alpha-legal {
      system: symbolic;
      symbols: A B C D E F G H I J K L M
               N O P Q R S T U V W X Y Z;
    }
  )CSS");
  EXPECT_EQ(styles.Write(u"upper-alpha-legal", 1), "A");
  EXPECT_EQ(styles.Write(u"upper-alpha-legal", 28), "BB");
  EXPECT_EQ(styles.Write(u"upper-alpha-legal", 55), "CCC");

  // Length limit exceeded. Fallback to 'decimal'.
  EXPECT_EQ(styles.Write(u"upper-alpha-legal", 1000000), "1000000");
}

TEST(CounterStyleTest, CyclicFallback) {
  const Styles styles(
      uR"CSS(
    @counter-style foo {
      system: fixed;
      symbols: A B;
      fallback: bar;
    }

    @counter-style bar {
      system: fixed;
      symbols: C D E F;
      fallback: baz;
    }

    @counter-style baz {
      system: additive;
      additive-symbols: 5 V;
      fallback: foo;
    }
  )CSS");
  // foo -> bar
  EXPECT_EQ(styles.Write(u"foo", 3), "E");

  // bar -> baz
  EXPECT_EQ(styles.Write(u"bar", 5), "V");

  // baz -> foo
  EXPECT_EQ(styles.Write(u"baz", 1), "A");

  // baz -> foo -> bar
  EXPECT_EQ(styles.Write(u"baz", 4), "F");

  // foo -> bar -> baz -> foo. Break fallback cycle with 'decimal'.
  EXPECT_EQ(styles.Write(u"foo", 6), "6");
}

TEST(CounterStyleTest, CustomNegative) {
  const Styles styles(
      uR"CSS(
    @counter-style financial-decimal {
      system: extends decimal;
      negative: '(' ')';
    }

    @counter-style extended {
      system: extends financial-decimal;
    }
  )CSS");
  // Getting custom 'negative' directly from descriptor value.
  EXPECT_EQ(styles.Write(u"financial-decimal", -999), "(999)");
  EXPECT_EQ(styles.Write(u"financial-decimal", -1), "(1)");
  EXPECT_EQ(styles.Write(u"financial-decimal", 0), "0");
  EXPECT_EQ(styles.Write(u"financial-decimal", 1), "1");
  EXPECT_EQ(styles.Write(u"financial-decimal", 99), "99");

  // Getting custom 'negative' indirectly by extending a counter style.
  EXPECT_EQ(styles.Write(u"extended", -999), "(999)");
  EXPECT_EQ(styles.Write(u"extended", -1), "(1)");
  EXPECT_EQ(styles.Write(u"extended", 0), "0");
  EXPECT_EQ(styles.Write(u"extended", 1), "1");
  EXPECT_EQ(styles.Write(u"extended", 99), "99");
}

TEST(CounterStyleTest, CustomPad) {
  const Styles styles(
      uR"CSS(
    @counter-style financial-decimal-pad {
      system: extends decimal;
      negative: '(' ')';
      pad: 4 '0';
    }

    @counter-style extended {
      system: extends financial-decimal-pad;
    }
  )CSS");
  // Getting custom 'pad' directly from descriptor value.
  EXPECT_EQ(styles.Write(u"financial-decimal-pad", -99), "(99)");
  EXPECT_EQ(styles.Write(u"financial-decimal-pad", -1), "(01)");
  EXPECT_EQ(styles.Write(u"financial-decimal-pad", 0), "0000");
  EXPECT_EQ(styles.Write(u"financial-decimal-pad", 1), "0001");
  EXPECT_EQ(styles.Write(u"financial-decimal-pad", 99), "0099");

  // Getting custom 'pad' indirectly by extending a counter style.
  EXPECT_EQ(styles.Write(u"extended", -99), "(99)");
  EXPECT_EQ(styles.Write(u"extended", -1), "(01)");
  EXPECT_EQ(styles.Write(u"extended", 0), "0000");
  EXPECT_EQ(styles.Write(u"extended", 1), "0001");
  EXPECT_EQ(styles.Write(u"extended", 99), "0099");
}

TEST(CounterStyleTest, PadOfRelativeLengths) {
  // Against the defaults of the media's values, as Chrome reads them.
  const Styles styles(
      uR"CSS(
    @counter-style cap { system: extends decimal; pad: calc(1cap / 1px) '0'; }
    @counter-style ex { system: extends decimal; pad: calc(1ex / 1px) '0'; }
    @counter-style lh { system: extends decimal; pad: calc(1lh / 1px) '0'; }
    @counter-style vw { system: extends decimal; pad: calc(1vw / 1px) '0'; }
  )CSS");
  EXPECT_EQ(styles.Write(u"cap", 1), "0000000000000001");
  EXPECT_EQ(styles.Write(u"ex", 1), "00000001");
  EXPECT_EQ(styles.Write(u"lh", 1), "1");
  EXPECT_EQ(styles.Write(u"vw", 1), "1");
}

TEST(CounterStyleTest, PadLengthLimit) {
  const Styles styles(
      uR"CSS(
    @counter-style foo {
      system: extends decimal;
      pad: 1000 '0';
    }
  )CSS");
  // Pad length is too long. Fallback to 'decimal'.
  EXPECT_EQ(styles.Write(u"foo", 0), "0");
}

TEST(CounterStyleTest, SymbolicWithExtendedRange) {
  const Styles styles(
      uR"CSS(
    @counter-style base {
      system: symbolic;
      symbols: A B;
    }

    @counter-style custom {
      system: extends base;
      range: infinite -2, 0 infinite;
    }

    @counter-style extended {
      system: extends custom;
    }
  )CSS");
  // Getting custom 'range' directly from descriptor value.
  EXPECT_EQ(styles.Write(u"custom", -3), "-AA");
  EXPECT_EQ(styles.Write(u"custom", -2), "-B");
  // -1 is out of 'range' value. Fallback to 'decimal'
  EXPECT_EQ(styles.Write(u"custom", -1), "-1");
  // 0 is within 'range' but not representable. Fallback to 'decimal'.
  EXPECT_EQ(styles.Write(u"custom", 0), "0");
  EXPECT_EQ(styles.Write(u"custom", 1), "A");

  // Getting custom 'range' indirectly by extending a counter style.
  EXPECT_EQ(styles.Write(u"extended", -3), "-AA");
  EXPECT_EQ(styles.Write(u"extended", -2), "-B");
  EXPECT_EQ(styles.Write(u"extended", -1), "-1");
  EXPECT_EQ(styles.Write(u"extended", 0), "0");
  EXPECT_EQ(styles.Write(u"extended", 1), "A");
}

TEST(CounterStyleTest, AdditiveWithExtendedRange) {
  const Styles styles(
      uR"CSS(
    @counter-style base {
      system: additive;
      additive-symbols: 2 B, 1 A;
    }

    @counter-style custom {
      system: extends base;
      range: infinite -2, 0 infinite;
    }

    @counter-style extended {
      system: extends custom;
    }
  )CSS");
  // Getting custom 'range' directly from descriptor value.
  EXPECT_EQ(styles.Write(u"custom", -3), "-BA");
  EXPECT_EQ(styles.Write(u"custom", -2), "-B");
  // -1 is out of 'range' value. Fallback to 'decimal'.
  EXPECT_EQ(styles.Write(u"custom", -1), "-1");
  // 0 is within 'range' but not representable. Fallback to 'decimal'.
  EXPECT_EQ(styles.Write(u"custom", 0), "0");
  EXPECT_EQ(styles.Write(u"custom", 1), "A");

  // Getting custom 'range' indirectly by extending a counter style.
  EXPECT_EQ(styles.Write(u"extended", -3), "-BA");
  EXPECT_EQ(styles.Write(u"extended", -2), "-B");
  EXPECT_EQ(styles.Write(u"extended", -1), "-1");
  EXPECT_EQ(styles.Write(u"extended", 0), "0");
  EXPECT_EQ(styles.Write(u"extended", 1), "A");
}

TEST(CounterStyleTest, CustomFirstSymbolValue) {
  const Styles styles(
      uR"CSS(
    @counter-style base {
      system: fixed 2;
      symbols: A B C;
    }

    @counter-style extended {
      system: extends base;
    }
  )CSS");
  // Getting custom first symbol value directly from descriptor value.
  EXPECT_EQ(styles.Write(u"base", 1), "1");
  EXPECT_EQ(styles.Write(u"base", 2), "A");
  EXPECT_EQ(styles.Write(u"base", 3), "B");
  EXPECT_EQ(styles.Write(u"base", 4), "C");
  EXPECT_EQ(styles.Write(u"base", 5), "5");

  // Getting custom first symbol value indirectly using 'extends'.
  EXPECT_EQ(styles.Write(u"extended", 1), "1");
  EXPECT_EQ(styles.Write(u"extended", 2), "A");
  EXPECT_EQ(styles.Write(u"extended", 3), "B");
  EXPECT_EQ(styles.Write(u"extended", 4), "C");
  EXPECT_EQ(styles.Write(u"extended", 5), "5");
}

TEST(CounterStyleTest, ExtremeValuesCyclic) {
  const Styles styles(
      uR"CSS(
    @counter-style cyclic { system: cyclic; symbols: A B C; }
  )CSS");
  EXPECT_EQ(styles.Write(u"cyclic", std::numeric_limits<int>::min()), "A");
  EXPECT_EQ(styles.Write(u"cyclic", std::numeric_limits<int>::max()), "A");
}

TEST(CounterStyleTest, ExtremeValuesNumeric) {
  const Styles styles(
      uR"CSS(
    @counter-style numeric { system: numeric; symbols: '0' '1' '2' '3' '4' '5' '6' '7' '8' '9' A B C D E F }
  )CSS");
  EXPECT_EQ(styles.Write(u"numeric", std::numeric_limits<int>::min()),
            "-80000000");
  EXPECT_EQ(styles.Write(u"numeric", std::numeric_limits<int>::max()),
            "7FFFFFFF");
}

TEST(CounterStyleTest, ExtremeValuesAlphabetic) {
  const Styles styles(
      uR"CSS(
    @counter-style alphabetic { system: alphabetic; symbols: A B C; range: infinite infinite; }
  )CSS");
  EXPECT_EQ(styles.Write(u"alphabetic", std::numeric_limits<int>::min()),
            "-ABAABABBBAACCCACACCB");
  EXPECT_EQ(styles.Write(u"alphabetic", std::numeric_limits<int>::max()),
            "ABAABABBBAACCCACACCA");
}

TEST(CounterStyleTest, ExtremeValuesAdditive) {
  const Styles styles(
      uR"CSS(
    @counter-style additive { system: additive; range: infinite infinite;additive-symbols: 2000000000 '2B',                   100000000 '1CM',                    40000000 '4DM',                     7000000 '7M',                      400000 '4CK',                       80000 '8DK',                        3000 '3K',                         600 '6C',                          40 '4D',                           8 '8I',                           7 '7I'; }
  )CSS");
  EXPECT_EQ(styles.Write(u"additive", std::numeric_limits<int>::min()),
            "-2B1CM4DM7M4CK8DK3K6C4D8I");
  EXPECT_EQ(styles.Write(u"additive", std::numeric_limits<int>::max()),
            "2B1CM4DM7M4CK8DK3K6C4D7I");
}

TEST(CounterStyleTest, ExtremeValuesSymbolic) {
  const Styles styles(
      uR"CSS(
    @counter-style symbolic { system: symbolic; symbols: A B C; range: infinite infinite; }
  )CSS");
  // No symbolic counter style can possibly represent such large values without
  // exceeding the length limit. Always fallbacks to 'decimal'.
  EXPECT_EQ(styles.Write(u"symbolic", std::numeric_limits<int>::min()),
            "-2147483648");
  EXPECT_EQ(styles.Write(u"symbolic", std::numeric_limits<int>::max()),
            "2147483647");
}

TEST(CounterStyleTest, ExtremeValuesFixed) {
  const Styles styles(
      uR"CSS(
    @counter-style fixed { system: fixed 2147483646; symbols: A B C D; }
    @counter-style lowest { system: fixed -2147483648; symbols: A B C D; }
  )CSS");
  // An int subtraction would overflow and return 2 as the result.
  EXPECT_EQ(styles.Write(u"fixed", std::numeric_limits<int>::min()),
            "-2147483648");
  EXPECT_EQ(styles.Write(u"fixed", std::numeric_limits<int>::max()), "B");
  EXPECT_EQ(styles.Write(u"lowest", std::numeric_limits<int>::min()), "A");
  EXPECT_EQ(styles.Write(u"lowest", std::numeric_limits<int>::max()),
            "2147483647");
}

TEST(CounterStyleTest, Hebrew) {
  const Styles styles(
      uR"CSS(
    @counter-style hebrew-as-specced {
    system: additive;
    range: 1 10999;
    additive-symbols: 10000 \5D9\5F3, 9000 \5D8\5F3, 8000 \5D7\5F3, 7000 \5D6\5F3, 6000 \5D5\5F3, 5000 \5D4\5F3, 4000 \5D3\5F3, 3000 \5D2\5F3, 2000 \5D1\5F3, 1000 \5D0\5F3, 400 \5EA, 300 \5E9, 200 \5E8, 100 \5E7, 90 \5E6, 80 \5E4, 70 \5E2, 60 \5E1, 50 \5E0, 40 \5DE, 30 \5DC, 20 \5DB, 19 \5D9\5D8, 18 \5D9\5D7, 17 \5D9\5D6, 16 \5D8\5D6, 15 \5D8\5D5, 10 \5D9, 9 \5D8, 8 \5D7, 7 \5D6, 6 \5D5, 5 \5D4, 4 \5D3, 3 \5D2, 2 \5D1, 1 \5D0;
  }
  )CSS");
  // Verifies that our 'hebrew' implementation matches the spec in the
  // officially specified range 1-10999.
  // https://drafts.csswg.org/css-counter-styles-3/#hebrew
  for (int value = 1; value <= 10999; ++value) {
    EXPECT_EQ(styles.Write(u"hebrew", value),
              styles.Write(u"hebrew-as-specced", value));
  }
}

TEST(CounterStyleTest, LowerArmenian) {
  const Styles styles(
      uR"CSS(
    @counter-style lower-armenian-as-specced {
    system: additive;
    range: 1 9999;
    additive-symbols: 9000 "\584", 8000 "\583", 7000 "\582", 6000 "\581", 5000 "\580", 4000 "\57F", 3000 "\57E", 2000 "\57D", 1000 "\57C", 900 "\57B", 800 "\57A", 700 "\579", 600 "\578", 500 "\577", 400 "\576", 300 "\575", 200 "\574", 100 "\573", 90 "\572", 80 "\571", 70 "\570", 60 "\56F", 50 "\56E", 40 "\56D", 30 "\56C", 20 "\56B", 10 "\56A", 9 "\569", 8 "\568", 7 "\567", 6 "\566", 5 "\565", 4 "\564", 3 "\563", 2 "\562", 1 "\561";
  }
  )CSS");
  // Verifies that our 'lower-armenian' implementation matches the spec in the
  // officially specified range 1-9999.
  // https://drafts.csswg.org/css-counter-styles-3/#valdef-counter-style-name-lower-armenian
  for (int value = 1; value <= 9999; ++value) {
    EXPECT_EQ(styles.Write(u"lower-armenian", value),
              styles.Write(u"lower-armenian-as-specced", value));
  }
}

TEST(CounterStyleTest, UpperArmenian) {
  const Styles styles(
      uR"CSS(
    @counter-style upper-armenian-as-specced {
    system: additive;
    range: 1 9999;
    additive-symbols: 9000 \554, 8000 \553, 7000 \552, 6000 \551, 5000 \550, 4000 \54F, 3000 \54E, 2000 \54D, 1000 \54C, 900 \54B, 800 \54A, 700 \549, 600 \548, 500 \547, 400 \546, 300 \545, 200 \544, 100 \543, 90 \542, 80 \541, 70 \540, 60 \53F, 50 \53E, 40 \53D, 30 \53C, 20 \53B, 10 \53A, 9 \539, 8 \538, 7 \537, 6 \536, 5 \535, 4 \534, 3 \533, 2 \532, 1 \531;
  }
  )CSS");
  // Verifies that our 'upper-armenian' implementation matches the spec in the
  // officially specified range 1-9999.
  // https://drafts.csswg.org/css-counter-styles-3/#valdef-counter-style-name-upper-armenian
  for (int value = 1; value <= 9999; ++value) {
    EXPECT_EQ(styles.Write(u"upper-armenian", value),
              styles.Write(u"upper-armenian-as-specced", value));
  }
}

TEST(CounterStyleTest, ExtendArmenianRangeToIncludeZero) {
  const Styles styles(
      uR"CSS(
    @counter-style extends-lower-armenian {
    system: extends lower-armenian;
    range: 0 infinity;
  }
    @counter-style extends-upper-armenian {
    system: extends upper-armenian;
    range: 0 infinity;
  }
  )CSS");
  // 'lower-armenian' and 'upper-armenian' counter styles cannot represent 0.
  // Even if we extend them to include 0 into the range, we still fall back.
  EXPECT_EQ(styles.Write(u"extends-lower-armenian", 0), "0");

  EXPECT_EQ(styles.Write(u"extends-upper-armenian", 0), "0");
}

TEST(CounterStyleTest, ExtendArmenianRangeToAuto) {
  const Styles styles(
      uR"CSS(
    @counter-style extends-lower-armenian {
    system: extends lower-armenian;
    range: auto;
  }
    @counter-style extends-upper-armenian {
    system: extends upper-armenian;
    range: 0 auto;
  }
  )CSS");
  // 'lower-armenian' and 'upper-armenian' counter styles cannot represent 0,
  // even if we extend their range to 'auto'.
  EXPECT_EQ(styles.Write(u"extends-lower-armenian", 0), "0");

  EXPECT_EQ(styles.Write(u"extends-upper-armenian", 0), "0");
}

TEST(CounterStyleTest, KoreanHangulFormal) {
  const Styles styles(
      uR"CSS(
    @counter-style korean-hangul-formal-as-specced {
    system: additive;
    range: -9999 9999;
    additive-symbols: 9000 \AD6C\CC9C, 8000 \D314\CC9C, 7000 \CE60\CC9C, 6000 \C721\CC9C, 5000 \C624\CC9C, 4000 \C0AC\CC9C, 3000 \C0BC\CC9C, 2000 \C774\CC9C, 1000 \C77C\CC9C, 900 \AD6C\BC31, 800 \D314\BC31, 700 \CE60\BC31, 600 \C721\BC31, 500 \C624\BC31, 400 \C0AC\BC31, 300 \C0BC\BC31, 200 \C774\BC31, 100 \C77C\BC31, 90 \AD6C\C2ED, 80 \D314\C2ED, 70 \CE60\C2ED, 60 \C721\C2ED, 50 \C624\C2ED, 40 \C0AC\C2ED, 30 \C0BC\C2ED, 20 \C774\C2ED, 10 \C77C\C2ED, 9 \AD6C, 8 \D314, 7 \CE60, 6 \C721, 5 \C624, 4 \C0AC, 3 \C0BC, 2 \C774, 1 \C77C, 0 \C601;
    negative: "\B9C8\C774\B108\C2A4  ";
  }
  )CSS");
  // Verifies that our 'korean-hangul-formal' implementation matches the spec in
  // the officially specified range 1-9999.
  // https://drafts.csswg.org/css-counter-styles-3/#korean-hangul-formal
  for (int value = -9999; value <= 9999; ++value) {
    EXPECT_EQ(styles.Write(u"korean-hangul-formal", value),
              styles.Write(u"korean-hangul-formal-as-specced", value));
  }
}

TEST(CounterStyleTest, KoreanHanjaFormal) {
  const Styles styles(
      uR"CSS(
    @counter-style korean-hanja-formal-as-specced {
    system: additive;
    range: -9999 9999;
    additive-symbols: 9000 \4E5D\4EDF, 8000 \516B\4EDF, 7000 \4E03\4EDF, 6000 \516D\4EDF, 5000 \4E94\4EDF, 4000 \56DB\4EDF, 3000 \53C3\4EDF, 2000 \8CB3\4EDF, 1000 \58F9\4EDF, 900 \4E5D\767E, 800 \516B\767E, 700 \4E03\767E, 600 \516D\767E, 500 \4E94\767E, 400 \56DB\767E, 300 \53C3\767E, 200 \8CB3\767E, 100 \58F9\767E, 90 \4E5D\62FE, 80 \516B\62FE, 70 \4E03\62FE, 60 \516D\62FE, 50 \4E94\62FE, 40 \56DB\62FE, 30 \53C3\62FE, 20 \8CB3\62FE, 10 \58F9\62FE, 9 \4E5D, 8 \516B, 7 \4E03, 6 \516D, 5 \4E94, 4 \56DB, 3 \53C3, 2 \8CB3, 1 \58F9, 0 \96F6;
    negative: "\B9C8\C774\B108\C2A4  ";
  }
  )CSS");
  // Verifies that our 'korean-hanja-formal' implementation matches the spec in
  // the officially specified range 1-9999.
  // https://drafts.csswg.org/css-counter-styles-3/#korean-hanja-formal
  for (int value = -9999; value <= 9999; ++value) {
    EXPECT_EQ(styles.Write(u"korean-hanja-formal", value),
              styles.Write(u"korean-hanja-formal-as-specced", value));
  }
}

TEST(CounterStyleTest, KoreanHanjaInformal) {
  const Styles styles(
      uR"CSS(
    @counter-style korean-hanja-informal-as-specced {
    system: additive;
    range: -9999 9999;
    additive-symbols: 9000 \4E5D\5343, 8000 \516B\5343, 7000 \4E03\5343, 6000 \516D\5343, 5000 \4E94\5343, 4000 \56DB\5343, 3000 \4E09\5343, 2000 \4E8C\5343, 1000 \5343, 900 \4E5D\767E, 800 \516B\767E, 700 \4E03\767E, 600 \516D\767E, 500 \4E94\767E, 400 \56DB\767E, 300 \4E09\767E, 200 \4E8C\767E, 100 \767E, 90 \4E5D\5341, 80 \516B\5341, 70 \4E03\5341, 60 \516D\5341, 50 \4E94\5341, 40 \56DB\5341, 30 \4E09\5341, 20 \4E8C\5341, 10 \5341, 9 \4E5D, 8 \516B, 7 \4E03, 6 \516D, 5 \4E94, 4 \56DB, 3 \4E09, 2 \4E8C, 1 \4E00, 0 \96F6;
    negative: "\B9C8\C774\B108\C2A4  ";
  }
  )CSS");
  // Verifies that our 'korean-hanja-informal' implementation matches the spec
  // in the officially specified range 1-9999.
  // https://drafts.csswg.org/css-counter-styles-3/#korean-hanja-informal
  for (int value = -9999; value <= 9999; ++value) {
    EXPECT_EQ(styles.Write(u"korean-hanja-informal", value),
              styles.Write(u"korean-hanja-informal-as-specced", value));
  }
}

TEST(CounterStyleTest, EthiopicNumeric) {
  const Styles styles;
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 1), "\u1369");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 2), "\u136A");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 3), "\u136B");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 4), "\u136C");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 5), "\u136D");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 6), "\u136E");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 7), "\u136F");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 8), "\u1370");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 9), "\u1371");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 10), "\u1372");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 11), "\u1372\u1369");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 12), "\u1372\u136A");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 43), "\u1375\u136B");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 77), "\u1378\u136F");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 80), "\u1379");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 99), "\u137A\u1371");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 100), "\u137B");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 101), "\u137B\u1369");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 222), "\u136A\u137B\u1373\u136A");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 540), "\u136D\u137B\u1375");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 999), "\u1371\u137B\u137A\u1371");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 1000), "\u1372\u137B");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 1005), "\u1372\u137B\u136D");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 1060), "\u1372\u137B\u1377");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 1065),
            "\u1372\u137B\u1377\u136D");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 1800), "\u1372\u1370\u137B");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 1860),
            "\u1372\u1370\u137B\u1377");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 1865),
            "\u1372\u1370\u137B\u1377\u136D");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 5865),
            "\u1376\u1370\u137B\u1377\u136D");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 7005), "\u1378\u137B\u136D");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 7800), "\u1378\u1370\u137B");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 7864),
            "\u1378\u1370\u137B\u1377\u136C");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 9999),
            "\u137A\u1371\u137B\u137A\u1371");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 10000), "\u137C");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 78010092),
            "\u1378\u1370\u137B\u1369\u137C\u137A\u136A");
  EXPECT_EQ(styles.Write(u"ethiopic-numeric", 1000001), "\u137B\u137C\u1369");
}

// Every style that Chrome has by itself, as Chrome for Testing 157.0.8103.79
// writes with it.
TEST(CounterStyleTest, Predefined) {
  static constexpr std::array<int, 6> kValues = {-1, 0, 1, 28, 1984, 54321};
  struct {
    std::u16string_view name;
    std::array<std::string_view, kValues.size()> texts;
  } constexpr kCases[] = {
      {u"decimal", {"-1", "0", "1", "28", "1984", "54321"}},
      {u"decimal-leading-zero", {"-1", "00", "01", "28", "1984", "54321"}},
      {u"arabic-indic",
       {"-\u0661", "\u0660", "\u0661", "\u0662\u0668",
        "\u0661\u0669\u0668\u0664", "\u0665\u0664\u0663\u0662\u0661"}},
      {u"armenian",
       {"-1", "0", "\u0531", "\u053b\u0538", "\u054c\u054b\u0541\u0534",
        "\u0535\u0302\u054f\u0545\u053b\u0531"}},
      {u"upper-armenian",
       {"-1", "0", "\u0531", "\u053b\u0538", "\u054c\u054b\u0541\u0534",
        "\u0535\u0302\u054f\u0545\u053b\u0531"}},
      {u"lower-armenian",
       {"-1", "0", "\u0561", "\u056b\u0568", "\u057c\u057b\u0571\u0564",
        "\u0565\u0302\u057f\u0575\u056b\u0561"}},
      {u"bengali",
       {"-\u09e7", "\u09e6", "\u09e7", "\u09e8\u09ee",
        "\u09e7\u09ef\u09ee\u09ea", "\u09eb\u09ea\u09e9\u09e8\u09e7"}},
      {u"cambodian",
       {"-\u17e1", "\u17e0", "\u17e1", "\u17e2\u17e8",
        "\u17e1\u17e9\u17e8\u17e4", "\u17e5\u17e4\u17e3\u17e2\u17e1"}},
      {u"khmer",
       {"-\u17e1", "\u17e0", "\u17e1", "\u17e2\u17e8",
        "\u17e1\u17e9\u17e8\u17e4", "\u17e5\u17e4\u17e3\u17e2\u17e1"}},
      {u"cjk-decimal",
       {"-1", "\u3007", "\u4e00", "\u4e8c\u516b", "\u4e00\u4e5d\u516b\u56db",
        "\u4e94\u56db\u4e09\u4e8c\u4e00"}},
      {u"devanagari",
       {"-\u0967", "\u0966", "\u0967", "\u0968\u096e",
        "\u0967\u096f\u096e\u096a", "\u096b\u096a\u0969\u0968\u0967"}},
      {u"georgian",
       {"-1", "0", "\u10d0", "\u10d9\u10f1", "\u10e9\u10e8\u10de\u10d3",
        "54321"}},
      {u"gujarati",
       {"-\u0ae7", "\u0ae6", "\u0ae7", "\u0ae8\u0aee",
        "\u0ae7\u0aef\u0aee\u0aea", "\u0aeb\u0aea\u0ae9\u0ae8\u0ae7"}},
      {u"gurmukhi",
       {"-\u0a67", "\u0a66", "\u0a67", "\u0a68\u0a6e",
        "\u0a67\u0a6f\u0a6e\u0a6a", "\u0a6b\u0a6a\u0a69\u0a68\u0a67"}},
      {u"hebrew",
       {"-1", "\u05d0\u05e4\u05e1", "\u05d0", "\u05db\u05d7",
        "\u05d0\u05f3\u05ea\u05ea\u05e7\u05e4\u05d3",
        "\u05e0\u05d3\u05f3\u05e9\u05db\u05d0"}},
      {u"kannada",
       {"-\u0ce7", "\u0ce6", "\u0ce7", "\u0ce8\u0cee",
        "\u0ce7\u0cef\u0cee\u0cea", "\u0ceb\u0cea\u0ce9\u0ce8\u0ce7"}},
      {u"lao",
       {"-\u0ed1", "\u0ed0", "\u0ed1", "\u0ed2\u0ed8",
        "\u0ed1\u0ed9\u0ed8\u0ed4", "\u0ed5\u0ed4\u0ed3\u0ed2\u0ed1"}},
      {u"malayalam",
       {"-\u0d67", "\u0d66", "\u0d67", "\u0d68\u0d6e",
        "\u0d67\u0d6f\u0d6e\u0d6a", "\u0d6b\u0d6a\u0d69\u0d68\u0d67"}},
      {u"mongolian",
       {"-\u1811", "\u1810", "\u1811", "\u1812\u1818",
        "\u1811\u1819\u1818\u1814", "\u1815\u1814\u1813\u1812\u1811"}},
      {u"myanmar",
       {"-\u1041", "\u1040", "\u1041", "\u1042\u1048",
        "\u1041\u1049\u1048\u1044", "\u1045\u1044\u1043\u1042\u1041"}},
      {u"oriya",
       {"-\u0b67", "\u0b66", "\u0b67", "\u0b68\u0b6e",
        "\u0b67\u0b6f\u0b6e\u0b6a", "\u0b6b\u0b6a\u0b69\u0b68\u0b67"}},
      {u"persian",
       {"-\u06f1", "\u06f0", "\u06f1", "\u06f2\u06f8",
        "\u06f1\u06f9\u06f8\u06f4", "\u06f5\u06f4\u06f3\u06f2\u06f1"}},
      {u"lower-roman", {"-1", "0", "i", "xxviii", "mcmlxxxiv", "54321"}},
      {u"upper-roman", {"-1", "0", "I", "XXVIII", "MCMLXXXIV", "54321"}},
      {u"tamil",
       {"-\u0be7", "\u0be6", "\u0be7", "\u0be8\u0bee",
        "\u0be7\u0bef\u0bee\u0bea", "\u0beb\u0bea\u0be9\u0be8\u0be7"}},
      {u"telugu",
       {"-\u0c67", "\u0c66", "\u0c67", "\u0c68\u0c6e",
        "\u0c67\u0c6f\u0c6e\u0c6a", "\u0c6b\u0c6a\u0c69\u0c68\u0c67"}},
      {u"thai",
       {"-\u0e51", "\u0e50", "\u0e51", "\u0e52\u0e58",
        "\u0e51\u0e59\u0e58\u0e54", "\u0e55\u0e54\u0e53\u0e52\u0e51"}},
      {u"tibetan",
       {"-\u0f21", "\u0f20", "\u0f21", "\u0f22\u0f28",
        "\u0f21\u0f29\u0f28\u0f24", "\u0f25\u0f24\u0f23\u0f22\u0f21"}},
      {u"lower-alpha", {"-1", "0", "a", "ab", "bxh", "cbig"}},
      {u"lower-latin", {"-1", "0", "a", "ab", "bxh", "cbig"}},
      {u"upper-alpha", {"-1", "0", "A", "AB", "BXH", "CBIG"}},
      {u"upper-latin", {"-1", "0", "A", "AB", "BXH", "CBIG"}},
      {u"lower-greek",
       {"-1", "0", "\u03b1", "\u03b1\u03b4", "\u03b3\u03ba\u03c0",
        "\u03b3\u03c7\u03b7\u03b9"}},
      {u"hiragana",
       {"-1", "0", "\u3042", "\u3075", "\u308b\u305f", "\u306c\u3072\u3080"}},
      {u"hiragana-iroha",
       {"-1", "0", "\u3044", "\u304f", "\u3057\u306c", "\u3046\u304a\u3042"}},
      {u"katakana",
       {"-1", "0", "\u30a2", "\u30d5", "\u30eb\u30bf", "\u30cc\u30d2\u30e0"}},
      {u"katakana-iroha",
       {"-1", "0", "\u30a4", "\u30af", "\u30b7\u30cc", "\u30a6\u30aa\u30a2"}},
      {u"disc", {"\u2022", "\u2022", "\u2022", "\u2022", "\u2022", "\u2022"}},
      {u"circle", {"\u25e6", "\u25e6", "\u25e6", "\u25e6", "\u25e6", "\u25e6"}},
      {u"square", {"\u25a0", "\u25a0", "\u25a0", "\u25a0", "\u25a0", "\u25a0"}},
      {u"disclosure-open",
       {"\u25be", "\u25be", "\u25be", "\u25be", "\u25be", "\u25be"}},
      {u"disclosure-closed",
       {"\u25b8", "\u25b8", "\u25b8", "\u25b8", "\u25b8", "\u25b8"}},
      {u"cjk-earthly-branch",
       {"-1", "\u3007", "\u5b50", "\u4e8c\u516b", "\u4e00\u4e5d\u516b\u56db",
        "\u4e94\u56db\u4e09\u4e8c\u4e00"}},
      {u"cjk-heavenly-stem",
       {"-1", "\u3007", "\u7532", "\u4e8c\u516b", "\u4e00\u4e5d\u516b\u56db",
        "\u4e94\u56db\u4e09\u4e8c\u4e00"}},
      {u"japanese-informal",
       {"\u30de\u30a4\u30ca\u30b9\u4e00", "\u3007", "\u4e00",
        "\u4e8c\u5341\u516b", "\u5343\u4e5d\u767e\u516b\u5341\u56db",
        "\u4e94\u56db\u4e09\u4e8c\u4e00"}},
      {u"japanese-formal",
       {"\u30de\u30a4\u30ca\u30b9\u58f1", "\u96f6", "\u58f1",
        "\u5f10\u62fe\u516b", "\u58f1\u9621\u4e5d\u767e\u516b\u62fe\u56db",
        "\u4e94\u56db\u4e09\u4e8c\u4e00"}},
      {u"korean-hangul-formal",
       {"\ub9c8\uc774\ub108\uc2a4 \uc77c", "\uc601", "\uc77c",
        "\uc774\uc2ed\ud314", "\uc77c\ucc9c\uad6c\ubc31\ud314\uc2ed\uc0ac",
        "\uc624\ub9cc \uc0ac\ucc9c\uc0bc\ubc31\uc774\uc2ed\uc77c"}},
      {u"korean-hanja-informal",
       {"\ub9c8\uc774\ub108\uc2a4 \u4e00", "\u96f6", "\u4e00",
        "\u4e8c\u5341\u516b", "\u5343\u4e5d\u767e\u516b\u5341\u56db",
        "\u4e94\u842c \u56db\u5343\u4e09\u767e\u4e8c\u5341\u4e00"}},
      {u"korean-hanja-formal",
       {"\ub9c8\uc774\ub108\uc2a4 \u58f9", "\u96f6", "\u58f9",
        "\u8cb3\u62fe\u516b", "\u58f9\u4edf\u4e5d\u767e\u516b\u62fe\u56db",
        "\u4e94\u842c \u56db\u4edf\u53c3\u767e\u8cb3\u62fe\u58f9"}},
      {u"simp-chinese-informal",
       {"\u8d1f\u4e00", "\u96f6", "\u4e00", "\u4e8c\u5341\u516b",
        "\u4e00\u5343\u4e5d\u767e\u516b\u5341\u56db",
        "\u4e94\u4e07\u56db\u5343\u4e09\u767e\u4e8c\u5341\u4e00"}},
      {u"simp-chinese-formal",
       {"\u8d1f\u58f9", "\u96f6", "\u58f9", "\u8d30\u62fe\u634c",
        "\u58f9\u4edf\u7396\u4f70\u634c\u62fe\u8086",
        "\u4f0d\u4e07\u8086\u4edf\u53c1\u4f70\u8d30\u62fe\u58f9"}},
      {u"trad-chinese-informal",
       {"\u8ca0\u4e00", "\u96f6", "\u4e00", "\u4e8c\u5341\u516b",
        "\u4e00\u5343\u4e5d\u767e\u516b\u5341\u56db",
        "\u4e94\u842c\u56db\u5343\u4e09\u767e\u4e8c\u5341\u4e00"}},
      {u"trad-chinese-formal",
       {"\u8ca0\u58f9", "\u96f6", "\u58f9", "\u8cb3\u62fe\u634c",
        "\u58f9\u4edf\u7396\u4f70\u634c\u62fe\u8086",
        "\u4f0d\u842c\u8086\u4edf\u53c3\u4f70\u8cb3\u62fe\u58f9"}},
      {u"cjk-ideographic",
       {"\u8ca0\u4e00", "\u96f6", "\u4e00", "\u4e8c\u5341\u516b",
        "\u4e00\u5343\u4e5d\u767e\u516b\u5341\u56db",
        "\u4e94\u842c\u56db\u5343\u4e09\u767e\u4e8c\u5341\u4e00"}},
      {u"ethiopic-numeric",
       {"-1", "0", "\u1369", "\u1373\u1370", "\u1372\u1371\u137b\u1379\u136c",
        "\u136d\u137c\u1375\u136b\u137b\u1373\u1369"}},
      {u"ethiopic-halehame",
       {"-1", "0", "\u1200", "\u1200\u1208", "\u1208\u1340\u1240",
        "\u1210\u1208\u1260\u1230"}},
      {u"ethiopic-halehame-am",
       {"-1", "0", "\u1200", "\u1328", "\u1200\u1320\u1218",
        "\u1200\u12a0\u1330\u1210"}},
      {u"ethiopic-halehame-ti-er",
       {"-1", "0", "\u1200", "\u1330", "\u1208\u1200\u1350",
        "\u1200\u1308\u12a8\u1250"}},
      {u"ethiopic-halehame-ti-et",
       {"-1", "0", "\u1200", "\u1320", "\u1200\u12e8\u1270",
        "\u1200\u1270\u1348\u12e0"}},
      {u"hangul",
       {"-1", "0", "\uac00", "\uac00\ud558", "\ucc28\uac00\ucc28",
        "\uac00\ub9c8\uce74\ub098\uac00"}},
      {u"hangul-consonant",
       {"-1", "0", "\u3131", "\u3131\u314e", "\u314a\u3131\u314a",
        "\u3131\u3141\u314b\u3134\u3131"}},
      {u"urdu",
       {"-\u06f1", "\u06f0", "\u06f1", "\u06f2\u06f8",
        "\u06f1\u06f9\u06f8\u06f4", "\u06f5\u06f4\u06f3\u06f2\u06f1"}},
  };
  const Styles styles;
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.name));
    for (size_t i = 0; i < kValues.size(); ++i) {
      EXPECT_EQ(styles.Write(test.name, kValues[i]), test.texts[i]);
    }
  }
}

// A style without the symbols that its system needs defines nothing, not even
// for those that extend it.
TEST(CounterStyleTest, RulesWithoutSymbols) {
  const Styles styles(
      uR"CSS(
    @counter-style empty { system: cyclic; }
    @counter-style one { system: numeric; symbols: X; }
    @counter-style lower-roman { system: alphabetic; symbols: X; }
    @counter-style extended { system: extends empty; negative: n; }
  )CSS");
  EXPECT_EQ(styles.Write(u"empty", 4), "4");
  EXPECT_EQ(styles.Write(u"one", 4), "4");
  EXPECT_EQ(styles.Write(u"lower-roman", 4), "iv");
  EXPECT_EQ(styles.Write(u"extended", -4), "n4");
}

TEST(CounterStyleMapTest, ExtendsUaStyle) {
  const Styles styles(u"@counter-style foo { system: extends disc; }");
  EXPECT_EQ(styles.Write(u"foo", 1), "\u2022");
}

// The last rule that extends something says what is new.
TEST(CounterStyleMapTest, ExtendsAuthorStyle) {
  const Styles styles(
      uR"CSS(
    @counter-style bar { system: extends foo; pad: 3 p; }
    @counter-style foo { symbols: X; negative: n; range: infinite infinite; }
  )CSS");
  EXPECT_EQ(styles.Write(u"foo", -1), "nX");
  EXPECT_EQ(styles.Write(u"bar", -1), "npX");
}

// What a tree defines hides what is around it there alone.
TEST(CounterStyleMapTest, ExtendsParentScopeStyle) {
  const Styles document(
      uR"CSS(
    @counter-style foo { symbols: X; }
    @counter-style baz { symbols: Z; }
  )CSS");
  const Styles shadow(
      uR"CSS(
    @counter-style bar { system: extends foo; }
    @counter-style baz { symbols: Y; }
  )CSS",
      &document);
  EXPECT_EQ(shadow.Write(u"foo", 2), "XX");
  EXPECT_EQ(shadow.Write(u"bar", 2), "XX");
  EXPECT_EQ(shadow.Write(u"baz", 2), "YY");
  EXPECT_EQ(document.Write(u"bar", 2), "2");
  EXPECT_EQ(document.Write(u"baz", 2), "ZZ");
}

// Those in the cycle extend `decimal`, and `foo`, which is not, one of them.
TEST(CounterStyleMapTest, ExtendsCyclic) {
  const Styles styles(
      uR"CSS(
    @counter-style foo { system: extends bar; }
    @counter-style bar { system: extends baz; negative: b; }
    @counter-style baz { system: extends bar; pad: 3 z; }
  )CSS");
  EXPECT_EQ(styles.Write(u"foo", -1), "b1");
  EXPECT_EQ(styles.Write(u"bar", -1), "b1");
  EXPECT_EQ(styles.Write(u"baz", -1), "-z1");
}

TEST(CounterStyleMapTest, ExtendsNonexistentStyle) {
  const Styles styles(
      uR"CSS(
    @counter-style foo { system: extends bar; }
    @counter-style bar { system: extends baz; negative: b; }
  )CSS");
  EXPECT_EQ(styles.Write(u"foo", -1), "b1");
  EXPECT_EQ(styles.Write(u"bar", -1), "b1");
}

TEST(CounterStyleMapTest, Fallback) {
  const Styles styles(
      uR"CSS(
    @counter-style ua { symbols: X; fallback: disc; }
    @counter-style extended { system: extends ua; }
    @counter-style author { system: fixed; symbols: Y; fallback: zero; }
    @counter-style zero { system: numeric; symbols: o l; }
    @counter-style nonexistent { symbols: X; fallback: nothing; }
  )CSS");
  EXPECT_EQ(styles.Write(u"ua", 0), "\u2022");
  EXPECT_EQ(styles.Write(u"extended", 0), "\u2022");
  EXPECT_EQ(styles.Write(u"author", 2), "lo");
  EXPECT_EQ(styles.Write(u"nonexistent", 0), "0");
}

}  // namespace mitto
