#pragma once
// What the ring SERVICE (Java, AlarmService) tells the activity (ADR-021). The service
// starts the sound the moment the alarm fires, because Android refuses to launch the
// activity from the background (ADR-015); the activity, when it does get on screen,
// reads this to show the Ring screen and to take over. Plain C++ header.
#include <cstdint>
#include <vector>

namespace ring_service {

// A ring started by the service and not yet dismissed/snoozed/timed out.
bool active();
std::vector<int> activeIds();
int64_t activeFireMs();

// The activity entered its Ring screen: from now on IT owns the timeout and the
// dismiss/snooze bookkeeping; the service's own timeout does nothing.
void adopt();
// The activity finished the ring (dismiss or snooze): forget it. The caller also stops
// the Ringer and the service.
void clear();

}  // namespace ring_service
