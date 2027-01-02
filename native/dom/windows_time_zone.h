// The local time that Windows gives for a time of the past, which is not always
// what the clocks showed then, nor what a Date of Chrome has.

#ifndef MITTO_DOM_WINDOWS_TIME_ZONE_H_
#define MITTO_DOM_WINDOWS_TIME_ZONE_H_

#include <optional>

#include "base/time/time.h"

namespace mitto {

// What SystemTimeToTzSpecificLocalTime() gives for `time`, as if the local time
// were UTC, on a Windows whose time zone is the one that ICU's default stands
// for. By ICU's own rules for a zone that no time zone of Windows stands for,
// which no Machine has. Nothing where `time` or the local time is before the
// year 1601 or after 30827, which Windows does not have.
std::optional<base::Time> ToWindowsLocalTime(base::Time time);

}  // namespace mitto

#endif  // MITTO_DOM_WINDOWS_TIME_ZONE_H_
