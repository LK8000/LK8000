/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id: dlgWaypointEdit.cpp,v 1.1 2011/12/21 10:29:29 root Exp root $
*/

#include "externs.h"
#include "InputEvents.h"
#include "Waypointparser.h"
#include "Dialogs.h"
#include "dlgTools.h"
#include "WindowControls.h"
#include <cmath>
#include <iterator>
#include <functional>
#include "resource.h"
#include "LKStyle.h"
#include "utils/printf.h"
#include "Library/Utm.h"

using namespace std::placeholders;

namespace {

/** degrees and the five digits after the decimal point, as shown in the DD.ddddd fields */
struct decimal_degrees_t {
  int degrees;
  int decimals;
};

constexpr int DECIMALS_COUNT = 5;
constexpr int DECIMALS_UNIT = 100000;

decimal_degrees_t SplitDecimalDegrees(double value) {
  const long total = std::lround(std::fabs(value) * DECIMALS_UNIT);
  return {static_cast<int>(total / DECIMALS_UNIT), static_cast<int>(total % DECIMALS_UNIT)};
}

double JoinDecimalDegrees(const decimal_degrees_t& value) {
  return value.degrees + value.decimals / static_cast<double>(DECIMALS_UNIT);
}

// from the coordinate itself: degrees, minutes and seconds are rounded to whole seconds
void SetDecimalDegrees(WndForm* wf, const TCHAR* degrees_name, const TCHAR* decimals_name, double value) {
  const decimal_degrees_t split = SplitDecimalDegrees(value);

  auto wp = wf->FindByName<WndProperty>(degrees_name);
  if (wp) {
    wp->GetDataField()->SetAsFloat(split.degrees);
    wp->RefreshDisplay();
  }
  wp = wf->FindByName<WndProperty>(decimals_name);
  if (wp) {
    auto field = dynamic_cast<DataFieldFloat*>(wp->GetDataField());
    if (field) {
      field->SetInputLength(DECIMALS_COUNT);
    }
    wp->GetDataField()->SetAsFloat(split.decimals);
    wp->RefreshDisplay();
  }
}

}  // namespace

static WAYPOINT *global_wpt=NULL;

static void UpdateButtons(WndForm* pForm) {
  TCHAR text[MAX_PATH];

  WindowControl* wndName = pForm->FindByName(TEXT("cmdName"));
  if (wndName) {
    if (_tcslen(global_wpt->Name)<=0) {
      // LKTOKEN  _@M451_ = "Name"
      // LKTOKEN  _@M7_ = "(blank)"
      lk::snprintf(text,TEXT("%s: %s"), MsgToken<451>(), MsgToken<7>());
    } else {
      // LKTOKEN  _@M451_ = "Name"
      lk::snprintf(text,TEXT("%s: %s"), MsgToken<451>(), global_wpt->Name);
    }
    wndName->SetCaption(text);
  }


  WindowControl* wndComment = pForm->FindByName(TEXT("cmdComment"));
  if (wndComment) {
    if (global_wpt->Comment.empty()) {
      // LKTOKEN  _@M190_ = "Comment"
      // LKTOKEN  _@M7_ = "(blank)"
      lk::snprintf(text,TEXT("%s: %s"), MsgToken<190>(), MsgToken<7>());
    } else {
      // LKTOKEN  _@M190_ = "Comment"
      lk::snprintf(text, _T("%s: %s"), MsgToken<190>(), global_wpt->Comment.c_str());
    }
    wndComment->SetCaption(text);
  }
}

static void OnNameClicked(WndButton* pWnd) {
  dlgTextEntryShowModal(global_wpt->Name, NAME_SIZE);
  if(pWnd) {
    UpdateButtons(pWnd->GetParentWndForm());
  }
}

static void OnCommentClicked(WndButton* pWnd) {
	//@ 101219
	TCHAR comment[COMMENT_SIZE*2];
	lk::strcpy(comment, global_wpt->Comment.c_str());
	dlgTextEntryShowModal(comment, COMMENT_SIZE);
	SetWaypointComment(*global_wpt, comment);

  if(pWnd) {
    UpdateButtons(pWnd->GetParentWndForm());
  }
}


