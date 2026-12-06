/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
*/
#include "externs.h"
#include "RGB.h"
#include "Sideview.h"
#include "NavFunctions.h"
#include "LKObjects.h"
#include "DoInits.h"
#include "LKMapWindow.h"
#include "FlarmIdFile.h"
#include "FlarmRadar.h"
#include "Globals.h"
#include "Multimap.h"
#include "Bitmaps.h"
#include "Dialogs.h"
#include "Screen/Point.hpp"
#include "Screen/PenReference.h"
#include "Screen/BrushReference.h"
#include "InputEvents.h"
#include "ScreenGeometry.h"
#include "Asset.hpp"
#include "Dialogs/dlgMultiSelectList.h"
#include "ScreenDeclutterGrid.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <ranges>
#include "Library/PolygonTransform.h"
#include "Traffic/Common.h"
#include "Screen/InclusiveOutlineRect.h"
#include "Screen/LKSubSurface.h"

extern POINT startScreen;

#define NO_DASH_LINES
/*
#undef LKASSERT
#define LKASSERT(arg)
*/


#define F_SIZE0 0.0
#define F_SIZE1 0.5
#define F_SIZE2 0.75
#define F_SIZE3 1.0

#define IM_NO_TRACE       0
#define ALL_TRACE         1
#define IM_POS_TRACE_ONLY 2

int  iTraceDotSize = 5;
int RADAR_TURN = 90 ;            /* radar plane orientation             */
#define HEIGHT_RANGE (300.0  )    /* max hight ifference above and below in meters */
double ASYMETRIC_FACTOR = 0.7 ;     /* X center displacement               */
double SPLITSCREEN_FACTOR = F_SIZE2 ;   /* % of top view window                */
int bTrace = ALL_TRACE;
#define MIN_DIST_SCALE  0.1       /* minimum radar distance              */
#define MAX_DIST_SCALE 25.0       /* maximum radar distance              */

static int nEntrys=0;


struct sFlarmPositions {
	double fx;
	double fy;
	double fAlt;
	double fFlarmBearing;
	size_t BrushIdx;
};
static sFlarmPositions asFLARMPos[FLARM_MAX_TRAFFIC+1];

template<size_t size>
static void FormatTicText(TCHAR (&text)[size], const double val, const double step) {
  if (step<1.0) {
    lk::snprintf(text, TEXT("%.1f"), val);
  } else {
    lk::snprintf(text, TEXT("%.0f"), val);
  }
}

RasterPoint MapWindow::TextPosition(TextAlign align,
                                    const PixelSize& text_size) {
  switch (align) {
    case TextAlign::ABOVE_LEFT:
      return {-text_size.cx, -text_size.cy};
    case TextAlign::ABOVE_RIGHT:
      return {1, -text_size.cy};
    case TextAlign::ABOVE_CENTER:
      return {-text_size.cx / 2, -text_size.cy};
    case TextAlign::UNDER_LEFT:
      return {-text_size.cx, 0};
    case TextAlign::UNDER_RIGHT:
      return {1, 0};
    default:
    case TextAlign::UNDER_CENTER:
      return {-text_size.cx / 2, 0};
    case TextAlign::MIDDLE_LEFT:
      return {-text_size.cx, -text_size.cy / 2};
    case TextAlign::MIDDLE_RIGHT:
      return {1, -text_size.cy / 2};
    case TextAlign::MIDDLE_CENTER:
      return {-text_size.cx / 2, -text_size.cy / 2};
  }
  return {0, 0};
}

void MapWindow::DrawXGrid(LKSurface& Surface, const RECT& rc, double ticstep,
                          double unit_step, double zero, TextAlign iTextAlign,
                          const LKColor& color, DiagrammStruct* psDia,
                          const TCHAR* pLabel) {

  POINT line[2];
  double xval;
  if (psDia->fXMax == psDia->fXMin)
    psDia->fXMax++;
  double xscale = (rc.right) / (psDia->fXMax-psDia->fXMin);
  int xmin=0, ymin=0, xmax=0, ymax=0;
  double x_max = psDia->fXMax;
  double x_min = psDia->fXMin;
  TCHAR unit_text[MAX_PATH];
  for (xval=zero; xval< x_max; xval+= ticstep) {

    xmin = (int)((xval-x_min)*xscale)+rc.left;
    ymin = rc.top;
    xmax = xmin;
    ymax = rc.bottom;
    line[0].x = xmin;
    line[0].y = ymin;
    line[1].x = xmax;
    line[1].y = ymax;

#ifdef NO_DASH_LINES
    Surface.DrawLine(PEN_SOLID,1, line[0], line[1], color, rc);
#else
    Surface.DrawDashLine(ScreenThinSize, line[0], line[1], color, rc);
#endif

    if (iTextAlign != TextAlign::NO_TEXT) {
      FormatTicText(unit_text, xval * unit_step / ticstep, unit_step);
      PixelSize tsize = Surface.GetTextSize(unit_text);
      RasterPoint textPos = TextPosition(iTextAlign, tsize);
      Surface.DrawText(textPos + RasterPoint(xmin, ymax), unit_text);

      if (pLabel && (xval + ticstep) > x_max) {
        Surface.DrawText(xmin + IBLSCALE(1), ymax + textPos.y, pLabel);
      }
    }
  }

  for (xval = zero - ticstep; xval > x_min; xval -= ticstep) {

    xmin = (int)((xval-x_min)*xscale)+rc.left;
    ymin = rc.top;
    xmax = xmin;
    ymax = rc.bottom;
    line[0].x = xmin;
    line[0].y = ymin;
    line[1].x = xmax;
    line[1].y = ymax;

#ifdef NO_DASH_LINES
    Surface.DrawLine(PEN_SOLID,1, line[0], line[1], color, rc);
#else
    Surface.DrawDashLine(ScreenThinSize, line[0], line[1], color, rc);
#endif

    if (iTextAlign != TextAlign::NO_TEXT) {
      FormatTicText(unit_text, xval * unit_step / ticstep, unit_step);
      PixelSize tsize = Surface.GetTextSize(unit_text);
      RasterPoint textPos = TextPosition(iTextAlign, tsize);
      Surface.DrawText(textPos + RasterPoint(xmin, ymax), unit_text);
    }
  }
}

