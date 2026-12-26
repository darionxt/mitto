#include "mitto/page/precise_timers.h"

#include "build/build_config.h"

#if BUILDFLAG(IS_WIN)
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "base/time/time.h"
#endif

namespace mitto {

#if BUILDFLAG(IS_WIN)
namespace {

struct Askers {
  base::Lock lock;
  int count = 0;
};

// base has one switch for the process and doesn't count who turns it.
void CountAsker(int change) {
  static base::NoDestructor<Askers> askers;
  const base::AutoLock lock(askers->lock);
  askers->count += change;
  base::Time::EnableHighResolutionTimer(askers->count > 0);
}

}  // namespace

PreciseTimers::PreciseTimers() {
  CountAsker(1);
}

PreciseTimers::~PreciseTimers() {
  CountAsker(-1);
}
#else
PreciseTimers::PreciseTimers() = default;
PreciseTimers::~PreciseTimers() = default;
#endif

}  // namespace mitto
