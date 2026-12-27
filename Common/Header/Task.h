#if !defined(AFX_TASK_H__695AAC30_F401_4CFF_9BD9_FE62A2A2D0D2__INCLUDED_)
#define AFX_TASK_H__695AAC30_F401_4CFF_9BD9_FE62A2A2D0D2__INCLUDED_

#include "Sizes.h"
#include "tchar.h"
#include <memory>
#include <istream>
#include "types.h"
#include "Defines.h"

struct GeoPoint;
struct WAYPOINT;


enum class task_type_t : int {
  DEFAULT = 0,
  AAT = 1,
  GP = 2 // Race To Goal in PG Mode
};

enum class sector_type_t : int {
  CIRCLE = 0,
  SECTOR = 1,
  DAe = 2, // only Exist for not AAT and Not PGTask.
  LINE = 3, // only Used for Save Start and Finish Type in xml file.
//  CONE = 4, // deleted
  ESS_CIRCLE = 5, // Only Used In PG Optimized Task
  SGP_START = 6 // experimental : to follow sailplane GP start rule
};

struct task_sectors {
  virtual ~task_sectors() {}

  virtual const sector_type_t* begin() const = 0;
  virtual const sector_type_t* end() const = 0;

  virtual unsigned index(sector_type_t type) const = 0;
  virtual sector_type_t type(unsigned idx) const = 0;
};

std::unique_ptr<task_sectors> get_start_sectors(task_type_t type);
std::unique_ptr<task_sectors> get_finish_sectors(task_type_t type);
std::unique_ptr<task_sectors> get_task_sectors(task_type_t type);

const TCHAR* get_sectors_label(sector_type_t type);

/**
 * use to notify dlgTaskOverview about task change outside of dialog...
 */
constexpr unsigned UM_UPDATE_TASK_OVERVIEW = 2;


typedef struct _START_POINT
{
  int Index;
  double OutBound;
  bool Active;
  bool InSector;
} START_POINT;


struct TASK_POINT
{
  int Index;
  double InBound;
  double OutBound;
  double Bisector;
  double Leg;
  sector_type_t AATType;
  double AATCircleRadius;
  double AATSectorRadius;
  double AATStartRadial;
  double AATFinishRadial;
  double AATTargetOffsetRadius;
  double AATTargetOffsetRadial;
  double AATTargetLat;
  double AATTargetLon;
  POINT	 Target;
  bool   AATTargetLocked;
  double AATTargetAltitude;
};

typedef TASK_POINT Task_t[MAXTASKPOINTS +1];
typedef START_POINT Start_t[MAXSTARTPOINTS +1];

typedef struct _TASKSTATS_POINT
{
  double LengthPercent;
  double IsoLine_Latitude[MAXISOLINES];
  double IsoLine_Longitude[MAXISOLINES];
  bool IsoLine_valid[MAXISOLINES];
  POINT IsoLine_Screen[MAXISOLINES];
}TASKSTATS_POINT;

typedef TASKSTATS_POINT TaskStats_t[MAXTASKPOINTS +1];

extern bool TaskModified;
extern bool TargetModified;
extern TCHAR LastTaskFileName[MAX_PATH];

void ReplaceWaypoint(int index);
void InsertWaypoint(int index, unsigned short append=0);
void SwapWaypoint(int index);
void RemoveWaypoint(int index);
void RemoveTaskPoint(int index);
void FlyDirectTo(int index);
double AdjustAATTargets(double desired);
void RefreshTaskWaypoint(int i);
void RefreshTask(void);
BOOL CheckFAILeg(double leg, double total);

void CalculateTaskSectors(void);
void CalculateTaskSectors(int Idx);

void CalculateAATTaskSectors(void);

void guiStartLogger(bool noAsk = false);
void guiStopLogger(bool noAsk = false);
void guiToggleLogger(bool noAsk = false);

bool LoadCupTask(LPCTSTR FileName);

bool LoadGpxTask(LPCTSTR FileName);
bool LoadGpxTask(std::istream& stream);

bool LoadXctrackTask(const TCHAR* szFilePath);
bool LoadXctrackTask(std::istream& stream);
bool LoadXctrackTask(const char* begin, const char* end);

void SaveTask(const TCHAR *FileName);
void DefaultTask(void);
void ClearTask(void);
void RotateStartPoints(void);
bool ValidTaskPoint(int i);
bool ValidWayPoint(int i);
bool ValidNotResWayPoint(int i);
bool ValidResWayPoint(int i);
bool ValidResWayPointFast(int i);
bool ValidStartPoint(size_t i);

bool EnableMultipleStartPoints();

struct sector_param {
  sector_type_t type;
  double radius;
};