void MapWindow::DrawYGrid(LKSurface& Surface, const RECT& rc, double ticstep,
                          double unit_step, double zero, TextAlign iTextAlign,
                          const LKColor& color, DiagrammStruct* psDia,
                          const TCHAR* pUnit) {

  POINT line[2];

  double yval;
  double y_max = psDia->fYMax;
  double y_min = psDia->fYMin;

  int xmin=0, ymin=0, xmax=0, ymax=0;
  if (psDia->fYMax == psDia->fYMin)
    psDia->fYMax++;
  double yscale = (rc.bottom - rc.top) / (psDia->fYMax-psDia->fYMin);

  for (yval=zero; yval<= y_max; yval+= ticstep) {

    xmin = rc.left;
    ymin = (int)((y_max-yval)*yscale)+rc.top;
    xmax = rc.right;
    ymax = ymin;
    line[0].x = xmin;
    line[0].y = ymin;
    line[1].x = xmax;
    line[1].y = ymax;

    // If sideview is at minimal size, print units but not the dashed lines to avoid cluttering.
    // These are the elevation horizontal lines in sideview.
    if (Current_Multimap_SizeY<SIZE3) {
#ifdef NO_DASH_LINES
        Surface.DrawLine(PEN_SOLID,1, line[0], line[1], color, rc);
#else
        Surface.DrawDashLine(ScreenThinSize, line[0], line[1], color, rc);
#endif
    }

    // Do not print 0 altitude in shared maps, it is useless and we have no spare space to do it.
    // Beside, we would print it black on blue.
    if (IsMultiMapShared() && yval==0) continue;

    if (iTextAlign != TextAlign::NO_TEXT) {
      TCHAR unit_text[MAX_PATH];
      LKASSERT(ticstep!=0);
      FormatTicText(unit_text, yval*unit_step/ticstep, unit_step);
      if (pUnit && (yval + ticstep > y_max)) {
        TCHAR* begin = unit_text + _tcslen(unit_text);
        TCHAR* end = std::end(unit_text);
        lk::snprintf(begin, std::distance(begin, end), TEXT("%s"), pUnit);
      }
      PixelSize tsize = Surface.GetTextSize(unit_text);
      RasterPoint textPos = TextPosition(iTextAlign, tsize);
      Surface.DrawText(textPos + RasterPoint(xmin, ymax), unit_text);
    }
  }

  for (yval = zero - ticstep; yval >= y_min; yval -= ticstep) {

    xmin = rc.left;
    ymin = (int)((y_max-yval)*yscale)+rc.top;
    xmax = rc.right;
    ymax = ymin;
    line[0].x = xmin;
    line[0].y = ymin;
    line[1].x = xmax;
    line[1].y = ymax;

    if (Current_Multimap_SizeY<SIZE3) {
       // Who knows where is this line painted? 
#ifdef NO_DASH_LINES
        Surface.DrawLine(PEN_SOLID,1, (POINT) line[0], (POINT) line[1], color, rc);
#else
        Surface.DrawDashLine(ScreenThinSize, (POINT) line[0], (POINT) line[1], color, rc);
#endif
    }
    // Do not print 0 altitude in shared maps, it is useless and we have no spare space to do it.
    // Beside, we would print it black on blue.
    if (IsMultiMapShared() && yval==0) continue;

    if (iTextAlign != TextAlign::NO_TEXT) {
      TCHAR unit_text[MAX_PATH];
      FormatTicText(unit_text, yval * unit_step / ticstep, unit_step);
      PixelSize tsize = Surface.GetTextSize(unit_text);
      RasterPoint textPos = TextPosition(iTextAlign, tsize);
      Surface.DrawText(textPos + RasterPoint(xmin, ymax), unit_text);
    }
  }
}

int MapWindow::HeightToY(double fHeight, DiagrammStruct* psDia)
{
  int y0 = psDia->rc.bottom;

//  fMaxAltToday = 3300;
//  double hmin = max(0.0, alt-2300);
//  double hmax = max(fMaxAltToday, alt+1000);
  double hmin = psDia->fYMin;
  double hmax = psDia->fYMax;
  if (hmax==hmin) hmax++; // RECOVER DIVISION BY ZERO!
  double gfh = (fHeight-hmin)/(hmax-hmin);
  int yPos = (int)(gfh*(psDia->rc.top-psDia->rc.bottom)+y0)-1;
  if(yPos < psDia->rc.top) yPos = psDia->rc.top-1;
  if(yPos > psDia->rc.bottom) yPos = psDia->rc.bottom+1;
  return yPos;
//  fHeigh
}

int MapWindow::DistanceToX(double fDist,   DiagrammStruct* psDia)
{

if ( psDia->fXMax == psDia->fXMin) psDia->fXMax++; // RECOVER DIVISION BY ZERO!
double xscale =   (double) (psDia->rc.right - psDia->rc.left)/(psDia->fXMax - psDia->fXMin);
int	xPos = (int)((fDist- psDia->fXMin)*xscale)+psDia->rc.left ;
  return xPos;

}



