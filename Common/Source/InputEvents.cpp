/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

  $Id: InputEvents.cpp,v 8.11 2011/01/01 23:21:36 root Exp root $
*/

#include "externs.h"
#include "InputEvents.h"
#include "LKInterface.h"
#include "Terrain.h"
#include "LKProfiles.h"
#include "InfoBoxLayout.h"
#include "LKProcess.h"
#include "Atmosphere.h"
#include "Waypointparser.h"
#include "Message.h"
#include "AATDistance.h"
#include "DoInits.h"
#include "Logger.h"
#include "Modeltype.h"
#include "utils/stl_utils.h"
#include "RasterTerrain.h"
#include "Multimap.h"
#include "Dialogs.h"
#include "Sideview.h"
#include "CTaskFileHelper.h"
#include "utils/stringext.h"
#include "utils/zzip_file_stream.h"
#include "Asset.hpp"
#include "Event/Event.h"
#include "MapWindow.h"
#include "Sound/Sound.h"
#include "OS/RotateScreen.h"
#include "Time/PeriodClock.hpp"
#include "Library/Utm.h"
#include "utils/tokenizer.h"
#include "utils/lookup_table.h"
#include "GADirectTo.h"
#include <type_traits>
#include "Waypoints/SetHome.h"
#include "LocalPath.h"
#include "Dialogs/dlgMultiSelectList.h"
#include "Dialogs/Airspaces/dlgAirspaceDetails.h"
#include "Calc/Task/TimeGates.h"
#include "utils/stream_helper.h"
#include <algorithm>
#include <regex>
#include <vector>
#include <charconv>
#include "MapDraw/Terrain/ColorRamps.h"
#include "Window/WndMain.h"

using std::string_view_literals::operator""sv;

// uncomment for show all menu button with id as Label.
//#define TEST_MENU_LAYOUT

// Sensible maximums
#define MAX_MODE 100
#define MAX_MODE_STRING 25
#define MAX_KEY 255
#define MAX_TEXT2EVENTS_COUNT  256
#define MAX_LABEL NUMBUTTONLABELS

extern bool ForceRenderMap;

// Current modes - map mode to integer (primitive hash)
static std::string mode_current = "default";	// Current mode
static std::string mode_map[MAX_MODE];		// Map mode to location
static int mode_map_count = 0;
// Key to Event - Keys (per mode) mapped to events
static std::map<unsigned,unsigned> Key2Event[MAX_MODE];

// Glide Computer Events
static int GC2Event[MAX_MODE][GCE_COUNT];

// NMEA Triggered Events
static int N2Event[MAX_MODE][NE_COUNT];

// Events - What do you want to DO
struct Event_t {
  pt2Event event; // Which function to call (can be any, but should be here)
  const TCHAR *misc;    // Parameters
  unsigned next_event_id;       // Next in event list - eg: Macros
};

static std::vector<Event_t> Events;	 // the menu events items

// Labels - defined per mode
struct ModeLabelSTRUCT {
  const TCHAR *label;
  unsigned event_id;
} ;

static ModeLabelSTRUCT ModeLabel[MAX_MODE][MAX_LABEL];

namespace {

std::list<TCHAR*> label_pool;

// popup object details event queue data.
struct object_detail {
  object_detail() = delete;
  explicit object_detail(im_object_variant obj) : object(std::move(obj)) {}

  im_object_variant object;
};

// Event recorded in a replay log. The parameter string is owned by the queue
// and the handler is always invoked from the UI thread.
struct replay_event {
  pt2Event event;
  tstring misc;
  InputEvents::replay_position position;
};

class InputEventQueue {
 public:
  using event_t =
      std::variant<gc_event, nmea_event, object_detail, replay_event>;
  using queue_t = std::deque<event_t>;

  InputEventQueue() = default;

  InputEventQueue(const InputEventQueue&) = delete;
  InputEventQueue& operator=(const InputEventQueue&) = delete;

  void push(event_t&& event) {
    const std::lock_guard lock(_mtx);
    _queue.emplace_back(std::move(event));
  }

  bool pop(event_t& event) {
    const std::lock_guard lock(_mtx);
    if (_queue.empty()) {
      return false;
    }
    // We need to copy the event because we are going to pop it from the queue
    event = _queue.front();
    _queue.pop_front();
    return true;
  }

  void clear() {
    const std::lock_guard lock(_mtx);
    _queue.clear();
  }

  void clearReplayEvents() {
    const std::lock_guard lock(_mtx);
    _queue.erase(
        std::remove_if(_queue.begin(), _queue.end(),
                       [](const event_t& e) {
                         return std::holds_alternative<replay_event>(e);
                       }),
        _queue.end());
  }

 private:
  Mutex _mtx;
  queue_t _queue;
};

InputEventQueue _queue;

// Position recorded with the replay event which is processed by the UI thread.
// The position dependent handlers use it instead of the current GPS_INFO,
// which may already be further in the track.
thread_local const InputEvents::replay_position* CurrentReplayPosition = nullptr;

/*
 * Publish the position of a replay event for the duration of its handler, so
 * that a handler which throws cannot leave it published.
 */
class ReplayPositionScope {
 public:
  explicit ReplayPositionScope(const InputEvents::replay_position* position)
      : _previous(CurrentReplayPosition) {
    CurrentReplayPosition = position;
  }

  ~ReplayPositionScope() {
    CurrentReplayPosition = _previous;
  }

  ReplayPositionScope(const ReplayPositionScope&) = delete;
  ReplayPositionScope& operator=(const ReplayPositionScope&) = delete;

 private:
  const InputEvents::replay_position* _previous;
};

// Position recorded with the replay event being processed, or nullptr for any
// other event.
const InputEvents::replay_position* GetReplayPosition() {
  return CurrentReplayPosition;
}

struct processPopupDetails_visitor {
  void operator()(const im_airspace& obj) const {
    dlgAirspaceDetails(obj.pAirspace).DoModal();
  }

  void operator()(const im_waypoint& obj) const {
    // Do not update CommonList and Nearest Waypoint in details mode, max 60s
    WithLock(CritSec_FlightData, []() {
      LastDoCommon = GPS_INFO.Time + NEARESTONHOLD;  //@ 101003
    });

    SelectedWaypoint = obj.idx;
    PopupWaypointDetails();

    LastDoNearest = LastDoCommon = 0;  //@ 101003
  }

  void operator()(const im_flarm& obj) const {
    // Do not update Traffic while in details mode, max 10m
    WithLock(CritSec_FlightData, []() {
      LastDoTraffic = GPS_INFO.Time + 600;
    });

    dlgLKTrafficDetails(obj.idx);

    LastDoTraffic = 0;
  }

  void operator()(const im_task_pt& obj) const {
    assert(false);  // Task turnpoint should not be in the popup list.
  }

  void operator()(const im_oracle& obj) const {
    dlgOracleShowModal();
  }

  void operator()(const im_weatherst& obj) const {
    dlgWeatherStDetails(obj.idx);
  }

  void operator()(const im_own_pos& obj) const {
    dlgBasicSettingsShowModal();
  }

  void operator()(const im_team& obj) const {
    dlgTeamCodeShowModal();
  }

  void operator()(const im_thermal& obj) const {
    // Do not update while in details mode, max 10m
    WithLock(CritSec_FlightData, []() {
      LastDoThermalH = GPS_INFO.Time + 600;
    });

    dlgThermalDetails(obj.idx);

    LastDoThermalH = 0;
  }
};

PeriodClock myPeriodClock;

struct event_t {
  event_t() = default;

  void clear() {
    d_modes.clear();
    d_type.clear();
    d_data.clear();
    d_label.clear();
    event_id = 0;
    d_location = 0;
  }

  std::string d_modes;
  std::string d_type;
  std::string d_data;
  std::string d_label;
  int d_location = 0;
  int event_id = 0;
};

const TCHAR* CreateEventLabel(const std::string& string) {
  TCHAR* label = StringMallocParse(from_utf8(string.c_str()).c_str());
  label_pool.push_back(label);
  return label;
}

void CreateEvent(event_t& ev) {
  // General errors - these should be true
  assert(ev.d_location >= 0 && ev.d_location <= MAX_LABEL);
  assert(ev.event_id >= 0);

  const TCHAR* event_label = nullptr;

  // For each mode
  lk::tokenizer<char> tok(ev.d_modes.data());
  const char* token = tok.Next(" ", true);
  while (token) {
    // All modes are valid at this point
    int mode_id = InputEvents::mode2int(token, true);
    LKASSERT(mode_id >= 0);
    LKASSERT(mode_id < static_cast<int>(std::size(Key2Event)));

    // Make label event
    // TODO code: Consider Reuse existing entries...
    if (ev.d_location > 0) {
      // Only copy this once per object - save string space
      if (!event_label) {
        event_label = CreateEventLabel(ev.d_label);
      }
      InputEvents::makeLabel(mode_id, event_label, ev.d_location, ev.event_id);
    }

    if (ev.d_type == "key") {  // key - Hardware key or keyboard
      // Make key (Keyboard input)
      unsigned ikey =
          InputEvents::findKey(ev.d_data);  // Get the int key (eg: APP1 vs 'a')
      if (ikey > 0) {
        if (ev.event_id > 0) {
          Key2Event[mode_id][ikey] = ev.event_id;
        }
        else {
          Key2Event[mode_id].erase(ikey);
        }
      }
    }
    else if (ev.d_type == "gce"sv) {  // GCE - Glide Computer Event
      // Make gce (Glide Computer Event)
      gc_event iikey =
          InputEvents::findGCE(ev.d_data);  // Get the int key (eg: APP1 vs 'a')
      if (iikey < GCE_COUNT) {
        GC2Event[mode_id][iikey] = ev.event_id;
      }
    }
    else if (ev.d_type == "ne"sv) {  // NE - NMEA Event
      // Make ne (NMEA Event)
      nmea_event iiikey =
          InputEvents::findNE(ev.d_data);  // Get the int key (eg: APP1 vs 'a')
      if (iiikey < NE_COUNT) {
        N2Event[mode_id][iiikey] = ev.event_id;
      }
    }
    else if (ev.d_type == "label"sv) {
      // label only - no key associated (label can still be touch
      // screen) Nothing to do here...
    }

    token = tok.Next(" ", true);
  }
  // Clear all data.
  ev.clear();
}

bool InitONCE = false;

unsigned SelectedButtonId=0;

#ifdef LXMINIMAP
PeriodClock LastActiveSelectMode;
#endif

}  // namespace

// This is set when multimaps are calling MMCONF menu.
bool IsMultimapConfigShown=false;

// -----------------------------------------------------------------------
// Initialisation and Defaults
// -----------------------------------------------------------------------

// Read the data files
void InputEvents::readFile() {
  // clear the GCE and NMEA queues
  _queue.clear();

  // Get defaults
  if (!InitONCE) {
    InitDefaultMode();
    InitONCE = true;
  }

#ifndef TEST_MENU_LAYOUT
  // Read in user defined configuration file

  TCHAR xcifilepath[MAX_PATH];
  zzip_file_stream stream;

  //
  // ENGINEERING MODE: SELECTED XCI HAS PRIORITY
  //
  if (_tcslen(szInputFile)>0) {
    LocalPath(xcifilepath, _T(LKD_CONF), szInputFile);
    stream = zzip_file_stream(xcifilepath, "rb");
  }

  if (!stream) {
    // invalid ENGINEERING MODE: SELECTED XCI, reset config.
    lk::strcpy(szInputFile, _T(""));

    const TCHAR * xcifile = nullptr;
    // No special XCI in engineering, or nonexistent file.. go ahead with language check
    // Remember: DEFAULT_MENU existance is already been checked upon startup.
    switch(AircraftCategory) {
      case AircraftCategory_t::umGlider:
        xcifile = _T("MENU_GLIDER.TXT");
        break;
      case AircraftCategory_t::umParaglider:
        xcifile = _T("MENU_PARAGLIDER.TXT");
        break;
      case AircraftCategory_t::umCar:
        xcifile = _T("MENU_CAR.TXT");
        break;
      case AircraftCategory_t::umGAaircraft:
        xcifile = _T("MENU_GA.TXT");
        break;
      default:
        xcifile = _T("MENU_OTHER.TXT");
        break;
    }

    SystemPath(xcifilepath,_T(LKD_SYSTEM), xcifile);
    stream = zzip_file_stream(xcifilepath, "rb");
  }

  if (!stream) {
    SystemPath(xcifilepath,_T(LKD_SYSTEM), _T("DEFAULT_MENU.TXT"));
    stream = zzip_file_stream(xcifilepath, "rb");
  }

  if (!stream) {
    // This cannot happen
    StartupStore(_T("..... NO DEFAULT MENU <%s>, using internal XCI!"), xcifilepath);
    return;
  }

  StartupStore(_T(". Loaded menu <%s>"), xcifilepath);

  int line = 0;

  /* Read from the file */

  std::string buffer;
  std::istream in(&stream);

  const std::regex re_kv(R"(^\s*([^#\s][^=]*?)\s*=\s*(.*?)\s*$)");
  const std::regex re_event(R"(^\s*([^\s]*)\s*(.*?)\s*$)");

  event_t ev;

  while (lk::getline_unknown_charset(in, buffer)) {
    line++;

    // if the first line is "#CLEAR" then the whole default config is cleared
    // and can be overwritten by file
    if ((line == 1) && (buffer.find("#CLEAR") != std::string::npos)) {
      for (auto& Item : Key2Event) {
        Item.clear();
      }
      clearEvents();

      memset(&GC2Event, 0, sizeof(GC2Event));
      memset(&ModeLabel, 0, sizeof(ModeLabel));
      continue;
    }

    if (buffer.empty()) {
      if (!ev.d_modes.empty()) {
        CreateEvent(ev);
      }
      continue;
    }

    std::smatch match_kv;
    if (std::regex_match(buffer, match_kv, re_kv)) {
      std::string_view key = { match_kv[1].first, match_kv[1].second };
      std::string_view value = { match_kv[2].first, match_kv[2].second };

      if (key == "mode"sv) {
        ev.d_modes = value;
      }
      else if (key == "type"sv) {
        ev.d_type = value;
      }
      else if (key == "data"sv) {
        ev.d_data = value;
      }
      else if (key == "label"sv) {
        ev.d_label = value;
      }
      else if (key == "location"sv) {
        auto res = std::from_chars(value.begin(), value.end(), ev.d_location);
        if (res.ec != std::errc()) {
          ev.d_location = 0;
        }
      }
      else if (key == "event"sv) {
        std::cmatch match_event;
        if (std::regex_match(value.begin(), value.end(),
                             match_event, re_event)) {
          pt2Event pEvent =
              findEvent({match_event[1].first, match_event[1].second});
          if (pEvent) {
            auto d_misc = [&]() -> const TCHAR* {
              if (match_event[2].matched) {
                return CreateEventLabel(match_event[2].str());
              }
              else {
                return _T("");
              }
            };
            ev.event_id = makeEvent(pEvent, d_misc(), ev.event_id);
          }
        }
      }
    }
  }  // end while

  if (!ev.d_modes.empty()) {
    CreateEvent(ev);
  }

  TestLog(_T("... Loaded %u Menu Events\n"), (unsigned)Events.size());
#endif
}

void InputEvents::UnloadString() {
  memset(&ModeLabel, 0, sizeof(ModeLabel));

  std::for_each(label_pool.begin(), label_pool.end(), safe_free());
  label_pool.clear();
}

// Create EVENT Entry
// NOTE: String must already be copied (allows us to use literals
// without taking up more data - but when loading from file must copy string
unsigned InputEvents::makeEvent(pt2Event event, const TCHAR *misc, unsigned next) {
  Events.push_back({event, misc, next});
  return Events.size()-1;
}

void InputEvents::clearEvents() {
  // first Event must be null Event, all time.
  Events = {
    {&eventNull, TEXT(""), 0}
  };
}



