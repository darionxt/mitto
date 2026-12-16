// The tests of a program that unit_test.h's macros registered, and its main():
//
//   css_parser_test [FILTER]
//
// With a filter it runs only the tests whose "Suite.Name" holds it.

#include <stdint.h>
#include <stdio.h>

#include <bit>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/test/unit_test.h"

namespace mitto::unit_test {

namespace {

struct Test {
  const char* suite;
  const char* name;
  TestFunction function;
};

std::vector<Test>& Tests() {
  static base::NoDestructor<std::vector<Test>> tests;
  return *tests;
}

std::vector<std::string>& Traces() {
  static base::NoDestructor<std::vector<std::string>> traces;
  return *traces;
}

std::string& CurrentTest() {
  static base::NoDestructor<std::string> current_test;
  return *current_test;
}

int g_checks = 0;
int g_failures = 0;

}  // namespace

bool RegisterTest(const char* suite, const char* name, TestFunction function) {
  Tests().push_back({suite, name, function});
  return true;
}

int RunAllTests(std::string_view filter) {
  int tests = 0;
  int failed_tests = 0;
  for (const Test& test : Tests()) {
    CurrentTest() = base::StrCat({test.suite, ".", test.name});
    if (!CurrentTest().contains(filter)) {
      continue;
    }
    const int failures = g_failures;
    test.function();
    ++tests;
    if (g_failures != failures) {
      ++failed_tests;
    }
  }
  printf("%d of %d tests failed, with %d of %d checks\n", failed_tests, tests,
         g_failures, g_checks);
  // A filter that names no test is a mistake and no success.
  return failed_tests || !tests ? 1 : 0;
}

ScopedTrace::ScopedTrace(std::string_view text) {
  Traces().emplace_back(text);
}

ScopedTrace::~ScopedTrace() {
  Traces().pop_back();
}

Check::Check(bool passed, std::string message, const char* file, int line)
    : passed_(passed), message_(std::move(message)), file_(file), line_(line) {}

Check::~Check() {
  ++g_checks;
  if (passed_) {
    return;
  }
  ++g_failures;
  std::string text =
      base::StrCat({"FAIL ", CurrentTest(), " ", file_, ":",
                    base::NumberToString(line_), " ", message_, "\n"});
  for (const std::string& trace : Traces()) {
    base::StrAppend(&text, {"  in: ", trace, "\n"});
  }
  printf("%s", text.c_str());
}

bool AlmostEqual(double a, double b) {
  if (isnan(a) || isnan(b)) {
    return false;
  }
  if (a == b) {
    return true;
  }
  if (signbit(a) != signbit(b)) {
    return false;
  }
  const int64_t distance =
      std::bit_cast<int64_t>(a) - std::bit_cast<int64_t>(b);
  return distance >= -4 && distance <= 4;
}

}  // namespace mitto::unit_test

int main(int argc, char** argv) {
  base::CommandLine::Init(argc, argv);
  const base::CommandLine::StringVector arguments =
      base::CommandLine::ForCurrentProcess()->GetArgs();
  return mitto::unit_test::RunAllTests(
      arguments.empty() ? std::string()
                        : base::FilePath(arguments.front()).AsUTF8Unsafe());
}
