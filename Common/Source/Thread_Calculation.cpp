/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
 */

#include "externs.h"
#include "Logger.h"
#include "Tracking/Tracking.h"
#include "FlightDataRec.h"
#include "Hardware/CPU.hpp"
#include "Calc/Vario.h"
#include "LKInterface.h"
#include "OS/Sleep.h"
#include <chrono>
#include <cstdint>

#ifndef ENABLE_OPENGL
extern bool OnFastPanning;
#endif

// PulseEvent is unreliable. But it does not matter anymore, since we should
// change approach for compatibility with unix.

void TriggerRedraws() {

#ifndef ENABLE_OPENGL
    if (MapWindow::IsDisplayRunning()) {
        // 121028 Do not set MapDirty when we are fast panning, otherwise we shall overpass the
        // timeout (700ms) there, resulting in messy refreshes.

        if (OnFastPanning) {
            MapWindow::RequestFastRefresh();
        } else {
            MapWindow::RefreshMap();
        }
    }
#else
    MapWindow::RefreshMap();
#endif
}

class CalculationThread final : public Thread {
public:
    CalculationThread() : Thread("Calculation") { }

    void Run() override {
        while (Wait()) {

#ifdef HAVE_CPU_FREQUENCY
            const ScopeLockCPU cpu;
#endif

            // Remember which sample was requested before copying it. If a
            // replay producer publishes a new sample while we are copying, the
            // new request is acknowledged by the next run only.
            const uint64_t request = WithLock(mtx, [&]() { return request_id; });

            // make local copy before editing...
            UpdateLocalFlightData();

            // This sample is now available in Local_NMEA : allow the replay
            // producer to publish the next one without overwriting flight data
            // that calculations still need.
            WithLock(mtx, [&]() { consumed_id = request; });
            cond.notify_all();

            bool needcalculationsslow = false;

            if (DoCalculations(&Local_NMEA, &Local_DERIVED)) {
                if (!INPAN) {
                    MapWindow::MapDirty = true;
                }
                needcalculationsslow = true;

                if (Local_DERIVED.Circling) {
                    MapWindow::mode.Fly(MapWindow::Mode::MODE_FLY_CIRCLING);
                }
                else if (Local_DERIVED.FinalGlide) {
                    MapWindow::mode.Fly(MapWindow::Mode::MODE_FLY_FINAL_GLIDE);
                }
                else {
                    MapWindow::mode.Fly(MapWindow::Mode::MODE_FLY_CRUISE);
                }
            }

            // values changed, so copy them back now: ONLY CALCULATED INFO
            // should be changed in DoCalculations, so we only need to write
            // that one back (otherwise we may write over new data)
            // Need to be Done before TriggerRedraw
            UpdateCalculatedFlightData();

            // This is activating another run for Thread Draw
            TriggerRedraws();

            if (needcalculationsslow || (SIMMODE && ReplayLogger::IsEnabled())) {
                DoCalculationsSlow(&Local_NMEA, &Local_DERIVED);
                needcalculationsslow = false;

                // CALCULATED_INFO need to copy back second time if data are updated by DoCalculationsSlow;
                UpdateCalculatedFlightData();
            }

            // update live tracker with new values
            // this is a nonblocking call, live tracker runs on different thread
            tracking::Update(Local_NMEA, Local_DERIVED);

            UpdateFlightDataRecorder(Local_NMEA, Local_DERIVED);
            CheckAltitudeAlarms(Local_NMEA, Local_DERIVED);

            ExternalDeviceSendTarget();
            SendDataToExternalDevice(Local_NMEA, Local_DERIVED);
        }
    }

    void SignalNewData() {
        WithLock(mtx, [&]() {
            new_data = true;
        });
        // There can be more than one waiter (calculation thread and replay
        // acknowledgment), so wake all of them.
        cond.notify_all();
    }

    /*
     * Publish new data and wait until the calculation thread has copied it.
     * Used by the replay producer to keep every sample available until it has
     * been consumed. Returns false if the wait is canceled.
     */
    bool PublishAndWait(const std::atomic<bool>& canceled) {
        std::unique_lock lock(mtx);

        if (!run) {
            return false;
        }

        const uint64_t request = ++request_id;
        new_data = true;
        cond.notify_all();

        while (consumed_id < request) {
            if (!run || canceled.load(std::memory_order_acquire)) {
                return false;
            }
            cond.wait_for(lock, std::chrono::milliseconds(5));
        }
        return true;
    }

    bool CheckLastRun(unsigned duration) {
      const std::lock_guard lock(mtx);
      return last_run.Check(duration);
    }

    void RequestStop() {
        WithLock(mtx, [&]() {
            run = false;
        });
        cond.notify_all();
    }

private:

    void UpdateLocalFlightData() {
        const std::lock_guard lock(CritSec_FlightData);
        FLARM_RefreshSlots(&GPS_INFO);
        Fanet_RefreshSlots(&GPS_INFO); //refresh slots of FANET
        Local_NMEA = GPS_INFO;
        Local_DERIVED = CALCULATED_INFO;
    }

    void UpdateCalculatedFlightData() {
        const std::lock_guard lock(CritSec_FlightData);
        CALCULATED_INFO = Local_DERIVED;
    }

    bool Wait() {
        std::unique_lock lock(mtx);

        /*
         * updated here to avoid useless locking overhead :
         *
         * after each calculation run, this method is called to wait for new
         * data so last_run is updated at the end of each run.
         */
        last_run.Update();

        cond.wait(lock, [&]() {
            return new_data || !run;
        });

        new_data = false;
        return run;
    }

    NMEA_INFO Local_NMEA;
    DERIVED_INFO Local_DERIVED;

    Mutex mtx;
    Cond cond;
    bool run = true;
    bool new_data = false;
    uint64_t request_id = 0;
    uint64_t consumed_id = 0;

    PeriodClock last_run;
};

CalculationThread _CalculationThread;

void CreateCalculationThread() {
    _CalculationThread.Start();
}

void StopThreadCalculation() {
    // Stop and Wait end of thread.
    _CalculationThread.RequestStop();
    _CalculationThread.Join();
}

void TriggerGPSUpdate() {
    _CalculationThread.SignalNewData();
}

bool TriggerReplayGPSUpdate(const std::atomic<bool>& canceled) {
    return _CalculationThread.PublishAndWait(canceled);
}

bool CheckLastCalculationRun(unsigned duration) {
  return _CalculationThread.CheckLastRun(duration);
}