// Make a new label (add to the end each time)
// NOTE: String must already be copied (allows us to use literals
// without taking up more data - but when loading from file must copy string
void InputEvents::makeLabel(int mode_id, const TCHAR* label, unsigned MenuId, unsigned event_id) {

    static_assert(MAX_MODE == std::size(ModeLabel), "wrong array size" );
    static_assert(MAX_LABEL == std::size(ModeLabel[0]), "wrong array size" );

    unsigned LabelIdx = MenuId -1;

    if ((mode_id >= 0) && (mode_id < MAX_MODE) && (LabelIdx < MAX_LABEL)) {

        if(ModeLabel[mode_id][LabelIdx].label != nullptr && ModeLabel[mode_id][LabelIdx].label[0] != _T('\0')){
            StartupStore(_T("Menu \"%s\" override Menu \"%s\"" NEWLINE), label, ModeLabel[mode_id][LabelIdx].label);
            BUGSTOP_LKASSERT(false);
        }

        ModeLabel[mode_id][LabelIdx].label = label;
        ModeLabel[mode_id][LabelIdx].event_id = event_id;
    } else {
        LKASSERT(0);
    }
}

// Return 0 for anything else - should probably return -1 !
int InputEvents::mode2int(std::string_view mode, bool create) {
  int i = 0;

  for (i = 0; i < mode_map_count; i++) {
    if (mode == mode_map[i])
      return i;
  }

  if (create) {
    // Keep a copy
    mode_map[mode_map_count] = mode;
    mode_map_count++;
    return mode_map_count - 1;
  }
  return -1;
}

void InputEvents::setMode(std::string_view mode) {
  static int lastmode = -1;

  if (HasKeyboard()) {
    if (mode == "default"sv) {
      SelectedButtonId = 1;
    }
  }

  // Mode must already exist to use it here...
  int thismode = mode2int(mode, false);
  if (thismode < 0) { // Technically an error in config (eg
                    // event=Mode DoesNotExist)
    return;         // TODO enhancement: Add debugging here
  }

  mode_current = mode;

  if (thismode == lastmode) {
    //
    // Clicking again would switch menu off for these cases
    //
    if (mode == "MMCONF"sv || mode == "MTarget"sv) {
      IsMultimapConfigShown = false;
      mode_current = "default";
      thismode = mode2int("default", false);
    }
    else {
      //
      // For all other cases, simply do nothing
      //
      return;
    }
  }

  // Special flags cleanup..
  if (mode == "MMCONF"sv) {
    IsMultimapConfigShown = false;
  }

  drawButtons(thismode);

  lastmode = thismode;
}

void InputEvents::drawButtons(int Mode) {
    if (!(ProgramStarted == psNormalOp)) return;

    for (unsigned i = 0; i < std::size(ModeLabel[Mode]); i++) {
      ButtonLabel::SetLabelText( i+1, ModeLabel[Mode][i].label );
    }

#ifdef USE_GDI
    MapWindow::RequestFastRefresh();
#endif

}

const std::string& InputEvents::getMode() {
  return mode_current;
}

int InputEvents::getModeID() {
  return mode2int(getMode(), false);
}

// -----------------------------------------------------------------------
// Processing functions - which one to do
// -----------------------------------------------------------------------


// Input is a via the user touching the label on a touch screen / mouse
bool InputEvents::processButton(unsigned MenuId) {
    if (ProgramStarted != psNormalOp) {
      return false;
    }

    if (HasKeyboard()) {
      SelectedButtonId = MenuId;
    }

    int thismode = getModeID();
    unsigned i = MenuId - 1;
    LKASSERT(i < std::size(ModeLabel[thismode])); // Invalid MenuId

    int lastMode = thismode;

    if (!Debounce()) return true;

    // 101212 moved here so that an internal resource played will not stop LKsound running
	PlayResource(TEXT("IDR_WAV_CLICK"));

	if (ButtonLabel::IsEnabled(MenuId)) {
		processGo(ModeLabel[thismode][i].event_id);
	}

	// update button text, macro may change the label
	if ((lastMode == getModeID()) && (ModeLabel[thismode][i].label != NULL) && (ButtonLabel::IsVisible(MenuId))){
		drawButtons(thismode);
	}
    return true;
}


/*
  InputEvent::processKey(unsigned key_code);
  Process keys normally brought in by hardware or keyboard presses
  Future will also allow for long and double click presses...
  Return = We had a valid key (even if nothing happens because of Bounce)
*/
bool InputEvents::processKey(unsigned key_code) {
  if (ProgramStarted != psNormalOp) {
    return false;
  }

  // get current mode
  unsigned mode = getModeID();
  if(mode >= std::size(Key2Event)) {
    mode = 0;
  }

  unsigned event_id = 0;

  auto It = Key2Event[mode].find(key_code);
  if(It != Key2Event[mode].end()) {
    // Valid input
    event_id = It->second;
  }

  if (event_id == 0) {
    // fall back to default
    It = Key2Event[0].find(key_code);
    if(It != Key2Event[0].end()) {
      event_id = It->second;
    }
  }

  if (event_id > 0) {

    unsigned MenuId = 0;
    int lastMode = mode;
    const TCHAR *pLabelText = NULL;

    for (unsigned i = 0; i < std::size(ModeLabel[mode]); ++i) {
      if (ModeLabel[mode][i].event_id == event_id) {
        MenuId = i + 1;
        if (HasKeyboard()) {
          SelectedButtonId = MenuId;
        }
        pLabelText = ModeLabel[mode][i].label;
      }
    }

    if (MenuId == 0 || ButtonLabel::IsEnabled(MenuId)) {
      processGo(event_id);
    }

    // experimental: update button text, macro may change the value
    if ((lastMode == getModeID()) && (MenuId > 1) && (pLabelText != NULL) && ButtonLabel::IsVisible(MenuId)) {
      drawButtons(lastMode);
    }

    return true;
  }

  return false;
}


bool InputEvents::processNmea(nmea_event ne_id) {
  // add an event to the bottom of the queue
  _queue.push(ne_id);
  return true; // ok.
}


bool InputEvents::processGlideComputer(gc_event gce_id) {
  // add an event to the bottom of the queue
  _queue.push(gce_id);
  return true; // ok.
}


void InputEvents::processReplayEvent(pt2Event event, const TCHAR* misc,
                                     const replay_position& position) {
  _queue.push(replay_event{event, misc ? misc : _T(""), position});
}


void InputEvents::clearReplayEvents() {
  _queue.clearReplayEvents();
}


namespace {

template<typename id_to_event_t, typename event_id_t>
void processEvent(const id_to_event_t& id_to_event, event_id_t id) {

  static_assert(std::is_unsigned_v<std::underlying_type_t<event_id_t>>, "event_id_t must be signed");

  if (ProgramStarted != psNormalOp) {
    return;
  }

  int event_id = 0;

  // get current mode
  int mode = InputEvents::getModeID();
  if (id < std::size(id_to_event[mode])) {
    // Which key - can be defined locally or at default (fall back to default)
    event_id = id_to_event[mode][id];
    if (event_id == 0) {
      // go with default key...
      event_id = id_to_event[0][id];
    }
  }

  if (event_id > 0) {
    InputEvents::processGo(event_id);
  }
}

struct EventVisitor {
  void operator()(gc_event gce_id) const {
    processEvent(GC2Event, gce_id);
  }

  void operator()(nmea_event ne_id) const {
    processEvent(N2Event, ne_id);
  }

  void operator()(const object_detail& obj) const {
    std::visit(processPopupDetails_visitor(), obj.object);
  }

  void operator()(const replay_event& ev) const {
    if ((ProgramStarted != psNormalOp) || !ev.event) {
      return;
    }
    // The position recorded with the event is published to the handlers which
    // depend on it, so that they do not observe a fix which is further in the
    // track than the event.
    const InputEvents::replay_position* position =
        ev.position.valid ? &ev.position : nullptr;
    const ReplayPositionScope scope(position);
    ev.event(ev.misc.c_str());
  }
};

// process all events in the queue
void ProcessQueue() {
  InputEventQueue::event_t event;

  while (_queue.pop(event)) {
    try {
      // process the event
      std::visit(EventVisitor(), event);
    }
    catch (const std::exception& e) {
      StartupStore(_T("Error processing event: %s"), to_tstring(e.what()).c_str());
      // This should not happen, but if it does, just log the error and ignore the event
    }
  }
}

} // namespace

// This should be called ONLY by the GUI thread.
void InputEvents::DoQueuedEvents() {
  static bool blockqueue = false;
  if (blockqueue) return;
  // prevent this being re-entered by gui thread while
  // still processing

  blockqueue = true;

  if (RepeatWindCalc>0) { // 100203
    RepeatWindCalc=0;
    eventCalcWind(_T("AUTO"));
  }

  ProcessQueue();

  blockqueue = false; // ok, ready to go on.
}


void InputEvents::processPopupDetails(const im_object_variant& object) {
  _queue.push(object_detail{object});
}

extern int MenuTimeOut;

// EXECUTE an Event - lookup event handler and call back - no return
void InputEvents::processGo(unsigned event_id) {
  if (ProgramStarted!=psNormalOp) {
    return;
  }

  // evnentid 0 is special for "noop" - otherwise check event
  // exists (pointer to function)
  if (event_id < Events.size()) {
    const Event_t& event = Events[event_id];
    if (event.event) {
      event.event(event.misc);
      MenuTimeOut = 0;
    }
    if (event.next_event_id > 0)
      processGo(event.next_event_id);
  }
}

// -----------------------------------------------------------------------
// Execution - list of things you can do
// -----------------------------------------------------------------------

// TODO code: Keep marker text for use in log file etc.
void InputEvents::eventMarkLocation(const TCHAR *misc) {

  if (_tcscmp(misc, TEXT("reset")) == 0) {
    LockTaskData();
    for (short i=RESWP_FIRST_MARKER; i<=RESWP_LAST_MARKER; i++) {
      WayPointList[i].Latitude=RESWP_INVALIDNUMBER;
      WayPointList[i].Longitude=RESWP_INVALIDNUMBER;
      WayPointList[i].Altitude=RESWP_INVALIDNUMBER;
      WayPointList[i].Visible=FALSE;
      WayPointList[i].FarVisible=FALSE;
      WayPointCalc[i].WpType = WPT_UNKNOWN;
    }
    UnlockTaskData();
    return;
  }

  LKSound(TEXT("DROPMARKER.WAV"));

  if (_tcscmp(misc, TEXT("pan")) == 0) {
    short th = WithLock(RasterTerrain::mutex, []() {
      return RasterTerrain::GetTerrainHeight(MapWindow::GetPanLatitude(), MapWindow::GetPanLongitude());
    });
    if (th == TERRAIN_INVALID) {
      th = 0;
    }

    MarkLocation(MapWindow::GetPanLongitude(), MapWindow::GetPanLatitude(), th);
    ForceRenderMap = true;
  } else if (const InputEvents::replay_position* replay = GetReplayPosition()) {
    // Replay event : the marker is dropped at the position which was recorded
    // with the event, not at the one which is currently replayed.
    MarkLocation(replay->longitude, replay->latitude, replay->altitude);
  } else {
    auto pos = WithLock(CritSec_FlightData, [&]() -> AGeoPoint {
      return {{GPS_INFO.Latitude, GPS_INFO.Longitude}, CALCULATED_INFO.NavAltitude};
    });
    MarkLocation(pos.longitude, pos.latitude, pos.altitude);
  }
}

void InputEvents::eventDirectToFromPan(const TCHAR* /*misc*/) {
  if (!ISGAAIRCRAFT) return;
  if (!MapWindow::mode.Is(MapWindow::Mode::MODE_PAN)) return;

  double pan_lat = MapWindow::GetPanLatitude();
  double pan_lon = MapWindow::GetPanLongitude();

  short th = WithLock(RasterTerrain::mutex, [&]() {
    return RasterTerrain::GetTerrainHeight(pan_lat, pan_lon);
  });
  if (th == TERRAIN_INVALID) th = 0;

  {
    // Stage the candidate in the scratch slot, not the live RESWP_PANPOS target:
    // if a previous pan DirectTo is already active there, it must stay untouched
    // for the whole countdown, and Cancel must not lose its coordinates.
    const std::lock_guard lock(CritSec_TaskData);
    WayPointList[RESWP_PANPOS_CANDIDATE].Latitude  = pan_lat;
    WayPointList[RESWP_PANPOS_CANDIDATE].Longitude = pan_lon;
    WayPointList[RESWP_PANPOS_CANDIDATE].Altitude  = th;
  }

  MapWindow::Event_Pan(0);  // exit pan mode before showing countdown

  ShowDirectToFromPanDialog(RESWP_PANPOS_CANDIDATE, pan_lat, pan_lon);
}

void InputEvents::eventSounds(const TCHAR *misc) {

  if (_tcscmp(misc, TEXT("toggle")) == 0)
    EnableSoundModes = !EnableSoundModes;
  else if (_tcscmp(misc, TEXT("on")) == 0)
    EnableSoundModes = true;
  else if (_tcscmp(misc, TEXT("off")) == 0)
    EnableSoundModes = false;
  else if (_tcscmp(misc, TEXT("show")) == 0) {
    if (EnableSoundModes)
	// LKTOKEN  _@M625_ = "Sounds ON"
      DoStatusMessage(MsgToken<625>());
    else
	// LKTOKEN  _@M624_ = "Sounds OFF"
      DoStatusMessage(MsgToken<624>());
  }
}

void InputEvents::eventBaroAltitude(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("toggle")) == 0) {
    EnableNavBaroAltitude = !EnableNavBaroAltitude;
  }
  else if (_tcscmp(misc, TEXT("on")) == 0) {
    EnableNavBaroAltitude = true;
  }
  else if (_tcscmp(misc, TEXT("off")) == 0) {
    EnableNavBaroAltitude = false;
  }
  else if (_tcscmp(misc, TEXT("show")) == 0) {
    if (EnableNavBaroAltitude) {
      DoStatusMessage(MsgToken<1796>()); // USING BARO ALTITUDE
    }
    else {
      DoStatusMessage(MsgToken<757>()); // USING GPS ALTITUDE
    }
  }
}

void InputEvents::eventSnailTrail(const TCHAR *misc) {

  if (_tcscmp(misc, TEXT("toggle")) == 0) {
      // We dont change in 5.0 the order OFF-LONG-SHORT-FULL but we
      // want it to become nevertheless OFF-SHORT-LONG-FULL correctly
      // So this is the trick, for the trail button
      switch(TrailActive) {
          case 0: // off
              TrailActive=2; // short
              break;
          case 1: // long
              TrailActive=3; // full
              break;
          case 2: // short
              TrailActive=1; // long
              break;
          case 3: // full
              TrailActive=0; // off
              break;
      }
  }
  else if (_tcscmp(misc, TEXT("off")) == 0)
    TrailActive = 0;
  else if (_tcscmp(misc, TEXT("long")) == 0)
    TrailActive = 1;
  else if (_tcscmp(misc, TEXT("short")) == 0)
    TrailActive = 2;
  else if (_tcscmp(misc, TEXT("full")) == 0)
    TrailActive = 3;

  else if (_tcscmp(misc, TEXT("show")) == 0) {
    if (TrailActive==0)
	// LKTOKEN  _@M620_ = "SnailTrail OFF"
      DoStatusMessage(MsgToken<620>());
    if (TrailActive==1)
	// LKTOKEN  _@M622_ = "SnailTrail ON Long"
      DoStatusMessage(MsgToken<622>());
    if (TrailActive==2)
	// LKTOKEN  _@M623_ = "SnailTrail ON Short"
      DoStatusMessage(MsgToken<623>());
    if (TrailActive==3)
	// LKTOKEN  _@M621_ = "SnailTrail ON Full"
      DoStatusMessage(MsgToken<621>());
  }
}


// The old event for VisualGlide is kept for possible future usages within M4
void InputEvents::eventVisualGlide(const TCHAR *misc) {
}

void InputEvents::eventAirSpace(const TCHAR *misc) {

  if (_tcscmp(misc, TEXT("toggle")) == 0) {
	ToggleMultimapAirspace();
  }
}