// draw Flarm aircraft
void RenderFlarmPlaneSideview(LKSurface& Surface, const RECT& rc,double fDist, double fAltitude,double brg, DiagrammStruct* psDia ,double fScale )
{


  #define NO_AP_PTS 17
  const double fCos = fastcosine(brg);
  const double fSin = fastsine(brg);

  int TAIL   = (int)(6.0  * fScale) ;
  int PROFIL = 1;
  int FINB   = (int)(3.0  * fScale);
  int BODY   = (int)(2.0  * fScale);
  int NOSE   = (int)(7.0  * fScale);
  int WING   = (int)(22.0 * fScale );
  int TUBE   = (int)(14.0 * fScale ) ;
  int FINH   = (int)((6+BODY) * fScale);

  POINT Start;
  int HEAD = TUBE / 2;
  TUBE =  3 * TUBE/ 2;
  POINT AircraftSide
  [8] = {
      {(int)(fSin * (HEAD+0   )    ), -BODY-1},  // 1
      {(int)(fSin * (HEAD+NOSE)    ),  0},       // 2
      {(int)(fSin * (HEAD+0   )    ),  BODY+1},  // 3
      {(int)(fSin * (-TUBE)        ),  BODY},    // 4   -1
      {(int)(fSin * -TUBE          ), -FINH},    // 5
      {(int)(fSin * (-TUBE+FINB)   ), -FINH},    // 6
      {(int)(fSin * (-TUBE+FINB+3) ), -BODY+1},  // 7  +1
      {(int)(fSin * (HEAD+0)       ), -BODY-1}   // 8
  };

  #define  FACT 2

  BODY = (int)((double)(BODY+1) * fCos * fCos);

  int DIA = (BODY + PROFIL);

  /* both wings */
   POINT AircraftWing
  [13] = {
      {(int)(fCos * BODY              ) ,  -DIA},     // 1
      {(int)(fCos * (int)( FACT*BODY) ), -PROFIL},    // 2
      {(int)(fCos * WING              ) ,  -PROFIL},  // 3
      {(int)(fCos * WING              ), 0* PROFIL},  // 4
      {(int)(fCos * (int)( FACT*BODY) ) , PROFIL},    // 5
      {(int)(fCos *  BODY             ), DIA},        // 6
      {(int)(fCos * -BODY             ) , DIA},       // 7
      {(int)(fCos * (int)( -FACT*BODY)), PROFIL},     // 8
      {(int)(fCos * -WING             ), 0* PROFIL  },// 9
      {(int)(fCos * -WING             ) , -PROFIL}  , // 10
      {(int)(fCos * (int)( -FACT*BODY)), -PROFIL},    // 11
      {(int)(fCos * -BODY             ) , -DIA},      // 12
      {(int)(fCos *  BODY             ), -DIA}        // 13
  };


    POINT AircraftWingL
  [7] = {

      {(int)(0 * -BODY                ),  DIA       },    // 1
      {(int)(fCos * (int)( -FACT*BODY)),  PROFIL    },    // 2
      {(int)(fCos * -WING             ),  0* PROFIL },    // 3
      {(int)(fCos * -WING             ), -PROFIL    },    // 4
      {(int)(fCos * (int)( -FACT*BODY)), -PROFIL    },    // 5
      {(int)(0 * -BODY                ), -DIA       },    // 6
      {(int)(0 * -BODY                ),  DIA       }     // 7
  };


   POINT AircraftWingR
  [7] = {
      {(int)(0 * BODY                 ) ,  -DIA    },   // 1
      {(int)(fCos * (int)( FACT*BODY) ) , -PROFIL  },   // 2
      {(int)(fCos * WING              ) ,  -PROFIL },   // 3
      {(int)(fCos * WING              ) , 0* PROFIL},   // 4
      {(int)(fCos * (int)( FACT*BODY) ) , PROFIL   },   // 5
      {(int)(0 *  BODY                ) , DIA      },   // 6
      {(int)(0 *  BODY                ) , -DIA     }    // 7
  };



   POINT AircraftTail
  [5] = {
      {(int)(fCos *  TAIL - fSin*TUBE), -FINH},            // 1
      {(int)(fCos *  TAIL - fSin*TUBE), -FINH +PROFIL},    // 2
      {(int)(fCos * -TAIL - fSin*TUBE), -FINH +PROFIL},    // 3
      {(int)(fCos * -TAIL - fSin*TUBE), -FINH },           // 4
      {(int)(fCos *  TAIL - fSin*TUBE), -FINH},            // 5

  };
 // int MapWindow::DistanceToX(double fDist, const RECT rc,  DiagrammStruct* psDia)
  Start.x =  MapWindow::DistanceToX(fDist,  psDia);
  Start.y =  MapWindow::HeightToY(fAltitude,  psDia);

  const auto oldPen = Surface.SelectObject(LKPen_Grey_N0);
  PolygonTransform transform(Start, 0);

  transform.Apply(AircraftWing);
  transform.Apply(AircraftSide);
  transform.Apply(AircraftTail);
  transform.Apply(AircraftWingL);
  transform.Apply(AircraftWingR);



  if((brg < 180))
  {
    Surface.Polygon(AircraftWingL);
    Surface.Polygon(AircraftSide);
    Surface.Polygon(AircraftWingR);
  }
  else
  {
    Surface.Polygon(AircraftWingR);
    Surface.Polygon(AircraftSide);
    Surface.Polygon(AircraftWingL);
    Surface.Polygon(AircraftWing);
  }
  if((brg < 90)|| (brg > 270)) {
    Surface.Polygon(AircraftTail);
  }
  Surface.SelectObject(oldPen);
} //else !asp_heading_task


