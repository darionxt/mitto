// The offset from UTC that Windows gives for a time of the past, which is not
// always the one that held then, nor the one that a Date of Chrome has.

#ifndef MITTO_DOM_WINDOWS_TIME_ZONE_H_
#define MITTO_DOM_WINDOWS_TIME_ZONE_H_

#include "base/time/time.h"

namespace mitto {

// What SystemTimeToTzSpecificLocalTime() adds to `time` on a Windows whose time
// zone is the one that ICU's default stands for. ICU's own offset for a zone
// that no time zone of Windows stands for, which no Machine has.
base::TimeDelta GetWindowsUtcOffset(base::Time time);

}  // namespace mitto

#endif  // MITTO_DOM_WINDOWS_TIME_ZONE_H_
