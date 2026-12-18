#include "mitto/dom/style_version.h"

namespace mitto {

namespace {

constinit uint64_t g_style_version = 0;

}  // namespace

uint64_t StyleVersion() {
  return g_style_version;
}

void IncrementStyleVersion() {
  ++g_style_version;
}

}  // namespace mitto