void MapWindow::LKDrawFlarmRadar(LKSurface& Surface, const PixelRect& rci)
{
  PixelRect rc_side(rci); /* rectangle for sideview */
  PixelRect rc_top(rci); /* rectangle for topview */

  /* 2/3 for topview */
  rc_top.bottom = rc_top.top + rci.GetHeight() * SPLITSCREEN_FACTOR;
  rc_side.top = rc_top.bottom;

static double fScaleFact = 5.0;
auto iCircleSize    = IBLSCALE<PixelScalar>(4);
auto iRectangleSize = IBLSCALE<PixelScalar>(4);

static short tscaler=0;
static RECT PositionTopView[FLARM_MAX_TRAFFIC];
static RECT PositionSideView[FLARM_MAX_TRAFFIC];
int iTouchAreaSize = 45;
LKPen   hOrangePen ;
LKPen   hGreenPen ;
PenReference hDrawPen;
BrushReference hDrawBrush;
bool bSideview = true;


const auto hfOldFont = Surface.SelectObject(LK8PanelUnitFont);
LKColor rgbGridColor = RGB_DARKGREEN;
LKColor rgbDrawColor = RGB_GREEN;
LKColor rgb_targetlinecol = RGB_RED;
double fPlaneSize = 1.0;
double fOwnTopPlaneSize = 1.0;

static int aiSortArray[FLARM_MAX_TRAFFIC];

static bool bHeightScale = false;
static double fHeigtScaleFact = 1.0f;

bool bInvCol =  INVERTCOLORS;
/*********************************************************************************
 * change colors on inversion
 *********************************************************************************/
if(bInvCol)
{
  rgbDrawColor = IsDithered() ? RGB_WHITENOREV : RGB_GREY;
  rgbGridColor = IsDithered() ? RGB_WHITENOREV : RGB_GREY;
  hGreenPen.Create(PEN_SOLID, ScreenThinSize, IsDithered() ? RGB_WHITENOREV : RGB_GREEN);
  rgb_targetlinecol = RGB_LIGHTBLUE;
  hDrawPen   = LKPen_Grey_N0;
  hDrawBrush = LKBrush_White;
  hOrangePen.Create(PEN_SOLID, NIBLSCALE (1),RGB_ORANGE);
}
else
{
  rgbDrawColor = IsDithered() ? RGB_BLACK : RGB_DARKGREY;
  rgbGridColor = IsDithered() ? RGB_BLACK : RGB_DARKGREY;
  hGreenPen.Create(PEN_SOLID, ScreenThinSize,IsDithered() ? RGB_SBLACK : RGB_DARKGREY);
  rgb_targetlinecol = RGB_BLUE;
  hDrawPen   = LKPen_Grey_N0; // GetStockObject( WHITE_PEN );
  hDrawBrush = LKBrush_Black;
  hOrangePen.Create(PEN_SOLID, NIBLSCALE (1),RGB_LIGHTORANGE);
}

BOOL bFound = false;
switch(LKevent)
{
  case LKEVENT_NEWRUN:
	// CALLED ON ENTRY: when we select this page coming from another mapspace
//	fHeigtScaleFact = 1.0;
		bHeightScale	= false;
  break;
  case LKEVENT_UP:
	if(bHeightScale)
	  fHeigtScaleFact /= ZOOMFACTOR;
	else
      fScaleFact /= ZOOMFACTOR;
  break;
  case LKEVENT_DOWN:
	if(bHeightScale)
	  fHeigtScaleFact *= ZOOMFACTOR;
	else
      fScaleFact *= ZOOMFACTOR;
  break;
  case LKEVENT_TOPLEFT:
  {
    bTrace++;
    bTrace %= 3;
  }
  break;
  case LKEVENT_TOPRIGHT:
	  iFlarmDirection = 	(iFlarmDirection+1)%3;

  break;
  case LKEVENT_LONGCLICK:
    if (PtInRect(&rc_top, startScreen)) {
      bHeightScale = false;
    }
    for (int i = 0; i < nEntrys; i++) {
		  LKASSERT(i<FLARM_MAX_TRAFFIC);
		  LKASSERT(aiSortArray[i]>=0 && aiSortArray[i]<FLARM_MAX_TRAFFIC);
		  if( PtInRect(&PositionTopView[aiSortArray[i]], startScreen) ||
		      PtInRect(&PositionSideView[aiSortArray[i]], startScreen) )
		  {
		    for (int j = 0; j < FLARM_MAX_TRAFFIC; j++ ) {
			  LKASSERT(aiSortArray[i]>=0 && aiSortArray[i]<FLARM_MAX_TRAFFIC);
			  if(LKTraffic[aiSortArray[i]].RadioId == LKTraffic[j].RadioId) {
#ifdef FLARM_MS
			    DlgMultiSelect::AddItem(im_flarm{j}, LKTraffic[j].Distance);
#else
			    InputEvents::processPopupDetails(im_flarm{j}); // With no Multiselect
#endif
			    bFound = true;
			  }
		    }
		  }
	    }

#ifdef FLARM_MS
    if(bFound) {
        /*
         * we can't show dialog from Draw thread
         * instead, new event is queued, dialog will be popup by main thread
         */
        InputEvents::processGlideComputer(GCE_POPUP_MULTISELECT);
    }
#endif
	if(!bFound)
	  if( PtInRect(&rc_side, startScreen))
		bHeightScale	= !bHeightScale;

  break;

  case LKEVENT_PAGEUP:
	  if(SPLITSCREEN_FACTOR == F_SIZE1) SPLITSCREEN_FACTOR = F_SIZE0;
	  if(SPLITSCREEN_FACTOR == F_SIZE2) SPLITSCREEN_FACTOR = F_SIZE1;
	  if(SPLITSCREEN_FACTOR == F_SIZE3) SPLITSCREEN_FACTOR = F_SIZE2;
  break;
  case LKEVENT_PAGEDOWN:
	  if(SPLITSCREEN_FACTOR == F_SIZE2) SPLITSCREEN_FACTOR = F_SIZE3;
	  if(SPLITSCREEN_FACTOR == F_SIZE1) SPLITSCREEN_FACTOR = F_SIZE2;
	  if(SPLITSCREEN_FACTOR == F_SIZE0) SPLITSCREEN_FACTOR = F_SIZE1;
  break;
  case LKEVENT_ENTER:

  break;
  default:
  break;
}
Current_Multimap_SizeY = (int)(SPLITSCREEN_FACTOR*100);
LKevent=LKEVENT_NONE; /* remove event from list */
if(SPLITSCREEN_FACTOR >0.95)
	bSideview = false;

switch(iFlarmDirection)
{
	case 0: {RADAR_TURN = 90; ASYMETRIC_FACTOR = 0.7 ; } break;
	case 1: {RADAR_TURN = 0 ; ASYMETRIC_FACTOR = 0.5 ; } break;
	case 2: {RADAR_TURN = 0 ; ASYMETRIC_FACTOR = 0.5 ; } break;
}

  static double oldSplit = 0;
  if (oldSplit != SPLITSCREEN_FACTOR) {
    oldSplit = SPLITSCREEN_FACTOR;
    rc_top.bottom = rc_top.top + (rci.GetHeight() * SPLITSCREEN_FACTOR);
    rc_side.top = rc_top.bottom;
  }

  /****************************************************************/

  Surface.SetTextColor(rgbDrawColor);
  const auto hOldPen   = Surface.SelectObject(hDrawPen);
  const auto hOldBrush = Surface.SelectObject(hDrawBrush);


#define NUMAIRCRAFTPTS (std::size(AircraftTop))
POINT AircraftTop[] = {
  { 1,-6},
  {2,-1},
  {15,0},
  {15,2},
  {2,2},
  {1,10},
  {4,11},
  {4,12},
  {-4,12},
  {-4,11},
  {-1,10},
  {-2,2},
  {-15,2},
  {-15,0},
  {-2,-1},
  {-1,-6},
  { 1,-6}
};


for(unsigned i=0; i < NUMAIRCRAFTPTS; i++)
{
  AircraftTop[i].x =  ( AircraftTop[i].x * fOwnTopPlaneSize);
  AircraftTop[i].y =  ( AircraftTop[i].y * fOwnTopPlaneSize);
}

fScaleFact = std::clamp(fScaleFact, MIN_DIST_SCALE, MAX_DIST_SCALE); /* check ranges */

BOOL bLandscape = true;

double range = 1000; // km
double GPSlat, GPSlon, GPSalt, GPSbrg ;
double Planebrg =0.0 ;
double fx,fy;
DiagrammStruct sDia;


  GPSlat = DrawInfo.Latitude;
  GPSlon = DrawInfo.Longitude;
  GPSalt = DrawInfo.Altitude;
  GPSbrg = DrawInfo.TrackBearing;


  LastDoTraffic=0;
  DoTraffic(&DrawInfo,&DerivedDrawInfo);

  GPSalt =  DerivedDrawInfo.NavAltitude;

  if (DoInit(MDI_FLARMRADAR)) {

	  fScaleFact =5.0;

	  switch (ScreenSize) {
		case ss480x640:
		case ss480x800:
		case ss800x480:
		case ss640x480:
			iCircleSize = 9;
			iTraceDotSize = 5;
			iRectangleSize = 7;
			tscaler=(NIBLSCALE(7)-2)    ;
			break;
		case ss240x320:
		case ss272x480:
		case ss320x240:
		case ss480x272:
		case ss480x234:
		case ss400x240:
			iCircleSize = 7;
			iTraceDotSize = 3;
			iRectangleSize = 5;
			tscaler=(NIBLSCALE(13)-2)      ;
			break;
		default:
			iCircleSize = 7;
			iTraceDotSize = 3;
			iRectangleSize = 5;
			tscaler=NIBLSCALE(7)      ;
			break;
	}



        bLandscape = ScreenLandscape;


	if(   bLandscape)
	  {RADAR_TURN = 90; ASYMETRIC_FACTOR = 0.7 ; }
	else
	  {RADAR_TURN = 0 ; ASYMETRIC_FACTOR = 0.5 ; };


	iCircleSize    = IBLSCALE(4);
	iTraceDotSize  = IBLSCALE(2);
	iRectangleSize = IBLSCALE(4);
  }


  /*******************************************************
  * draw sky
  *******************************************************/
  if (bSideview && !IsDithered() && !bInvCol) {
    RenderSky(Surface, rc_side, SKY_HORIZON_COL, SKY_SPACE_COL, GC_NO_COLOR_STEPS);
  }

  /****************************************************************************************************
   * scale X axis
   ****************************************************************************************************/

  sDia.fXMin = -fScaleFact*(1.0-ASYMETRIC_FACTOR)*10000.0;
  sDia.fXMax =  fScaleFact*(    ASYMETRIC_FACTOR)*10000.0;
  range =sDia.fXMax - sDia.fXMin ;
  sDia.rc = rc_side;


  double xtick = 0.001;
  if (range>0.05*1000.0) xtick = 0.1;
  if (range>0.1*1000.0) xtick = 0.2;
  if (range>1.0*1000.0) xtick = 0.5;
  if (range>2.0*1000.0) xtick = 1.0;
  if (range>10.0*1000.0) xtick = 5.0;
  if (range>50.0*1000.0) xtick = 10.0;
  if (range>100.0*1000.0) xtick = 20.0;
  if (range>200.0*1000.0) xtick = 25.0;
  if (range>250.0*1000.0) xtick = 50.0;
  if (range>500.0*1000.0) xtick = 100.0;

  LKASSERT(range!=0);

  if(xtick == 0.0) xtick = 1.0;

  RECT rc34 = rc_side;
  rc34.top -= (rc_top.GetHeight() / 2);

  DrawXGrid(Surface, rc34, Units::FromDistance(xtick), xtick, 0,
            TextAlign::ABOVE_LEFT, rgbGridColor, &sDia,
            Units::GetDistanceName());

  /****************************************************************************************************
   * draw side elements
   ****************************************************************************************************/

double fLon;
double fLat;
double fDistBearing;
double fFlarmBearing=0.0;
double fFlarmAlt;
double fFlarmDist;
TCHAR lbuffer[50];

LKASSERT(rc_top.GetWidth() > 0);
double fRatio = (double)rc_top.GetHeight() / (double)( rc_top.GetWidth());
DiagrammStruct sTopDia;
sTopDia.rc    = rc_top;
sTopDia.fXMin = sDia.fXMin;
sTopDia.fXMax = sDia.fXMax;
sTopDia.fYMin = -(sDia.fXMax-sDia.fXMin)/2 * fRatio;
sTopDia.fYMax =  (sDia.fXMax-sDia.fXMin)/2 * fRatio;

 int x_middle = DistanceToX  (0, &sTopDia); // (rct.right-rct.left)/2;
 int y_middle = HeightToY    (0, &sTopDia);//(rct.bottom-rct.top)/2;

  /*******************************************************
   * draw radar circles
   *******************************************************/

  Surface.SelectObject(LKBrush_Hollow);
  Surface.SelectObject(hGreenPen);

  if (sDia.fXMax == sDia.fXMin) {
    sDia.fXMax = sDia.fXMin + 1.0;
  }

  const double fscale = Units::FromDistance((rc_top.GetWidth()) / (sDia.fXMax - sDia.fXMin));
  const int radius_tick = xtick * fscale;

  const int max_x = std::max(rc_top.right - x_middle, x_middle - rc_top.left);
  const int max_y = std::max(rc_top.bottom - y_middle, y_middle - rc_top.top);
  const int max_radius = sqrt(max_x * max_x + max_y * max_y);


  for (int radius = radius_tick; radius < max_radius; radius += radius_tick) {
    Surface.DrawCircle(x_middle, y_middle, radius, rc_top, false);
  }

  // Borders in green not used in v6 for the flarm radar multimap page.
  // Surface.Rectangle(rct.left , rct.bottom ,rct.right, rct.top);

  if ((max_radius / radius_tick) < 3) {
    Surface.SelectObject(hOrangePen);
    for (int radius = radius_tick / 2; radius < max_radius; radius += radius_tick) {
      Surface.DrawCircle(x_middle, y_middle, radius, rc_top, false);
    }
  }

  Surface.SelectObject(hDrawBrush);
  Surface.SelectObject(hDrawPen);


	/***********************************************
	 * sort indexes for altitude
	 ***********************************************/
	  nEntrys=0;


	/**********************************************
	 * loop over FLARM objects.
	 */
	Surface.SelectObject(hDrawPen);
	if(iFlarmDirection == 2)
	{
		Planebrg = GPSbrg;
		GPSbrg =0.0;
	}
	for (int i=0; i<FLARM_MAX_TRAFFIC; i++)
	{
	  if ((LKTraffic[i].Status != LKT_EMPTY) && (LKTraffic[i].Speed > 0) )
	  {
		/*************************************************************************
		 * calculate positions
		 *************************************************************************/
		fLon          =  LKTraffic[i].Longitude;
		fLat          =  LKTraffic[i].Latitude;
		fFlarmBearing =  LKTraffic[i].TrackBearing;
		fFlarmAlt     =  LKTraffic[i].Altitude -  DrawInfo.Altitude;
		DistanceBearing( GPSlat, GPSlon, fLat,  fLon, &fFlarmDist, &fDistBearing);

		fDistBearing = ( fDistBearing - GPSbrg + RADAR_TURN);
		asFLARMPos[i].fFlarmBearing= (fFlarmBearing - GPSbrg + RADAR_TURN);
		asFLARMPos[i].fx = fFlarmDist * sin(fDistBearing*DEG_TO_RAD);
		asFLARMPos[i].fy = fFlarmDist * cos(fDistBearing*DEG_TO_RAD);
		asFLARMPos[i].fAlt = fFlarmAlt;
		asFLARMPos[i].BrushIdx = Flarm::BrushIdx(LKTraffic[i]);

		LKASSERT(nEntrys>=0 && nEntrys<FLARM_MAX_TRAFFIC);
		aiSortArray[nEntrys++] = i;
	  }

	}

  std::ranges::sort(std::span(aiSortArray, nEntrys), [](int a, int b) {
    return asFLARMPos[a].fAlt > asFLARMPos[b].fAlt;
  });

    /***********************************************
     * draw traces
     ***********************************************/
     if(bTrace)
       if(SPLITSCREEN_FACTOR >0)
         DrawFlarmObjectTrace(Surface, fScaleFact,&sTopDia);

    /***********************************************
     * FLARM object loop
     ***********************************************/
bool bCenter = false;
Surface.SelectObject(hDrawPen);
if (SPLITSCREEN_FACTOR > 0) {
  for (auto i : std::span(aiSortArray, nEntrys)) {
	  /*************************************************************************
	   * calculate positions
	   *************************************************************************/
	  fx = asFLARMPos[i].fx;
	  fy = asFLARMPos[i].fy;
	  fFlarmAlt = asFLARMPos[i].fAlt;
	  int x  = DistanceToX(fx,  &sTopDia);
	  int y  = HeightToY  (fy,  &sTopDia);
	  PositionTopView[i].left   = x - iTouchAreaSize;
	  PositionTopView[i].right  = x + iTouchAreaSize;
	  PositionTopView[i].top    = y - iTouchAreaSize;
	  PositionTopView[i].bottom = y + iTouchAreaSize;
	  TextInBoxMode_t displaymode = {};
	  displaymode.NoSetFont = true;
	  displaymode.Border = true;


    if (sTopDia.IsInside(fx, fy)) /* sing sight ? */
	  {
	    /***********************************************
	     * draw center aircraft if first time above
	     ***********************************************/
	    if(bCenter == false)
	    {
	      if(fFlarmAlt > 0 )
	      {
	        bCenter = true;
		    Surface.SelectObject(hDrawBrush);
		    Surface.SelectObject(hDrawPen);
		    PolygonTransform transform(POINT(x_middle, y_middle), RADAR_TURN + Planebrg);
  			transform.Apply(AircraftTop);
		    Surface.Polygon(AircraftTop);
	      }
	    }
	    /*************************************************************************
	     * calculate climb color
	     *************************************************************************/
	    Surface.SelectObject(Flarm::Brush(LKTraffic[i]));
	    Surface.SelectObject(hDrawPen);

	    /*************************************************************************
	     * draw side view
	     *************************************************************************/
	    switch (LKTraffic[i].Status) { // 100321
		  case LKT_GHOST:
			Surface.Rectangle(x-iRectangleSize, y-iRectangleSize,x+iRectangleSize, y+iRectangleSize);
			break;
		  case LKT_ZOMBIE:
			Surface.DrawCircle(x, y, iCircleSize, rc_top, true );
			break;
		  default:
            Flarm::Arrow(Surface, {x, y}, 1.7,
                         AngleLimit360(asFLARMPos[i].fFlarmBearing));

		    /*************************************************************************
		     * draw label
		     *************************************************************************/
		    Flarm::Label(lbuffer, LKTraffic[i]);

		    Surface.SetBackgroundTransparent();
		    if (_tcslen(lbuffer)>0) {
		      SIZE tsize;
              Surface.GetTextSize(lbuffer, &tsize);
			  TextInBox(Surface, &rc_top, lbuffer,x+tscaler, y+tsize.cy/4, &displaymode, false);
            }
			break;
	      }
	    /*********************************************
	     * draw lines to target if target selected
	     */
	      if(LKTraffic[i].Locked)
	      {
                    #ifdef NO_DASH_LINES
		    Surface.DrawLine(PEN_SOLID,2, (POINT){x_middle, y_middle},(POINT){ x, y} ,rgb_targetlinecol, rc_top );
                    #else
		    Surface.DrawDashLine(4, (POINT){x_middle, y_middle},(POINT){ x, y} ,rgb_targetlinecol, rc_top );
                    #endif
	      }
	    }
    }
  }
  /***********************************************
   * draw center aircraft if highest (was never drawn)
   ***********************************************/
  if(SPLITSCREEN_FACTOR >0)
  {
    if(bCenter == false)
    {
      Surface.SelectObject(hDrawBrush);
      Surface.SelectObject(hDrawPen);
      PolygonTransform transform(POINT(x_middle, y_middle), RADAR_TURN+Planebrg);
      transform.Apply(AircraftTop);
      Surface.Polygon(AircraftTop);
    }
  }

  if (bSideview) {
    // use subSurface for to clip drawing to the side view rectangle
    LKSubSurface subSurface(Surface, rc_side.GetTopLeft(), rc_side.GetSize());

    // set the drawing rectangle for the side view
    PixelRect rc_draw_side({0, 0}, rc_side.GetSize());
    sDia.rc = rc_draw_side;
    const int x_middle_side = DistanceToX(0, &sDia);

    subSurface.SetTextColor(rgbDrawColor);
    ScopeSelectObject scopeBrush(subSurface, LKBrush_Hollow);
    /*********************************************************************************
     * Draw Y Grid
     *********************************************************************************/

    if (HEIGHT_RANGE * fHeigtScaleFact > 4000.0) {
      fHeigtScaleFact /= ZOOMFACTOR;
    }

    if (HEIGHT_RANGE * fHeigtScaleFact < 100.0) {
      fHeigtScaleFact *= ZOOMFACTOR;
    }

    sDia.fYMin = std::max(-GPSalt, -HEIGHT_RANGE * fHeigtScaleFact);
    sDia.fYMax = HEIGHT_RANGE * fHeigtScaleFact;

    double ytick = 10.0;
    double fHeight = (sDia.fYMax - sDia.fYMin);
    if (fHeight > 50.0) {
      ytick = 50.0;
    }
    if (fHeight > 100.0) {
      ytick = 100.0;
    }
    if (fHeight > 500.0) {
      ytick = 200.0;
    }
    if (fHeight > 1000.0) {
      ytick = 500.0;
    }
    if (fHeight > 2000.0) {
      ytick = 1000.0;
    }
    if (fHeight > 4000.0) {
      ytick = 2000.0;
    }
    if (fHeight > 8000.0) {
      ytick = 4000.0;
    }
    if (Units::GetAltitudeUnit() == unFeet) {
      ytick = ytick * 4.0;
    }

    DrawYGrid(subSurface, rc_draw_side, Units::FromAltitude(ytick), ytick, 0,
              TextAlign::UNDER_RIGHT, rgbGridColor, &sDia,
              Units::GetAltitudeName());

    /*************************************************************************
     * sideview
     *************************************************************************/
    std::ranges::sort(std::span(aiSortArray, nEntrys), [](int a, int b) {
      return asFLARMPos[a].fy < asFLARMPos[b].fy;
    });

    /***********************************************
     * FLARM object loop
     ***********************************************/
    bCenter = false;
    const auto sideOffset = rc_side.GetTopLeft();
    for (int j = 0; j < nEntrys; j++) {
      int i = aiSortArray[j];
      const auto& flarmPos = asFLARMPos[i];
      const auto& traffic = LKTraffic[i];

      /*************************************************************************
        * calculate positions
        *************************************************************************/
      fx = flarmPos.fx;
      fy = flarmPos.fy;
      fFlarmAlt = flarmPos.fAlt;
      int x = DistanceToX(fx, &sDia);
      int hy = HeightToY(fFlarmAlt, &sDia);
      PositionSideView[i] = {0, 0, 0, 0};
      TextInBoxMode_t displaymode = {};
      displaymode.NoSetFont = true;
      displaymode.Border = true;

      if (sDia.IsInside(fx, fFlarmAlt)) { /* in sight ? */
        PositionSideView[i] = {
          sideOffset.x + x - iTouchAreaSize,
          sideOffset.y + hy - iTouchAreaSize,
          sideOffset.x + x + iTouchAreaSize,
          sideOffset.y + hy + iTouchAreaSize
        };
        if (bCenter == false && fy < 0) {
          bCenter = true;
          subSurface.SelectObject(hDrawBrush);
          subSurface.SelectObject(hDrawPen);
          RenderFlarmPlaneSideview(subSurface, rc_side, 0, 0,
                                   RADAR_TURN + Planebrg, &sDia, fPlaneSize);
        }
        /*************************************************************************
          * get the climb color
          *************************************************************************/
        subSurface.SelectObject(Flarm::Brush(flarmPos.BrushIdx));
        subSurface.SelectObject(hDrawPen);
        /*************************************************************************
          * draw side view
          *************************************************************************/
        switch (traffic.Status) {  // 100321
          case LKT_GHOST:
            subSurface.Rectangle(x - iRectangleSize,
                                 hy - iRectangleSize,
                                 x + iRectangleSize,
                                 hy + iRectangleSize);
            break;
          case LKT_ZOMBIE:
            subSurface.DrawCircle(x, hy, iCircleSize, true);
            break;
          default:
            RenderFlarmPlaneSideview(
                subSurface, rc_draw_side, fx, fFlarmAlt,
                flarmPos.fFlarmBearing, &sDia,
                fPlaneSize /*1.0 - cos(fDistBearing*DEG_TO_RAD)/4*/);
            break;
        }

        Flarm::Label(lbuffer, traffic);

        subSurface.SetBackgroundTransparent();
        if (_tcslen(lbuffer) > 0) {
          SIZE tsize;
          subSurface.GetTextSize(lbuffer, &tsize);
          TextInBox(subSurface, &rc_draw_side, lbuffer, x + tscaler,
                    hy + tsize.cy / 4, &displaymode, false);
        }
        /*********************************************
          * draw lines to target if target selected
          */
        if (traffic.Locked) {
          int h0 = HeightToY(0, &sDia);
#ifdef NO_DASH_LINES
          subSurface.DrawLine(PEN_SOLID, 2, (POINT){x_middle_side, h0},
                              (POINT){x, hy}, rgb_targetlinecol,
                              rc_draw_side);
#else
          subSurface.DrawDashLine(4, (POINT){x_middle_side, h0}, (POINT){x, hy},
                                  rgb_targetlinecol, rc_draw_side);
#endif
        }
      }
    }
    /*************************************************************************
     * draw own plane position
     *************************************************************************/
    subSurface.SelectObject(hDrawBrush);
    if (!bCenter) {
      RenderFlarmPlaneSideview(subSurface, rc_draw_side, 0, 0,
                                RADAR_TURN + Planebrg, &sDia, fPlaneSize);
    }

    /*****************************************
     * draw sideview frame
     *****************************************/
    subSurface.SelectObject(hGreenPen);
    subSurface.SelectObject(LKBrush_Hollow);
    subSurface.Rectangle(InclusiveOutlineRect(rc_draw_side, ScreenThinSize));
  }
  else {
    std::ranges::fill(PositionSideView, RECT{0, 0, 0, 0});
  }

  const LKIcon* pBmpTemp = NULL;

  /********************************************************
   * draw trace icon
   ********************************************************/
  switch (bTrace) {
    default:
    case IM_NO_TRACE:  //  no trace
      pBmpTemp = &hNoTrace;
      break;
    case ALL_TRACE:  //  climb/sink trace
      pBmpTemp = &hFullTrace;
      break;
    case IM_POS_TRACE_ONLY:  //  climb trace
      pBmpTemp = &hClimbTrace;
      break;
  }
  if (pBmpTemp) {
    pBmpTemp->Draw(Surface, rci.left + NIBLSCALE(5), rci.top + TOPLIMITER,
                   NIBLSCALE(22), NIBLSCALE(22));
  }

  /********************************************************
   * draw head up/right icon
   ********************************************************/
  switch (iFlarmDirection) {
    default:
    case 0:
      pBmpTemp = &hHeadRight;
      break;
    case 1:
      pBmpTemp = &hHeadUp;
      break;
    case 2:
      pBmpTemp = &hNorthUp;
      break;
  }
  if (pBmpTemp) {
    pBmpTemp->Draw(Surface, rci.right - NIBLSCALE(27), rci.top + TOPLIMITER,
                   NIBLSCALE(22), NIBLSCALE(22));
  }

  if (bHeightScale) {
    DrawSelectionFrame(Surface, rc_side);
  }

Surface.SelectObject(hfOldFont);
Surface.SelectObject(hOldPen);
Surface.SelectObject(hOldBrush);
}




