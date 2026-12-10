/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 * 
 * File:   FilePort.cpp
 * Author: Bruno de Lacheisserie
 * 
 * Created on February 22, 2016, 8:29 PM
 */
#include "externs.h"
#include "FilePort.h"
#include <algorithm>
#include <functional>
#include "utils/stringext.h"
#include "OS/Sleep.h"
#include "LocalPath.h"

using namespace std::placeholders;

bool FilePort::Initialize() {
  const TCHAR* file_name = PortConfig[GetPortIndex()].Replay_FileName;

  TCHAR szReplayFileName [MAX_PATH];
  LocalPath(szReplayFileName,TEXT(LKD_LOGS), file_name);
	FileStream = make_unique_file_ptr(szReplayFileName, TEXT("rt"));

	if (!FileStream) {
		 StartupStore(_T(". FilePort  %u failed to open file %s Port <%s>"), GetPortIndex() + 1, file_name, GetPortName());
		 StatusMessage(_T("{} {}"), MsgToken<762>(), GetPortName());
		 return false;
	}
	StartupStore(_T(". FilePort  %u open file %s Port <%s> OK"), GetPortIndex() + 1, file_name, GetPortName());
	m_dwWaitTime =0;
	return true;
}


int FilePort::SetRxTimeout(int TimeOut) {
// not yet needed
return 0;
}

int FilePort::ReadLine(char* pString, size_t size) {
	if(!FileStream) {
		return -1;
	}

	if (FileStream.fgets(pString, size)==NULL) {
		pString[0] = '\0';
		return -1;
	}
	return strlen(pString);;
}


bool FilePort::Close() {
	ComPort::Close();
	FileStream = nullptr;
	StartupStore(_T(". FilePort %u %s closed Ok."), GetPortIndex(), GetPortName());
	return true;
}

int32_t GGA_RMC_seconds(const char *StrTime) {
  int32_t Hour=0, Minute=0, Second=0;

  if (_istdigit(StrTime[0]) && _istdigit(StrTime[1])) {
      Hour = (StrTime[0] - '0')*10 + (StrTime[1] - '0');
  }
  if (_istdigit(StrTime[2]) && _istdigit(StrTime[3])) {
      Minute = (StrTime[2] - '0')*10 + (StrTime[3] - '0');
  }
  if (_istdigit(StrTime[4]) && _istdigit(StrTime[5])) {
      Second = (StrTime[4] - '0')*10 + (StrTime[5] - '0');
  }
  return Hour*3600+ Minute * 60 + Second;
}


namespace {

// Above this replay rate, calculations and statistics cannot be accurate
// anymore (see the help text of the replay dialog) : the replay is then only a
// "fast forward" which jump over the sentences instead of replaying all of them.
constexpr int REPLAY_MAX_ACCURATE_RATE = 10;

// Maximum duration to wait for the next sentence : a longer gap in the log is
// considered as a break without data, and is jumped over.
constexpr unsigned REPLAY_MAX_WAIT_MS = 10000;

// Wait between two replayed sentences in "fast forward" mode (5 Hz).
constexpr unsigned REPLAY_FAST_FORWARD_WAIT_MS = 200;

// Replay rate used when "0x" is selected : 0.1x, i.e. one file second every 10s
constexpr double REPLAY_MIN_RATE = 0.1;

constexpr double SECONDS_PER_DAY = 86400.;

/*
 * Parse the NMEA time field "HHMMSS[.ss]" of a $GPRMC or $GPGGA sentence into
 * seconds since midnight, or return a negative value if this field is not a
 * valid time (empty field, garbage, ...).
 * The fractional part matters : some loggers record a time with a resolution
 * better than one second (10Hz devices for example).
 */
double NMEATimeSeconds(const char* StrTime) {
  for (int i = 0; i < 6; ++i) {
    if (!_istdigit(StrTime[i])) {
      return -1.;  // not a valid "HHMMSS" field
    }
  }

  double Seconds = GGA_RMC_seconds(StrTime);

  const char* p = StrTime;
  while (_istdigit(*p)) {
    ++p;
  }
  if (*p == '.') {
    double Scale = 0.1;
    for (++p; _istdigit(*p); ++p, Scale *= 0.1) {
      Seconds += (*p - '0') * Scale;
    }
  }
  if (Seconds >= SECONDS_PER_DAY) {
    return -1.;  // out of range
  }
  return Seconds;
}

}  // namespace


