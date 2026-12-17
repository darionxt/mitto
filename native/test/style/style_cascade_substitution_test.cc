// The values are those that Chrome 157 gives.

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "mitto/style/match_result.h"
#include "mitto/test/style/test_cascade.h"
#include "mitto/test/unit_test.h"

namespace mitto {

TEST(StyleCascadeSubstitutionTest, Attr) {
  const struct {
    std::vector<std::pair<std::string_view, std::string_view>> attributes;
    std::string_view declarations;
    std::string_view property;
    std::string_view value;
  } kCases[] = {
      {{{"data-a", "b c"}}, "--a: attr(data-a)", "--a", "\"b c\""},
      {{}, "--a: attr(data-a)", "--a", "''"},
      {{}, "--a: attr(data-a, x)", "--a", "x"},
      {{{"data-a", "\"q\""}},
       "--a: attr(data-a raw-string)",
       "--a",
       "\"\\\"q\\\"\""},
      {{{"data-a", "12"}}, "--a: attr(data-a px)", "--a", "12px"},
      {{{"data-a", "12px"}}, "--a: attr(data-a px)", "--a", kNoValue},
      {{{"data-a", "x"}}, "--a: attr(data-a px)", "--a", kNoValue},
      {{{"data-a", "x"}}, "--a: attr(data-a px, 3em)", "--a", "3em"},
      {{{"data-a", "calc(1 + 2)"}}, "--a: attr(data-a px, 3em)", "--a", "3em"},
      {{{"data-a", " 5.5 "}}, "--a: attr(data-a %)", "--a", kNoValue},
      {{{"data-a", "7"}}, "--a: attr(data-a number)", "--a", "7"},
      {{{"data-a", "7"}}, "--a: attr(data-a type(<number>))", "--a", "7"},
      {{{"data-a", "7px"}},
       "--a: attr(data-a type(<number>))",
       "--a",
       kNoValue},
      {{{"data-a", "1em 2px"}},
       "--a: attr(data-a type(<length>+))",
       "--a",
       "1em 2px"},
      {{{"data-a", "any {thing}"}},
       "--a: attr(data-a type(*))",
       "--a",
       "any {thing}"},
      {{{"data-a", "var(--b)"}},
       "--b: 9; --a: attr(data-a type(*))",
       "--a",
       "9"},
      {{{"data-a", "var(--a)"}},
       "--a: attr(data-a type(*), f)",
       "--a",
       kNoValue},
      {{{"data-a", "attr(data-a type(*))"}},
       "--a: attr(data-a type(*), f)",
       "--a",
       "f"},
      {{{"data-a", "attr(data-b type(*))"}, {"data-b", "ok"}},
       "--a: attr(data-a type(*), f)",
       "--a",
       "ok"},
      {{{"data-a", "4"}}, "--a: attr(DATA-A px)", "--a", "4px"},
      {{{"data-a", "40"}}, "width: attr(data-a px)", "width", "40px"},
      {{{"data-a", "2em"}},
       "width: attr(data-a type(<length>), 10px)",
       "width",
       "32px"},
      {{{"data-a", "lime"}},
       "color: attr(data-a type(<color>), red)",
       "color",
       "rgb(0, 255, 0)"},
      {{{"data-a", "nope"}},
       "color: attr(data-a type(<color>), red)",
       "color",
       "rgb(255, 0, 0)"},
      {{{"data-a", ""}}, "--a: attr(data-a) attr(data-b, y)", "--a", "\"\" y"},
      {{{"data-a", "1e400"}},
       "--a: attr(data-a px) x",
       "--a",
       "3.40282e+38px x"},
      {{{"data-a", "1"}}, "--a: attr(data-a zz)", "--a", kNoValue},
      {{{"data-a", "1"}}, "--a: attr(data-a zz, 5)", "--a", "5"},
  };
  for (const auto& [attributes, declarations, property, value] : kCases) {
    SCOPED_TRACE(declarations);
    TestCascade cascade({.attributes = attributes});
    cascade.Add(declarations);
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue(property), value);
  }
}