// THIS IS NOT USED ANYMORE
void InputEvents::eventActiveMap(const TCHAR *misc) {
#if 0
  if (_tcscmp(misc, TEXT("toggle")) == 0) {
	ActiveMap=!ActiveMap;
	if (ActiveMap)
		LKSound(TEXT("LK_TONEUP.WAV"));
	else
		LKSound(TEXT("LK_TONEDOWN.WAV"));
  }
  else if (_tcscmp(misc, TEXT("off")) == 0) {
    ActiveMap=false;
    LKSound(TEXT("LK_TONEDOWN.WAV"));
  } else if (_tcscmp(misc, TEXT("on")) == 0) {
    ActiveMap=true;
    LKSound(TEXT("LK_TONEUP.WAV"));
  } else if (_tcscmp(misc, TEXT("show")) == 0) {
	if (ActiveMap)
		DoStatusMessage(MsgToken<854>(),NULL,false); // ActiveMap ON
	else
		DoStatusMessage(MsgToken<855>(),NULL,false); // ActiveMap OFF
  }
#endif
}

// THIS EVENT IS NOT USED ANYMORE
void InputEvents::eventScreenModes(const TCHAR *misc) {

}



// eventAutoZoom - Turn on|off|toggle AutoZoom
// misc:
//	auto on - Turn on if not already
//	auto off - Turn off if not already
//	auto toggle - Toggle current full screen status
//	auto show - Shows autozoom status
//	+	- Zoom in
//	++	- Zoom in near
//	-	- Zoom out
//	--	- Zoom out far
//	n.n	- Zoom to a set scale
//	show - Show current zoom scale
void InputEvents::eventZoom(const TCHAR* misc) {
  // JMW pass through to handler in MapWindow
  // here:
  // -1 means toggle
  // 0 means off
  // 1 means on
  float zoom;

  if (_tcscmp(misc, TEXT("auto toggle")) == 0)
    MapWindow::zoom.EventAutoZoom(-1);
  else if (_tcscmp(misc, TEXT("auto on")) == 0)
    MapWindow::zoom.EventAutoZoom(1);
  else if (_tcscmp(misc, TEXT("auto off")) == 0)
    MapWindow::zoom.EventAutoZoom(0);
  else if (_tcscmp(misc, TEXT("auto show")) == 0) {
    if (MapWindow::zoom.AutoZoom())
	// 856 AutoZoom ON
      DoStatusMessage(MsgToken<856>());
    else
	// 857 AutoZoom OFF
      DoStatusMessage(MsgToken<857>());
  }
  else if (_tcscmp(misc, TEXT("slowout")) == 0)
    MapWindow::zoom.EventScaleZoom(-4);
  else if (_tcscmp(misc, TEXT("slowin")) == 0)
    MapWindow::zoom.EventScaleZoom(4);
  else if (_tcscmp(misc, TEXT("out")) == 0)
    MapWindow::zoom.EventScaleZoom(-1);
  else if (_tcscmp(misc, TEXT("in")) == 0)
    MapWindow::zoom.EventScaleZoom(1);
  else if (_tcscmp(misc, TEXT("-")) == 0)
    MapWindow::zoom.EventScaleZoom(-1);
  else if (_tcscmp(misc, TEXT("+")) == 0)
    MapWindow::zoom.EventScaleZoom(1);
  else if (_tcscmp(misc, TEXT("--")) == 0)
    MapWindow::zoom.EventScaleZoom(-2);
  else if (_tcscmp(misc, TEXT("++")) == 0)
    MapWindow::zoom.EventScaleZoom(2);
  else if (_stscanf(misc, TEXT("%f"), &zoom) == 1)
    MapWindow::zoom.EventSetZoom((double)zoom);

  else if (_tcscmp(misc, TEXT("circlezoom toggle")) == 0) {
    MapWindow::zoom.CircleZoom(!MapWindow::zoom.CircleZoom());
  } else if (_tcscmp(misc, TEXT("circlezoom on")) == 0) {
    MapWindow::zoom.CircleZoom(true);
  } else if (_tcscmp(misc, TEXT("circlezoom off")) == 0) {
    MapWindow::zoom.CircleZoom(false);
  } else if (_tcscmp(misc, TEXT("circlezoom show")) == 0) {
    if (MapWindow::zoom.CircleZoom())
	// LKTOKEN  _@M173_ = "Circling Zoom ON"
      DoStatusMessage(MsgToken<173>());
    else
	// LKTOKEN  _@M172_ = "Circling Zoom OFF"
      DoStatusMessage(MsgToken<172>());
  }
}

// Pan
//	on	Turn pan on
//	off	Turn pan off
//      supertoggle Toggles pan and fullscreen
//	up	zoomin		Zoom in
//	down	zoomout		Zoom out
//	left	moveleft	Pan left
//	right	moveright	Pan right
//		moveup		Pan up
//		movedown	Pan down
void InputEvents::eventPan(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("toggle")) == 0)
    MapWindow::Event_Pan(-1);
  else if (_tcscmp(misc, TEXT("supertoggle")) == 0)
    MapWindow::Event_Pan(-2);
  else if (_tcscmp(misc, TEXT("on")) == 0)
    MapWindow::Event_Pan(1);
  else if (_tcscmp(misc, TEXT("off")) == 0)
    MapWindow::Event_Pan(0);

  else if (_tcscmp(misc, TEXT("up")) == 0 || _tcscmp(misc, TEXT("zoomin")) == 0)
    MapWindow::zoom.EventScaleZoom(1);
  else if (_tcscmp(misc, TEXT("down")) == 0 || _tcscmp(misc, TEXT("zoomout")) == 0)
    MapWindow::zoom.EventScaleZoom(-1); // fixed v58
  else if (_tcscmp(misc, TEXT("left")) == 0 || _tcscmp(misc, TEXT("moveleft")) == 0)
    MapWindow::Event_PanCursor(1,0);
  else if (_tcscmp(misc, TEXT("right")) == 0 || _tcscmp(misc, TEXT("moveright")) == 0)
    MapWindow::Event_PanCursor(-1,0);
  else if (_tcscmp(misc, TEXT("moveup")) == 0)
    MapWindow::Event_PanCursor(0,1);
  else if (_tcscmp(misc, TEXT("movedown")) == 0)
    MapWindow::Event_PanCursor(0,-1);
  else if (_tcscmp(misc, TEXT("show")) == 0) {
    if (MapWindow::mode.AnyPan())
      DoStatusMessage(MsgToken<858>()); // Pan mode ON
    else
      DoStatusMessage(MsgToken<859>()); // Pan mode OFF
  }

}

void InputEvents::eventTerrainTopology(const TCHAR *misc) {

  if (_tcscmp(misc, TEXT("terrain toggle")) == 0) {
	ToggleMultimapTerrain();
	//MapWindow::RefreshMap();
  }
  if (_tcscmp(misc, TEXT("topology toggle")) == 0) {
	ToggleMultimapTopology();
	//MapWindow::RefreshMap();
  }
}


// ArmAdvance
// Controls waypoint advance trigger:
//     on: Arms the advance trigger
//    off: Disarms the advance trigger
//   toggle: Toggles between armed and disarmed.
//   show: Shows current armed state
void InputEvents::eventArmAdvance(const TCHAR *misc) {
  if (AutoAdvance>=2) {
    if (_tcscmp(misc, TEXT("on")) == 0) {
      AdvanceArmed = true;
    }
    if (_tcscmp(misc, TEXT("off")) == 0) {
      AdvanceArmed = false;
    }
    if (_tcscmp(misc, TEXT("toggle")) == 0) {
      AdvanceArmed = !AdvanceArmed;
    }
  }
  if (_tcscmp(misc, TEXT("show")) == 0) {
    switch (AutoAdvance) {
    case 0:
	// LKTOKEN  _@M105_ = "Auto Advance: Manual"
      DoStatusMessage(MsgToken<105>());
      break;
    case 1:
	// LKTOKEN  _@M103_ = "Auto Advance: Automatic"
      DoStatusMessage(MsgToken<103>());
      break;
    case 2:
      if (AdvanceArmed) {
	// LKTOKEN  _@M102_ = "Auto Advance: ARMED"
        DoStatusMessage(MsgToken<102>());
      } else {
	// LKTOKEN  _@M104_ = "Auto Advance: DISARMED"
        DoStatusMessage(MsgToken<104>());
      }
      break;
    case 3:
      if (ActiveTaskPoint<2) { // past start (but can re-start)
        if (AdvanceArmed) {
	// LKTOKEN  _@M102_ = "Auto Advance: ARMED"
          DoStatusMessage(MsgToken<102>());
        } else {
	// LKTOKEN  _@M104_ = "Auto Advance: DISARMED"
          DoStatusMessage(MsgToken<104>());
        }
      } else {
	// LKTOKEN  _@M103_ = "Auto Advance: Automatic"
        DoStatusMessage(MsgToken<103>());
      }
      break;
    case 4:
      if (ActiveTaskPoint==0) { // past start (but can re-start)
	// LKTOKEN  _@M103_ = "Auto Advance: Automatic"
        DoStatusMessage(MsgToken<103>());
      }
      else {
        if (AdvanceArmed) {
	// LKTOKEN  _@M102_ = "Auto Advance: ARMED"
          DoStatusMessage(MsgToken<102>());
        } else {
	// LKTOKEN  _@M104_ = "Auto Advance: DISARMED"
          DoStatusMessage(MsgToken<104>());
        }
      }
      break;
    default:
      break;
    }
  }
}

// Mode
// Sets the current event mode.
//  The argument is the label of the mode to activate.
//  This is used to activate menus/submenus of buttons
void InputEvents::eventMode(const TCHAR *misc) {
  LKASSERT(misc != NULL);
  setMode(to_utf8(misc));

#ifdef USE_GDI
  // trigger redraw of screen to reduce blank area under windows
  MapWindow::RequestFastRefresh();
#endif
}


// Checklist
// Displays the checklist dialog
//  See the checklist dialog section of the reference manual for more info.
void InputEvents::eventChecklist(const TCHAR *misc) {
	(void)misc;
  dlgChecklistShowModal(0); // 0 for notepad
}


// Displays the task calculator dialog
//  See the task calculator dialog section of the reference manual
// for more info.
void InputEvents::eventCalculator(const TCHAR *misc) {
	(void)misc;
  dlgTaskCalculatorShowModal();
}

// Status
// Displays one of the three status dialogs:
//    system: display the system status
//    aircraft: displays the aircraft status
//    task: displays the task status
//  See the status dialog section of the reference manual for more info
//  on these.
void InputEvents::eventStatus(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("system")) == 0) {
    dlgStatusShowModal(1);
  } else if (_tcscmp(misc, TEXT("task")) == 0) {
    dlgStatusShowModal(2);
  } else if (_tcscmp(misc, TEXT("Aircraft")) == 0) {
    dlgStatusShowModal(0);
  } else {
    dlgStatusShowModal(-1);
  }
}

// Analysis
// Displays the analysis/statistics dialog
//  See the analysis dialog section of the reference manual
// for more info.
void InputEvents::eventAnalysis(const TCHAR *misc) {
  dlgAnalysisShowModal(ANALYSYS_PAGE_DEFAULT);
}

// WaypointDetails
// Displays waypoint details
//         current: the current active waypoint
//          select: brings up the waypoint selector, if the user then
//                  selects a waypoint, then the details dialog is shown.
//  See the waypoint dialog section of the reference manual
// for more info.
void InputEvents::eventWaypointDetails(const TCHAR *misc) {

  if (_tcscmp(misc, TEXT("current")) == 0) {
    if (ValidTaskPoint(ActiveTaskPoint)) { // BUGFIX 091116
      SelectedWaypoint = Task[ActiveTaskPoint].Index;
    }
    if (SelectedWaypoint<0){
	// LKTOKEN  _@M462_ = "No Active Waypoint!"
      DoStatusMessage(MsgToken<462>());
      return;
    }
    PopupWaypointDetails();
  } else {
    if (_tcscmp(misc, TEXT("select")) == 0) {
      int res = dlgSelectWaypoint();

      if (res != -1) {
	    SelectedWaypoint = res;
	    PopupWaypointDetails();
      }
    }
  }
}

void InputEvents::eventTimeGates(const TCHAR* misc) {
  if (gTaskType == task_type_t::GP) {
    dlgTimeGatesShowModal();
  }
}

void InputEvents::eventMyMenu(const TCHAR* misc) {
  unsigned int i = _tcstoul(misc, nullptr, 10);
  if (i > 0 && i < 11) {
    CustomKeyHandler(CustomKeyFromMenu(i));
  }
  else {
    assert(false);
  }
}

// StatusMessage
// Displays a user defined status message.
//    The argument is the text to be displayed.
//    No punctuation characters are allowed.
void InputEvents::eventStatusMessage(const TCHAR *misc) {
  // 110102 shorthack to handle lktokens and any character
  if (_tcslen(misc)>4) {
	if (misc[0]=='Z' && misc[1]=='Y' && misc[2]=='X') {	// ZYX synthetic tokens inside XCIs
		TCHAR nmisc[10];
		lk::strcpy(nmisc,_T("_@M"));
		_tcscat(nmisc,&misc[3]);
		_tcscat(nmisc,_T("_"));
		DoStatusMessage(LKGetText(nmisc));
		return;
	}
  }
  DoStatusMessage(misc);
}

// Plays a sound from the filename
void InputEvents::eventPlaySound(const TCHAR *misc) {
  PlayResource(misc);
}

static
void MacCreadyProcessing(int UpDown) {

  if (UpDown == 1) {
    CALCULATED_INFO.AutoMacCready = false;  // 091214 disable AutoMacCready when changing MC values
    CheckSetMACCREADY(MACCREADY + Units::FromVerticalSpeed(0.1), nullptr); // BUGFIX 100102
  }
  else if(UpDown == -1) {
    CALCULATED_INFO.AutoMacCready = false;  // 091214 disable AutoMacCready when changing MC values
    CheckSetMACCREADY(MACCREADY - Units::FromVerticalSpeed(0.1), nullptr); // 100102
  }
  else if (UpDown == 0) {
    CALCULATED_INFO.AutoMacCready = !CALCULATED_INFO.AutoMacCready;
    // JMW toggle automacready
	}
  else if (UpDown == -2) {
    CALCULATED_INFO.AutoMacCready = false;  // SDP on auto maccready
  }
  else if (UpDown == +2) {
    CALCULATED_INFO.AutoMacCready = true;	// SDP off auto maccready
  }
  else if (UpDown == 3) {
    CALCULATED_INFO.AutoMacCready = false;  // 091214 disable AutoMacCready when changing MC values
    CheckSetMACCREADY(MACCREADY + Units::FromVerticalSpeed(0.5), nullptr); // 100102
  }
  else if (UpDown == -3) {
    CALCULATED_INFO.AutoMacCready = false;  // 091214 disable AutoMacCready when changing MC values
    CheckSetMACCREADY(MACCREADY - Units::FromVerticalSpeed(0.5), nullptr); // 100102
  }
  else if (UpDown == -5) {
    CALCULATED_INFO.AutoMacCready = true;
    AutoMcMode = amcFinalGlide;
  }
  else if (UpDown == -6) {
    CALCULATED_INFO.AutoMacCready = true;
    AutoMcMode = amcAverageClimb;
  }
  else if (UpDown == -7) {
    CALCULATED_INFO.AutoMacCready = true;
    AutoMcMode = amcEquivalent;
  }
  else if (UpDown == -8) {
    CALCULATED_INFO.AutoMacCready = true;
    AutoMcMode = amcFinalAndClimb;
  }

  // required to speedup overlay redraw
  MapWindow::RefreshMap();
}