sector_param GetTaskSectorParameter(int TskIdx);

double FindInsideAATSectorRange(double latitude,
                                double longitude,
                                int taskwaypoint,
                                double course_bearing,
                                double p_found);
double FindInsideAATSectorDistance(double latitude,
                                double longitude,
                                int taskwaypoint,
                                double course_bearing,
                                double p_found=0.0);

double DoubleLegDistance(int taskwaypoint,
                         double longitude,
                         double latitude);

/**
 * Return the target of an AAT sector as defined only by the sector geometry and
 * by the user (radial/radius) offsets, i.e. the point of the sector bisector.
 * This is the "neutral" target, used when there is nothing better to do.
 */
GeoPoint GetAATNeutralTarget(int taskwaypoint);

/**
 * Return the target of an AAT sector : the point of the iso-line of equal
 * remaining task distance (the "blue arc") of the neutral target which lies
 * inside the zone and minimizes
 *     distance(position -> target) + distance(target -> next target),
 * i.e. the point giving the shortest total path through the target.
 *
 * Aircraft don't need to be inside the sector, and the search is over every
 * bearing (not only the flown course), so when the zone is approached at a
 * shallow angle to the arc the target is placed on the near side (where the
 * pilot really is) instead of the middle of the arc. The remaining task
 * distance is kept equal to the neutral target, so no dogleg is needed.
 *
 * Return false if no point of the iso-line lies inside the zone (caller should
 * fallback to GetAATNeutralTarget()).
 */
bool GetAATCourseTarget(const GeoPoint& position, int taskwaypoint, GeoPoint& target);

/**
 * Update Task[taskwaypoint] AAT target from the current position/course.
 * Do nothing (return false) if taskwaypoint target is not an AAT sector, is
 * locked, or if the new target doesn't move enough.
 */
bool UpdateAATTargetFromCourse(const GeoPoint& position, int taskwaypoint);

void CalculateAATIsoLines(void);

void SaveDefaultTask(void);

const WAYPOINT* TaskWayPoint(size_t idx);

void ReverseTask();

int GetTaskBearing();

GeoPoint GetWayPointPosition(const WAYPOINT& p);

GeoPoint GetWaypointPosition(size_t idx);

GeoPoint GetTurnpointTarget(size_t idx);

/**
 * Return the point of the finish zone boundary which is the closest to
 * `position`.
 *
 * A task is finished as soon as the finish zone is entered (cylinder) or
 * crossed (line), so all task calculations must use that boundary point and
 * not the finish waypoint center :
 *  - for a cylinder, it is the point of the circle border on the line joining
 *    the center to `position` (or `position` itself when already inside),
 *  - for a line, it is the closest point of the line segment,
 *  - for a sector (or an unknown finish type), the center is kept.
 *
 * caller must hold CritSec_TaskData lock.
 */
GeoPoint GetFinishTarget(const GeoPoint& position);

/**
 * Update the target of the final task point to the point of the finish zone
 * boundary closest to the previous task point target.
 *
 * This is the "planned" finish target used by drawing and by AAT distance
 * computation. It is intentionally not based on the current aircraft position
 * so that it remains stable during the final leg.
 *
 * Do nothing for a Race To Goal task with optimized route (the PGTaskOptimizer
 * owns the targets) and for non AAT tasks.
 *
 * `force` is used on task refresh to reinitialize the target even if it did
 * not move enough.
 *
 * caller must hold CritSec_TaskData lock.
 */
void UpdateAATFinishTarget(bool force = false);

/**
 * Remaining task distance, computed to the finish waypoint center, following
 * the planned task targets (AAT rules).
 *
 * Used for AAT task distance and average speed, which must not be affected by
 * the finish zone boundary optimization used for navigation.
 *
 * caller must hold CritSec_TaskData lock (getFinalWaypoint() will lock it too,
 * but the task points must not change during the computation).
 */
double GetTaskDistanceToGoToFinishCenter(const GeoPoint& position);

/**
 * Total planned task distance from the start through the task targets to the
 * finish waypoint center (AAT rules).
 *
 * caller must hold CritSec_TaskData lock.
 */
double GetTaskTotalDistanceToFinishCenter();

/**
 * Return the point of the start line which minimizes the total path
 *   distance(position -> point) + distance(point -> next turnpoint).
 * The start line is centered on the start waypoint and perpendicular to the
 * outbound course (see TaskRendererLine), with an half length of StartRadius.
 * Mainly meaningful when StartLine == sector_type_t::LINE, so that the pilot is
 * guided to the start crossing point giving the shortest route through the gate.
 */
GeoPoint GetStartLineTarget(const GeoPoint& position);

GeoPoint GetTurnpointPosition(size_t idx);

#endif
