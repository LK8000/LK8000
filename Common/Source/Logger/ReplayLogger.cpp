/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
*/

#include "externs.h"
#include "Logger.h"
#include "InputEvents.h"
#include "Dialogs.h"
#include <algorithm>
#include <atomic>
#include <exception>
#include "NavFunctions.h"
#include "LocalPath.h"
#include "OS/Sleep.h"
#include "Thread/Thread.hpp"
#include "Time/PeriodClock.hpp"

extern int NumLoggerBuffered;

// #define DEBUG_REPLAY 1

namespace {

// Maximum update rate of the replay thread : whatever the acceleration factor,
// the replay is never updated faster than this.
constexpr double REPLAY_MAX_UPDATE_RATE = 50.;  // Hz

// Minimum and maximum interval between two updates of the replay.
constexpr double REPLAY_MIN_UPDATE_PERIOD_MS = 1000. / REPLAY_MAX_UPDATE_RATE;
constexpr double REPLAY_MAX_UPDATE_PERIOD_MS = 1000.;

// "Stop" request is checked at least this often while waiting for next update.
constexpr unsigned REPLAY_SLEEP_STEP_MS = 25;

// Polling period of the replay thread when there's nothing to replay.
constexpr unsigned REPLAY_IDLE_STEP_MS = 100;

/*
 * The replay is driven by its own thread : the update rate follows the
 * acceleration factor, so that each update replays about one second of track
 * (1Hz at 1x, 10Hz at 10x, ...). The calculations and the screen are refreshed
 * at the same rate, so the flight is replayed smoothly and no point is skipped.
 *
 * UpdateInternal() also caps the time advance of one update : if this thread is
 * late (slow device, heavy calculations) the replay is slowed down instead of
 * jumping over the track.
 */
class ReplayDriver final : public Thread {
 public:
  ReplayDriver() : Thread("ReplayDriver") {}

  ~ReplayDriver() override {
    Stop();
  }

  void Stop() {
    _stop.store(true, std::memory_order_release);
    Join();
    _stop.store(false, std::memory_order_relaxed);
  }

 private:
  void Run() override {
    while (!_stop.load(std::memory_order_acquire)) {
      if (ReplayLogger::Update()) {
        // Keep this sample available until the calculation thread has copied
        // it, so that the next replay update cannot overwrite GPS_INFO while
        // the signal represents only one pending update.
        if (!TriggerReplayGPSUpdate(_stop)) {
          break;
        }
        WaitNextUpdate();
      } else {
        // End of file (or replay stopped by user) : stay alive but idle until
        // Stop() is requested, so that this thread can always be joined the
        // standard way (a finished thread is not joinable on all platforms).
        Sleep(REPLAY_IDLE_STEP_MS);
      }
    }
  }

  void WaitNextUpdate() const {
    int Wait = UpdatePeriod();
    while ((Wait > 0) && !_stop.load(std::memory_order_acquire)) {
      const int Step = std::min(Wait, static_cast<int>(REPLAY_SLEEP_STEP_MS));
      Sleep(Step);
      Wait -= Step;
    }
  }

  // one update per replayed second of track
  static int UpdatePeriod() {
    const double rate = ReplayLogger::TimeScale.load(std::memory_order_relaxed);
    const double Period = 1000. / std::max(rate, 1.);
    return static_cast<int>(std::clamp(
        Period, REPLAY_MIN_UPDATE_PERIOD_MS, REPLAY_MAX_UPDATE_PERIOD_MS));
  }

  std::atomic<bool> _stop = false;
};

ReplayDriver replay_driver;

}  // namespace

bool ReplayLogger::ReadLine(TCHAR *buffer) {
  static FILE *fp = NULL;
  if (!buffer) {
    if (fp) {
      fclose(fp);
      fp= NULL;
    }
    return false;
  }
  if (!fp) {
    if (_tcslen(FileName)>0) {

      TCHAR szFilePath[MAX_PATH];
      LocalPath(szFilePath, _T(LKD_LOGS), FileName);

      fp = _tfopen(szFilePath, TEXT("rt"));
    }
  }
  if (fp==NULL) {
    return false;
  }

  if (_fgetts(buffer, 200, fp)==NULL) {
    buffer[0] = TEXT('\0');
    return false;
  }
  return true;
}