void MapWindow::DrawFlarmObjectTrace(LKSurface& Surface, double fZoom, DiagrammStruct* pDia) {
  if(fZoom  < 0.05) {
    return;
  }

  GeoPoint GPSpos = {
    DrawInfo.Latitude,
    DrawInfo.Longitude
  };

  double GPSbrg = DrawInfo.TrackBearing;
  if (iFlarmDirection == 2) {
    // Planebrg = GPSbrg;
    GPSbrg = 0.0;
  }

  PeriodClock StartTime;
  StartTime.Update();

  static ScreenDeclutterGrid trace_declutter;

  const unsigned cell_px = std::max(3u * iTraceDotSize, 1u);
  trace_declutter.BeginFrame(PixelRect(pDia->rc), {cell_px, cell_px});

  for (auto& trace : DrawInfo.FLARM_Trace) {
    if ((bTrace == IM_POS_TRACE_ONLY) && (trace.Vario <= 0)) {
      continue;  // do nothing (skip drawing if neg vario)!!
    }

    double fFlarmDist, fDistBearing;
    GPSpos.Reverse(trace.Position, fDistBearing, fFlarmDist);
	  fDistBearing = fDistBearing - GPSbrg + RADAR_TURN;

    RasterPoint Pnt = {
      DistanceToX(fFlarmDist * sin(fDistBearing * DEG_TO_RAD), pDia),
      HeightToY(fFlarmDist * cos(fDistBearing * DEG_TO_RAD), pDia)
    };

    if (trace_declutter.Accept(Pnt)) {

      const PixelRect rcDot = {
        Pnt.x - iTraceDotSize,
        Pnt.y - iTraceDotSize,
        Pnt.x + iTraceDotSize,
        Pnt.y + iTraceDotSize
      };

      Surface.FillRect(&rcDot, Flarm::Brush(trace));
    }

    /************************************************************************
     * check drawing timeout (350m)
     */
	  if(StartTime.Check(350)) {
      /* drawing still took less than 350ms */
      /* fast exit on timeout               */
      return;
    }
  }
}