// MacCready
// Adjusts MacCready settings
// up, down, auto on, auto off, auto toggle, auto show
void InputEvents::eventMacCready(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("up")) == 0) {
    MacCreadyProcessing(1);
  } else if (_tcscmp(misc, TEXT("down")) == 0) {
    MacCreadyProcessing(-1);
  } else if (_tcscmp(misc, TEXT("5up")) == 0) {
    MacCreadyProcessing(+3);
  } else if (_tcscmp(misc, TEXT("5down")) == 0) {
    MacCreadyProcessing(-3);
  } else if (_tcscmp(misc, TEXT("auto toggle")) == 0) {
    MacCreadyProcessing(0);
  } else if (_tcscmp(misc, TEXT("auto on")) == 0) {
    MacCreadyProcessing(+2);
  } else if (_tcscmp(misc, TEXT("auto off")) == 0) {
    MacCreadyProcessing(-2);
  } else if (_tcscmp(misc, TEXT("auto final")) == 0) {
    MacCreadyProcessing(-5);
  } else if (_tcscmp(misc, TEXT("auto climb")) == 0) {
    MacCreadyProcessing(-6);
  } else if (_tcscmp(misc, TEXT("auto equiv")) == 0) {
    MacCreadyProcessing(-7);
  } else if (_tcscmp(misc, TEXT("auto both")) == 0) {
    MacCreadyProcessing(-8);
  } else if (_tcscmp(misc, TEXT("auto show")) == 0) {
    if (CALCULATED_INFO.AutoMacCready) {
      DoStatusMessage(MsgToken<860>()); // Auto MacCready ON
    } else {
      DoStatusMessage(MsgToken<861>()); // Auto MacCready OFF
    }
  } else if (_tcscmp(misc, TEXT("show")) == 0) {
    TCHAR Temp[100];
    lk::snprintf(Temp,TEXT("%0.1f"),Units::ToVerticalSpeed(MACCREADY));
    DoStatusMessage(TEXT("MacCready "), Temp);
  }
}

void InputEvents::eventChangeWindCalcSpeed(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("5up")) == 0) {
	ChangeWindCalcSpeed(5);
  } else if (_tcscmp(misc, TEXT("10up")) == 0) {
	ChangeWindCalcSpeed(10);
  } else if (_tcscmp(misc, TEXT("5down")) == 0) {
	ChangeWindCalcSpeed(-5);
  } else if (_tcscmp(misc, TEXT("10down")) == 0) {
	ChangeWindCalcSpeed(-10);
  }
}

void InputEvents::eventChangeMultitarget(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("TASK")) == 0) {
	OvertargetMode=OVT_TASK;
  } else if (_tcscmp(misc, TEXT("TASKCENTER")) == 0) {
	OvertargetMode=OVT_TASKCENTER;
  } else if (_tcscmp(misc, TEXT("BALT")) == 0) {
	OvertargetMode=OVT_BALT;
  } else if (_tcscmp(misc, TEXT("ALT1")) == 0) {
	OvertargetMode=OVT_ALT1;
  } else if (_tcscmp(misc, TEXT("ALT2")) == 0) {
	OvertargetMode=OVT_ALT2;
  } else if (_tcscmp(misc, TEXT("HOME")) == 0) {
	OvertargetMode=OVT_HOME;
  } else if (_tcscmp(misc, TEXT("THER")) == 0) {
	OvertargetMode=OVT_THER;
  } else if (_tcscmp(misc, TEXT("MATE")) == 0) {
	OvertargetMode=OVT_MATE;
  } else if (_tcscmp(misc, TEXT("XC")) == 0) {
	OvertargetMode=OVT_XC;
  } else if (_tcscmp(misc, TEXT("FLARM")) == 0) {
	OvertargetMode=OVT_FLARM;
  } else if (_tcscmp(misc, TEXT("MARK")) == 0) {
	OvertargetMode=OVT_MARK;
  } else if (_tcscmp(misc, TEXT("PASS")) == 0) {
	OvertargetMode=OVT_PASS;
  } else if (_tcscmp(misc, TEXT("ROTATE")) == 0) {
	RotateOvertarget();
  } else if (_tcscmp(misc, TEXT("MENU")) == 0) {
	setMode("MTarget"sv);
  }
  MapWindow::RefreshMap();
}


// Allows forcing of flight mode (final glide)
void InputEvents::eventFlightMode(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("finalglide on")) == 0) {
    ForceFinalGlide = true;
  }
  if (_tcscmp(misc, TEXT("finalglide off")) == 0) {
    ForceFinalGlide = false;
  }
  if (_tcscmp(misc, TEXT("finalglide toggle")) == 0) {
    ForceFinalGlide = !ForceFinalGlide;
  }
  if (_tcscmp(misc, TEXT("show")) == 0) {
    if (ForceFinalGlide) {
	// LKTOKEN  _@M289_ = "Final glide forced ON"
      DoStatusMessage(MsgToken<289>());
    } else {
	// LKTOKEN  _@M288_ = "Final glide automatic"
      DoStatusMessage(MsgToken<288>());
    }
  }
  if (ForceFinalGlide && ActiveTaskPoint == -1){
	// LKTOKEN  _@M462_ = "No Active Waypoint!"
    DoStatusMessage(MsgToken<462>());
  }
}


// Wind
// Adjusts the wind magnitude and direction
//     up: increases wind magnitude
//   down: decreases wind magnitude
//   left: rotates wind direction counterclockwise
//  right: rotates wind direction clockwise
//   save: saves wind value, so it is used at next startup
//
// TODO feature: Increase wind by larger amounts ? Set wind to specific amount ?
//	(may sound silly - but future may get SMS event that then sets wind)
void InputEvents::eventWind(const TCHAR *misc) {
#if KEYPAD_WIND	// LXMINIMAP may use this? TODO Check
  if (_tcscmp(misc, TEXT("up")) == 0) {
    WindSpeedProcessing(1);
  }
  if (_tcscmp(misc, TEXT("down")) == 0) {
    WindSpeedProcessing(-1);
  }
  if (_tcscmp(misc, TEXT("left")) == 0) {
    WindSpeedProcessing(-2);
  }
  if (_tcscmp(misc, TEXT("right")) == 0) {
    WindSpeedProcessing(2);
  }
  if (_tcscmp(misc, TEXT("save")) == 0) {
    WindSpeedProcessing(0);
  }
#endif
}

// SendNMEA
//  Sends a user-defined NMEA string to an external instrument.
//   The string sent is prefixed with the start character '$'
//   and appended with the checksum e.g. '*40'.  The user needs only
//   to provide the text in between the '$' and '*'.
//
// For the simple SendNMEA without port specified, we assume it is a FLARM
// commanded action from menu buttons.
//


void InputEvents::eventSendNMEA(const TCHAR *misc) {
  //
  // We might consider strings starting with PF being FLARM stuff.
  // But since we only manage FLARM buttons in v5, no reason to complicate life.
  // if ( strncmp  misc PF ..)

  if (misc) {
    DeviceDescriptor_t* found_flarm = nullptr;
    for ( auto &dev : DeviceList) {
      if (dev.nmeaParser.isFlarm) {
        found_flarm = &dev;
        break; // we have got first available Flarm device, ingore next device.
      }
    }
    if (found_flarm) {
      devWriteNMEAString(found_flarm, misc);
    } else {
      DoStatusMessage(_T("NO FLARM"));
      StartupStore(_T("eventSendNMEA : NO FLARM\n"));
    }
  }
}


// AdjustWaypoint
// Adjusts the active waypoint of the task
//  next: selects the next waypoint, stops at final waypoint
//  previous: selects the previous waypoint, stops at start waypoint
//  nextwrap: selects the next waypoint, wrapping back to start after final
//  previouswrap: selects the previous waypoint, wrapping to final after start
void InputEvents::eventAdjustWaypoint(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("next")) == 0) {
    NextUpDown(1); // next
  } else if (_tcscmp(misc, TEXT("nextwrap")) == 0) {
    NextUpDown(2); // next - with wrap
  } else if (_tcscmp(misc, TEXT("previous")) == 0) {
    NextUpDown(-1); // previous
  } else if (_tcscmp(misc, TEXT("previouswrap")) == 0) {
    NextUpDown(-2); // previous with wrap
  }
}


// There is no more Suspend task 091216, eventAbortTask changed
void InputEvents::eventAbortTask(const TCHAR *misc) {
  if (ValidTaskPoint(ActiveTaskPoint)) {
    if (MessageBoxX(MsgToken<179>(), MsgToken<178>(), mbYesNo) == IdYes) {
      // LKTOKEN  _@M179_ = "Clear the task?"
      // LKTOKEN  _@M178_ = "Clear task"

      // clear task is locking taskdata already
      ClearTask();
      bool reset_home = WithLock(CritSec_FlightData, []() {
        // do not reset Home when flying, but reset it when not flying,
        // so that we have a chance to get a new Home after landing
        return !CALCULATED_INFO.Flying;
      });
      if (reset_home) {
        SetHome(true);  // force home reload
      }
    }
  }
  else {
    MessageBoxX(MsgToken<468>(), MsgToken<178>(), mbOk);
    // LKTOKEN  _@M468_ = "No Task"
    // LKTOKEN  _@M178_ = "Clear task"
  }
}


extern int CalculateWindRotary(windrotary_s *wbuf, double iaspeed, double *wfrom, double *wspeed, int windcalctime, int wmode);

#define RESCHEDTIME 20
//  if AUTO mode, be quiet and say nothing until successful
void InputEvents::eventCalcWind(const TCHAR *misc) {
  double wfrom=0, wspeed=0;
  int resw=0;
  static TCHAR mbuf[200];
  TCHAR ttmp[50];
  bool reschedule=false, automode=false;
  static int wmode=0;
  // number of seconds to retry after a failure to calculate
  static short retry=RESCHEDTIME;


  // TODO use digital compass if available, using D as degrees example D125
  if (misc) {
	if (_tcscmp(misc,_T("C0")) == 0) {
		wmode=0;
	}
	if (_tcscmp(misc,_T("C1")) == 0) {
		wmode=1;
	}
	if (_tcscmp(misc,_T("C2")) == 0) {
		wmode=2;
	}
  }

  // if not automode, prepare for next automode retries
  if (misc && _tcscmp(misc,_T("AUTO"))==0) {
	automode=true;
  } else {
	RepeatWindCalc=0;
	retry=RESCHEDTIME;
  }


  // IAS if available is used automatically and in this case WindCalcSpeed is ignored
  resw=CalculateWindRotary(&rotaryWind,WindCalcSpeed, &wfrom, &wspeed,WindCalcTime, wmode);

  if (resw<=0) {
	switch(resw) {
		case WCALC_INVALID_SPEED:
	// LKTOKEN  _@M369_ = "KEEP SPEED LONGER PLEASE"
			lk::strcpy(mbuf,MsgToken<369>());
			reschedule=true;
			break;
		case WCALC_INVALID_TRACK:
	// LKTOKEN  _@M367_ = "KEEP HEADING LONGER PLEASE"
			lk::strcpy(mbuf,MsgToken<367>());
			reschedule=true;
			break;
		case WCALC_INVALID_ALL:
	// LKTOKEN  _@M368_ = "KEEP SPEED AND HEADING LONGER PLEASE"
			lk::strcpy(mbuf,MsgToken<368>());
			reschedule=true;
			break;
		case WCALC_INVALID_HEADING:
	// LKTOKEN  _@M344_ = "INACCURATE HEADING OR TOO STRONG WIND"
			lk::strcpy(mbuf,MsgToken<344>());
			break;
		case WCALC_INVALID_IAS:
	// LKTOKEN  _@M366_ = "KEEP AIRSPEED CONSTANT LONGER PLEASE"
			lk::strcpy(mbuf,MsgToken<366>());
			reschedule=true;
			break;
		case WCALC_INVALID_NOIAS:
	// LKTOKEN  _@M345_ = "INVALID AIRSPEED"
			lk::strcpy(mbuf,MsgToken<345>());
			break;
		default:
			lk::snprintf(mbuf,_T("INVALID DATA CALCULATING WIND %d"), resw);
			break;
	}
	if (automode==true) {
		if (reschedule && --retry>0)
			RepeatWindCalc=1;
		else
			// be sure that we dont enter a loop here!
			RepeatWindCalc=0;
	} else {
		if (reschedule) {
			DoStatusMessage(mbuf);
			RepeatWindCalc=1;
		} else {
			DoStatusMessage(mbuf);
			RepeatWindCalc=0;
		}
	}
	return;
  }

  lk::snprintf(mbuf,_T("%.0f%s from %.0f°\n\nAccept and save?"),
        Units::ToHorizontalSpeed(wspeed / 3.6), 
        Units::GetHorizontalSpeedName(), 
        wfrom);

#if 0
  if (reswp<80) lk::snprintf(ttmp,_T("TrueWind! Quality: low"));
  if (reswp<98) lk::snprintf(ttmp,_T("TrueWind! Quality: fair"));
  if (reswp>=98) lk::snprintf(ttmp,_T("TrueWind! Quality: good"));
#else
  lk::snprintf(ttmp,_T("TrueWind! %s: %d%%"),MsgToken<866>(),resw); // Quality
#endif

  if (MessageBoxX(mbuf, ttmp, mbYesNo) == IdYes) {

	SetWindEstimate(wspeed/3.6,wfrom);

	CALCULATED_INFO.WindSpeed=wspeed/3.6;
	CALCULATED_INFO.WindBearing=wfrom;

	// LKTOKEN  _@M746_ = "TrueWind updated!"
	DoStatusMessage(MsgToken<746>());
  }
}

void InputEvents::eventInvertColor(const TCHAR* misc) {  // 100114
  static short oldOutline;
  if (DoInit(MDI_EVENTINVERTCOLOR)) {
    oldOutline = OutlinedTp;
  }

  if (OutlinedTp > (OutlinedTp_t)otDisabled) {
    OutlinedTp = (OutlinedTp_t)otDisabled;
  }
  else {
    OutlinedTp = oldOutline;
  }
  Appearance.InverseInfoBox = !Appearance.InverseInfoBox;
}

void InputEvents::eventResetTask(const TCHAR *misc) { // 100117

  if (ValidTaskPoint(ActiveTaskPoint) && ValidTaskPoint(1)) {
	if (MessageBoxX(
	// LKTOKEN  _@M563_ = "Restart task?"
		MsgToken<563>(),
	// LKTOKEN  _@M562_ = "Restart task"
		MsgToken<562>(),
		mbYesNo) == IdYes) {
		LockTaskData();
		ResetTask(true);
		UnlockTaskData();
	}
  } else {
	MessageBoxX(
	// LKTOKEN  _@M468_ = "No Task"
		MsgToken<468>(),
	// LKTOKEN  _@M562_ = "Restart task"
		MsgToken<562>(),
		mbOk);
  }

}

void InputEvents::eventResetQFE(const TCHAR *misc) { // 100211
	if (MessageBoxX(
	// LKTOKEN  _@M557_ = "Reset QFE?"
		MsgToken<557>(),
	// LKTOKEN  _@M559_ = "Reset zero QFE"
		MsgToken<559>(),
		mbYesNo) == IdYes) {
			QFEAltitudeOffset = CALCULATED_INFO.NavAltitude; // 100211
	}

}

void InputEvents::eventRestartCommPorts(const TCHAR *misc) { // 100211
	if (MessageBoxX(
	// LKTOKEN  _@M558_ = "Reset and restart COM Ports?"
		MsgToken<558>(),
	// LKTOKEN  _@M538_ = "RESET ALL COMM PORTS"
		MsgToken<538>(),
		mbYesNo) == IdYes) {
			LKForceComPortReset=true;
			// also reset warnings
			PortMonitorMessages=0; // 100221
	}
}

