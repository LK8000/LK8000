/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
*/

#include "externs.h"




double SpeedHeight(NMEA_INFO *Basic, DERIVED_INFO *Calculated) {
  double to_go = Calculated->TaskDistanceToGo;

  if (gTaskType == task_type_t::AAT) {
    // keep consistency with AAT task distance and average speed (finish center)
    to_go = GetTaskDistanceToGoToFinishCenter(GetCurrentPosition(*Basic));
  }

  if (to_go <= 0) {
    return 0;
  }

  // Fraction of task distance covered
  double d_fraction = Calculated->TaskDistanceCovered /
                      (Calculated->TaskDistanceCovered + to_go);

  double dh_start = Calculated->TaskStartAltitude;

  double dh_finish = FAIFinishHeight(Basic, Calculated, -1);

  // Excess height
  return Calculated->NavAltitude 
    - (dh_start*(1.0-d_fraction)+dh_finish*(d_fraction));
}