bool ReplayLogger::ScanBuffer(TCHAR *buffer, double *Time, double *Latitude,
			      double *Longitude, double *Altitude)
{
  int DegLat, DegLon;
  int MinLat, MinLon;
  TCHAR NoS, EoW;
  int iAltitude;
  int bAltitude;
  int Hour=0;
  int Minute=0;
  int Second=0;

  int lfound=0;
  int found=0;

  if ((lfound =
       _stscanf(buffer,
	       TEXT("B%02d%02d%02d%02d%05d%c%03d%05d%cA%05d%05d"),
	       &Hour, &Minute, &Second,
	       &DegLat, &MinLat, &NoS, &DegLon, &MinLon,
	       &EoW, &iAltitude, &bAltitude
	       )) != EOF) {

    if (lfound==11) {
      *Latitude = DegLat+MinLat/60000.0;
      if (NoS==_T('S')) {
	*Latitude *= -1;
      }

      *Longitude = DegLon+MinLon/60000.0;
      if (EoW==_T('W')) {
	*Longitude *= -1;
      }
      if (bAltitude>0) *Altitude = bAltitude;
	else *Altitude = iAltitude;
      *Time = Hour*3600+Minute*60+Second;
    }
  }

  TCHAR event[200];
  TCHAR misc[200];

  found = _stscanf(buffer,
		   TEXT("LPLT event=%[^ ] %[A-Za-z0-9 \\/().,]"),
		   event,misc);
  if (found>0) {
    pt2Event fevent = InputEvents::findEvent(to_utf8(event));
    if (fevent) {
      if (found==2) {
	TCHAR *mmisc = StringMallocParse(misc);
	if (mmisc!=NULL) {
		InputEvents::processReplayEvent(fevent, mmisc);
		free(mmisc);
	}
      } else {
	InputEvents::processReplayEvent(fevent, TEXT("\0"));
      }
    }

  }
  return (lfound==11 && (*Latitude!=0 && *Longitude!=0) );
}


bool ReplayLogger::ReadPoint(double *Time,
			     double *Latitude,
			     double *Longitude,
			     double *Altitude)
{
  TCHAR buffer[200]={0};
/*
  // This is creating problems with the interpolator and calculations based on differential times
  // such as variometer derived from altitude differences. Probably due to vario lowpass filters.
  while(ReadLine(buffer)) {
    if(ScanBuffer(buffer, Time, Latitude, Longitude, Altitude))
      return true;
  }
  return false;
*/
  bool found=false;
  while(ReadLine(buffer) &&!found) {
    if(ScanBuffer(buffer, Time, Latitude, Longitude, Altitude))
      found=true;
  }
  return found;
}



TCHAR ReplayLogger::FileName[MAX_PATH+1];
std::atomic<bool> ReplayLogger::Enabled = false;
std::atomic<double> ReplayLogger::TimeScale = 1.0;
std::atomic<int> ReplayLogger::SeekOffset = 0;
std::atomic<bool> ReplayLogger::DataOwned = false;


bool ReplayLogger::IsEnabled(void) {
  return Enabled;
}


typedef struct _LOGGER_INTERP_POINT
{
  double lat;
  double lon;
  double alt;
  double t;
} LOGGER_INTERP_POINT;

/*
  ps = (1 u u^2 u^3)[0  1 0 0] p0
  [-t 0 t 0] p1
  [2t t-3 3-2t -t] p2
  [-t 2-t t-2 t] p3

*/

class CatmullRomInterpolator {
public:
  CatmullRomInterpolator() {
    Reset();
  }
  void Reset() {
    num=0;
    for (int i=0; i<4; i++) {
      p[i].t= 0;
    }
  }

  LOGGER_INTERP_POINT p[4];

  bool Update(double t, double lon, double lat, double alt) {
    if (num<4) { num++; }
	if ( p[3].t >t ) {
		for (int i=0; i<4; i++) {
			p[i].lat = lat;
			p[i].lon = lon;
			p[i].alt = alt;
			p[i].t   = t;
		}
		return false;
	}

    for (int i=0; i<3; i++) {
      p[i].lat = p[i+1].lat;
      p[i].lon = p[i+1].lon;
      p[i].alt = p[i+1].alt;
      p[i].t   = p[i+1].t;
    }
    p[3].lat = lat;
    p[3].lon = lon;
    p[3].alt = alt;
    p[3].t   = t;

	return true; // 100827
  }