TEST(StyleCascadeSubstitutionTest, If) {
  static constexpr struct {
    std::string_view declarations;
    std::string_view property;
    std::string_view value;
  } kCases[] = {
      {"--b: 1; --a: if(style(--b: 1): yes; else: no)", "--a", "yes"},
      {"--b: 2; --a: if(style(--b: 1): yes; else: no)", "--a", "no"},
      {"--b: 2; --a: if(style(--b: 1): yes)", "--a", kNoValue},
      {"--a: if(style(--b): yes; else: no)", "--a", "no"},
      {"--b: x; --a: if(style(--b): yes; else: no)", "--a", "yes"},
      {"--b: ; --a: if(style(--b): yes; else: no)", "--a", "yes"},
      {"--a: if(style(--b: initial): yes; else: no)", "--a", "yes"},
      {"--b: initial; --a: if(style(--b: initial): yes; else: no)", "--a",
       "yes"},
      {"--b: 1; --a: if(style(--b: initial): yes; else: no)", "--a", "no"},
      {"--b: 1; --a: if(style(--b: revert): yes; else: no)", "--a", "no"},
      {"--a: if(style(--b: inherit): yes; else: no)", "--a", "yes"},
      {"--a: if(style(--b: unset): yes; else: no)", "--a", "yes"},
      {"--b: 3; --a: if(style(--b > 2): yes; else: no)", "--a", "yes"},
      {"--b: 3; --a: if(style(--b < 2): yes; else: no)", "--a", "no"},
      {"--b: 3; --a: if(style(2 < --b): yes; else: no)", "--a", "yes"},
      {"--b: 3; --a: if(style(2 < --b <= 3): yes; else: no)", "--a", "yes"},
      {"--b: 3px; --a: if(style(--b > 2): yes; else: no)", "--a", "no"},
      {"--b: 3px; --a: if(style(--b > 0): yes; else: no)", "--a", "yes"},
      {"--b: 3px; --a: if(style(1em > --b): yes; else: no)", "--a", "yes"},
      {"--b: 30%; --a: if(style(--b > 2%): yes; else: no)", "--a", "yes"},
      {"--b: 30%; --a: if(style(--b > calc(2% + 1px)): yes; else: no)", "--a",
       "no"},
      {"--b: 1s; --a: if(style(--b = 1000ms): yes; else: no)", "--a", "yes"},
      {"--b: 5; --c: 5; --a: if(style(--b = var(--c)): yes; else: no)", "--a",
       "yes"},
      {"--b: 5; --c: 5; --a: if(style(--b = --c): yes; else: no)", "--a",
       "yes"},
      {"--b: 5; --c: 5; --a: if(style(--b: var(--c)): yes; else: no)", "--a",
       "yes"},
      {"--b: 5; --a: if(not style(--b: 5): yes; else: no)", "--a", "no"},
      {"--b: 5; --c: 6; --a: if(style(--b: 5) and style(--c: 6): yes; else: "
       "no)",
       "--a", "yes"},
      {"--b: 5; --a: if(style(--b: 5) and style(--c: 6): yes; else: no)", "--a",
       "no"},
      {"--b: 5; --a: if(style(--b: 5) or style(--c: 6): yes; else: no)", "--a",
       "yes"},
      {"--b: 5; --a: if((style(--b: 5)): yes; else: no)", "--a", "yes"},
      {"--a: if(media(min-width: 1px): yes; else: no)", "--a", "yes"},
      {"--a: if(media(max-width: 1px): yes; else: no)", "--a", "no"},
      {"--a: if(media(print): yes; media(screen): mid; else: no)", "--a", "no"},
      {"--a: if(supports(color: red): yes; else: no)", "--a", "yes"},
      {"--a: if(supports(color: nope): yes; else: no)", "--a", "no"},
      {"--a: if(style(--a: 1): yes; else: no)", "--a", kNoValue},
      {"--b: if(style(--a: 1): yes; else: no); --a: if(style(--b: 1): yes; "
       "else: no)",
       "--a", kNoValue},
      {"--a: if(else: x; style(--b): y)", "--a", "x"},
      {"--a: if(style(--b): y;)", "--a", kNoValue},
      {"--b: 1; --a: [if(style(--b): y;)] z", "--a", "[y] z"},
      {"--b: 1; --a: if(style(--b): ; else: n)", "--a", ""},
      {"--b: 1; --c: if(style(--b): ; else: n); --a: [var(--c, n)]", "--a",
       "[]"},
      {"width: if(style(--b): 1px; else: 20px)", "width", "20px"},
      {"--b: 1; margin: if(style(--b): 1px 2px; else: 20px)", "margin",
       "1px 2px"},
      {"--b: 1; --a: if(style(--b:1): attr(data-x, q); else: n)", "--a", "q"},
  };
  for (const auto& [declarations, property, value] : kCases) {
    SCOPED_TRACE(declarations);
    TestCascade cascade;
    cascade.Add(declarations);
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue(property), value);
  }
}