// Simple events with no arguments.
// USE SERVICE EVENTS INSTEAD OF CREATING NEW EVENTS!
void InputEvents::eventService(const TCHAR *misc) {

  if (_tcscmp(misc, TEXT("TAKEOFF")) == 0) {
	// No MESSAGE on screen, only a sound
	if (ISCAR)
		DoStatusMessage(MsgToken<571>(),NULL,false); // START
	else {
		if (SIMMODE) DoStatusMessage(MsgToken<930>(),NULL,false); // Takeoff
	}
    LKSound(_T("LK_TAKEOFF.WAV"));
	return;
  }
  if (_tcscmp(misc, TEXT("LANDING")) == 0) {
	DoStatusMessage(MsgToken<931>(),NULL,false);
    LKSound(_T("LK_LANDING.WAV"));
	return;
  }


  if (_tcscmp(misc, TEXT("FINALGLIDEABOVE")) == 0) {
	// LKTOKEN  _@M932_ = "Above Final Glide"
	Message::AddMessage(5000, MSG_FINALGLIDE, MsgToken<932>()); // 5 seconds
	LKSound(_T("LK_LONGHITONE.WAV"));
	return;
  }
  if (_tcscmp(misc, TEXT("FINALGLIDEBELOW")) == 0) {
	// LKTOKEN  _@M933_ = "Below Final Glide"
	Message::AddMessage(5000, MSG_FINALGLIDE, MsgToken<933>()); // 5 seconds
	LKSound(_T("LK_LONGHITONE.WAV"));
	return;
  }
  if (_tcscmp(misc, TEXT("FINALGLIDETERRAIN")) == 0) {
	// LKTOKEN  _@M934_ = "Final Glide Through Terrain"
	Message::AddMessage(5000, MSG_FINALGLIDE, MsgToken<934>()); // 5 seconds
	LKSound(_T("LK_LONGHITONE.WAV"));
	return;
  }

  if (_tcscmp(misc, TEXT("GPSRESTART")) == 0) {
	DoStatusMessage(MsgToken<928>(),NULL,false);
	return;
  }

  if (_tcscmp(misc, TEXT("TASKSTART")) == 0) {
    TaskStartMessage();
    LKSound(_T("LK_TASKSTART.WAV"));
    return;
  }

  if (_tcscmp(misc, TEXT("TASKFINISH")) == 0) {

    TaskFinishMessage();
    LKSound(_T("LK_TASKFINISH.WAV"));
    return;
  }

  if (_tcscmp(misc, TEXT("TASKNEXTWAYPOINT")) == 0) {
	// LKTOKEN  _@M461_ = "Next turnpoint"
	DoStatusMessage(MsgToken<461>());
	LKSound(_T("LK_TASKPOINT.WAV"));
	return;
  }

  if (_tcscmp(misc, TEXT("ORBITER")) == 0) {
	Orbiter=!Orbiter;
	if (Orbiter)
		DoStatusMessage(MsgToken<867>()); // ORBITER ON
	else
		DoStatusMessage(MsgToken<868>()); // ORBITER OFF
	return;
  }

  if (_tcscmp(misc, TEXT("TASKCONFIRMSTART")) == 0) {
	bool startTaskAnyway = false;
        LKSound(_T("LK_TASKSTART.WAV"));
	dlgStartTaskShowModal(&startTaskAnyway,
		CALCULATED_INFO.TaskStartTime,
		CALCULATED_INFO.TaskStartSpeed,
		CALCULATED_INFO.TaskStartAltitude);
	if (startTaskAnyway) {
		ActiveTaskPoint=0;
		StartTask(&GPS_INFO,&CALCULATED_INFO, true, true);
		// GCE_TASK_START does not work here, why?
		eventService(_T("TASKSTART"));
	}
	return;
  }


  if (_tcscmp(misc, TEXT("SHADING")) == 0) {
	Shading = !Shading;
	return;
  }
  if (_tcscmp(misc, TEXT("OVERLAYS")) == 0) {
	ToggleMultimapOverlays();
	return;
  }

  if (_tcscmp(misc, TEXT("LOCKMODE")) == 0) {
	TCHAR mtext[80];
	if (LockMode(1)) {
		// LKTOKEN  _@M960_ = "CONFIRM SCREEN UNLOCK?"
		lk::strcpy(mtext, MsgToken<960>());
	} else {
		// LKTOKEN  _@M961_ = "CONFIRM SCREEN LOCK?"
		lk::strcpy(mtext, MsgToken<961>());
	}
	if (MessageBoxX(
		mtext, _T(""),
		mbYesNo) == IdYes) {
			if (LockMode(2)) { // invert LockMode
				if (ISPARAGLIDER)
					DoStatusMessage(MsgToken<962>()); // SCREEN IS LOCKED UNTIL TAKEOFF
				DoStatusMessage(MsgToken<1601>()); // DOUBLECLICK TO UNLOCK
			} else
				DoStatusMessage(MsgToken<964>()); // SCREEN IS UNLOCKED
	}
	return;
  }

  if (_tcscmp(misc, TEXT("UTMPOS")) == 0) {
	int utmzone; char utmchar;
	double easting, northing;
	TCHAR mbuf[80];
	PlayResource(TEXT("IDR_WAV_CLICK"));
	LatLonToUtmWGS84 ( utmzone, utmchar, easting, northing, GPS_INFO.Latitude, GPS_INFO.Longitude );
	lk::snprintf(mbuf,_T("UTM %d%c  %.0f  %.0f"), utmzone, utmchar, easting, northing);
	Message::Lock();
	Message::AddMessage(60000, 1, mbuf);
	TCHAR sLongitude[16];
	TCHAR sLatitude[16];
	Units::LongitudeToString(GPS_INFO.Longitude, sLongitude);
	Units::LatitudeToString(GPS_INFO.Latitude, sLatitude);
	lk::snprintf(mbuf,_T("%s %s"), sLatitude, sLongitude);
	Message::AddMessage(60000, 1, mbuf);
	Message::Unlock();
	return;
  }

  if (_tcscmp(misc, TEXT("ORACLE")) == 0) {
	if (GPS_INFO.NAVWarning) {
		DoStatusMessage(MsgToken<1702>()); // Oracle wants gps fix
		return;
	}

	LKSound(TEXT("LK_BELL.WAV"));
	dlgOracleShowModal();
	return;
  }

  if (_tcscmp(misc, TEXT("TOTALEN")) == 0) {
	UseTotalEnergy=!UseTotalEnergy;
	if (UseTotalEnergy)
		DoStatusMessage(MsgToken<1667>()); // TOTAL ENERGY ON
	else
		DoStatusMessage(MsgToken<1668>()); // TOTAL ENERGY OFF
	return;
  }

  if (_tcscmp(misc, TEXT("AIRSPACELU")) == 0) {
    CustomKeyHandler(CustomKeyMode_t::ckAirspaceLookup); // passthrough mode
    return;
  }

  if (_tcscmp(misc, TEXT("TERRCOL")) == 0) {
    if (TerrainRamp + 1 >= TerrainColorRamps::size()) {
      TerrainRamp = 0;  // wrap to first terrain ramp
    }
    else {
      ++TerrainRamp;
    }
    MapWindow::RefreshMap();
    return;
  }
  if (_tcscmp(misc, TEXT("TERRCOLBACK")) == 0) {
    if (TerrainRamp < 1) {
      // wrap to last terrain ramp
      TerrainRamp = TerrainColorRamps::size() - 1;
    }
    else {
      --TerrainRamp;
    }
    MapWindow::RefreshMap();
    return;
  }

  if (_tcscmp(misc, TEXT("LOGBTXT")) == 0) {
	dlgChecklistShowModal(1); // 1 for logbook TXT
	return;
  }
  if (_tcscmp(misc, TEXT("LOGBLST")) == 0) {
	dlgChecklistShowModal(2); // 2 for logbook LST
	return;
  }
  if (_tcscmp(misc, TEXT("IGCFILE")) == 0) {
	dlgIgcFileShowModal();
	return;
  }

  if (_tcscmp(misc, TEXT("LOGBRESET")) == 0) {
	if (MessageBoxX(MsgToken<1751>(), _T(""), mbYesNo) == IdYes) {
		ResetLogBook();
		DoStatusMessage(MsgToken<1752>()); // Reset
	}
	return;
  }

  if(!IsEmbedded()) {
    if (_tcscmp(misc, TEXT("SS320x240")) == 0) {
      RECT w=WindowResize(320,240);
      main_window->Resize(w.right-w.left, w.bottom-w.top);
      return;
    }
    if (_tcscmp(misc, TEXT("SS480x272")) == 0) {
      RECT w=WindowResize(480,272);
      main_window->Resize(w.right-w.left, w.bottom-w.top);
      return;
    }
    if (_tcscmp(misc, TEXT("SS640x480")) == 0) {
      RECT w=WindowResize(640,480);
      main_window->Resize(w.right-w.left, w.bottom-w.top);
      return;
    }
    if (_tcscmp(misc, TEXT("SS800x480")) == 0) {
      RECT w=WindowResize(800,480);
      main_window->Resize(w.right-w.left, w.bottom-w.top);
      return;
    }
    if (_tcscmp(misc, TEXT("SS896x672")) == 0) {
      RECT w=WindowResize(896,672);
      main_window->Resize(w.right-w.left, w.bottom-w.top);
      return;
    }
    if (_tcscmp(misc, TEXT("SS800x600")) == 0) {
      RECT w=WindowResize(800,600);
      main_window->Resize(w.right-w.left, w.bottom-w.top);
      return;
    }
    if (_tcscmp(misc, TEXT("SSINVERT")) == 0) {
      const PixelRect Rect(main_window->GetClientRect());
      if (Rect.GetSize().cx==896) return;
      RECT w=WindowResize(Rect.GetSize().cy, Rect.GetSize().cx);
      main_window->Resize(w.right-w.left, w.bottom-w.top);
      return;
    }
  } else {
    if (_tcscmp(misc, TEXT("SSINV90")) == 0) {
      RotateScreen(90);
      return;
    }
    if (_tcscmp(misc, TEXT("SSINV180")) == 0) {
      RotateScreen(180);
      return;
    }
  }

  if (_tcscmp(misc, TEXT("SAVESYS")) == 0) {
	dlgProfilesShowModal(0);
	return;
  }
  if (_tcscmp(misc, TEXT("SAVEPIL")) == 0) {
	dlgProfilesShowModal(1);
	return;
  }
  if (_tcscmp(misc, TEXT("SAVEAIR")) == 0) {
	dlgProfilesShowModal(2);
	return;
  }
  if (_tcscmp(misc, TEXT("SAVEDEV")) == 0) {
	dlgProfilesShowModal(3);
	return;
  }
  if (_tcscmp(misc, TEXT("CLEARALTERNATES")) == 0) {
	LockTaskData();
	Alternate1 = -1;
	Alternate2 = -1;
	RefreshTask();
	UnlockTaskData();
	DoStatusMessage(MsgToken<177>()); // clear alternates
	return;
  }
  if (_tcscmp(misc, TEXT("PANREPOS")) == 0) {
	if (!SIMMODE) return;
	GPS_INFO.Latitude=MapWindow::GetPanLatitude();
	GPS_INFO.Longitude=MapWindow::GetPanLongitude();
	LastDoRangeWaypointListTime=0; // force DoRange
	LKSound(_T("LK_BEEP1.WAV"));
	extern bool ForceRenderMap;
	ForceRenderMap=true;
	MapWindow::ForceVisibilityScan=true;
	return;
  }

  if (_tcscmp(misc, TEXT("MMTERRAIN")) == 0) {
	ToggleMultimapTerrain();
	return;
  }
  if (_tcscmp(misc, TEXT("MMAIRSPACE")) == 0) {
	ToggleMultimapAirspace();
	return;
  }
  if (_tcscmp(misc, TEXT("MMTOPOLOGY")) == 0) {
	ToggleMultimapTopology();
	return;
  }
  if (_tcscmp(misc, TEXT("MMWAYPOINTS")) == 0) {
	ToggleMultimapWaypoints();
	return;
  }
  if (_tcscmp(misc, TEXT("MMOVERLAYS")) == 0) {
	ToggleMultimapOverlays();
	return;
  }
  if (_tcscmp(misc, TEXT("TASKFAI")) == 0) {
    ToggleDrawTaskFAI();
    return;
  }

  if (_tcscmp(misc, TEXT("DRAWXC")) == 0) {
	  CustomKeyHandler(CustomKeyMode_t::ckDrawXCToggle); // passthrough mode
	return;
  }


  if (_tcscmp(misc, TEXT("SONAR")) == 0) {
	CustomKeyHandler(CustomKeyMode_t::ckSonarToggle); // passthrough mode
	return;
  }

  if (_tcscmp(misc, TEXT("CREDITS")) == 0) {
      dlgChecklistShowModal(3); // 3 for Credits
      return;
  }

  if(_tcscmp(misc, TEXT("TASKREVERSE")) == 0) {
	if (ValidTaskPoint(ActiveTaskPoint) && ValidTaskPoint(1)) {
		if (MessageBoxX(
			MsgToken<1852>(), // LKTOKEN  _@M1852_ = "Reverse task?"
			MsgToken<1851>(), // LKTOKEN  _@M1851_ = "Reverse task"
			mbYesNo) == IdYes) {
			LockTaskData();
			ReverseTask();
			UnlockTaskData();
		}
	  } else {
		MessageBoxX(
			MsgToken<468>(),  // LKTOKEN  _@M468_ = "No Task"
			MsgToken<1851>(), // LKTOKEN  _@M1851_ = "Reverse task"
			mbOk);
	  }
	return;
  }

  if (_tcscmp(misc, TEXT("TERMINAL")) == 0) {
    dlgTerminal(0);
    return;
  }

  if (_tcscmp(misc, TEXT("DEFTASK")) == 0) {
     DefaultTask();
     return;
  }

  if (_tcscmp(misc, TEXT("LUMUP")) == 0) {
     if (TerrainWhiteness<=1.45) TerrainWhiteness+=0.05;
     return;
  }
  if (_tcscmp(misc, TEXT("LUMDOWN")) == 0) {
     if (TerrainWhiteness>=0.55) TerrainWhiteness-=0.05;
     return;
  }

  // we should not get here
  DoStatusMessage(_T("Unknown Service: "),misc);

}

void InputEvents::eventChangeBack(const TCHAR *misc) { // 100114

  if (BgMapColor>=(LKMAXBACKGROUNDS-1))
	BgMapColor=0;
  else
	BgMapColor++;

  return;

}


#include "Comm/device.h"
#include "McReady.h"

// Bugs
// Adjusts the degradation of glider performance due to bugs
// up: increases the performance by 10%
// down: decreases the performance by 10%
// max: cleans the aircraft of bugs
// min: selects the worst performance (50%)
// show: shows the current bug degradation
void InputEvents::eventBugs(const TCHAR *misc) {

  LockFlightData();

  if (_tcscmp(misc, TEXT("up")) == 0) {
    CheckSetBugs(iround(BUGS*100+10) / 100.0, nullptr);
  }
  else if (_tcscmp(misc, TEXT("down")) == 0) {
    CheckSetBugs(iround(BUGS*100-10) / 100.0, nullptr);
  }
  else if (_tcscmp(misc, TEXT("max")) == 0) {
    CheckSetBugs(1.0, nullptr);
  }
  else if (_tcscmp(misc, TEXT("min")) == 0) {
    CheckSetBugs(0.5, nullptr);
  }

  UnlockFlightData();

  if (_tcscmp(misc, TEXT("show")) == 0) {
    TCHAR Temp[100];
    lk::snprintf(Temp,TEXT("%d"), iround(BUGS*100));
    DoStatusMessage(TEXT("Bugs Performance"), Temp);
  }
}

// Ballast
// Adjusts the ballast setting of the glider
// up: increases ballast by 10%
// down: decreases ballast by 10%
// max: selects 100% ballast
// min: selects 0% ballast
// show: displays a status message indicating the ballast percentage
void InputEvents::eventBallast(const TCHAR *misc) {
  LockFlightData();
  if (_tcscmp(misc, TEXT("up")) == 0) {
    CheckSetBallast(iround(BALLAST*100.0+10) / 100.0, nullptr);
  }
  if (_tcscmp(misc, TEXT("down")) == 0) {
    CheckSetBallast(iround(BALLAST*100.0-10) / 100.0, nullptr);
  }
  if (_tcscmp(misc, TEXT("max")) == 0) {
    CheckSetBallast(1.0, nullptr);
  }
  if (_tcscmp(misc, TEXT("min")) == 0) {
    CheckSetBallast(0.0, nullptr);
  }
  UnlockFlightData();

  if (_tcscmp(misc, TEXT("show")) == 0) {
    TCHAR Temp[100];
    lk::snprintf(Temp,TEXT("%d"),iround(BALLAST*100));
    DoStatusMessage(TEXT("Ballast %"), Temp);
  }
}

#include "Task.h"
#include "Logger.h"
#include "Kobo/System.hpp"
#include "Draw/ScreenProjection.h"


