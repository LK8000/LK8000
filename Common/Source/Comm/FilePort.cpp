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
  for (int i = 0; i < 6; ++i) {
    if (!_istdigit(StrTime[i])) {
      return -1;
    }
  }

  const int32_t Hour = (StrTime[0] - '0') * 10 + (StrTime[1] - '0');
  const int32_t Minute = (StrTime[2] - '0') * 10 + (StrTime[3] - '0');
  const int32_t Second = (StrTime[4] - '0') * 10 + (StrTime[5] - '0');

  if ((Hour > 23) || (Minute > 59) || (Second > 60)) {
    return -1;  // invalid time field
  }

  return Hour * 3600 + Minute * 60 + Second;
}


namespace {

// Above this replay rate the replay is only a "fast forward" which jumps over
// the sentences instead of replaying all of them.
constexpr int REPLAY_MAX_FULL_RATE = 10;

// Maximum duration to wait for the next sentence : a longer gap in the log is
// considered as a break without data, and is jumped over.
constexpr unsigned REPLAY_MAX_WAIT_MS = 10000;

// Wait between two replayed sentences in "fast forward" mode (5 Hz).
constexpr unsigned REPLAY_FAST_FORWARD_WAIT_MS = 200;

// Maximum number of lines read in one fast-forward step. This bounds the time
// spent in the scan so that a run of non-sync sentences cannot consume the
// whole log before the outer loop checks for a stop request.
constexpr int REPLAY_FAST_FORWARD_MAX_READS = 1000;

// Replay rate used when "0x" is selected : 0.1x, i.e. one file second every 10s
constexpr double REPLAY_MIN_RATE = 0.1;

constexpr double SECONDS_PER_DAY = 86400.;

// A backward step of the NMEA time is a midnight rollover only if it is at
// least this long, unless the log date tells otherwise. A shorter step back is
// a same-day backstep of the log.
constexpr double REPLAY_ROLLOVER_MIN_BACKSTEP = SECONDS_PER_DAY / 2.;

/*
 * Difference between two NMEA times of the log, taking a midnight rollover
 * into account.
 *
 * A backward step is a midnight rollover only when the log date ($GPRMC)
 * advanced, or, for the undated sentences ($GPGGA), when the step is nearly a
 * whole day. Otherwise this is a same-day backstep : the elapsed time is zero,
 * so that it is neither replayed as a whole day nor taken as the new pacing
 * reference.
 */
double ElapsedSeconds(double Time, double LastTime, int Date, int LastDate) {
  if (Time >= LastTime) {
    return Time - LastTime;
  }
  const bool Rollover = ((Date >= 0) && (LastDate >= 0))
                            ? (Date > LastDate)
                            : ((LastTime - Time) >= REPLAY_ROLLOVER_MIN_BACKSTEP);
  if (!Rollover) {
    return 0.;  // same-day backstep
  }
  return Time + SECONDS_PER_DAY - LastTime;
}

/*
 * Parse the date field of a $GPRMC sentence into a day number counted from
 * 1980-01-01, or return a negative value if the field is not a valid date.
 * Counting from an epoch before all the supported dates keeps every valid
 * date nonnegative, so a negative value always means an invalid date.
 */
int NMEADateDays(const char* StrDate) {
  for (int i = 0; i < 6; ++i) {
    if (!_istdigit(StrDate[i])) {
      return -1;
    }
  }

  const int Day = (StrDate[0] - '0') * 10 + (StrDate[1] - '0');
  const int Month = (StrDate[2] - '0') * 10 + (StrDate[3] - '0');
  const int YearDigits = (StrDate[4] - '0') * 10 + (StrDate[5] - '0');
  // The NMEA year number has only 2 digits : use the same pivot as the RMC
  // parser (see parse_rmc_date()), so that both read the same date.
  const int Year = YearDigits + ((YearDigits > 79) ? 1900 : 2000);

  if ((Day < 1) || (Day > 31) || (Month < 1) || (Month > 12)) {
    return -1;
  }

  /*
   * Day number since 1980-01-01, valid from 1980 to 2079 : every supported
   * date is nonnegative, so a negative value is reserved for invalid dates.
   * One leap day every four years is enough for this range (2000 is a leap
   * year, 2100 is out of the range). The leap days are counted from the epoch
   * year, and the leap day of the current year is added by the month
   * adjustment below.
   * The GPS week number rollover workaround of the RMC parser is not applied
   * here : only the difference between two dates of the same log is used.
   */
  static const int DaysToMonth[12] = {0,   31,  59,  90,  120, 151,
                                      181, 212, 243, 273, 304, 334};
  const int LeapDays = (Year - 1) / 4 - (1980 - 1) / 4;
  int Days = (Year - 1980) * 365 + LeapDays;
  Days += DaysToMonth[Month - 1];
  if ((Month > 2) && ((Year % 4) == 0)) {
    ++Days;
  }
  return Days + Day - 1;
}

/*
 * Day number (see NMEADateDays) of the date field of a $GPRMC sentence, or a
 * negative value when the sentence does not carry a valid date.
 */
int RMCDateDays(const char* SzString) {
  // $GPRMC,hhmmss.ss,A,llll.ll,a,yyyyy.yy,a,ddmmyy,... : the date is the
  // ninth comma separated field
  const char* p = SzString;
  for (int Field = 0; Field < 9; ++Field) {
    while ((*p != ',') && (*p != '\0')) {
      ++p;
    }
    if (*p != ',') {
      return -1;  // truncated sentence : no date field
    }
    ++p;
  }
  return NMEADateDays(p);
}

/*
 * Parse the NMEA time field "HHMMSS[.ss]" of a $GPRMC or $GPGGA sentence into
 * seconds since midnight, or return a negative value if this field is not a
 * valid time (empty field, garbage, ...).
 * The fractional part matters : some loggers record a time with a resolution
 * better than one second (10Hz devices for example).
 */
double NMEATimeSeconds(const char* StrTime) {
  const int32_t BaseSeconds = GGA_RMC_seconds(StrTime);
  if (BaseSeconds < 0) {
    return -1.;  // not a valid "HHMMSS" field
  }

  double Seconds = BaseSeconds;

  const char* p = StrTime + 6;
  if (*p == '.') {
    ++p;
    if (!_istdigit(*p)) {
      return -1.;  // a decimal point must be followed by at least one digit
    }
    double Scale = 0.1;
    for (; _istdigit(*p); ++p, Scale *= 0.1) {
      Seconds += (*p - '0') * Scale;
    }
  }

  // The field must end here, either directly after "HHMMSS" or after the
  // optional fractional part. Anything else (for example "...123junk") is
  // malformed and must not advance the replay clock.
  switch (*p) {
    case '\0':
    case ',':
    case '*':
    case '\r':
    case '\n':
      break;
    default:
      return -1.;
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

  // time (seconds since midnight) and date (day number, negative when the log
  // does not carry any date) of the last "sync" sentence read from file
  double LastFileTime = -1.;
  int LastFileDate = -1;

  bool opened = false;  // Call devOpen() once at startup
  while (!WaitForStop(0)) {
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
    } else if ((strncmp(szString, szRef[Port.ReplaySync], 6) == 0) &&
               (szString[6] == ',')) {
      double FileTime = NMEATimeSeconds(&szString[7]);
      if (FileTime >= 0.) {  // ignore sentences without a valid time
        // date of the sentence : the undated sentences ($GPGGA) have none
        const bool DatedSentence =
            (strncmp(szRef[Port.ReplaySync], "$GPRMC", 6) == 0);
        int FileDate = DatedSentence ? RMCDateDays(szString) : -1;
        if (rate > REPLAY_MAX_FULL_RATE) {
          // Above 10x the replay is only a "fast forward" to a given point of
          // the flight, so we jump over the sentences instead of replaying all
          // of them.
          const double JumpTime = (rate * REPLAY_FAST_FORWARD_WAIT_MS) / 1000.;

          // Keep the last valid sync sentence as a fallback. If the log ends
          // before the target time is reached, or if the scan stops on the
          // read cap, this sentence is still dispatched, so the outer loop can
          // check for a stop request and make progress through the file. This
          // also covers the case where the next valid timestamp is less than
          // one fast-forward step ahead.
          char szFallback[MAX_NMEA_LEN];
          int nFallback = nRecv;
          std::copy(szString, szString + nRecv + 1, szFallback);

          int Reads = 0;
          bool TargetReached = false;
          while ((LastFileTime >= 0.) &&
                 (ElapsedSeconds(FileTime, LastFileTime, FileDate, LastFileDate) <
                  JumpTime) &&
                 (Reads++ < REPLAY_FAST_FORWARD_MAX_READS)) {
            nRecv = ReadLine(szString, MAX_NMEA_LEN - 1);
            if (nRecv <= 0) {
              break;
            }
            if ((strncmp(szString, szRef[Port.ReplaySync], 6) == 0) &&
                (szString[6] == ',')) {
              const double ReadTime = NMEATimeSeconds(&szString[7]);
              if (ReadTime >= 0.) {
                FileTime = ReadTime;
                FileDate = DatedSentence ? RMCDateDays(szString) : -1;
                std::copy(szString, szString + nRecv + 1, szFallback);
                nFallback = nRecv;
                TargetReached =
                    (ElapsedSeconds(FileTime, LastFileTime, FileDate,
                                    LastFileDate) >= JumpTime);
              }
            }
          }

          if (!TargetReached) {
            // End of file or read cap before the target : replay the last
            // valid sync sentence instead of dropping it.
            std::copy(szFallback, szFallback + nFallback + 1, szString);
            nRecv = nFallback;
          }
          WaitTime = REPLAY_FAST_FORWARD_WAIT_MS;
        } else if (LastFileTime >= 0.) {
          // All the sentences of the track are replayed, the rate only compress
          // the file time between two of them : a sentence is never skipped,
          // otherwise all calculations based on the time elapsed between two
          // samples (vario, averages, statistics, ...) would be wrong.
          const double ElapsedTime =
              ElapsedSeconds(FileTime, LastFileTime, FileDate, LastFileDate);
          if (ElapsedTime > 0.) {
            WaitTime = static_cast<unsigned>(std::min(
                ElapsedTime * 1000. / rate, double(REPLAY_MAX_WAIT_MS)));
          } else {
            // Same-day backstep : it is not replayed as a whole day, and the
            // pacing reference is kept so that the following sentences are
            // paced from the time of the track.
            FileTime = LastFileTime;
            FileDate = LastFileDate;
          }
        }
        LastFileTime = FileTime;
        LastFileDate = FileDate;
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

    // nRecv is always positive here : end of file is handled above, and the
    // fast-forward scan restores the last valid sentence before leaving.
    if (Port.RawByteData) {
      ProcessData(szString, nRecv);
    } else {
      devParseNMEA(GetPortIndex(), szString, &GPS_INFO);
    }
    AddStatTx(nRecv);
  }

  return 0UL;
}
