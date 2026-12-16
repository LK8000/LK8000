/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id: InputEvents.h,v 1.1 2011/12/21 10:35:29 root Exp root $
*/

#ifndef INPUTEVENTS_H
#define INPUTEVENTS_H

#include "types.h"
#include <cstdint>
#include <string>
#include <string_view>
#include "Event/object_identifier.h"

/**
 * forward declaration
 */
template<size_t idx>
void devWriteNMEA(const TCHAR *Text);

template<size_t idx>
void devWriteData(const TCHAR *Text);
/******/

typedef void (*pt2Event)(const TCHAR *);

// GCE = Glide Computer Event
enum gc_event : uint8_t {
  GCE_COMMPORT_RESTART,
  GCE_FLARM_NOTRAFFIC,
  GCE_FLARM_TRAFFIC,
  GCE_FLIGHTMODE_CLIMB,
  GCE_FLIGHTMODE_CRUISE,
  GCE_FLIGHTMODE_FINALGLIDE,
  GCE_FLIGHTMODE_FINALGLIDE_TERRAIN,
  GCE_FLIGHTMODE_FINALGLIDE_ABOVE,
  GCE_FLIGHTMODE_FINALGLIDE_BELOW,
  GCE_LANDING,
  GCE_STARTUP_REAL,
  GCE_STARTUP_SIMULATOR,
  GCE_TAKEOFF,
  GCE_TASK_NEXTWAYPOINT,
  GCE_TASK_START,
  GCE_TASK_FINISH,
  GCE_TEAM_POS_REACHED,
  GCE_ARM_READY,
  GCE_TASK_CONFIRMSTART,
  GCE_POPUP_MULTISELECT,
  GCE_WAYPOINT_DETAILS_SCREEN,
  GCE_COUNT			// How many we have for arrays etc
};

// NE = NMEA Events (hard coded triggered events from the NMEA processor)
// NMEA Events are Not Used, leave in code only for allow reuse in futur.
enum nmea_event : uint8_t {
  NE_DUMMY,
  NE_COUNT // How many we have for arrays etc
};


class InputEvents {
private:
  static double getIncStep(const TCHAR *misc, double step);
  static double getIncStep(double step, int *count, int *otherCount);

public:

  static void InitDefaultMode();

  static void readFile();
  static void UnloadString();

  static int mode2int(std::string_view mode, bool create);
  static void setMode(std::string_view mode);
  static const std::string& getMode();
  static int getModeID();
  static unsigned findKey(std::string_view data);

  static gc_event findGCE(std::string_view data);
  static nmea_event findNE(std::string_view data);
  static pt2Event findEvent(std::string_view data);

  // Position captured when an event was read from a replay log, so that the
  // position dependent handlers observe the fix which was recorded with the
  // event instead of a later one.
  struct replay_position {
    double latitude = 0.;
    double longitude = 0.;
    double altitude = 0.;
    bool valid = false;
  };

  static bool processKey(unsigned key_code);
  static bool processNmea(nmea_event ne_id);
  static bool processButton(unsigned MenuId);
  static bool processGlideComputer(gc_event gce_id);
  // Queue an event recorded in a replay log, to be dispatched by the UI thread.
  static void processReplayEvent(pt2Event event, const TCHAR* misc,
                                  const replay_position& position);
  // Discard queued replay events (used when the replay session is stopped).
  static void clearReplayEvents();
  static void processPopupDetails(const im_object_variant& object);
  static void DoQueuedEvents();
  static void processGo(unsigned event_id);

  static unsigned  makeEvent(pt2Event event, const TCHAR *misc, unsigned next = 0);
  static void clearEvents();

  static void makeLabel(int mode_id, const TCHAR *label, unsigned MenuId, unsigned event_id);

  static void drawButtons(int Mode);


  // -------