void InputEvents::eventAutoLogger(const TCHAR *misc) {
  #if TESTBENCH
  #else
  if (SIMMODE) return;
  #endif
  if (!DisableAutoLogger) {
    eventLogger(misc);
  }
}

// Logger
// Activates the internal IGC logger
//  start: starts the logger
// start ask: starts the logger after asking the user to confirm
// stop: stops the logger
// stop ask: stops the logger after asking the user to confirm
// toggle: toggles between on and off
// toggle ask: toggles between on and off, asking the user to confirm
// show: displays a status message indicating whether the logger is active
// nmea: turns on and off NMEA logging
// note: the text following the 'note' characters is added to the log file
void InputEvents::eventLogger(const TCHAR *misc) {

  TestLog(_T(". eventLogger: %s"), misc );

  if (_tcscmp(misc, TEXT("start ask")) == 0) {
    guiStartLogger();
    return;
  } else if (_tcscmp(misc, TEXT("start")) == 0) {
    guiStartLogger(true);
    return;
  } else if (_tcscmp(misc, TEXT("stop ask")) == 0) {
    guiStopLogger();
    return;
  } else if (_tcscmp(misc, TEXT("stop")) == 0) {
    guiStopLogger(true);
    return;
  } else if (_tcscmp(misc, TEXT("toggle ask")) == 0) {
    guiToggleLogger();
    return;
  } else if (_tcscmp(misc, TEXT("toggle")) == 0) {
    guiToggleLogger(true);
    return;
  } else if (_tcscmp(misc, TEXT("nmea")) == 0) {
    EnableLogNMEA = !EnableLogNMEA;
    if (EnableLogNMEA) {
      DoStatusMessage(MsgToken<864>()); // NMEA Log ON
      TestLog(_T("... NMEA LOG IS ON @%s"), WhatTimeIsIt());
    } else {
      StartupStore(_T("... NMEA LOG IS OFF @%s"), WhatTimeIsIt());
      DoStatusMessage(MsgToken<865>()); // NMEA Log OFF
    }
    return;
  } else if (_tcscmp(misc, TEXT("show")) == 0) {
    if (LoggerActive) {
      DoStatusMessage(MsgToken<862>()); // Logger ON
    } else {
      DoStatusMessage(MsgToken<863>()); // Logger OFF
    }
  }
}

// RepeatStatusMessage
// Repeats the last status message.  If pressed repeatedly, will
// repeat previous status messages
void InputEvents::eventRepeatStatusMessage(const TCHAR *misc) {
  (void)misc;
	// new interface
  // TODO enhancement: display only by type specified in misc field
  Message::Repeat(0);
}

// NearestAirspaceDetails
// Displays details of the nearest airspace to the aircraft in a
// status message.  This does nothing if there is no airspace within
// 100km of the aircraft.
// If the aircraft is within airspace, this displays the distance and bearing
// to the nearest exit to the airspace.


void InputEvents::eventNearestAirspaceDetails(const TCHAR *misc) {
  SetModeType(LKMODE_MAP,MP_MAPASP);
}

extern POINT startScreen;
// NearestWaypointDetails
// Displays the waypoint details dialog
//  aircraft:   the waypoint nearest the aircraft
//  pan:        the waypoint nearest to the pan cursor
//  screen :    the waypoint nearest to "long click" event on MapSpace ( #startScreen global variable )
void InputEvents::eventNearestWaypointDetails(const TCHAR *misc) {
    bool bOK = false;
    const InputEvents::replay_position* replay = GetReplayPosition();
    double lon = replay ? replay->longitude : GPS_INFO.Longitude;
    double lat = replay ? replay->latitude : GPS_INFO.Latitude;
    if (_tcscmp(misc, TEXT("aircraft")) == 0) {
        bOK = true;
    }
    if (_tcscmp(misc, TEXT("pan")) == 0) {
        bOK = true;
        if((MapWindow::mode.Is(MapWindow::Mode::MODE_PAN) || MapWindow::mode.Is(MapWindow::Mode::MODE_TARGET_PAN))) {
            lon = MapWindow::GetPanLongitude();
            lat = MapWindow::GetPanLatitude();
        }
    }
    if (_tcscmp(misc, TEXT("screen")) == 0) {
        bOK = true;
        const ScreenProjection _Proj = MapWindow::GetProjection();
        _Proj.Screen2LonLat(startScreen, lon, lat);
    }
    if(bOK) {
        MapWindow::Event_NearestWaypointDetails(lon, lat);
    }
}

// Null
// The null event does nothing.  This can be used to override
// default functionality
void InputEvents::eventNull(const TCHAR *misc) {
	(void)misc;
  // do nothing
}

// TaskLoad
// Loads the task of the specified filename
void InputEvents::eventTaskLoad(const TCHAR *misc) {
  if (misc && (_tcslen(misc)>0)) {

    TCHAR szFileName[MAX_PATH];
	LocalPath(szFileName,_T(LKD_TASKS), misc);
    LPCTSTR wextension = _tcsrchr(szFileName, '.');
    if(wextension) {
        if(_tcscmp(wextension,_T(LKS_TSK))==0) {
            CTaskFileHelper helper;
            if(!helper.Load(szFileName)) {
              // TODO: display error
            }
        }
    }
  }
}

// TaskSave
// Saves the task to the specified filename
void InputEvents::eventTaskSave(const TCHAR *misc) {
  TCHAR buffer[MAX_PATH];
  if (_tcslen(misc)>0) {
	LockTaskData();
	LocalPath(buffer,_T(LKD_TASKS), misc);
	SaveTask(buffer);
	UnlockTaskData();
  }
}


extern void SettingsEnter();
extern void SettingsLeave();

// ProfileLoad
// Loads the profile of the specified filename
void InputEvents::eventProfileLoad(const TCHAR *misc) {
  TCHAR buffer[MAX_PATH];
  TCHAR buffer2[MAX_PATH];
  bool factory=false;
  if (_tcslen(misc)>0) {

	if (_tcscmp(misc,_T("Factory")) == 0) {
		if (MessageBoxX(
			_T("This will reset configuration to factory default. Confirm ?"),
			_T("Reset Factory Profile"),
			mbYesNo) == IdNo) {
			return;
		}
		SystemPath(buffer,_T(LKD_SYSTEM), _T("FACTORYPRF")); // 100223
		factory=true;
	} else {
		LocalPath(buffer,_T(LKD_CONF), misc); // 100223
	}

	FILE *fp=NULL;
	if (_tcslen(buffer)>0) fp = _tfopen(buffer, TEXT("rb"));
	if(fp == NULL) {
		if (factory)
			lk::snprintf(buffer2,_T("Profile \"%s\" not found inside _System"),misc);
		else
			lk::snprintf(buffer2,_T("Profile \"%s\" not found inside _Configuration"),misc);
		MessageBoxX(buffer2, _T("Load Profile"), mbOk);
		return;
	}
	fclose(fp);

	if (!factory) {
		lk::snprintf(buffer2,_T("Confirm loading \"%s\" from _Configuration ?"),misc);
		if (MessageBoxX(
			buffer2,
			_T("Load Profile"),
			mbYesNo) == IdNo) {
			return;
		}
	}

	SettingsEnter();
	LKProfileLoad(buffer);
    LKProfileInitRuntime();
	SettingsLeave();
	lk::snprintf(buffer2,_T("Profile \"%s\" loaded"),misc);
	MessageBoxX(buffer2, _T("Load Profile"), mbOk);
  }
}

// ProfileSave
// Saves the profile to the specified filename
void InputEvents::eventProfileSave(const TCHAR *misc) {
  TCHAR buffer[MAX_PATH];
  if (_tcslen(misc)>0) {
	lk::snprintf(buffer,_T("Confirm saving \"%s\" to _Configuration ?"),misc);
	if (MessageBoxX(
		buffer,
		_T("Save Profile"),
		mbYesNo) == IdNo) {
		return;
	}

	LocalPath(buffer,_T(LKD_CONF)); // 100223
	_tcscat(buffer,_T(DIRSEP));
	_tcscat(buffer,misc);
	LKProfileSave(buffer);
	lk::snprintf(buffer,_T("%s saved to _Configuration "),misc);
	MessageBoxX(buffer, _T("Save Profile"), mbOk);
  }
}


void InputEvents::eventBeep(const TCHAR *misc) {
  switch (misc[0]) {
  case '1':
    LKSound(TEXT("LK_BEEP1.WAV"));
    break;
  case '2':
    LKSound(TEXT("LK_BEEP2.WAV"));
    break;
  case '3':
    LKSound(TEXT("LK_BEEP3.WAV"));
    break;
  case '4':
    LKSound(TEXT("LK_BEEP4.WAV"));
    break;
  case '6':
    LKSound(TEXT("LK_BEEP6.WAV"));
    break;
  case '9':
    LKSound(TEXT("LK_BEEP9.WAV"));
    break;
  }
}

void SystemConfiguration(short mode);

// Setup
// Activates configuration and setting dialogs
//  Basic: Basic settings (QNH/Bugs/Ballast/MaxTemperature)
//  Wind: Wind settings
//  Task: Task editor
//  Airspace: Airspace filter settings
//  Replay: IGC replay dialog
void InputEvents::eventSetup(const TCHAR *misc) {

  if (_tcscmp(misc,TEXT("Basic"))==0){
    dlgBasicSettingsShowModal();
  } else if (_tcscmp(misc,TEXT("Wind"))==0){
    dlgWindSettingsShowModal();
  } else if (_tcscmp(misc,TEXT("System"))==0){
    SystemConfiguration(0);
  } else if (_tcscmp(misc,TEXT("Radio"))==0){
    if(RadioPara.Enabled) {
      dlgRadioSettingsShowModal();
    }
  } else if (_tcscmp(misc,TEXT("Aircraft"))==0){
    SystemConfiguration(2);
  } else if (_tcscmp(misc,TEXT("Pilot"))==0){
    SystemConfiguration(1);
  } else if (_tcscmp(misc,TEXT("Device"))==0){
    SystemConfiguration(3);
  } else if (_tcscmp(misc,TEXT("Task"))==0){
    dlgTaskOverviewShowModal();
  } else if (_tcscmp(misc,TEXT("Airspace"))==0){
    dlgAirspaceMode();
  } else if (_tcscmp(misc,TEXT("Replay"))==0){
      dlgLoggerReplayShowModal();
  } else if (_tcscmp(misc,TEXT("OlcAnalysis"))==0){
    dlgAnalysisShowModal(ANALYSIS_PAGE_CONTEST);
  } else if (_tcscmp(misc,TEXT("Teamcode"))==0){
    dlgTeamCodeShowModal();
  } else if (_tcscmp(misc,TEXT("Target"))==0){
    dlgTarget();
  }

}


// AdjustForecastTemperature
// Adjusts the maximum ground temperature used by the convection forecast
// +: increases temperature by one degree celsius
// -: decreases temperature by one degree celsius
// show: Shows a status message with the current forecast temperature
void InputEvents::eventAdjustForecastTemperature(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("+")) == 0) {
    CuSonde::adjustForecastTemperature(1.0);
  }
  if (_tcscmp(misc, TEXT("-")) == 0) {
    CuSonde::adjustForecastTemperature(-1.0);
  }
  if (_tcscmp(misc, TEXT("show")) == 0) {
    TCHAR Temp[100];
    lk::snprintf(Temp,TEXT("%f"),CuSonde::maxGroundTemperature);
    DoStatusMessage(TEXT("Forecast temperature"), Temp);
  }
}

// Run
// Runs an external program of the specified filename.
// Note that LK will wait until this program exits.
void InputEvents::eventRun(const TCHAR *misc) {
#ifdef _WIN32
  bool doexec=false;
  TCHAR path[MAX_PATH];
  if (_tcscmp(misc, TEXT("ext1")) == 0) {
	LocalPath(path,_T("ext1.exe"));
	doexec=true;
  }
  if (_tcscmp(misc, TEXT("ext2")) == 0) {
	LocalPath(path,_T("ext2.exe"));
	doexec=true;
  }
  if (_tcscmp(misc, TEXT("ext3")) == 0) {
	LocalPath(path,_T("ext3.exe"));
	doexec=true;
  }
  if (_tcscmp(misc, TEXT("ext4")) == 0) {
	LocalPath(path,_T("ext4.exe"));
	doexec=true;
  }

  if (!doexec) {
	StartupStore(_T("..... Run type <%s> unknown%s"),misc,NEWLINE);
	return;
  }
  StartupStore(_T("..... Running <%s>%s"),path,NEWLINE);


  PROCESS_INFORMATION pi;
  STARTUPINFO si;
  ZeroMemory(&si,sizeof(STARTUPINFO));
  si.cb=sizeof(STARTUPINFO);
  si.wShowWindow= SW_SHOWNORMAL;
  si.dwFlags = STARTF_USESHOWWINDOW;
  // example if (!::CreateProcess(_T("C:\\WINDOWS\\notepad.exe"),_T(""), NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {

  /*cf. http://msdn.microsoft.com/en-us/library/windows/desktop/ms682425(v=vs.85).aspx
   * The Unicode version of this function, CreateProcessW, can modify the contents of this string. Therefore, this
   * parameter cannot be a pointer to read-only memory (such as a const variable or a literal string). If this parameter
   * is a constant string, the function may cause an access violation.
   * */
  if (!::CreateProcess(path,NULL, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, NULL, &si, &pi)) {
	StartupStore(_T("... RUN FAILED%s"),NEWLINE);
	return;
  }

  ::WaitForSingleObject(pi.hProcess, INFINITE);
  ::CloseHandle(pi.hProcess);
  ::CloseHandle(pi.hThread);
  StartupStore(_T("... RUN TERMINATED%s"),NEWLINE);
#endif
}

void InputEvents::eventDeclutterLabels(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("toggle")) == 0) {

	short i=GetMultimap_Labels();
	LKASSERT( (i>=0) && (i<=MAPLABELS_END));
	if (++i>MAPLABELS_END) i=MAPLABELS_START;
	SetMultimap_Labels(i);

	switch (GetMultimap_Labels()) {

		case 0:	// MAPLABELS_ALLON
			EnableMultimapWaypoints();
			break;

		case 1: // MAPLABELS_ONLYWPS
			EnableMultimapWaypoints();
			break;

		case 2: // MAPLABELS ONLYTOPO
			DisableMultimapWaypoints();
			break;

		case 3: // MAPLABELS ALLOFF
			DisableMultimapWaypoints();
			break;

		default:
			#if TESTBENCH
			LKASSERT(0);
			#endif
			break;
	}

  }
}



void InputEvents::eventExit(const TCHAR *misc) {
	(void)misc;
#ifdef KOBO
    extern bool RestartToNickel;
    RestartToNickel = false;
#endif
    main_window->Close();
}

void InputEvents::eventChangeTurn(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("left")) == 0){
	if (SimTurn<=-45) return;
	SimTurn-=5;
  }
  if (_tcscmp(misc, TEXT("right")) == 0){
	if (SimTurn>=45) return;
	SimTurn+=5;
  }
}

void InputEvents::eventChangeHGPS(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("up")) == 0){
	if (Units::GetAltitudeUnit() == unFeet)
		GPS_INFO.Altitude += 45.71999999;
	else
		GPS_INFO.Altitude += 50;
	return;
  }
  if (_tcscmp(misc, TEXT("down")) == 0){
	if (Units::GetAltitudeUnit() == unFeet)
		GPS_INFO.Altitude -= 45.71999999;
	else
		GPS_INFO.Altitude -= 50;
	if ((GPS_INFO.Altitude+40)<40) GPS_INFO.Altitude=0;
	return;
  }
}

double InputEvents::getIncStep(const TCHAR *misc, double step) {
static int upCount = 0;
static int downCount = 0;

if (_tcscmp(misc, TEXT("up")) == 0 || (HasKeyboard()&&(_tcscmp(misc, TEXT("kup")) == 0))){
    step = getIncStep(step, &upCount, &downCount);
} else if (_tcscmp(misc, TEXT("down")) == 0 || (HasKeyboard()&&(_tcscmp(misc, TEXT("kdown")) == 0))){
    step = getIncStep(step, &downCount, &upCount);
}
return step;
}