  bool Ready() {
    return (num==4);
  }
  double GetSpeed(double time) {
    if (p[1].t == p[0].t ) return 0.0;
    if (p[2].t == p[1].t ) return 0.0;
    if (Ready()) {
      double u= (time-p[1].t)/(p[2].t-p[1].t);
      double s0;
      DistanceBearing(p[0].lat, p[0].lon,
                      p[1].lat, p[1].lon, &s0, NULL);

      s0/= (p[1].t-p[0].t);
      double s1;
      DistanceBearing(p[1].lat, p[1].lon,
                      p[2].lat, p[2].lon, &s1, NULL);
      s1/= (p[2].t-p[1].t);
      u = max(0.0,min(1.0,u));
      return s1*u+s0*(1.0-u);
    } else {
      return 0.0;
    }
  }
  void Interpolate(double time, double *lon, double *lat, double *alt) {
    if (!Ready()) {
      *lon = p[num].lon;
      *lat = p[num].lat;
      *alt = p[num].alt;
      return;
    }
    double t=0.98;
    BUGSTOP_LKASSERT( p[2].t != p[1].t );
    if ( p[2].t == p[1].t ) {
      *lat = p[1].lat;
      *lon = p[1].lon;
      *alt = p[1].alt;
      return;
    }

    double u= (time-p[1].t)/(p[2].t-p[1].t);

    if (u<0.0) {
      *lat = p[1].lat;
      *lon = p[1].lon;
      *alt = p[1].alt;
      return;
    }
    if (u>1.0) {
      *lat = p[2].lat;
      *lon = p[2].lon;
      *alt = p[2].alt;
      return;
    }

    double u2 = u*u;
    double u3 = u2*u;
    double c[4]= {-t*u3+2*t*u2-t*u,
                  (2-t)*u3+(t-3)*u2+1,
                  (t-2)*u3+(3-2*t)*u2+t*u,
                  t*u3-t*u2};
    /*
      double c[4] = {-t*u+2*t*u2-t*u3,
      1+(t-3)*u2+(2-t)*u3,
      t*u+(3-2*t)*u2+(t-2)*u3,
      -t*u2+t*u3};
    */

    *lat = (p[0].lat*c[0] + p[1].lat*c[1] + p[2].lat*c[2] + p[3].lat*c[3]);
    *lon = (p[0].lon*c[0] + p[1].lon*c[1] + p[2].lon*c[2] + p[3].lon*c[3]);
    *alt = (p[0].alt*c[0] + p[1].alt*c[1] + p[2].alt*c[2] + p[3].alt*c[3]);

  }
  double GetMinTime(void) {
    return p[0].t;
  }
  double GetCurrentPointTime(void) const {
    return p[1].t;
  }
  double GetNextTime(void) const {
    return p[2].t;
  }
  double GetMaxTime(void) {
    return max(0.0,max(p[0].t, max(p[1].t, max(p[2].t, p[3].t))));
  }
  double GetAverageTime(void) {
    double tav= 0;
    if (num>0) {
      for (int i=0; i<num; i++) {
        tav += p[i].t/num;
      }
    }
    return tav;
  }
  bool NeedData(double tthis) {
    // Read at most one new fix at a time once the interpolator is ready, so
    // that no fix is discarded before it has been published.
    return (!Ready())||(p[2].t<=tthis);
  }
private:
  int num;
};


// IGC time of replay running log
double ReplayTime=0;

