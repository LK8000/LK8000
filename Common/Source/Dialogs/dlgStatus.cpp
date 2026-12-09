/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id: dlgStatus.cpp,v 1.1 2011/12/21 10:29:29 root Exp root $
*/


#include "externs.h"
#include "Waypointparser.h"
#include "Logger.h"
#include "LKProcess.h"
#include "Dialogs.h"
#include "WindowControls.h"
#include "Comm/device.h"
#include "dlgTools.h"
#include "Event/Event.h"
#include "resource.h"
#include "NavFunctions.h"
#include "Calc/Vario.h"
#include "Library/TimeFunctions.h"
#include "Baro.h"

extern BOOL extGPSCONNECT;

static WndForm *wf=NULL;
static bool multi_page = false;
static int status_page = 0;
static WndFrame *wStatus0=NULL;
static WndFrame *wStatus1=NULL;
static WndFrame *wStatus2=NULL;
static WndFrame *wStatus3=NULL;
static WndFrame *wStatus4=NULL;
static WndFrame *wStatus5=NULL;

#define NUMPAGES 6

static void NextPage(int Step){
  status_page += Step;
  if (status_page>=NUMPAGES) { status_page=0; }
  if (status_page<0) { status_page=NUMPAGES-1; }
  switch(status_page) {
  case 0:
	// LKTOKEN  _@M661_ = "Status: Aircraft"
    wf->SetCaption(MsgToken<661>());
    break;
  case 1:
    if (SIMMODE) {
	TCHAR sysmode[100];
	lk::snprintf(sysmode,_T("%s (%s)"),MsgToken<664>(),MsgToken<1211>() );
	wf->SetCaption(sysmode);
    } else {
	// LKTOKEN  _@M664_ = "Status: System"
	wf->SetCaption(MsgToken<664>());
#if FLARMDEADLOCK
  for(const auto& dev : DeviceList) {
    if(dev.nmeaParser.isFlarm) {
      devRequestFlarmVersion(&dev);
      break; // we have got first available Flarm device, ingore next device.
    }
  }
#endif
    }
    break;
  case 2:
	// LKTOKEN  _@M665_ = "Status: Task"
    wf->SetCaption(MsgToken<665>());
    break;
  case 3:
	// LKTOKEN  _@M663_ = "Status: Rules"
    wf->SetCaption(MsgToken<663>());
    break;
  case 4:
	// LKTOKEN  _@M666_ = "Status: Times"
    wf->SetCaption(MsgToken<666>());
    break;
  case 5:
	// LKTOKEN  _@M662_ = "Status: Ext.Device"
    wf->SetCaption(MsgToken<662>());
    break;
  }
  wStatus0->SetVisible(status_page == 0);
  wStatus1->SetVisible(status_page == 1);
  wStatus2->SetVisible(status_page == 2);
  wStatus3->SetVisible(status_page == 3);
  wStatus4->SetVisible(status_page == 4);
  wStatus5->SetVisible(status_page == 5);

}

static void OnCloseClicked(WndButton* pWnd) {
  if(pWnd) {
    WndForm * pForm = pWnd->GetParentWndForm();
    if(pForm) {
      pForm->SetModalResult(mrOK);
    }
  }
}

static bool FormKeyDown(WndForm* pWnd, unsigned KeyCode) {
    Window * pBtn = NULL;

    switch (KeyCode & 0xffff) {
        case KEY_LEFT:
        case '6':
            pBtn = pWnd->FindByName(TEXT("cmdPrev"));
            NextPage(-1);
            break;
        case KEY_RIGHT:
        case '7':
            pBtn = pWnd->FindByName(TEXT("cmdNext"));
            NextPage(+1);
            break;;
    }
    if (pBtn) {
        pBtn->SetFocus();
        return true;
    }

    return false;
}

static void OnNextClicked(WndButton* pWnd) {
    NextPage(+1);
}

static void OnPrevClicked(WndButton* pWnd) {
    NextPage(-1);
}


static CallBackTableEntry_t CallBackTable[]={
  CallbackEntry(OnNextClicked),
  CallbackEntry(OnPrevClicked),
  EndCallbackEntry()
};

static bool first = true;