unsigned FilePort::RxThread() {
  PeriodClock Timer;

  char szString[MAX_NMEA_LEN];
  char szRef[3][MAX_NMEA_LEN] = {{"nosync"}, {"$GPRMC"}, {"$GPGGA"}};

  auto& Port = PortConfig[GetPortIndex()];

  // time (seconds since midnight) of the last "sync" sentence read from file
  double LastFileTime = -1.;

  bool opened = false;  // Call devOpen() once at startup
  while (!WaitForStop(5)) {
    if (!opened) {
      opened = true;
      devOpen(devGetDeviceOnPort(GetPortIndex()));
    }

    const int speed = Port.ReplaySpeed;
    // "0x" is replayed at 0.1x : one file second every ten seconds
    const double rate = (speed <= 0) ? REPLAY_MIN_RATE : double(speed);

    int nRecv = ReadLine(szString, MAX_NMEA_LEN - 1);
    if (nRecv <= 0) {
      // end of file : nothing left to replay
      WaitForStop(200);
      continue;
    }

    // duration to wait before replaying this sentence
    unsigned WaitTime = 0;

    if (Port.ReplaySync == 0) {
      // "Timer" mode : the file does not carry any time information, so one
      // sentence is replayed for each period (rate is a number of sentence/s)
      WaitTime = static_cast<unsigned>(
          std::min(1000. / rate, double(REPLAY_MAX_WAIT_MS)));
    } else if (strncmp(szString, szRef[Port.ReplaySync], 6) == 0) {
      double FileTime = NMEATimeSeconds(&szString[7]);
      if (FileTime >= 0.) {  // ignore sentences without a valid time
        if (rate > REPLAY_MAX_ACCURATE_RATE) {
          // Above 10x, results are inaccurate anyway : the replay is only a
          // "fast forward" to a given point of the flight, so we jump over the
          // sentences instead of replaying all of them.
          const double JumpTime = rate * (REPLAY_FAST_FORWARD_WAIT_MS / 1000.);
          while ((LastFileTime >= 0.) && ((FileTime - LastFileTime) < JumpTime)) {
            nRecv = ReadLine(szString, MAX_NMEA_LEN - 1);
            if (nRecv <= 0) {
              break;
            }
            if (strncmp(szString, szRef[Port.ReplaySync], 6) == 0) {
              const double ReadTime = NMEATimeSeconds(&szString[7]);
              if (ReadTime >= 0.) {
                FileTime = ReadTime;
              }
            }
          }
          WaitTime = REPLAY_FAST_FORWARD_WAIT_MS;
        } else if (LastFileTime >= 0.) {
          // All the sentences of the track are replayed, the rate only compress
          // the file time between two of them : a sentence is never skipped,
          // otherwise all calculations based on the time elapsed between two
          // samples (vario, averages, statistics, ...) would be wrong.
          double ElapsedTime = FileTime - LastFileTime;
          if (ElapsedTime < 0.) {
            ElapsedTime += SECONDS_PER_DAY;  // midnight rollover
          }
          if (ElapsedTime > 0.) {
            WaitTime = static_cast<unsigned>(std::min(
                ElapsedTime * 1000. / rate, double(REPLAY_MAX_WAIT_MS)));
          }
        }
        LastFileTime = FileTime;
      }
    }

    /*
     * Wait until the sentence is due. The timer is set to the due time instead
     * of "now", so that the time needed to read and parse the sentences is
     * compensated and the replay rate stays accurate during long replay.
     */
    const int Elapsed = Timer.IsDefined() ? std::max(0, Timer.Elapsed()) : 0;
    const int Remaining = static_cast<int>(WaitTime) - Elapsed;

    m_dwWaitTime = WaitTime;

    if (Remaining > 0) {
      Timer.UpdateWithOffset(Remaining);
      WaitForStop(Remaining);  // returns immediately if replay is stopped
    } else if (WaitTime > 0) {
      // the replay cannot keep up with the requested rate : restart the
      // reference instead of accumulating the delay
      Timer.Update();
    }

    if (nRecv > 0) {
      if (Port.RawByteData) {
        ProcessData(szString, nRecv);
      } else {
        devParseNMEA(GetPortIndex(), szString, &GPS_INFO);
      }
      AddStatTx(nRecv);
    }
  }

  return 0UL;
}