double InputEvents::getIncStep(double step, int *count, int *otherCount) {

    *otherCount = 0;

    if (!myPeriodClock.CheckAlwaysUpdate(300)) {
        (*count) ++;
    } else {
        *count = 1;
    }
    if (*count >= 20) {
        step = step *10;
    }

    return step;
}

// 10 Kmh
void InputEvents::eventChangeGS(const TCHAR *misc) {
double step=0;
  if (Units::GetHorizontalSpeedUnit() == unKnots)
	step=0.514444; //@ 1 knot, 1.8kmh  (1 knot is 1 nautical mile per hour)
  if (Units::GetHorizontalSpeedUnit() == unKiloMeterPerHour)
	step=0.27778; //@ 1 kmh 0.27777  has a rounding error
  if (Units::GetHorizontalSpeedUnit() == unStatuteMilesPerHour)
	step=0.44704; //@ 1 mph = 1.6kmh

step = getIncStep(misc, step);

if (_tcscmp(misc, TEXT("up")) == 0){
    if (AircraftCategory == AircraftCategory_t::umParaglider)
		GPS_INFO.Speed += step;
	else
		GPS_INFO.Speed += step*5;
	return;
  }
  if (_tcscmp(misc, TEXT("down")) == 0){
	if (AircraftCategory == AircraftCategory_t::umParaglider)
		GPS_INFO.Speed -= step;
	else
		GPS_INFO.Speed -= step*5;
	if (GPS_INFO.Speed <0) GPS_INFO.Speed=0;
	return;
  }
  if(HasKeyboard()) {
    // key action from PC is always fine-tuned
    if (_tcscmp(misc, TEXT("kup")) == 0){
      GPS_INFO.Speed += step;
      return;
    }
    if (_tcscmp(misc, TEXT("kdown")) == 0){
      GPS_INFO.Speed -= step;
      if (GPS_INFO.Speed <0) GPS_INFO.Speed=0;
      return;
    }
  }
}

void InputEvents::eventChangeNettoVario(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("up")) == 0){
	SimNettoVario+=0.1;
  }
  if (_tcscmp(misc, TEXT("down")) == 0){
	SimNettoVario-=0.1;
  }
}

void InputEvents::eventWifi(const TCHAR *misc) {
  if (_tcscmp(misc, TEXT("toggle")) == 0){
#ifdef KOBO
      if(IsKoboWifiOn()) {
          KoboWifiOff();
          DoStatusMessage(_T("Wifi OFF"));
      } else {
          KoboWifiOn();
          DoStatusMessage(_T("Wifi ON"));
      }
#endif
  }
}

void InputEvents::eventMoveGlider(const TCHAR *misc) {
  int i;
  if (_tcscmp(misc, TEXT("reset")) == 0){
	MapWindow::GliderScreenPositionX=50;
	MapWindow::GliderScreenPositionY=MapWindow::GliderScreenPosition;
  } else if (_tcscmp(misc, TEXT("down")) == 0){
	i=MapWindow::GliderScreenPositionY - 10;
	// 20 is 20%, to avoid positioning on the bottom bar
	if (i <20) i=90;
	MapWindow::GliderScreenPositionY=i;
  } else if (_tcscmp(misc, TEXT("up")) == 0){
	i=MapWindow::GliderScreenPositionY + 10;
	if (i >90) i=20;
	MapWindow::GliderScreenPositionY=i;
  } else if (_tcscmp(misc, TEXT("left")) == 0){
	i=MapWindow::GliderScreenPositionX - 10;
	if (i <10) i=90;
	MapWindow::GliderScreenPositionX=i;
  } else if (_tcscmp(misc, TEXT("right")) == 0){
	i=MapWindow::GliderScreenPositionX + 10;
	if (i >90) i=10;
	MapWindow::GliderScreenPositionX=i;
  }
  MapWindow::RefreshMap();

}

void InputEvents::eventUserDisplayModeForce(const TCHAR *misc){

  TCHAR tmode[50];
  lk::snprintf(tmode,_T("%s: "), MsgToken<2249>());

  if (_tcscmp(misc, TEXT("unforce")) == 0){
    MapWindow::mode.UserForcedMode(MapWindow::Mode::MODE_FLY_NONE);
    _tcscat(tmode,MsgToken<2034>());
  }
  else if (_tcscmp(misc, TEXT("forceclimb")) == 0){
    MapWindow::mode.UserForcedMode(MapWindow::Mode::MODE_FLY_CIRCLING);
    _tcscat(tmode,MsgToken<2031>());
  }
  else if (_tcscmp(misc, TEXT("forcecruise")) == 0){
    MapWindow::mode.UserForcedMode(MapWindow::Mode::MODE_FLY_CRUISE);
    _tcscat(tmode,MsgToken<2032>());
  }
  else if (_tcscmp(misc, TEXT("forcefinal")) == 0){
    MapWindow::mode.UserForcedMode(MapWindow::Mode::MODE_FLY_FINAL_GLIDE);
    _tcscat(tmode,MsgToken<2033>());
  }
  #if 0
  else if (_tcscmp(misc, TEXT("show")) == 0){ // UNUSED
    // DoStatusMessage(TEXT(""));
  }
  #endif
  DoStatusMessage(tmode);

}

void InputEvents::eventAirspaceDisplayMode(const TCHAR *misc){

  if (_tcscmp(misc, TEXT("toggle")) == 0){
    if (++AltitudeMode >ALLOFF) AltitudeMode=ALLON;
	switch(AltitudeMode) {
		case 0:
	// LKTOKEN  _@M71_ = "Airspaces: ALL ON"
			DoStatusMessage(MsgToken<71>());
			break;
		case 1:
	// LKTOKEN  _@M73_ = "Airspaces: CLIPPED"
			DoStatusMessage(MsgToken<73>());
			break;
		case 2:
	// LKTOKEN  _@M72_ = "Airspaces: AUTO"
			DoStatusMessage(MsgToken<72>());
			break;
		case 3:
	// LKTOKEN  _@M69_ = "Airspaces: ALL BELOW"
			DoStatusMessage(MsgToken<69>());
			break;
		case 4:
	// LKTOKEN  _@M74_ = "Airspaces: INSIDE"
			DoStatusMessage(MsgToken<74>());
			break;
		case 5:
	// LKTOKEN  _@M70_ = "Airspaces: ALL OFF"
			DoStatusMessage(MsgToken<70>());
			break;
		default:
			break;
	}
  }
  if (_tcscmp(misc, TEXT("all")) == 0){
    AltitudeMode = ALLON;
  }
  else if (_tcscmp(misc, TEXT("clip")) == 0){
    AltitudeMode = CLIP;
  }
  else if (_tcscmp(misc, TEXT("auto")) == 0){
    AltitudeMode = AUTO;
  }
  else if (_tcscmp(misc, TEXT("below")) == 0){
    AltitudeMode = ALLBELOW;
  }
  else if (_tcscmp(misc, TEXT("off")) == 0){
    AltitudeMode = ALLOFF;
  }
}

// THIS IS UNUSED, AND SHOULD NOT BE USED SINCE IT DOES NOT SUPPORT CUPs
void InputEvents::eventAddWaypoint(const TCHAR *misc) {
  WAYPOINT edit_waypoint;
  LockTaskData();
  size_t tmpWaypointNum = WayPointList.size();

  edit_waypoint.Latitude = GPS_INFO.Latitude;
  edit_waypoint.Longitude = GPS_INFO.Longitude;
  edit_waypoint.Altitude = CALCULATED_INFO.TerrainAlt;
  edit_waypoint.FileNum = -1; // don't put into file
  edit_waypoint.Flags = 0;
  if (_tcscmp(misc, TEXT("landable")) == 0) {
    edit_waypoint.Flags += LANDPOINT;
  }
  lk::snprintf(edit_waypoint.Name,TEXT("_%u"), (unsigned)tmpWaypointNum);
  edit_waypoint.Number = WayPointList.size();

  AddWaypoint(edit_waypoint);

  UnlockTaskData();
}



void InputEvents::eventOrientation(const TCHAR* misc) {
  int iOrientation = DisplayOrientation;

  if (_tcscmp(misc, TEXT("northup")) == 0) {
    iOrientation = NORTHUP;
  } else if (_tcscmp(misc, TEXT("northcircle")) == 0) {
    iOrientation = NORTHCIRCLE;
  } else if (_tcscmp(misc, TEXT("trackcircle")) == 0) {
    iOrientation = TARGETCIRCLE;
  } else if (_tcscmp(misc, TEXT("trackup")) == 0) {
    iOrientation = TRACKUP;
  } else if (_tcscmp(misc, TEXT("northtrack")) == 0) {
    iOrientation = NORTHTRACK;
  } else if (_tcscmp(misc, TEXT("northsmart")) == 0) {  // 100417
    iOrientation = NORTHSMART;
  } else if (_tcscmp(misc, TEXT("targetup")) == 0) {
    iOrientation = TARGETUP;
  }

  if (MapSpaceMode == MSM_MAP) {
    DisplayOrientation = iOrientation;
    MapWindow::SetAutoOrientation();  // 101008 reset it
  } else {
    SetMMNorthUp(GetSideviewPage(), iOrientation);
  }
}

void SwitchToMapWindow(void)
{
  main_window->SetFocus();

  if (MenuTimeOut< MenuTimeout_Config) {
	MenuTimeOut = MenuTimeout_Config;
  }
}


void PopupWaypointDetails()
{
  // Quick is returning:
  // 0 for cancel or error
  // 1 for details
  // 2 for goto
  // 3 and 4 for alternates
  // 5 for task

  // DialogActive is needed if not full screen!
  // DialogActive=true;
  short ret= dlgWayQuickShowModal();
  // DialogActive=false;

  switch(ret) {
	case 1:
		dlgWayPointDetailsShowModal(0);
		break;
	case 2:
		SetModeType(LKMODE_MAP,MP_MOVING);
		break;
	case 5:
		dlgWayPointDetailsShowModal(2);
		break;
	default:
		break;
  }
}


void PopupBugsBallast(int UpDown)
{
  (void)UpDown;
  FullScreen();
  SwitchToMapWindow();
}

void HideMenu() {
    MenuTimeOut = MenuTimeout_Config;
}

void ShowMenu() {
  PlayResource(TEXT("IDR_WAV_CLICK"));
  if (MapWindow::mode.AnyPan()) {
    InputEvents::setMode("pan"sv);
  } else {
    InputEvents::setMode("Menu"sv);
  }
  MenuTimeOut = 0;
}



void FullScreen() {

  if (!MenuActive) {
#ifdef USE_GDI
    main_window->Fullscreen();
#endif
  }
  MapWindow::RequestFastRefresh();
}

#if KEYPAD_WIND // LXMINIMAP TODO CHECK IF NEEDED
void	WindDirectionProcessing(int UpDown)
{

	if(UpDown==1)
	{
		CALCULATED_INFO.WindBearing  += 5;
		while (CALCULATED_INFO.WindBearing  >= 360)
		{
			CALCULATED_INFO.WindBearing  -= 360;
		}
	}
	else if (UpDown==-1)
	{
		CALCULATED_INFO.WindBearing  -= 5;
		while (CALCULATED_INFO.WindBearing  < 0)
		{
			CALCULATED_INFO.WindBearing  += 360;
		}
	} else if (UpDown == 0) {
          SetWindEstimate(CALCULATED_INFO.WindSpeed,
                          CALCULATED_INFO.WindBearing);
	}
	return;
}


void	WindSpeedProcessing(int UpDown)
{
	if(UpDown==1) {
		CALCULATED_INFO.WindSpeed += Units::FromWindSpeed(1);
  }
	else if (UpDown== -1)
	{
		CALCULATED_INFO.WindSpeed -= Units::FromWindSpeed(1);
		if(CALCULATED_INFO.WindSpeed < 0)
			CALCULATED_INFO.WindSpeed = 0;
	}
	// JMW added faster way of changing wind direction
	else if (UpDown== -2) {
		WindDirectionProcessing(-1);
	} else if (UpDown== 2) {
		WindDirectionProcessing(1);
	} else if (UpDown == 0) {
          SetWindEstimate(CALCULATED_INFO.WindSpeed,
                          CALCULATED_INFO.WindBearing);
	}
	return;
}
#endif

/*
	1	Next waypoint
	0	Show waypoint details
	-1	Previous waypoint
	2	Next waypoint with wrap around
	-2	Previous waypoint with wrap around
*/
void NextUpDown(int UpDown)
{

  if (!ValidTaskPoint(ActiveTaskPoint)) {	// BUGFIX 091116
	StartupStore(_T(". DBG-801 activewaypoint%s"),NEWLINE);
	return;
  }

  LockTaskData();

  if(UpDown>0) {
    // this was a bug. checking if AWP was < 0 assuming AWP if inactive was -1; actually it can also be 0, a bug is around
    if(ActiveTaskPoint < MAXTASKPOINTS) {
      // Increment Waypoint
      if(Task[ActiveTaskPoint+1].Index >= 0) {
	if(ActiveTaskPoint == 0)	{
	  // manual start
	  // TODO bug: allow restart
	  // TODO bug: make this work only for manual
	  if (CALCULATED_INFO.TaskStartTime==0) {
	    CALCULATED_INFO.TaskStartTime = GPS_INFO.Time;
	  }
	}
	ActiveTaskPoint ++;
        LKASSERT(ValidTaskPoint(ActiveTaskPoint));
        if (ValidTaskPoint(ActiveTaskPoint)) {
	    AdvanceArmed = false;
	    CALCULATED_INFO.LegStartTime = GPS_INFO.Time ;
        } else {
	    ActiveTaskPoint--;
        }
      }
      // No more, try first
      else
        if((UpDown == 2) && (Task[0].Index >= 0)) {
          /* ****DISABLED****
          if(ActiveTaskPoint == 0)	{
            // TODO bug: allow restart
            // TODO bug: make this work only for manual

            // TODO bug: This should trigger reset of flight stats, but
            // should ask first...
            if (CALCULATED_INFO.TaskStartTime==0) {
              CALCULATED_INFO.TaskStartTime = GPS_INFO.Time ;
            }
          }
          */
          AdvanceArmed = false;
          ActiveTaskPoint = 0;
          CALCULATED_INFO.LegStartTime = GPS_INFO.Time ;
        }
    }
  }
  else if (UpDown<0){
    if(ActiveTaskPoint >0) {

      ActiveTaskPoint --;

      // if it is a back to start and we have TimeGates ask if pilot wants to reset the Task
      if (ActiveTaskPoint == 0 && UseGates()) {
        if (MessageBoxX(MsgToken<563>(),MsgToken<562>(),mbYesNo) == IdYes) {  // LKTOKEN  _@M563_ = "Restart task?" _@M562_ = "Restart task"
          LockTaskData();
          ResetTask(true);
          UnlockTaskData();
        }
      }

      /*
	XXX How do we know what the last one is?
	} else if (UpDown == -2) {
	ActiveTaskPoint = MAXTASKPOINTS;
      */
    } else {
      if (ActiveTaskPoint==0) {

        RotateStartPoints();

	// restarted task..
	//	TODO bug: not required? CALCULATED_INFO.TaskStartTime = 0;
      }
    }
    aatdistance.ResetEnterTrigger(ActiveTaskPoint);
  }
  else if (UpDown==0) {
    BUGSTOP_LKASSERT(ActiveTaskPoint>=0);
    if (ActiveTaskPoint>=0) {
        SelectedWaypoint = Task[ActiveTaskPoint].Index;
        PopupWaypointDetails();
    }
  }
  if (ActiveTaskPoint>=0) {
    SelectedWaypoint = Task[ActiveTaskPoint].Index;
  }
  UnlockTaskData();
}


//
//       ***************** MINIMAP ONLY ************************
//

unsigned InputEvents::getSelectedButtonId()
{
	return SelectedButtonId;
}

void InputEvents::selectNextButton()
{
  SelectedButtonId = ButtonLabel::GetNextMenuId(SelectedButtonId);;
  drawButtons(getModeID());
}