#ifndef FLARM_MS
void MapWindow::DrawFlarmPicto(LKSurface& Surface, const RECT& rc, FLARM_TRAFFIC* pTraf) {
}
#else

namespace {

void DrawFlarmPictoRectangle(LKSurface& Surface, const RECT& rc) {
  int cx = rc.right - rc.left;
  int cy = rc.bottom - rc.top;
  int iRectangleSize = cy / 5;
  int x = rc.left + cx / 2;
  int y = rc.top + cy / 2;

  Surface.Rectangle(x - iRectangleSize, y - iRectangleSize, x + iRectangleSize, y + iRectangleSize);
}

void DrawFlarmPictoCircle(LKSurface& Surface, const PixelRect& rc) {
  int cx = rc.right - rc.left;
  int cy = rc.bottom - rc.top;
  int x = rc.left + cx / 2;
  int y = rc.top + cy / 2;
  int iCircleSize = cy / 5;

  Surface.DrawCircle(x, y, iCircleSize, rc, true);
}

void DrawFlarmPictoTriangle(LKSurface& Surface, const RECT& rc, double Bearing) {
  int cx = rc.right - rc.left;
  int cy = rc.bottom - rc.top;
  int x = rc.left + cx / 2;
  int y = rc.top + cy / 2;

  double zoomfact = cy / NIBLSCALE<double>(18);
  Flarm::Arrow(Surface, {x, y}, zoomfact, Bearing);
}

} // namespace

void MapWindow::DrawFlarmPicto(LKSurface& Surface, const PixelRect& rc, FLARM_TRAFFIC* pTraf) {

  const auto oldb = Surface.SelectObject(Flarm::Brush(*pTraf));

  if (pTraf->Speed <= 0) {
    DrawFlarmPictoCircle(Surface, rc);
    return;
  }

  switch (pTraf->Status) {  // 100321
    case LKT_GHOST:
      DrawFlarmPictoRectangle(Surface, rc);
      break;
    case LKT_ZOMBIE:
      DrawFlarmPictoCircle(Surface, rc);
      break;
    default:
      DrawFlarmPictoTriangle(Surface, rc, AngleLimit360(pTraf->TrackBearing));
  }
  Surface.SelectObject(oldb);
}
// This is painting traffic icons on the screen.
#endif