static void UpdateValuesSystem() {

  static int extGPSCONNECT_last = extGPSCONNECT;
  static bool NAVWarning_last = GPS_INFO.NAVWarning;
  static int SatellitesUsed_last = GPS_INFO.SatellitesUsed;
  static int VarioAvailable_last = VarioAvailable(GPS_INFO);
  static int FLARM_Available_last = GPS_INFO.FLARM_Available;
  static bool LoggerActive_last = LoggerActive;
  static bool DeclaredToDevice_last = DeclaredToDevice;
  static double SupplyBatteryVoltage_last = GPS_INFO.SupplyBatteryVoltage;
  static int PDABatteryPercent_last = PDABatteryPercent;
  static int batterybank_last = GPS_INFO.ExtBatt_Bank;
  static double extbatt1_voltage = GPS_INFO.ExtBatt1_Voltage;
  static double extbatt2_voltage = GPS_INFO.ExtBatt2_Voltage;

  //static double FLARM_HW_Version = GPS_INFO.FLARM_HW_Version;
  //static double FLARM_SW_Version = GPS_INFO.FLARM_SW_Version;


  if (first ||
      (extGPSCONNECT_last != extGPSCONNECT) ||
      (NAVWarning_last != GPS_INFO.NAVWarning) ||
      (SatellitesUsed_last != GPS_INFO.SatellitesUsed) ||
      (VarioAvailable_last != VarioAvailable(GPS_INFO)) ||
      (FLARM_Available_last != GPS_INFO.FLARM_Available) ||
      (LoggerActive_last != LoggerActive) ||
      (DeclaredToDevice_last != DeclaredToDevice) ||
      (SupplyBatteryVoltage_last != GPS_INFO.SupplyBatteryVoltage) ||
      (batterybank_last != GPS_INFO.ExtBatt_Bank) ||
      (extbatt1_voltage != GPS_INFO.ExtBatt1_Voltage) ||
      (extbatt2_voltage != GPS_INFO.ExtBatt2_Voltage) ||
      // (FLARM_HW_Version != GPS_INFO.FLARM_HW_Version) ||
      // (FLARM_SW_Version != GPS_INFO.FLARM_SW_Version) ||
      (PDABatteryPercent_last != PDABatteryPercent)) {
    first = false;

    extGPSCONNECT_last = extGPSCONNECT;
    NAVWarning_last = GPS_INFO.NAVWarning;
    SatellitesUsed_last = GPS_INFO.SatellitesUsed;
    VarioAvailable_last = VarioAvailable(GPS_INFO);
    FLARM_Available_last = GPS_INFO.FLARM_Available;
    LoggerActive_last = LoggerActive;
    DeclaredToDevice_last = DeclaredToDevice;
    SupplyBatteryVoltage_last = GPS_INFO.SupplyBatteryVoltage;
    PDABatteryPercent_last = PDABatteryPercent;
    batterybank_last = GPS_INFO.ExtBatt_Bank;
    extbatt1_voltage = GPS_INFO.ExtBatt1_Voltage;
    extbatt2_voltage = GPS_INFO.ExtBatt2_Voltage;
    // FLARM_HW_Version = GPS_INFO.FLARM_HW_Version;
    // FLARM_SW_Version = GPS_INFO.FLARM_SW_Version;
  } else {
    return;
  }

  TCHAR Temp[80];
  TCHAR Temp2[80];

  WndProperty* wp;
  wp = wf->FindByName<WndProperty>(TEXT("prpGPS"));
  if (wp) {
    if (extGPSCONNECT) {
      if (GPS_INFO.NAVWarning) {
	// LKTOKEN  _@M303_ = "Fix invalid"
        wp->SetText(MsgToken<303>());
      } else {
        if (GPS_INFO.SatellitesUsed==0) {
	// LKTOKEN  _@M471_ = "No fix"
          wp->SetText(MsgToken<471>());
        } else {
	// LKTOKEN  _@M31_ = "3D fix"
          wp->SetText(MsgToken<31>());
        }
      }
      wp->RefreshDisplay();

      wp = wf->FindByName<WndProperty>(TEXT("prpNumSat"));
      if (wp) {
        if (GPS_INFO.SatellitesUsed >= 0) {  // known numer of sats
          lk::snprintf(Temp,TEXT("%d"),GPS_INFO.SatellitesUsed);
        } else { // valid but unknown number of sats
          lk::strcpy(Temp,TEXT(">3"));
        }
        for(const auto& dev : DeviceList) {
          if(dev.nmeaParser.activeGPS) {
            TCHAR* text = Temp + _tcslen(Temp);
            TCHAR* text_end = std::end(Temp);

            lk::snprintf(text, std::distance(text, text_end), _T("  (Dev:%c)"), _T('A')+dev.PortNumber);
            break; // we have got the first active port.
          }
        }
        wp->SetText(Temp);
        wp->RefreshDisplay();
      }
    } else {
	// LKTOKEN  _@M240_ = "Disconnected"
      wp->SetText(MsgToken<240>());
      wp->RefreshDisplay();
    }
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpVario"));
  if (wp) {
    const DeviceDescriptor_t* dev = getVarioDevice(GPS_INFO);
    if(dev) {
      const TCHAR* devName = dev->Name;
#ifdef DEVICE_SERIAL
      if(dev->HardwareId > 0) {
        lk::snprintf(Temp,TEXT("%s (%i)"),dev->Name, dev->HardwareId);
        devName = Temp;
      }
#endif
      wp->SetText(devName);
    } else {
      // LKTOKEN  _@M240_ = "Disconnected"
      wp->SetText(MsgToken<240>());
    }
    wp->RefreshDisplay();
  }

  if (wp) {
    wp = wf->FindByName<WndProperty>(TEXT("prpFLARM"));
    if (GPS_INFO.FLARM_Available) {
	// LKTOKEN  _@M199_ = "Connected"

#if FLARMDEADLOCK
      if(FLARM_SW_Version > 0.0)
      {
    //	StartupStore(_T("STATUS: Flarm Version: %4.2f/%4.2f\n"),FLARM_SW_Version, FLARM_HW_Version);
		lk::snprintf(Temp,TEXT("OK (%4.2f/%4.2f) "),FLARM_SW_Version, FLARM_HW_Version);
	wp->SetText(Temp);
      }
      else
#endif
        wp->SetText(MsgToken<199>());
    } else {
	// LKTOKEN  _@M240_ = "Disconnected"
      wp->SetText(MsgToken<240>());
    }
    wp->RefreshDisplay();
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpLogger"));
  if (wp) {
    if (LoggerGActive()) {
      if (LoggerActive) {
	// LKTOKEN  _@M494_ = "ON (G)"
        wp->SetText(MsgToken<494>());
      } else {
	// LKTOKEN  _@M489_ = "OFF (G)"
        wp->SetText(MsgToken<489>());
      }
    }
    else { // no G Record
      if (LoggerActive) {
	// LKTOKEN  _@M495_ = "ON (no G)"
        wp->SetText(MsgToken<495>());
      } else {
	// LKTOKEN  _@M490_ = "OFF (no G)"
        wp->SetText(MsgToken<490>());
      }
    }
    wp->RefreshDisplay();
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpDeclared"));
  if (wp) {
    if (DeclaredToDevice) {
	// LKTOKEN  _@M827_ = "Yes"
      wp->SetText(MsgToken<827>());
    } else {
      wp->SetText(MsgToken<890>()); // No
    }
    wp->RefreshDisplay();
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpVersion"));
  if (wp) {
      TCHAR softversion[100];
#ifndef LKCOMPETITION
      lk::snprintf(softversion,_T("%s.%s"),_T(LKVERSION), _T(LKRELEASE));
#else
      lk::snprintf(softversion,_T("%s.%s Competition"),_T(LKVERSION), _T(LKRELEASE));
#endif
      wp->SetText(softversion);
      wp->RefreshDisplay();
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpBattBank"));
  if (wp) {
    lk::snprintf(Temp,TEXT("%d"),GPS_INFO.ExtBatt_Bank);
    wp->SetText(Temp);
    wp->RefreshDisplay();
  }
  wp = wf->FindByName<WndProperty>(TEXT("prpBatt1Volt"));
  if (wp) {
	if (GPS_INFO.ExtBatt1_Voltage>=1000)
		lk::snprintf(Temp,TEXT("%.0f%%"),GPS_INFO.ExtBatt1_Voltage-1000);
	else
		lk::snprintf(Temp,TEXT("%.2f V"),GPS_INFO.ExtBatt1_Voltage);
    wp->SetText(Temp);
    wp->RefreshDisplay();
  }
  wp = wf->FindByName<WndProperty>(TEXT("prpBatt2Volt"));
  if (wp) {
	if (GPS_INFO.ExtBatt2_Voltage>=1000)
		lk::snprintf(Temp,TEXT("%.0f%%"),GPS_INFO.ExtBatt2_Voltage-1000);
	else
		lk::snprintf(Temp,TEXT("%.2f V"),GPS_INFO.ExtBatt2_Voltage);
    wp->SetText(Temp);
    wp->RefreshDisplay();
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpBattery"));
  if (wp) {
    lk::strcpy(Temp,TEXT("\0"));
    if (HaveBatteryInfo) {
        lk::snprintf(Temp2,TEXT("%d%% "), PDABatteryPercent);
        _tcscat(Temp, Temp2);
    }
    if (GPS_INFO.SupplyBatteryVoltage == 0) {
      lk::strcpy(Temp2,TEXT("\0"));
    } else {
      lk::snprintf(Temp2,TEXT("%.1f V"),GPS_INFO.SupplyBatteryVoltage);
    }
    _tcscat(Temp, Temp2);

    wp->SetText(Temp);
    wp->RefreshDisplay();
  }
}


static void UpdateValuesTimes(void) {
  TCHAR Temp[1000];

  WndProperty* wp = wf->FindByName<WndProperty>(TEXT("prpSunset"));
  if (wp) {
    const unsigned sunset_time = DoSunEphemeris(GPS_INFO.Longitude, GPS_INFO.Latitude);
    Units::TimeToText(Temp, sunset_time);
    wp->SetText(Temp);
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpLocalTime"));
  if (wp) {
    Units::TimeToText(Temp, LocalTime());
    wp->SetText(Temp);
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpTakeoffTime"));
  if (wp) {
    if (CALCULATED_INFO.FlightTime>0) {
      Units::TimeToText(Temp, LocalTime(CALCULATED_INFO.TakeOffTime));
      wp->SetText(Temp);
    } else {
      wp->SetText(TEXT(""));
    }
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpLandingTime"));
  if (wp) {
    if (!CALCULATED_INFO.Flying) {
      Units::TimeToText(Temp, LocalTime(CALCULATED_INFO.TakeOffTime + CALCULATED_INFO.FlightTime));
      wp->SetText(Temp);
    } else {
      wp->SetText(TEXT(""));
    }
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpFlightTime"));
  if (wp) {
    if (CALCULATED_INFO.FlightTime > 0){
      Units::TimeToText(Temp, (int)CALCULATED_INFO.FlightTime);
      wp->SetText(Temp);
    } else {
      wp->SetText(TEXT(""));
    }
  }

}

static int nearest_waypoint= -1;


static void UpdateValuesFlight(void) {
  WndProperty *wp;
  TCHAR Temp[1000];
  double bearing;
  double distance;
  TCHAR sCoordinate[33]={0};
  TCHAR sBaroDevice[33]={0};

  Units::CoordinateToString(GPS_INFO.Longitude, GPS_INFO.Latitude, sCoordinate);

  wp = wf->FindByName<WndProperty>(TEXT("prpCoordinate"));
  if(wp) {
	  wp->SetText(sCoordinate);
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpAltitude"));
  if (wp) {

    lk::strcpy(sBaroDevice, TEXT("GPS"));
    if(EnableNavBaroAltitude)
    {
      if (BaroAltitudeAvailable(GPS_INFO)) {
        lk::strcpy(sBaroDevice, DeviceList[GPS_INFO.BaroAltitude.index()].Name);
      }
    }
    lk::snprintf(Temp, _T("%.0f%s (%s)"),
                    Units::ToAltitude(CALCULATED_INFO.NavAltitude),
                    Units::GetAltitudeName(),
                    sBaroDevice);
    wp->SetText(Temp);
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpMaxHeightGain"));
  if (wp) {
    lk::snprintf(Temp, TEXT("%.0f %s"),
              Units::ToAltitude(CALCULATED_INFO.MaxHeightGain),
              Units::GetAltitudeName());
    wp->SetText(Temp);
  }

  if (nearest_waypoint>=0) {

    DistanceBearing(GPS_INFO.Latitude,
                    GPS_INFO.Longitude,
                    WayPointList[nearest_waypoint].Latitude,
                    WayPointList[nearest_waypoint].Longitude,
                    &distance,
                    &bearing);

    wp = wf->FindByName<WndProperty>(TEXT("prpNear"));
    if (wp) {
      wp->SetText(WayPointList[nearest_waypoint].Name);
    }

    wp = wf->FindByName<WndProperty>(TEXT("prpBearing"));
    if (wp) {
      lk::snprintf(Temp, _T("%d°"), iround(bearing));
      wp->SetText(Temp);
    }

    wp = wf->FindByName<WndProperty>(TEXT("prpDistance"));
    if (wp) {
      TCHAR DistanceText[MAX_PATH];
      Units::FormatDistance(distance,DistanceText, 10);
      wp->SetText(DistanceText);
    }

  } else {
    wp = wf->FindByName<WndProperty>(TEXT("prpNear"));
    if (wp) {
      wp->SetText(TEXT("-"));
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpBearing"));
    if (wp) {
      wp->SetText(TEXT("-"));
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpDistance"));
    if (wp) {
      wp->SetText(TEXT("-"));
    }
  }

}


static void UpdateValuesRules(void) {
  WndProperty *wp;
  TCHAR Temp[80];

  wp = wf->FindByName<WndProperty>(TEXT("prpValidStart"));
  if (wp) {
    if (CALCULATED_INFO.ValidStart) {
	// LKTOKEN  _@M677_ = "TRUE"
      wp->SetText(MsgToken<677>());
    } else {
	// LKTOKEN  _@M278_ = "FALSE"
      wp->SetText(MsgToken<278>());
    }
  }
  wp = wf->FindByName<WndProperty>(TEXT("prpValidFinish"));
  if (wp) {
    if (CALCULATED_INFO.ValidFinish) {
	// LKTOKEN  _@M677_ = "TRUE"
      wp->SetText(MsgToken<677>());
    } else {
	// LKTOKEN  _@M278_ = "FALSE"
      wp->SetText(MsgToken<278>());
    }
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpStartTime"));
  if (wp) {
    if (CALCULATED_INFO.TaskStartTime>0) {
      Units::TimeToText(Temp, LocalTime(CALCULATED_INFO.TaskStartTime));
      wp->SetText(Temp);
    } else {
      wp->SetText(TEXT(""));
    }
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpStartSpeed"));
  if (wp) {
    if (CALCULATED_INFO.TaskStartTime>0) {
      lk::snprintf(Temp, TEXT("%.0f %s"),
                Units::ToTaskSpeed(CALCULATED_INFO.TaskStartSpeed),
                Units::GetTaskSpeedName());
      wp->SetText(Temp);
    } else {
      wp->SetText(TEXT(""));
    }
  }
  // StartMaxHeight, StartMaxSpeed;

  //  double start_h;
  LockTaskData();

  wp = wf->FindByName<WndProperty>(TEXT("prpStartPoint"));

  if (ValidTaskPoint(0)) {
    //    start_h = WayPointList[Task[0].Index].Altitude;
    if (wp) {
      wp->SetText(WayPointList[Task[0].Index].Name);
    }
  } else {
    //    start_h = 0;
    if (wp) {
      wp->SetText(TEXT(""));
    }
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpStartHeight"));
  if (wp) {
    if (CALCULATED_INFO.TaskStartTime>0) {
      lk::snprintf(Temp, TEXT("%.0f %s"),
                Units::ToAltitude(CALCULATED_INFO.TaskStartAltitude),
                Units::GetAltitudeName());
      wp->SetText(Temp);
    } else {
      wp->SetText(TEXT(""));
    }
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpFinishAlt"));
  if (wp) {
    double finish_min = FAIFinishHeight(&GPS_INFO, &CALCULATED_INFO, -1);
    lk::snprintf(Temp, TEXT("%.0f %s"),
              Units::ToAltitude(finish_min),
              Units::GetAltitudeName());
    wp->SetText(Temp);
  }

  UnlockTaskData();
}


static void UpdateValuesTask(void) {
  WndProperty *wp;
  TCHAR Temp[80];

  wp = wf->FindByName<WndProperty>(TEXT("prpTaskTime"));
  Units::TimeToText(Temp, (int)AATTaskLength*60);
  if (wp) {
    if (!UseAATTarget()) {
      wp->SetVisible(false);
    } else {
      wp->SetText(Temp);
    }
  }

  double EstimatedTaskTime = CALCULATED_INFO.TaskTimeToGo;
  if (CALCULATED_INFO.TaskStartTime>0.0) {
    EstimatedTaskTime += GPS_INFO.Time-CALCULATED_INFO.TaskStartTime;
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpETETime"));
  if (wp) {
    Units::TimeToText(Temp, EstimatedTaskTime);
    wp->SetText(Temp);
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpRemainingTime"));
  if (wp) {
    if (IsValidTaskTimeToGo(CALCULATED_INFO)) {
      Units::TimeToText(Temp, CALCULATED_INFO.TaskTimeToGo);
    } else {
      lk::strcpy(Temp, _T("--:--"));
    }
    wp->SetText(Temp);
  }

  double TaskDistance =
      CALCULATED_INFO.TaskDistanceToGo + CALCULATED_INFO.TaskDistanceCovered;

  if (CALCULATED_INFO.ValidFinish) {
    // completed task : use the distance saved at finish time, so that moving
    // after the finish line doesn't change the completed distance.
    TaskDistance = TaskDistanceAtFinish;
  } else if (gTaskType == task_type_t::AAT) {
    // AAT rules : total task distance is computed to the finish waypoint
    // center, while the remaining distance keeps using the finish border.
    LockTaskData();
    TaskDistance = GetTaskDistanceToGoToFinishCenter(GetCurrentPosition(GPS_INFO)) +
                   CALCULATED_INFO.TaskDistanceCovered;
    UnlockTaskData();
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpTaskDistance"));
  if (wp) {
    lk::snprintf(Temp, TEXT("%.0f %s"),
                Units::ToDistance(TaskDistance),
                Units::GetDistanceName());
    wp->SetText(Temp);
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpRemainingDistance"));
  if (wp) {
    lk::snprintf(Temp, TEXT("%.0f %s"),
                Units::ToDistance(CALCULATED_INFO.TaskDistanceToGo),
                Units::GetDistanceName());
    wp->SetText(Temp);
  }

  double EstimatedTaskSpeed = 0;
  if (EstimatedTaskTime > 0) {
    EstimatedTaskSpeed = TaskDistance / EstimatedTaskTime;
    // TODO bug: this fails for OLC
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpEstimatedSpeed"));
  if (wp) {
    lk::snprintf(Temp, TEXT("%.0f %s"),
              Units::ToTaskSpeed(EstimatedTaskSpeed),
              Units::GetTaskSpeedName());
    wp->SetText(Temp);
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpAverageSpeed"));
  if (wp) {
    lk::snprintf(Temp, TEXT("%.0f %s"),
              Units::ToTaskSpeed(CALCULATED_INFO.TaskSpeed),
              Units::GetTaskSpeedName());
    wp->SetText(Temp);
  }
}

static bool OnTimerNotify(WndForm* pWnd) {

    UpdateValuesSystem();
    UpdateValuesFlight();

    return true;
}


void dlgStatusShowModal(int start_page){

  if (start_page==-1) {
    multi_page = true;
    status_page = max(0,min(NUMPAGES-1,status_page));
  } else {
    status_page = start_page;
    multi_page = false;
  }

  first = true;

  wf = dlgLoadFromXML(CallBackTable, IDR_XML_STATUS);

  if (!wf) return;

  wf->SetKeyDownNotify(FormKeyDown);

  (wf->FindByName<WndButton>(TEXT("cmdClose")))->SetOnClickNotify(OnCloseClicked);

  wStatus0    = (wf->FindByName<WndFrame>(TEXT("frmStatusFlight")));
  wStatus1    = (wf->FindByName<WndFrame>(TEXT("frmStatusSystem")));
  wStatus2    = (wf->FindByName<WndFrame>(TEXT("frmStatusTask")));
  wStatus3    = (wf->FindByName<WndFrame>(TEXT("frmStatusRules")));
  wStatus4    = (wf->FindByName<WndFrame>(TEXT("frmStatusTimes")));
  wStatus5    = (wf->FindByName<WndFrame>(TEXT("frmStatusExtDevice")));

  //ASSERT(wStatus0!=NULL);
  //ASSERT(wStatus1!=NULL);
  //ASSERT(wStatus2!=NULL);
  //ASSERT(wStatus3!=NULL);
  //ASSERT(wStatus4!=NULL);
  //ASSERT(wStatus5!=NULL);

  wf->SetTimerNotify(1000, OnTimerNotify);

  if (!multi_page) {
    WndButton *wb;
    wb = (wf->FindByName<WndButton>(TEXT("cmdNext")));
    if (wb != NULL) {
      wb->SetVisible(false);
    }
    wb = (wf->FindByName<WndButton>(TEXT("cmdPrev")));
    if (wb != NULL) {
      wb->SetVisible(false);
    }
  }

  nearest_waypoint = FindNearestWayPoint(GPS_INFO.Longitude,
                                         GPS_INFO.Latitude,
                                         100000.0); // big range limit

  UpdateValuesSystem();
  UpdateValuesFlight();
  UpdateValuesTask();
  UpdateValuesRules();
  UpdateValuesTimes();

  NextPage(0); // just to turn proper pages on/off

  wf->ShowModal();

  delete wf;

  wf = NULL;

}
