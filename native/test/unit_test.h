// A small stand-in for the parts of GoogleTest that Blink's tests of CSS call,
// so that one of them keeps its text here. Only the fuzz build reads //testing.
//
// A test program is this, unit_test_main.cc and a source file per test of
// Blink's. It prints each check that fails, with the test, the line and both
// values, and fails if any does.

#ifndef MITTO_TEST_UNIT_TEST_H_
#define MITTO_TEST_UNIT_TEST_H_

#include <stdint.h>

#include <concepts>
#include <memory>
#include <ranges>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"

namespace mitto::unit_test {

using TestFunction = void (*)();

// Adds a test to those that RunAllTests() runs. Returns true, for the variable
// whose initializer calls it.
bool RegisterTest(const char* suite, const char* name, TestFunction function);

// Runs every test, or those whose "Suite.Name" holds `filter`, and returns the
// program's exit code.
int RunAllTests(std::string_view filter);

// What the checks below say they were of, as SCOPED_TRACE gives it.
class ScopedTrace {
 public:
  explicit ScopedTrace(std::string_view text);
  explicit ScopedTrace(std::u16string_view text)
      : ScopedTrace(std::string_view(base::UTF16ToUTF8(text))) {}
  ScopedTrace(const ScopedTrace&) = delete;
  ScopedTrace& operator=(const ScopedTrace&) = delete;
  ~ScopedTrace();
};

// A value as a failed check prints it.
template <typename T>
std::string Describe(const T& value) {
  std::ostringstream stream;
  if constexpr (std::convertible_to<const T&, std::u16string_view>) {
    stream << '"' << base::UTF16ToUTF8(std::u16string_view(value)) << '"';
  } else if constexpr (std::convertible_to<const T&, std::string_view>) {
    stream << '"' << std::string_view(value) << '"';
  } else if constexpr (std::same_as<T, bool>) {
    stream << (value ? "true" : "false");
  } else if constexpr (std::is_enum_v<T>) {
    stream << static_cast<int64_t>(value);
  } else if constexpr (std::is_arithmetic_v<T>) {
    stream << +value;
  } else if constexpr (requires { value.CssText(); }) {
    stream << '"' << base::UTF16ToUTF8(value.CssText()) << '"';
  } else if constexpr (requires { stream << value.ToString(); }) {
    stream << value.ToString();
  } else if constexpr (std::ranges::input_range<const T&>) {
    stream << '{';
    for (const auto& item : value) {
      stream << Describe(item) << ", ";
    }
    stream << '}';
  } else {
    stream << "a value of " << sizeof(T) << " bytes";
  }
  return stream.str();
}

// A check. It prints what failed as it goes, with what the test wrote to it.
class [[maybe_unused]] Check {
 public:
  Check(bool passed, std::string message, const char* file, int line);
  Check(const Check&) = delete;
  Check& operator=(const Check&) = delete;
  ~Check();

  explicit operator bool() const { return passed_; }

  template <typename T>
  Check& operator<<(const T& value) {
    if (!passed_) {
      message_ += " ";
      message_ += Describe(value);
    }
    return *this;
  }

 private:
  const bool passed_;
  std::string message_;
  const char* const file_;
  const int line_;
};

template <typename A, typename B>
std::string DescribeBoth(const char* what, const A& a, const B& b) {
  return std::string(what) + "\n    " + Describe(a) + "\n    " + Describe(b);
}

template <typename A, typename B>
Check CheckEqual(const char* what,
                 const A& a,
                 const B& b,
                 const char* file,
                 int line) {
  const bool passed = a == b;
  return Check(passed, passed ? std::string() : DescribeBoth(what, a, b), file,
               line);
}

template <typename A, typename B>
Check CheckNotEqual(const char* what,
                    const A& a,
                    const B& b,
                    const char* file,
                    int line) {
  const bool passed = !(a == b);
  return Check(passed, passed ? std::string() : DescribeBoth(what, a, b), file,
               line);
}

// Whether two doubles are within four representable ones of each other.
bool AlmostEqual(double a, double b);

}  // namespace mitto::unit_test

#define MITTO_TEST_CONCAT2(a, b) a##b
#define MITTO_TEST_CONCAT(a, b) MITTO_TEST_CONCAT2(a, b)

#define TEST(suite, name)                                                      \
  static void suite##_##name##_Test();                                         \
  [[maybe_unused]] static const bool suite##_##name##_registered =             \
      ::mitto::unit_test::RegisterTest(#suite, #name, &suite##_##name##_Test); \
  static void suite##_##name##_Test()

#define SCOPED_TRACE(text)                                                   \
  const ::mitto::unit_test::ScopedTrace MITTO_TEST_CONCAT(trace, __LINE__) { \
    text                                                                     \
  }

#define EXPECT_TRUE(value) \
  ::mitto::unit_test::Check(!!(value), "is true: " #value, __FILE__, __LINE__)
#define EXPECT_FALSE(value) \
  ::mitto::unit_test::Check(!(value), "is false: " #value, __FILE__, __LINE__)
#define EXPECT_EQ(a, b)                                                    \
  ::mitto::unit_test::CheckEqual("are equal: " #a ", " #b, a, b, __FILE__, \
                                 __LINE__)
#define EXPECT_NE(a, b)                                                 \
  ::mitto::unit_test::CheckNotEqual("are not equal: " #a ", " #b, a, b, \
                                    __FILE__, __LINE__)
#define EXPECT_DOUBLE_EQ(a, b)                                          \
  ::mitto::unit_test::Check(                                            \
      ::mitto::unit_test::AlmostEqual(a, b),                            \
      ::mitto::unit_test::DescribeBoth("are equal: " #a ", " #b, a, b), \
      __FILE__, __LINE__)

// These leave the test, which must return nothing, when the check fails.
#define ASSERT_TRUE(value)   \
  if (!EXPECT_TRUE(value)) { \
    return;                  \
  }
#define ASSERT_FALSE(value)   \
  if (!EXPECT_FALSE(value)) { \
    return;                   \
  }
#define ASSERT_EQ(a, b)   \
  if (!EXPECT_EQ(a, b)) { \
    return;               \
  }
#define ASSERT_NE(a, b)   \
  if (!EXPECT_NE(a, b)) { \
    return;               \
  }
#define ASSERT_DOUBLE_EQ(a, b)   \
  if (!EXPECT_DOUBLE_EQ(a, b)) { \
    return;                      \
  }

#endif  // MITTO_TEST_UNIT_TEST_H_