  static void eventAbortTask(const TCHAR *misc);
  static void eventAdjustForecastTemperature(const TCHAR *misc);
  static void eventAdjustWaypoint(const TCHAR *misc);
  static void eventAnalysis(const TCHAR *misc);
  static void eventArmAdvance(const TCHAR *misc);
  static void eventBallast(const TCHAR *misc);
  static void eventBugs(const TCHAR *misc);
  static void eventCalculator(const TCHAR *misc);
  static void eventChecklist(const TCHAR *misc);
  static void eventFlightMode(const TCHAR *misc);
  static void eventLogger(const TCHAR *misc);
  static void eventMacCready(const TCHAR *misc);
  static void eventMarkLocation(const TCHAR *misc);
  static void eventDirectToFromPan(const TCHAR *misc);
  static void eventMode(const TCHAR *misc);
  static void eventNearestAirspaceDetails(const TCHAR *misc);
  static void eventNearestWaypointDetails(const TCHAR *misc);
  static void eventNull(const TCHAR *misc);
  static void eventPan(const TCHAR *misc);
  static void eventPlaySound(const TCHAR *misc);
  static void eventProfileLoad(const TCHAR *misc);
  static void eventProfileSave(const TCHAR *misc);
  static void eventRepeatStatusMessage(const TCHAR *misc);
  static void eventRun(const TCHAR *misc);
  static void eventScreenModes(const TCHAR *misc);
  static void eventSendNMEA(const TCHAR *misc);
  static void eventSetup(const TCHAR *misc);
  static void eventSnailTrail(const TCHAR *misc);
  static void eventVisualGlide(const TCHAR *misc); // VENTA3
  static void eventAirSpace(const TCHAR *misc); // VENTA3
  static void eventSounds(const TCHAR *misc);
  static void eventStatus(const TCHAR *misc);
  static void eventStatusMessage(const TCHAR *misc);
  static void eventTaskLoad(const TCHAR *misc);
  static void eventTaskSave(const TCHAR *misc);
  static void eventTerrainTopology(const TCHAR *misc);
  static void eventWaypointDetails(const TCHAR *misc);
  static void eventWind(const TCHAR *misc);
  static void eventZoom(const TCHAR *misc);
  static void eventDeclutterLabels(const TCHAR *misc);
  static void eventExit(const TCHAR *misc);
  static void eventBeep(const TCHAR *misc);
  static void eventUserDisplayModeForce(const TCHAR *misc);
  static void eventAirspaceDisplayMode(const TCHAR *misc);
  static void eventAutoLogger(const TCHAR *misc);
  static void eventMyMenu(const TCHAR *misc);
  static void eventAddWaypoint(const TCHAR *misc);
  static void eventOrientation(const TCHAR *misc);
  static void eventCalcWind(const TCHAR *misc);
  static void eventInvertColor(const TCHAR *misc);
  static void eventChangeBack(const TCHAR *misc);
  static void eventResetTask(const TCHAR *misc);
  static void eventResetQFE(const TCHAR *misc);
  static void eventRestartCommPorts(const TCHAR *misc);
  static void eventMoveGlider(const TCHAR *misc);
  static void eventActiveMap(const TCHAR *misc);
  static void eventChangeWindCalcSpeed(const TCHAR *misc);
  static void eventTimeGates(const TCHAR *misc);
  static void eventChangeMultitarget(const TCHAR *misc);
  static void eventBaroAltitude(const TCHAR *misc);
  static void eventChangeHGPS(const TCHAR *misc);
  static void eventChangeGS(const TCHAR *misc);
  static void eventChangeTurn(const TCHAR *misc);
  static void eventChangeNettoVario(const TCHAR *misc);
  static void eventService(const TCHAR *misc);
  static void eventWifi(const TCHAR *misc);

  static void eventInfoStripe(const TCHAR *misc);
  static void eventInfoPage(const TCHAR *misc);
  static void eventModeType(const TCHAR *misc);

  static void eventShowMultiselect(const TCHAR *misc);

  template<size_t idx>
  static void eventSendDataPort(const TCHAR *misc) {
    devWriteData<idx>(misc);
  }

  template<size_t idx>
  static void eventSendNMEAPort(const TCHAR *misc) {
    devWriteNMEA<idx>(misc);
  }

  static void eventPilotEvent(const TCHAR* misc);

  // -------

  static void showErrors();

  static unsigned getSelectedButtonId();
  static void selectNextButton();
  static void selectPrevButton();
  static void triggerSelectedButton();

#ifdef LXMINIMAP
  static void eventChangeSorting(const TCHAR *misc);
  static bool isSelectMode();
#endif
  // This must be public in any case
  static void eventMinimapKey(const TCHAR *misc);
};

#endif