TEST(StyleCascadeSubstitutionTest, FunctionWithLongResult) {
  // Each color that a list computes to is longer than its name.
  std::string colors;
  for (int i = 0; i < 160'000; ++i) {
    colors += "red ";
  }
  const std::string functions = base::StrCat(
      {"@function --f() returns <color>+ { result: ", colors, "}"});
  TestCascade cascade({.functions = functions});
  cascade.Add("--a: --f(); --b: var(--a, fallback)");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("--b"), "fallback");
}

TEST(StyleCascadeSubstitutionTest, Function) {
  static constexpr struct {
    std::string_view functions;
    std::string_view declarations;
    std::string_view property;
    std::string_view value;
  } kCases[] = {
      {"@function --f() { result: 1 }", "--a: --f()", "--a", "1"},
      {"@function --f() { result: 1 }", "--a: --f(2)", "--a", kNoValue},
      {"@function --f(--x) { result: var(--x) }", "--a: --f(2)", "--a", "2"},
      {"@function --f(--x) { result: var(--x) }", "--a: --f()", "--a",
       kNoValue},
      {"@function --f(--x: 7) { result: var(--x) }", "--a: --f()", "--a", "7"},
      {"@function --f(--x: 7, --y: var(--x) 8) { result: var(--y) }",
       "--a: --f(1)", "--a", "1 8"},
      {"@function --f(--x: var(--y), --y: 8) { result: var(--x) }",
       "--a: --f()", "--a", "8"},
      {"@function --f(--x: var(--y), --y: var(--x)) { result: 1 }",
       "--a: --f()", "--a", "1"},
      {"@function --f(--x <length>) { result: var(--x) }", "--a: --f(1em)",
       "--a", "16px"},
      {"@function --f(--x <length>) { result: var(--x, none) }",
       "--a: --f(red)", "--a", "none"},
      {"@function --f(--x <length>: 3px) { result: var(--x) }", "--a: --f(red)",
       "--a", "3px"},
      {"@function --f(--x) returns <length> { result: calc(var(--x) * 2) }",
       "--a: --f(1em)", "--a", "32px"},
      {"@function --f(--x) returns <length> { result: var(--x) }",
       "--a: --f(red)", "--a", kNoValue},
      {"@function --f(--x) returns <color> { result: var(--x) }",
       "--a: --f(red)", "--a", "rgb(255, 0, 0)"},
      {"@function --f() { --x: 1; --x: 2; result: var(--x) }", "--a: --f()",
       "--a", "2"},
      {"@function --f() { result: var(--x); --x: 2 }", "--a: --f()", "--a",
       "2"},
      {"@function --f() { result: 1; result: 2 }", "--a: --f()", "--a", "2"},
      {"@function --f() { --x: 1 }", "--a: --f()", "--a", kNoValue},
      {"@function --f() { result: var(--x) }", "--x: 5; --a: --f()", "--a",
       "5"},
      {"@function --f(--x) { result: var(--x) }", "--x: 5; --a: --f(6)", "--a",
       "6"},
      {"@function --f() { --x: initial; result: var(--x, none) }",
       "--x: 5; --a: --f()", "--a", "none"},
      {"@function --f() { --x: inherit; result: var(--x, none) }",
       "--x: 5; --a: --f()", "--a", "5"},
      {"@function --f(--x) { --x: initial; result: var(--x, none) }",
       "--x: 5; --a: --f(6)", "--a", "6"},
      {"@function --f(--x) { --x: inherit; result: var(--x, none) }",
       "--x: 5; --a: --f(6)", "--a", "5"},
      {"@function --f() { --x: unset; result: var(--x, none) }",
       "--x: 5; --a: --f()", "--a", "none"},
      {"@function --g() { result: var(--x) } @function --f(--x) { result: "
       "--g() }",
       "--a: --f(4)", "--a", "4"},
      {"@function --g(--x) { result: var(--x) } @function --f(--x) { --y: 9; "
       "result: --g(var(--x) var(--y)) }",
       "--a: --f(4)", "--a", "4 9"},
      {"@function --f() { result: --f() }", "--a: --f()", "--a", kNoValue},
      {"@function --f() { result: --g() } @function --g() { result: --f() }",
       "--a: --f()", "--a", kNoValue},
      {"@function --f(--x) { result: var(--x) }", "--a: --f(--f(3))", "--a",
       kNoValue},
      {"@function --f(--x, --y) { result: var(--y) var(--x) }",
       "--a: --f(1, 2)", "--a", "2 1"},
      {"@function --f(--x, --y) { result: var(--y) var(--x) }",
       "--a: --f({1, 2}, 3)", "--a", "3 1, 2"},
      {"@function --f(--x, --y) { result: var(--y) var(--x) }",
       "--a: --f(1 2, 3)", "--a", "3 1 2"},
      {"@function --f() { result: 1; @media (min-width: 1px) { result: 2 } }",
       "--a: --f()", "--a", "2"},
      {"@function --f() { result: 1; @media (max-width: 1px) { result: 2 } }",
       "--a: --f()", "--a", "1"},
      {"@function --f() { @supports (color: red) { --x: 3; result: var(--x) } "
       "}",
       "--a: --f()", "--a", "3"},
      {"@function --f() { result: 1 } @function --f() { result: 2 }",
       "--a: --f()", "--a", "2"},
      {"", "--a: --nope()", "--a", kNoValue},
      {"", "--a: --nope() x", "--a", kNoValue},
      {"@function --f() { result: 20px }", "width: --f()", "width", "20px"},
      {"@function --f() { result: 1px 2px }", "margin: --f()", "margin",
       "1px 2px"},
      {"@function --f(--x <number>) returns <number> { result: calc(var(--x) * "
       "var(--x)) }",
       "--a: --f(--f(3))", "--a", kNoValue},
      {"@function --f(--x <length>) { result: if(style(--x: 16px): yes; else: "
       "no) }",
       "--a: --f(1em)", "--a", "yes"},
      {"@function --f(--x) { result: if(style(--x: 16px): yes; else: no) }",
       "--a: --f(1em)", "--a", "no"},
      {"@function --f() { result: attr(data-a, z) }", "--a: --f()", "--a", "z"},
      {"@function --f(--x) { result: env(nope, var(--x)) }",
       "--x: 2; --a: --f(1)", "--a", "2"},
      {"@function --f() { result: inherit }", "--a: --f()", "--a", kNoValue},
      {"@function --f() { result: initial }", "--b: --f(); --a: var(--b, none)",
       "--a", "none"},
      {"@function --f(--x) { result: a var(--x) b }", "--a: --f(initial)",
       "--a", "a initial b"},
      {"@function --f(--x <string>) { result: var(--x) }", "--a: --f(\"q\")",
       "--a", "\"q\""},
      {"@function --f(--x type(<length> | auto)) { result: var(--x) }",
       "--a: --f(auto) --f(1pt)", "--a", "auto 1.33333px"},
  };
  for (const auto& [functions, declarations, property, value] : kCases) {
    SCOPED_TRACE(functions);
    SCOPED_TRACE(declarations);
    TestCascade cascade({.functions = functions});
    cascade.Add(declarations);
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue(property), value);
  }
}

