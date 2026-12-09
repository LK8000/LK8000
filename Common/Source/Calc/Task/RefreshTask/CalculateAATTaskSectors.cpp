/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
*/

#include "externs.h"
#include "Waypointparser.h"
#include "NavFunctions.h"
#include "CalcTask.h"

extern bool TargetDialogOpen;

void CalculateAATTaskSectors() {
  const std::lock_guard lock(CritSec_TaskData);

  int awp = ActiveTaskPoint;

  if(!UseAATTarget())
    return;

  double latitude = GPS_INFO.Latitude;
  double longitude = GPS_INFO.Longitude;
  double altitude = GPS_INFO.Altitude;

  Task[0].AATTargetOffsetRadius = 0.0;
  Task[0].AATTargetOffsetRadial = 0.0;
  if (Task[0].Index >= 0) {
    Task[0].AATTargetLat = WayPointList[Task[0].Index].Latitude;
    Task[0].AATTargetLon = WayPointList[Task[0].Index].Longitude;
  }

  for(int i=1;i<MAXTASKPOINTS;i++) {
    if(ValidTaskPointFast(i)) {
      if (!ValidTaskPointFast(i+1)) {
        // final waypoint : not an AAT OZ. Its target is the point of the
        // finish zone boundary closest to the previous target (or to the
        // current position when the finish is already active).
        UpdateAATFinishTarget(true);
        continue;
      }

      // JMWAAT: if locked, don't move it
      if (i < awp) {
        // only update targets for current/later waypoints
        continue;
      }

      Task[i].AATTargetOffsetRadius = std::clamp(Task[i].AATTargetOffsetRadius, -1.0, 1.0);
      Task[i].AATTargetOffsetRadial = std::clamp(Task[i].AATTargetOffsetRadial, -90.0, 90.0);

      // TODO accuracy: if i=awp and in sector, range parameter needs to
      // go from current aircraft position to projection of target
      // out to the edge of the sector

      if ((awp == i) && !Task[i].AATTargetLocked && InTurnSector({{latitude, longitude}, altitude}, i)) {
        // special case, currently in AAT sector/cylinder

        double dist;
        double qdist;
        double bearing;

        // find bearing from last target through current aircraft position with offset
        DistanceBearing(Task[i-1].AATTargetLat,
                        Task[i-1].AATTargetLon,
                        latitude,
                        longitude,
                        &qdist, &bearing);

        bearing = AngleLimit360(bearing+Task[i].AATTargetOffsetRadial);

        dist = ((Task[i].AATTargetOffsetRadius+1)/2.0)*
          FindInsideAATSectorDistance(latitude, longitude, i, bearing);

        // if (dist+qdist>aatdistance.LegDistanceAchieved(awp)) {
        // JMW: don't prevent target from being closer to the aircraft
        // than the best achieved, so can properly plan arrival time

        FindLatitudeLongitude (latitude,
                               longitude,
                               bearing,
                               dist,
                               &Task[i].AATTargetLat,
                               &Task[i].AATTargetLon);

        UpdateTargetAltitude(Task[i]);

        TargetModified = true;

        // }

      } else {
        // aircraft is not (yet) in the sector : place the target on the course
        // the pilot is flying, so there is no need to fly a dogleg to reach it.
        GeoPoint target;
        if (!((awp == i) && !Task[i].AATTargetLocked &&
              GetAATCourseTarget({latitude, longitude}, i, target))) {
          // no course target : use the point of the sector bisector
          target = GetAATNeutralTarget(i);
        }

        Task[i].AATTargetLat = target.latitude;
        Task[i].AATTargetLon = target.longitude;

        UpdateTargetAltitude(Task[i]);
        TargetModified = true;
      }
    }
  }

  CalculateAATIsoLines();
  if (!TargetDialogOpen) {
    TargetModified = false;
    // allow target dialog to detect externally changed targets
  }
}