bool ReplayLogger::UpdateInternal(void) {
  static bool init = true;
  static CatmullRomInterpolator cli;
  static PeriodClock Realtime;

  if (!Enabled) {
    init = true;
    ReadLine(NULL);  // close file
    Enabled = true;
  }

  bool finished = false;

  /*
   * Advance the virtual replay time from the real time elapsed since the
   * previous update (monotonic clock, in millisecond).
   * The update rate is driven by ReplayDriver : it follows the acceleration
   * factor, so that each update replay about one second of track. Recorded
   * fixes are published in order, and a late update is slowed down instead of
   * jumping over the track.
   */
  double deltatimereal = 0.;
  if (init) {
    // (re)start of the replay
    Realtime.Update();
    ReplayTime = 0;
    cli.Reset();
  } else {
    deltatimereal = Realtime.ElapsedUpdate() / 1000.;
  }

  // Load the rate once : a single update must use the same acceleration for
  // the time step limit and for the time advance.
  const double rate = ReplayLogger::TimeScale.load(std::memory_order_relaxed);

  // Never replay more than this much of the track in one update, otherwise a
  // late update would jump over the track instead of replaying it.
  const double MaxTimeStep = std::max(1.0, rate / REPLAY_MAX_UPDATE_RATE);
  double TimeStep = std::min(std::max(rate, 0.) * deltatimereal, MaxTimeStep);

  // Never advance past the next recorded fix : if the requested speed is
  // faster than the calculation rate, the replay slows down instead of
  // skipping fixes.
  if (cli.Ready()) {
    // The next fix which has not been published yet: p1 when the replay is
    // still before the current interpolation interval, p2 otherwise.
    const double CurrentFixTime = cli.GetCurrentPointTime();
    const double NextFixTime =
        (ReplayTime < CurrentFixTime) ? CurrentFixTime : cli.GetNextTime();
    if (NextFixTime > ReplayTime) {
      TimeStep = std::min(TimeStep, NextFixTime - ReplayTime);
    }
  }
  ReplayTime += TimeStep;

  // Seek requests are accumulated by the UI (dialog buttons or keyboard) and
  // applied here because this is the only thread which modifies the replay
  // time.
  const int Seek = SeekOffset.exchange(0);
  if (Seek != 0) {
    ReplayTime += Seek;
  }

#if DEBUG_REPLAY
  TCHAR tutc[20];
  Units::TimeToText(tutc, (int)ReplayTime);
  StartupStore(_T("........ REPLAY: UTC h%s\n"),tutc);
#endif

  double mintime = cli.GetMinTime(); // li_lat.GetMinTime();
  if (ReplayTime<mintime) {
	ReplayTime = mintime;
  }

  // if need a new point
  while (cli.NeedData(ReplayTime)&&(!finished)) {

    double t1, Lat1, Lon1, Alt1;
    finished = !ReadPoint(&t1,&Lat1,&Lon1,&Alt1);

    if (!finished && (t1>0)) {
	if (!cli.Update(t1,Lon1,Lat1,Alt1)) {
		break;
	}
    }
  }

  if (!finished) {

    double LatX, LonX, AltX, SpeedX, BearingX;
    double LatX1, LonX1, AltX1;

    cli.Interpolate(ReplayTime, &LonX, &LatX, &AltX);
    cli.Interpolate(ReplayTime+0.1, &LonX1, &LatX1, &AltX1);

    SpeedX = cli.GetSpeed(ReplayTime);
    DistanceBearing(LatX, LonX, LatX1, LonX1, NULL, &BearingX);

    if ((SpeedX>0) && (LatX != LatX1) && (LonX != LonX1)) {

      LockFlightData();
      if (init) {
        flightstats.Reset();
      }
      GPS_INFO.Latitude = LatX;
      GPS_INFO.Longitude = LonX;
      GPS_INFO.Speed = SpeedX;
      GPS_INFO.TrackBearing = BearingX;
      GPS_INFO.Altitude = AltX;
      GPS_INFO.Time = ReplayTime;
      DataOwned = true;
      UnlockFlightData();
    } else {
      // This is required in case the integrator fails,
      // which can occur due to parsing faults
      ReplayTime = cli.GetMaxTime();
    }
  }

  // quit if finished.
  if (finished) {
    #if DEBUG_REPLAY
    StartupStore(_T("......... REPLAY: FINISHED\n"));
    #endif
    // Do NOT call Stop() here : we are running in the replay thread, and Stop()
    // wait for this thread to end. Just release the replay, so that the thread
    // can end by itself.
    if (DataOwned.exchange(false)) {
      LockFlightData();
      GPS_INFO.Speed = 0;
      UnlockFlightData();
    }
    Enabled = false;
    ReadLine(NULL);  // close the file
  }
  init = false;

  return !finished;
}


void ReplayLogger::Stop(void) {
  // stop the replay thread first : it is the only one reading the file and
  // updating the replay state while the replay is running.
  replay_driver.Stop();

  // pending seek requests belong to the session which is being stopped
  SeekOffset.store(0);

  // Reset the speed only when the flight data came from this replay. Do not
  // touch flight data when the replay was already stopped or when the next
  // file has not been opened yet.
  if (DataOwned.exchange(false)) {
    LockFlightData();
    GPS_INFO.Speed = 0;
    UnlockFlightData();
  }

  Enabled = false;
  ReadLine(NULL);  // close the file

  // discard replay events which have not been processed by the UI thread yet
  InputEvents::clearReplayEvents();
}


void ReplayLogger::Start(void) {
  Stop();  // stop any previous replay, and join its thread

  flightstats.Reset();
  if (!UpdateInternal()) {
    MessageBoxX(
	// LKTOKEN  _@M201_ = "Could not open IGC file!"
		MsgToken<201>(),
	// LKTOKEN  _@M305_ = "Flight replay"
		MsgToken<305>(),
		mbOk);
    return;
  }

  // the replay is now driven by its own thread, at the replayed rate
  try {
    if (!replay_driver.Start()) {
      StartupStore(_T(". ReplayLogger : failed to start replay thread%s"), NEWLINE);
      Stop();
    }
  } catch (const std::exception& e) {
    // Thread start can throw std::system_error (or a Poco exception, which
    // derives from std::exception) : use the same cleanup as a false return.
    StartupStore(_T(". ReplayLogger : failed to start replay thread : %s%s"),
                 to_tstring(e.what()).c_str(), NEWLINE);
    Stop();
  }
}


TCHAR* ReplayLogger::GetFilename(void) {
  return FileName;
}


void ReplayLogger::SetFilename(const TCHAR *name) {
  if (!name) {
    return;
  }
  if (_tcscmp(FileName,name)!=0) {
    lk::strcpy(FileName,name);
  }
}

bool ReplayLogger::Update(void) {
  if (!Enabled) {
    return false;
  }

  if (!UpdateInternal()) {
    Enabled = false;
    return false;
  }
  return true;
}
