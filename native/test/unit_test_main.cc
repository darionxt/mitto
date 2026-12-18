// The main() of a program that only runs the tests that unit_test.h's macros
// registered:
//
//   css_parser_test [FILTER]
//
// With a filter it runs only the tests whose "Suite.Name" holds it.

#include <string>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "mitto/test/unit_test.h"

int main(int argc, char** argv) {
  base::CommandLine::Init(argc, argv);
  const base::CommandLine::StringVector arguments =
      base::CommandLine::ForCurrentProcess()->GetArgs();
  return mitto::unit_test::RunAllTests(
      arguments.empty() ? std::string()
                        : base::FilePath(arguments.front()).AsUTF8Unsafe());
}
