#include "mitto/dom/style_version.h"

#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/no_destructor.h"

namespace mitto {

namespace {

constinit uint64_t g_style_version = 0;

std::vector<base::OnceClosure>& StyleChangeCallbacks() {
  static base::NoDestructor<std::vector<base::OnceClosure>> callbacks;
  return *callbacks;
}

}  // namespace

uint64_t StyleVersion() {
  return g_style_version;
}

void IncrementStyleVersion() {
  ++g_style_version;
  RunStyleChangeCallbacks();
}

void RunAtNextStyleChange(base::OnceClosure callback) {
  StyleChangeCallbacks().push_back(std::move(callback));
}

void RunStyleChangeCallbacks() {
  if (StyleChangeCallbacks().empty()) {
    return;
  }
  for (base::OnceClosure& callback :
       std::exchange(StyleChangeCallbacks(), {})) {
    std::move(callback).Run();
  }
}

}  // namespace mitto
