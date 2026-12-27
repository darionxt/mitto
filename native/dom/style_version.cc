#include "mitto/dom/style_version.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/no_destructor.h"
#include "mitto/dom/animation/animation_clock.h"

namespace mitto {

namespace {

constinit uint64_t g_style_version = 0;
constinit uint64_t g_style_change_count = 0;
constinit std::optional<StyleChangeTask> g_last_style_change_task;

// A task that raised `g_style_version`, and to what.
struct StyleVersionChange {
  StyleChangeTask task;
  uint64_t version = 0;
};

// The last ones, oldest first. The oldest also stands for all before it.
constexpr size_t kMaxStyleVersionChanges = 32;
std::vector<StyleVersionChange>& StyleVersionChanges() {
  static base::NoDestructor<std::vector<StyleVersionChange>> changes;
  return *changes;
}

std::vector<base::OnceClosure>& StyleChangeCallbacks() {
  static base::NoDestructor<std::vector<base::OnceClosure>> callbacks;
  return *callbacks;
}

bool IsOfCurrentTask(const StyleChangeTask& change) {
  return change.number == AnimationClock::CurrentTask();
}

}  // namespace

// static
StyleChangeTask StyleChangeTask::Current() {
  return {.number = AnimationClock::CurrentTask(),
          .time = base::TimeTicks::Now()};
}

uint64_t StyleVersion() {
  return g_style_version;
}

void IncrementStyleVersion() {
  ++g_style_version;
  std::vector<StyleVersionChange>& changes = StyleVersionChanges();
  if (changes.empty() || !IsOfCurrentTask(changes.back().task)) {
    if (changes.size() == kMaxStyleVersionChanges) {
      changes[1].task = changes[0].task;
      changes.erase(changes.begin());
    }
    changes.push_back({.task = StyleChangeTask::Current()});
  }
  changes.back().version = g_style_version;
  RunStyleChangeCallbacks();
}

void RunAtNextStyleChange(base::OnceClosure callback) {
  StyleChangeCallbacks().push_back(std::move(callback));
}

uint64_t StyleChangeCount() {
  return g_style_change_count;
}

std::optional<StyleChangeTask> LastStyleChangeTask() {
  return g_last_style_change_task;
}

std::optional<StyleChangeTask> FirstStyleVersionChangeSince(uint64_t version) {
  const std::vector<StyleVersionChange>& changes = StyleVersionChanges();
  const auto it = std::ranges::upper_bound(changes, version, {},
                                           &StyleVersionChange::version);
  return it == changes.end() ? std::nullopt : std::optional(it->task);
}

void RunStyleChangeCallbacks() {
  if (!g_last_style_change_task ||
      !IsOfCurrentTask(*g_last_style_change_task)) {
    g_last_style_change_task = StyleChangeTask::Current();
  }
  ++g_style_change_count;
  if (StyleChangeCallbacks().empty()) {
    return;
  }
  for (base::OnceClosure& callback :
       std::exchange(StyleChangeCallbacks(), {})) {
    std::move(callback).Run();
  }
}

}  // namespace mitto
