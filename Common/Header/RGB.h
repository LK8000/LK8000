/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id: RGB.h,v 1.1 2011/12/21 10:35:29 root Exp root $
*/
#ifndef _RGB_H_
#define _RGB_H_

#include "Screen/LKColor.h"

// MapWindow::TextColor() supported colours
constexpr	LKColor RGB_BLACK(0,0,0);
constexpr	LKColor RGB_WHITE(255,255,255);
constexpr	LKColor RGB_WHITENOREV(254,254,254);		// this color will not be reversed
constexpr	LKColor RGB_BLUE(0x00,0x00,0xff);
constexpr	LKColor RGB_LIGHTBLUE(0x81,0xd4,0xfa);
constexpr	LKColor RGB_GREY(0x99,0x99,0x99);
constexpr	LKColor RGB_LIGHTGREY(0xcc,0xcc,0xcc);
constexpr	LKColor RGB_VDARKGREY(0xf,0xf,0xf);		// was 0x0d
constexpr	LKColor RGB_LIGHTORANGE(255,184,51);
constexpr	LKColor RGB_ORANGE(255,165,0);
constexpr	LKColor RGB_GREEN(0,255,0);
constexpr	LKColor RGB_DARKGREEN(40,80,40);
constexpr	LKColor RGB_LIGHTGREEN(0xc2,0xff,0xc2);
constexpr	LKColor RGB_RED(255,0,0);
constexpr	LKColor RGB_LIGHTRED(0xff,0xc2,0xc2);
constexpr	LKColor RGB_YELLOW(255,255,0);
constexpr	LKColor RGB_LIGHTYELLOW(0xff,0xff,0xc2);
constexpr	LKColor RGB_CYAN(0,255,255);
constexpr	LKColor RGB_LIGHTCYAN(0xc2,0xff,0xff);
constexpr	LKColor RGB_MAGENTA(255,0,255);
// unsupported
constexpr	LKColor RGB_AMBER(0xff,0xbe,0x00);
constexpr	LKColor RGB_AMBERNOREV(0xff,0xbd,0x01);		// amber not reversed
constexpr	LKColor RGB_INDIGO(0x4b,0x00,0x82);
constexpr	LKColor RGB_DARKRED(200,0,0);
constexpr	LKColor RGB_VDARKRED(160,0,0);
constexpr	LKColor RGB_DARKBLUE(0x00,0x00,160);
constexpr	LKColor RGB_DARKYELLOW(255,100,0);
// dy2 for vario
constexpr	LKColor RGB_DARKYELLOW2(255,215,0);
constexpr	LKColor RGB_ICEWHITE(0xf0,0xf0,0xf0);
constexpr	LKColor RGB_DARKWHITE(0xd9,0xd9,0xd9);
// unsupported, special use
constexpr	LKColor RGB_SBLACK(0,0,1);
constexpr	LKColor RGB_SWHITE(255,255,254);
// background mapspace
constexpr	LKColor RGB_MDARK(RGB_BLACK);
constexpr	LKColor RGB_MLIGHT(RGB_DARKWHITE);
// background navboxes
constexpr	LKColor RGB_NDARK(RGB_VDARKGREY);
constexpr	LKColor RGB_NLIGHT(RGB_ICEWHITE);
// inverted things on map
constexpr	LKColor RGB_INVDRAW(RGB_LIGHTGREEN);
// background moving map with no terrrain
constexpr	LKColor RGB_LCDGREEN(197,223,194);
constexpr	LKColor RGB_LAKE(88,158,253);
constexpr	LKColor RGB_GGREY(117,160,150);
constexpr	LKColor RGB_LCDDARKGREEN(59,179,158);
constexpr	LKColor RGB_EMERALD(5,139,111);
constexpr	LKColor RGB_DARKSLATE(89,113,125);
constexpr	LKColor RGB_RIFLEGREY(41,52,46);

constexpr	LKColor RGB_MIDDLEGREY(128,128,128);
// Original colors
// MessageBoxX
constexpr	LKColor RGB_BADYELLOW(0xda, 0xdb, 0xab);
// mapwindows crosshair
constexpr	LKColor RGB_DARKGREY(50,50,50);
// task line color, originally darg green
constexpr	LKColor RGB_DGREEN1(0,120,0);
// buttons
// #define RGB_BUTTGREEN	LKColor(0xA0,0xE0,0xA0) // 1.22b button green

// 2.0 button green
constexpr	LKColor RGB_BUTTGREEN	(160,255,190);

