/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 */

#ifndef TASKCOLORS_H
#define TASKCOLORS_H

#include "Screen/LKColor.h"

/**
 * Color of the leg (track line) leading to task point tp_index and of its arrow.
 *   - active turnpoint  -> RGB_TASKCOLOR_TARGET (magenta)
 *   - next turnpoint    -> RGB_TASKCOLOR_NEXT (light green), except a
 *     start / finish gate : RGB_TASKCOLOR_START_FINISH (red), so the leg to the
 *     finish is red only when the finish is the next point
 *   - passed turnpoint  -> RGB_TASKCOLOR_PASSED (grey)
 *   - everything else   -> RGB_TASKCOLOR_SUBSEQUENT (muted, finish gate included)
 * e-ink / greyscale screens keep the original single task color (RGB_TASKLINECOL).
 *
 * The "route" leg lines (drawn from turnpoint to turnpoint in DrawTask.cpp :
 * AAT target polyline, NO_DASH_LINES / Android solid line) use
 * GetTaskRouteLegColor() there : the leg leading to the active turnpoint keeps
 * RGB_TASKLINECOL (never magenta), the track to the active turnpoint is the
 * solid magenta line drawn from the aircraft (DrawBearing).
 *
 * Implemented in Draw/DrawTask.cpp (task zone / leg color helpers, see the
 * RGB_TASKCOLOR_* constants in RGB.h) and shared with Draw/DrawBearing.cpp, so
 * every place drawing task legs uses the very same destination color selection.
 *
 * Must be called with CritSec_TaskData locked : it reads Task[] and
 * ActiveTaskPoint.
 */
LKColor GetTaskLegColor(int tp_index);

#endif /* TASKCOLORS_H */
