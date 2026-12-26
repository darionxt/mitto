// Windows' high-resolution timer, which a precise timer of any thread wakes
// within a millisecond by, and without which it waits for the next tick of
// Windows' default timer. Chrome keeps it on while the computer is plugged in,
// and the Page process while something in it asks for it. Other platforms have
// no such switch.

#ifndef MITTO_PAGE_PRECISE_TIMERS_H_
#define MITTO_PAGE_PRECISE_TIMERS_H_

namespace mitto {

// Asks for the timer while it lives, on any thread.
class PreciseTimers {
 public:
  PreciseTimers();
  PreciseTimers(const PreciseTimers&) = delete;
  PreciseTimers& operator=(const PreciseTimers&) = delete;
  ~PreciseTimers();
};

}  // namespace mitto

#endif  // MITTO_PAGE_PRECISE_TIMERS_H_
