/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
*/

#include "externs.h"

bool ValidWayPoint(int i) {
  const std::lock_guard lock(CritSec_TaskData);
  return ValidWayPointFast(i);
}

// A waypoint is valid here only if a list exists,
// it is within range and it is not reserved
bool ValidNotResWayPoint(int i) {  // 091213
  const std::lock_guard lock(CritSec_TaskData);
  return (i > RESWP_END) && (i < static_cast<int>(WayPointList.size()));
}

// 100929 A waypoint is valid here only if it is virtual,
// and with a valid content
bool ValidResWayPointFast(int i) {  // 091213
  if (i < 0) {
    return false;
  }
  if (i > RESWP_END) {
    return false;
  }
  if (WayPointList[i].Latitude == RESWP_INVALIDNUMBER) {
    return false;
  }
  return true;
}

bool ValidResWayPoint(int i) { // 091213
  const std::lock_guard lock(CritSec_TaskData);
  return ValidResWayPointFast(i);
}

bool ValidTaskPoint(int i) {
  const std::lock_guard lock(CritSec_TaskData);
  return ValidTaskPointFast(i);
}

bool ValidStartPoint(size_t i) {
  if (i < MAXSTARTPOINTS) {
    const std::lock_guard lock(CritSec_TaskData);
    return ValidWayPointFast(StartPoints[i].Index);
  }
  return false;
}

bool EnableMultipleStartPoints() {
  if (gTaskType == task_type_t::GP) {
    // Multiple start points are not allowed for GP tasks
    return false;
  }
  return MultipleStartPoints && ValidStartPoint(0);
}

bool ValidStartSpeed(NMEA_INFO* Basic, DERIVED_INFO* Calculated, unsigned Margin) {
  bool valid = true;
  if (StartMaxSpeed != 0) {
    if (Basic->IndicatedAirSpeed.available()) {
      if (Units::To(unKiloMeterPerHour, Basic->IndicatedAirSpeed.value()) > (StartMaxSpeed + Margin)) {
        valid = false;
      }
    }
    else {
      // StartMaxSpeed is in millimeters per second, and so is Margin
      if ((Basic->Speed * 1000) > (StartMaxSpeed + Margin)) {  //@ 101014 FIX
        valid = false;
      }
    }
  }
  return valid;
}

bool ValidStartSpeed(NMEA_INFO* Basic, DERIVED_INFO* Calculated) {
  return ValidStartSpeed(Basic, Calculated, 0);
}

bool ValidFinish(NMEA_INFO* Basic, DERIVED_INFO* Calculated) {
  if (((FinishMinHeight / 1000) > 0) && (Calculated->TerrainValid) &&
      (Calculated->AltitudeAGL < (FinishMinHeight / 1000.))) {
    return false;
  }
  else {
    return true;
  }
}