static void SetUnits(WndForm* wf) {
  WndProperty* wp;
  switch (Units::GetCoordinateFormat()) {
  case cfDDMMSS: // ("DDMMSS");
  case cfDDMMSSss: // ("DDMMSS.ss");
    wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeDDDD"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeDDDD"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLongitudemmm"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLatitudemmm"));
    if (wp) {
      wp->SetVisible(false);
    }
    break;
  case cfDDMMmmm: // ("DDMM.mmm");
    wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeDDDD"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeDDDD"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeS"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeS"));
    if (wp) {
      wp->SetVisible(false);
    }
    break;
  case cfDDdddd: // ("DD.ddddd");
    wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeM"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeM"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeS"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeS"));
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLongitudemmm"));
    // hide this field for DD.dddd format
    if (wp) {
      wp->SetVisible(false);
    }
    wp = wf->FindByName<WndProperty>(TEXT("prpLatitudemmm"));
    if (wp) {
      wp->SetVisible(false);
    }
    break;
  case cfUTM: // UTM (" 32T 123456 1234567 ")
    break;
  }

  if(Units::GetCoordinateFormat() == cfDDMMSSss) {
    // change DisplayFormat, EditFormat and Step of DataField for allow imput of desimal seconds
    for(const auto name : { TEXT("prpLongitudeS"), TEXT("prpLatitudeS") } ) {
      wp = wf->FindByName<WndProperty>(name);
      if (wp) {
        DataField* pDataField = wp->GetDataField();
        if(pDataField) {
            pDataField->SetDisplayFormat(TEXT("%.02fs"));
            pDataField->SetEditFormat(TEXT("%.02fs"));
            pDataField->SetStep(0.01);
        }
      }
    }
  } else {
      /* no need to handle other case, because Unit can't be modified whenthis dialog is open
       * default value are right for all other case.
       */
  }
}
static const TCHAR* cYZone[] = {
		TEXT("C"),TEXT("D"),TEXT("E"),TEXT("F"),
		TEXT("G"),TEXT("H"),TEXT("J"),TEXT("K"),
		TEXT("L"),TEXT("M"),TEXT("N"),TEXT("P"),
		TEXT("Q"),TEXT("R"),TEXT("S"),TEXT("T"),
		TEXT("U"),TEXT("V"),TEXT("W"),TEXT("X")
};

char enumToYZone(int i){
	static const char cArray[] = "CDEFGHJKLMNPQRSTUVWX";
	return cArray[i];
}

int YZoneToenum(char c){
	static const char cArray[] = "CDEFGHJKLMNPQRSTUVWX";

	return std::distance(std::begin(cArray), std::find(std::begin(cArray), std::end(cArray), c));
}