// A random() whose value is worked out in a function has a key of its own for
// each call, and one that only the property parses has the property's.
TEST(StyleCascadeSubstitutionTest, RandomKeysInFunctions) {
  static constexpr struct {
    std::string_view functions;
    std::string_view declarations;
    std::string_view keys;
  } kCases[] = {
      {"@function --f() returns <number> { result: random(0, 1) }",
       "opacity: --f()", "ua---f1;result-1"},
      {"@function --f() returns <number> { result: random(0, 1) }",
       "opacity: calc(--f() + --f())", "ua---f1;result-1 ua---f2;result-1"},
      {"@function --f() { result: random(0, 1) }", "opacity: --f()",
       "ua-opacity-1"},
      {"@function --f(--x <number>) { result: var(--x) }",
       "opacity: --f(random(0, 1))", "ua---x-1"},
      {"@function --f() { --x: random(0, 1); result: var(--x) }",
       "opacity: --f()", "ua-opacity-1"},
  };
  for (const auto& [functions, declarations, keys] : kCases) {
    SCOPED_TRACE(functions);
    TestCascade cascade({.functions = functions});
    cascade.Add(declarations);
    cascade.Apply();
    std::string names;
    for (const std::string& name : cascade.element().random_keys()) {
      names += (names.empty() ? "" : " ") + name;
    }
    EXPECT_EQ(names, keys);
  }
}

}  // namespace mitto