void InputEvents::selectPrevButton()
{
  SelectedButtonId = ButtonLabel::GetPrevMenuId(SelectedButtonId);;
  drawButtons(getModeID());
}

void InputEvents::triggerSelectedButton()
{
  const int thismode = getModeID();
  const unsigned MenuId = SelectedButtonId;
  const unsigned i = MenuId - 1;
  if( i < std::size(ModeLabel[thismode])) {
    const int lastMode = thismode;

    if (ButtonLabel::IsEnabled(MenuId)) {
      processGo(ModeLabel[thismode][i].event_id);
    }

    // update button text, macro may change the label
    if ((lastMode == getModeID()) && (ModeLabel[thismode][i].label != NULL) && ButtonLabel::IsVisible(MenuId)){
      drawButtons(thismode);
    }
  }
}


#ifdef LXMINIMAP

void InputEvents::eventChangeSorting(const TCHAR *misc)
{
      int j = SortedMode[MapSpaceMode];

	  if (_tcscmp(misc, TEXT("PREVIOUS")) == 0)
	  {
			  if(j==0)
				  j = 4;
			  else
				  j--;

	  }
	  else
	  {
		  if(j>=4)
		    j = 0;
		  else
		    j++;
	  }

	  switch(MapSpaceMode) {
			case MSM_LANDABLE:
			case MSM_AIRPORTS:
			case MSM_NEARTPS:
						SortedMode[MapSpaceMode]=j;
						LKForceDoNearest=true;
						PlayResource(TEXT("IDR_WAV_CLICK"));
						break;
			case MSM_TRAFFIC:
						SortedMode[MapSpaceMode]=j;
						// force immediate resorting
						LastDoTraffic=0;
						PlayResource(TEXT("IDR_WAV_CLICK"));
						break;
			case MSM_AIRSPACES:
						SortedMode[MapSpaceMode]=j;
						LastDoAirspaces=0;
						PlayResource(TEXT("IDR_WAV_CLICK"));
						break;

			case MSM_THERMALS:
						SortedMode[MapSpaceMode]=j;
						// force immediate resorting
						LastDoThermalH=0;
						PlayResource(TEXT("IDR_WAV_CLICK"));
						break;
			default:
					//	DoStatusMessage(_T("ERR-022 UNKNOWN MSM in VK"));
						break;
		}
		SelectedPage[MapSpaceMode]=0;
		SelectedRaw[MapSpaceMode]=0;
		MapWindow::RefreshMap();

}

bool InputEvents::isSelectMode()
{
	if(!LastActiveSelectMode.Check(5000))
	{
		 LastActiveSelectMode.Update();
		return true;
	}
	else return false;
}

void InputEvents::eventMinimapKey(const TCHAR *misc) {
  // MinimapKey

  if (_tcscmp(misc, TEXT("J")) == 0) {

    PlayResource(TEXT("IDR_WAV_CLICK"));
    eventZoom(_T("out"));

  } else if (_tcscmp(misc, TEXT("K")) == 0) {
    
    PlayResource(TEXT("IDR_WAV_CLICK"));
    eventZoom(_T("in"));

  } else if (_tcscmp(misc, TEXT("SELECTMODE")) == 0) {

    if (isSelectMode()) {
      LastActiveSelectMode.Reset();
      eventStatusMessage(_T("Select deactive!"));
    } else if (ModeIndex == 0) {
      PlayResource(TEXT("IDR_WAV_CLICK"));
      eventZoom(_T("out"));
    } else {
      LastActiveSelectMode.Update();
      eventStatusMessage(_T("Select active!"));
    }

  } else if (_tcscmp(misc, TEXT("DOWN")) == 0) {

    if (isSelectMode()) {
      LKevent = LKEVENT_DOWN;
      MapWindow::RefreshMap();
    } else if (ButtonLabel::IsVisible()) {
      PlayResource(TEXT("IDR_WAV_CLICK"));
      selectNextButton();
    } else {
      NextModeIndex();
      MapWindow::RefreshMap();
      SoundModeIndex();
    }

  } else if (_tcscmp(misc, TEXT("UP")) == 0) {

    if (isSelectMode()) {
      LKevent = LKEVENT_UP;
      MapWindow::RefreshMap();
    } else if (ButtonLabel::IsVisible()) {
      PlayResource(TEXT("IDR_WAV_CLICK"));
      selectPrevButton();
    } else {
      PreviousModeIndex();
      MapWindow::RefreshMap();
      SoundModeIndex();
    }

  } else if (_tcscmp(misc, TEXT("LEFT")) == 0) {

    if (isSelectMode()) {
      eventChangeSorting(_T("PREVIOUS"));
    } else if (ModeIndex == 0) {
      BottomBarChange(false);
      MapWindow::RefreshMap();
      PlayResource(TEXT("IDR_WAV_BTONE2"));
    } else {
      ProcessVirtualKey(100, 100, 0, LKGESTURE_LEFT);
    }

  } else if (_tcscmp(misc, TEXT("RIGHT")) == 0) {

    if (isSelectMode()) {
      eventChangeSorting(_T("NEXT"));
    } else if (ModeIndex == 0) {
      BottomBarChange(true);
      MapWindow::RefreshMap();
      PlayResource(TEXT("IDR_WAV_BTONE2"));
    } else {
      ProcessVirtualKey(100, 100, 0, LKGESTURE_RIGHT);
    }

  } else if (_tcscmp(misc, TEXT("RETURN")) == 0) {

    if (isSelectMode()) {
      LKevent = LKEVENT_ENTER;
      MapWindow::RefreshMap();
    } else if (ButtonLabel::IsVisible()) {
      PlayResource(TEXT("IDR_WAV_CLICK"));
      triggerSelectedButton();
    } else {
      PlayResource(TEXT("IDR_WAV_CLICK"));
      eventZoom(_T("in"));
    }
  }
}
#else // LXMINIMAP

void InputEvents::eventMinimapKey(const TCHAR *misc) {
};

#endif // no LXMINIMAP

void InputEvents::eventInfoStripe(const TCHAR *misc) {
    if (_tcscmp(misc, TEXT("NEXT")) == 0) {
        BottomBarChange(true);
    } else if (_tcscmp(misc, TEXT("PREVIOUS")) == 0) {
        BottomBarChange(false);
    }
    BottomSounds();
    MapWindow::RefreshMap();
}

void InputEvents::eventInfoPage(const TCHAR *misc) {
    if (_tcscmp(misc, TEXT("NEXT")) == 0) {
        NextModeIndex();
    } else if (_tcscmp(misc, TEXT("PREVIOUS")) == 0) {
        PreviousModeIndex();
    }
    MapWindow::RefreshMap();
    SoundModeIndex();
}

void InputEvents::eventModeType(const TCHAR *misc) {
    if (_tcscmp(misc, TEXT("NEXT")) == 0) {
        NextModeType();
    } else if (_tcscmp(misc, TEXT("PREVIOUS")) == 0) {
        PreviousModeType();
    }
    MapWindow::RefreshMap();
}

void InputEvents::eventShowMultiselect(const TCHAR*) {
  DlgMultiSelect::ShowModal();
}

void InputEvents::eventPilotEvent(const TCHAR*) {
  // TODO : Check if start rule is set to PEV

  int event_utc_time = LogPilotEvent(GPS_INFO);
  TriggerPevStart(event_utc_time);
}

namespace {

  #define DELARE_EVENT(Name) { #Name, &InputEvents::event ## Name }
  // Mapping text names of events to the real thing

  constexpr auto Text2Event = lookup_table<std::string_view, pt2Event>({
    DELARE_EVENT(AbortTask),
    DELARE_EVENT(AdjustForecastTemperature),
    DELARE_EVENT(AdjustWaypoint),
    DELARE_EVENT(Analysis),
    DELARE_EVENT(ArmAdvance),
    DELARE_EVENT(Ballast),
    DELARE_EVENT(Bugs),
    DELARE_EVENT(Calculator),
    DELARE_EVENT(Checklist),
    DELARE_EVENT(FlightMode),
    DELARE_EVENT(Logger),
    DELARE_EVENT(MacCready),
    DELARE_EVENT(MarkLocation),
    DELARE_EVENT(Mode),
    DELARE_EVENT(NearestAirspaceDetails),
    DELARE_EVENT(NearestWaypointDetails),
    DELARE_EVENT(Null),
    DELARE_EVENT(Pan),
    DELARE_EVENT(PlaySound),
    DELARE_EVENT(ProfileLoad),
    DELARE_EVENT(ProfileSave),
    DELARE_EVENT(RepeatStatusMessage),
    DELARE_EVENT(Run),
    DELARE_EVENT(ScreenModes),
    DELARE_EVENT(SendNMEA),
    DELARE_EVENT(Setup),
    DELARE_EVENT(SnailTrail),
    DELARE_EVENT(VisualGlide),
    DELARE_EVENT(AirSpace),
    DELARE_EVENT(Sounds),
    DELARE_EVENT(Status),
    DELARE_EVENT(StatusMessage),
    DELARE_EVENT(TaskLoad),
    DELARE_EVENT(TaskSave),
    DELARE_EVENT(TerrainTopology),
    DELARE_EVENT(WaypointDetails),
    DELARE_EVENT(Wind),
    DELARE_EVENT(Zoom),
    DELARE_EVENT(DeclutterLabels),
    DELARE_EVENT(Exit),
    DELARE_EVENT(Beep),
    DELARE_EVENT(UserDisplayModeForce),
    DELARE_EVENT(AirspaceDisplayMode),
    DELARE_EVENT(AutoLogger),
    DELARE_EVENT(MyMenu),
    DELARE_EVENT(AddWaypoint),
    DELARE_EVENT(Orientation),
    DELARE_EVENT(CalcWind),
    DELARE_EVENT(InvertColor),
    DELARE_EVENT(ChangeBack),
    DELARE_EVENT(ResetTask),
    DELARE_EVENT(ResetQFE),
    DELARE_EVENT(RestartCommPorts),
    DELARE_EVENT(MoveGlider),
    DELARE_EVENT(ActiveMap),
    DELARE_EVENT(ChangeWindCalcSpeed),
    DELARE_EVENT(TimeGates),
    DELARE_EVENT(ChangeMultitarget),
    DELARE_EVENT(BaroAltitude),
    DELARE_EVENT(ChangeHGPS),
    DELARE_EVENT(ChangeGS),
    DELARE_EVENT(ChangeTurn),
    DELARE_EVENT(Service),
    DELARE_EVENT(MinimapKey),
    DELARE_EVENT(InfoStripe),
    DELARE_EVENT(InfoPage),
    DELARE_EVENT(ModeType),
    DELARE_EVENT(ShowMultiselect),
    DELARE_EVENT(ChangeNettoVario),
    DELARE_EVENT(Wifi),

    { "SendNMEAPort1", &InputEvents::eventSendNMEAPort<0> },
    { "SendNMEAPort2", &InputEvents::eventSendNMEAPort<1> },
    { "SendNMEAPort3", &InputEvents::eventSendNMEAPort<2> },
    { "SendNMEAPort4", &InputEvents::eventSendNMEAPort<3> },
    { "SendNMEAPort5", &InputEvents::eventSendNMEAPort<4> },
    { "SendNMEAPort6", &InputEvents::eventSendNMEAPort<5> },

    { "SendDataPort1", &InputEvents::eventSendDataPort<0> },
    { "SendDataPort2", &InputEvents::eventSendDataPort<1> },
    { "SendDataPort3", &InputEvents::eventSendDataPort<2> },
    { "SendDataPort4", &InputEvents::eventSendDataPort<3> },
    { "SendDataPort5", &InputEvents::eventSendDataPort<4> },
    { "SendDataPort6", &InputEvents::eventSendDataPort<5> },
    DELARE_EVENT(PilotEvent),
    DELARE_EVENT(DirectToFromPan),
  });

  #define DELARE_GCE(Name) { #Name, GCE_ ## Name }

  constexpr auto Text2GCE = lookup_table<std::string_view, gc_event>({
    DELARE_GCE(COMMPORT_RESTART),
    DELARE_GCE(FLARM_NOTRAFFIC),
    DELARE_GCE(FLARM_TRAFFIC),
    DELARE_GCE(FLIGHTMODE_CLIMB),
    DELARE_GCE(FLIGHTMODE_CRUISE),
    DELARE_GCE(FLIGHTMODE_FINALGLIDE),
    DELARE_GCE(FLIGHTMODE_FINALGLIDE_TERRAIN),
    DELARE_GCE(FLIGHTMODE_FINALGLIDE_ABOVE),
    DELARE_GCE(FLIGHTMODE_FINALGLIDE_BELOW),
    DELARE_GCE(LANDING),
    DELARE_GCE(STARTUP_REAL),
    DELARE_GCE(STARTUP_SIMULATOR),
    DELARE_GCE(TAKEOFF),
    DELARE_GCE(TASK_NEXTWAYPOINT),
    DELARE_GCE(TASK_START),
    DELARE_GCE(TASK_FINISH),
    DELARE_GCE(TEAM_POS_REACHED),
    DELARE_GCE(ARM_READY),
    DELARE_GCE(TASK_CONFIRMSTART),
    DELARE_GCE(POPUP_MULTISELECT),
    DELARE_GCE(WAYPOINT_DETAILS_SCREEN)
  });

  #define DELARE_NE(Name) { #Name, NE_ ## Name }

  constexpr auto Text2NE = lookup_table<std::string_view, nmea_event>({
    DELARE_NE(DUMMY) // to avoid empty initializer list error.
  });

  constexpr auto Text2Key = lookup_table<std::string_view, unsigned, ci_equal<std::string_view>>({
    { "APP1", KEY_APP1 },
    { "APP2", KEY_APP2 },
    { "APP3", KEY_APP3 },
    { "APP4", KEY_APP4 },
    { "APP5", KEY_APP5 },
    { "APP6", KEY_APP6 },

    { "F1", KEY_F1 },
    { "F2", KEY_F2 },
    { "F3", KEY_F3 },
    { "F4", KEY_F4 },
    { "F5", KEY_F5 },
    { "F6", KEY_F6 },
    { "F7", KEY_F7 },
    { "F8", KEY_F8 },
    { "F9", KEY_F9 },
    { "F10", KEY_F10 },
    { "F11", KEY_F11 },
    { "F12", KEY_F12 },

    { "LEFT", KEY_LEFT },
    { "RIGHT", KEY_RIGHT },
    { "UP", KEY_UP },
    { "DOWN", KEY_DOWN },

    { "RETURN", KEY_RETURN },
    { "ESCAPE", KEY_ESCAPE },
    { "SPACE", KEY_SPACE },

    { "0", KEY_0 },
    { "1", KEY_1 },
    { "2", KEY_2 },
    { "3", KEY_3 },
    { "4", KEY_4 },
    { "5", KEY_5 },
    { "6", KEY_6 },
    { "7", KEY_7 },
    { "8", KEY_8 },
    { "9", KEY_9 },

    { "A", KEY_A },
    { "B", KEY_B },
    { "C", KEY_C },
    { "D", KEY_D },
    { "E", KEY_E },
    { "F", KEY_F },
    { "G", KEY_G },
    { "H", KEY_H },
    { "I", KEY_I },
    { "J", KEY_J },
    { "K", KEY_K },
    { "L", KEY_L },
    { "M", KEY_M },
    { "N", KEY_N },
    { "O", KEY_O },
    { "P", KEY_P },
    { "Q", KEY_Q },
    { "R", KEY_R },
    { "S", KEY_S },
    { "T", KEY_T },
    { "U", KEY_U },
    { "V", KEY_V },
    { "W", KEY_W },
    { "X", KEY_X },
    { "Y", KEY_Y },
    { "Z", KEY_Z },
  });

}

pt2Event InputEvents::findEvent(std::string_view data) {
  return Text2Event.get(data, &eventNull);
}

gc_event InputEvents::findGCE(std::string_view data) {
  return Text2GCE.get(data, GCE_COUNT);
}

nmea_event InputEvents::findNE(std::string_view data) {
  return Text2NE.get(data, NE_COUNT);
}

unsigned InputEvents::findKey(std::string_view data) {
  return Text2Key.get(data, 0U);
}