static void SetValues(WndForm* wf) {
  WndProperty* wp;
  if(Units::GetCoordinateFormat()==cfUTM) {
	  int utmXZone;
	  char utmYZone;
	  double easting, northing;

      LatLonToUtmWGS84(utmXZone, utmYZone, easting, northing, global_wpt->Latitude, global_wpt->Longitude );

      wp = wf->FindByName<WndProperty>(TEXT("prpUTMzoneX"));
      if (wp) {
	wp->GetDataField()->SetAsInteger(utmXZone);
		wp->RefreshDisplay();
      }
      wp = wf->FindByName<WndProperty>(TEXT("prpUTMzoneY"));
      if (wp) {
	  DataField* dfe = wp->GetDataField();
	  if(dfe){
		  std::for_each(std::begin(cYZone), std::end(cYZone), std::bind(&DataField::addEnumText, dfe, _1, nullptr));
		  dfe->Set(YZoneToenum(utmYZone));
	  }
	  wp->RefreshDisplay();
      }
      wp = wf->FindByName<WndProperty>(TEXT("prpUTMeast"));
      if (wp) {
	  wp->GetDataField()->SetAsFloat(easting);
	  wp->RefreshDisplay();
      }
      wp = wf->FindByName<WndProperty>(TEXT("prpUTMnorth"));
      if (wp) {
	  wp->GetDataField()->SetAsFloat(northing);
	  wp->RefreshDisplay();
      }
  } else {
	  bool sign;
	  int dd,mm,ss;


	  Units::LongitudeToDMS(global_wpt->Longitude,
				&dd, &mm, &ss, &sign);

	   wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeSign"));
	  if (wp) {
		DataField* dfe = wp->GetDataField();
		dfe->addEnumText((TEXT("W")));
		dfe->addEnumText((TEXT("E")));
		dfe->Set(sign);
		wp->RefreshDisplay();
	  }
	  wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeD"));
	  if (wp) {
		wp->GetDataField()->SetAsFloat(dd);
		wp->RefreshDisplay();
	  }

	  switch (Units::GetCoordinateFormat()) {
	  case cfDDMMSS: // ("DDMMSS");
	  case cfDDMMSSss: // ("DDMMSS.ss");
		wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeM"));
		if (wp) {
		  wp->GetDataField()->SetAsFloat(mm);
		  wp->RefreshDisplay();
		}
		wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeS"));
		if (wp) {
		  wp->GetDataField()->SetAsFloat(ss);
		  wp->RefreshDisplay();
		}
		break;
	  case cfDDMMmmm: // ("DDMM.mmm");
		wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeM"));
		if (wp) {
		  wp->GetDataField()->SetAsFloat(mm);
		  wp->RefreshDisplay();
		}
		wp = wf->FindByName<WndProperty>(TEXT("prpLongitudemmm"));
		if (wp) {
		  wp->GetDataField()->SetAsFloat(1000.0*ss/60.0);
		  wp->RefreshDisplay();
		}
		break;
	  case cfDDdddd: // ("DD.ddddd");
		SetDecimalDegrees(wf, TEXT("prpLongitudeD"), TEXT("prpLongitudeDDDD"), global_wpt->Longitude);
		break;
	  case cfUTM:
		  break;
	  }

	  Units::LatitudeToDMS(global_wpt->Latitude,
				   &dd, &mm, &ss, &sign);

	  wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeSign"));
	  if (wp) {
		DataField* dfe = wp->GetDataField();
		dfe->addEnumText((TEXT("S")));
		dfe->addEnumText((TEXT("N")));
		dfe->Set(sign);
		wp->RefreshDisplay();
	  }
	  wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeD"));
	  if (wp) {
		wp->GetDataField()->SetAsFloat(dd);
		wp->RefreshDisplay();
	  }

	  switch (Units::GetCoordinateFormat()) {
	  case cfDDMMSS: // ("DDMMSS");
	  case cfDDMMSSss: // ("DDMMSS.ss");
		wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeM"));
		if (wp) {
		  wp->GetDataField()->SetAsFloat(mm);
		  wp->RefreshDisplay();
		}
		wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeS"));
		if (wp) {
		  wp->GetDataField()->SetAsFloat(ss);
		  wp->RefreshDisplay();
		}
		break;
	  case cfDDMMmmm: // ("DDMM.mmm");
		wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeM"));
		if (wp) {
		  wp->GetDataField()->SetAsFloat(mm);
		  wp->RefreshDisplay();
		}
		wp = wf->FindByName<WndProperty>(TEXT("prpLatitudemmm"));
		if (wp) {
		  wp->GetDataField()->SetAsFloat(1000.0*ss/60.0);
		  wp->RefreshDisplay();
		}
		break;
	  case cfDDdddd: // ("DD.ddddd");
		SetDecimalDegrees(wf, TEXT("prpLatitudeD"), TEXT("prpLatitudeDDDD"), global_wpt->Latitude);
		break;
	  case cfUTM:
		break;
	  }
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpAltitude"));
  if (wp) {
    wp->GetDataField()->SetAsFloat(iround(Units::ToAltitude(global_wpt->Altitude)));
    wp->GetDataField()->SetUnits(Units::GetAltitudeName());
    wp->RefreshDisplay();
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpFlags"));
  if (wp) {
    DataField* dfe = wp->GetDataField();
	// LKTOKEN _@M1226_ "Turnpoint"
    dfe->addEnumText(MsgToken<1226>());
	// LKTOKEN _@M1224_ "Airport"
    dfe->addEnumText(MsgToken<1224>());
	// LKTOKEN _@M1225_ "Landable"
    dfe->addEnumText(MsgToken<1225>());
    dfe->Set(0);
    if ((global_wpt->Flags & LANDPOINT)==LANDPOINT) {
      dfe->Set(2);
    }
    if ((global_wpt->Flags & AIRPORT)==AIRPORT) {
      dfe->Set(1);
    }

    wp->RefreshDisplay();
  }
}


static void GetValues(WndForm* wf) {
  WndProperty* wp;
  double num=0, mm = 0, ss = 0; // mm,ss are numerators (division) so don't want to lose decimals

  if(Units::GetCoordinateFormat()==cfUTM) {
	  int utmXZone=0;
	  char utmYZone='\0';;
	  double easting=0, northing=0;

      wp = wf->FindByName<WndProperty>(TEXT("prpUTMzoneX"));
      if (wp) {
	utmXZone = wp->GetDataField()->GetAsInteger();
      }
      wp = wf->FindByName<WndProperty>(TEXT("prpUTMzoneY"));
      if (wp) {
	  DataField* dfe = wp->GetDataField();
	  if(dfe){
		  utmYZone = enumToYZone(dfe->GetAsInteger());
	  }
      }
      wp = wf->FindByName<WndProperty>(TEXT("prpUTMeast"));
      if (wp) {
	  easting = wp->GetDataField()->GetAsFloat();
      }
      wp = wf->FindByName<WndProperty>(TEXT("prpUTMnorth"));
      if (wp) {
	  northing = wp->GetDataField()->GetAsFloat();
      }
      UtmToLatLonWGS84(utmXZone, utmYZone, easting, northing, global_wpt->Latitude, global_wpt->Longitude );

  } else {
	  bool sign = false;
	  int dd = 0;

	  wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeSign"));
	  if (wp) {
		sign = (wp->GetDataField()->GetAsInteger()==1);
	  }
	  wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeD"));
	  if (wp) {
		dd = wp->GetDataField()->GetAsInteger();
	  }

	  switch (Units::GetCoordinateFormat()) {
	  case cfDDMMSS: // ("DDMMSS");
	  case cfDDMMSSss: // ("DDMMSS.ss");
		wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeM"));
		if (wp) {
		  mm = wp->GetDataField()->GetAsInteger();
		}
		wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeS"));
		if (wp) {
		  ss = wp->GetDataField()->GetAsFloat();
		}
		num = dd+mm/60.0+ss/3600.0;
		break;
	  case cfDDMMmmm: // ("DDMM.mmm");
		wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeM"));
		if (wp) {
		  mm = wp->GetDataField()->GetAsInteger();
		}
		wp = wf->FindByName<WndProperty>(TEXT("prpLongitudemmm"));
		if (wp) {
		  ss = wp->GetDataField()->GetAsInteger();
		}
		num = dd+(mm+ss/1000.0)/60.0;
		break;
	  case cfDDdddd: // ("DD.ddddd");
		wp = wf->FindByName<WndProperty>(TEXT("prpLongitudeDDDD"));
		if (wp) {
		  num = JoinDecimalDegrees({dd, wp->GetDataField()->GetAsInteger()});
		}
		break;
	  case cfUTM:
		break;
	  }
	  if (!sign) {
		num = -num;
	  }

	  global_wpt->Longitude = num;

	  wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeSign"));
	  if (wp) {
		sign = (wp->GetDataField()->GetAsInteger()==1);
	  }
	  wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeD"));
	  if (wp) {
		dd = wp->GetDataField()->GetAsInteger();
	  }

	  switch (Units::GetCoordinateFormat()) {
	  case cfDDMMSS: // ("DDMMSS");
	  case cfDDMMSSss: // ("DDMMSS.ss");
		wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeM"));
		if (wp) {
		  mm = wp->GetDataField()->GetAsInteger();
		}
		wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeS"));
		if (wp) {
		  ss = wp->GetDataField()->GetAsFloat();
		}
		num = dd+mm/60.0+ss/3600.0;
		break;
	  case cfDDMMmmm: // ("DDMM.mmm");
		wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeM"));
		if (wp) {
		  mm = wp->GetDataField()->GetAsInteger();
		}
		wp = wf->FindByName<WndProperty>(TEXT("prpLatitudemmm"));
		if (wp) {
		  ss = wp->GetDataField()->GetAsInteger();
		}
		num = dd+(mm+ss/1000.0)/60.0;
		break;
	  case cfDDdddd: // ("DD.ddddd");
		wp = wf->FindByName<WndProperty>(TEXT("prpLatitudeDDDD"));
		if (wp) {
		  num = JoinDecimalDegrees({dd, wp->GetDataField()->GetAsInteger()});
		}
		break;
	  case cfUTM:
		break;
	  }
	  if (!sign) {
		num = -num;
	  }

	  global_wpt->Latitude = num;
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpAltitude"));
  if (wp) {
    ss = wp->GetDataField()->GetAsFloat();
    if (ss==0) {
      WaypointAltitudeFromTerrain(global_wpt);
    } else {
      global_wpt->Altitude = Units::FromAltitude(ss);
    }
  }

  wp = wf->FindByName<WndProperty>(TEXT("prpFlags"));
  if (wp) {
    int myflag = wp->GetDataField()->GetAsInteger();
    switch(myflag) {
    case 0:
      global_wpt->Flags = TURNPOINT;
	#if 100825
	if ( global_wpt->Format == LKW_CUP) {
		// set normal turnpoint style
		global_wpt->Style = STYLE_NORMAL;
	}
	#endif
      break;
    case 1:
      global_wpt->Flags = AIRPORT | TURNPOINT;
	#if 100825
	if ( global_wpt->Format == LKW_CUP) {
		// set airfield style
		global_wpt->Style = STYLE_AIRFIELDSOLID;
	}
	#endif
      break;
    case 2:
      global_wpt->Flags = LANDPOINT;
	#if 100825
	if ( global_wpt->Format == LKW_CUP) {
		// set outlanding style
		global_wpt->Style = STYLE_OUTLANDING;
	}
	#endif
      break;
    default:
      global_wpt->Flags = 0;
      break;
    };
  }
}


static void OnCloseClicked(WndButton* pWnd){
  if(pWnd) {
    WndForm * pForm = pWnd->GetParentWndForm();
    if(pForm) {
      pForm->SetModalResult(mrOK);
    }
  }
}


static CallBackTableEntry_t CallBackTable[]={
  CallbackEntry(OnCloseClicked),
  EndCallbackEntry()
};



void dlgWaypointEditShowModal(WAYPOINT *wpt) {
  if (!wpt) {
    return;
  }

  global_wpt = wpt;

  unsigned XmlResID = ScreenLandscape?IDR_XML_WAYPOINTEDIT_L:IDR_XML_WAYPOINTEDIT_P;

  if(Units::GetCoordinateFormat() == cfUTM) {
	  XmlResID = ScreenLandscape?IDR_XML_WAYPOINTEDITUTM_L:IDR_XML_WAYPOINTEDITUTM_P;
  }

  WndForm* wf = dlgLoadFromXML(CallBackTable, XmlResID);
  if (wf) {

    WndButton* buttonName = (wf->FindByName<WndButton>(TEXT("cmdName")));
    if (buttonName) {
      buttonName->SetOnClickNotify(OnNameClicked);
    }

    WndButton* buttonComment = (wf->FindByName<WndButton>(TEXT("cmdComment")));
    if (buttonComment) {
      buttonComment->SetOnClickNotify(OnCommentClicked);
    }

    UpdateButtons(wf);

    SetUnits(wf);
    SetValues(wf);

    if (wf->ShowModal()==mrOK) {

      ////
      GetValues(wf);

    }
    delete wf;
  }
}

#ifndef DOCTEST_CONFIG_DISABLE
#include <doctest/doctest.h>

TEST_CASE("Waypoint edit: decimal degrees") {
  CHECK_EQ(JoinDecimalDegrees({46, 4630}), doctest::Approx(46.04630).epsilon(1e-9));  // typed 04630
  CHECK_EQ(JoinDecimalDegrees({46, 46300}), doctest::Approx(46.463).epsilon(1e-9));

  CHECK_EQ(SplitDecimalDegrees(46.0463).degrees, 46);
  CHECK_EQ(SplitDecimalDegrees(46.0463).decimals, 4630);
  CHECK_EQ(SplitDecimalDegrees(-13.99999).decimals, 99999);
  CHECK_EQ(SplitDecimalDegrees(45.999999).degrees, 46);  // rounded up, no carry lost
  CHECK_EQ(SplitDecimalDegrees(45.999999).decimals, 0);
}

#endif  // DOCTEST_CONFIG_DISABLE