// LK8000 colors
constexpr	LKColor RGB_LGREEN1(0xa9,0xda,0xc3);
constexpr	LKColor RGB_LBLUE1(0xa9,0xd9,0xda);
constexpr	LKColor RGB_PETROLGREEN(0,66,66);
constexpr	LKColor RGB_PETROLBLUE(28,67,90);
constexpr	LKColor RGB_PETROL(RGB_PETROLBLUE);

// -------------  PROGRAM COLORS IN USE ---------------------
// MessageBox 
constexpr	LKColor RGB_TASKLINECOL(RGB_DGREEN1);

// -------------  TASK COLORS : visual priority by turnpoint order -----------
// Color of a task point zone (cylinder / sector / line) and of the task leg
// (track line) leading to it. Only the active turnpoint (the one we fly to) and
// the next one are highlighted, already passed turnpoints are grey, the others
// are muted, so that a task with many turnpoints in a small area (or
// start/finish gates at the same place) stays readable. Used by
// MapWindow::DrawTask (Draw/DrawTask.cpp), which also holds the line widths
// (penStartFinish/penGateHighlight/penGateNext/penTarget/...).
// Start / finish gates are always red (RGB_TASKCOLOR_START_FINISH) : drawn
// "fully red" (thick red outline) when the gate is the active turnpoint, light
// green outline with a red core in the middle when it is the next turnpoint
// (RGB_TASKCOLOR_NEXT), otherwise the classic look (thick task color outline +
// thin red core). The leg and its arrow take the color of the destination
// turnpoint, but red only when the gate is the next turnpoint (muted otherwise).
// e-ink / greyscale screens (IsDithered() && !IsEinkColored()) do not use these
// colors : they keep the original single color task display (RGB_TASKLINECOL).
// The thin dashed task lines (AAT planned route and the line from the aircraft
// to the active turnpoint center) are not highlighted : they keep the original
// RGB_TASKLINECOL (dark green), only the legs of passed turnpoints are grey.
// !!! to change the task colors, edit only these 5 constants !!!
constexpr	LKColor RGB_TASKCOLOR_START_FINISH(RGB_RED);		// start / finish gate, and leg to the next gate
constexpr	LKColor RGB_TASKCOLOR_TARGET(RGB_MAGENTA);		// active turnpoint (bearing line to it is magenta too)
constexpr	LKColor RGB_TASKCOLOR_NEXT(RGB_GREEN);			// turnpoint after the active one (light green)
constexpr	LKColor RGB_TASKCOLOR_SUBSEQUENT(RGB_DGREEN1);		// far ahead turnpoints (muted ; try LKColor(120, 72, 32) for brown)
constexpr	LKColor RGB_TASKCOLOR_PASSED(RGB_MIDDLEGREY);		// already passed turnpoints (grey ; try RGB_GREY / RGB_DARKGREY)


#define RGB_BUTTONS	      (IsDithered() ? RGB_WHITE : RGB_BUTTGREEN) // Color of Menu Buttons
#define RGB_WINBACKGROUND	(IsDithered() ? RGB_WHITE : RGB_PETROL) // default BackGronud color for WndForm
#define RGB_WINFOREGROUND	(IsDithered() ? RGB_BLACK : RGB_WHITE) // default foreground color for WndForm (text color)
#define RGB_HIGHTLIGHT     (IsDithered() ? RGB_GREY :  RGB_YELLOW) // default color for Active Window
#define RGB_LISTBG         (IsDithered() ? RGB_WHITE : RGB_LCDGREEN)


// The box title background, originally yellow
constexpr	LKColor RGB_MENUTITLEBG(RGB_BLACK);
constexpr	LKColor RGB_MENUTITLEFG(RGB_WHITE);

// LK new colors for windows
// WindowControls,
constexpr	LKColor RGB_LISTHIGHLIGHTBG(133,255,133);
constexpr	LKColor RGB_LISTHIGHLIGHTCORNER(RGB_PETROL);
constexpr	LKColor RGB_LISTFG(RGB_BLACK);
// slider: borders and box
constexpr	LKColor RGB_SCROLLBARBORDER(RGB_BLACK);
constexpr	LKColor RGB_SCROLLBARBOX(RGB_BLACK);

// Config buttons,  BG not yet used, cannot change!
constexpr	LKColor RGB_BUTTONFG(RGB_BLACK);
constexpr	LKColor RGB_BUTTONBG(154,184,195);

#endif // _RGB_H_
