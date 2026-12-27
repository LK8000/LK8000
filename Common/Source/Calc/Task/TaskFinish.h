/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   TaskFinish.h
 *
 * "FinishLine" and "FinishRadius" are shared settings, always applied to the
 * last task point, which hide the type and radius stored in that point.
 * In "Race To Goal" task every point has its own type and radius, so both must
 * be exchanged each time another point becomes the last one. Without this, a
 * goal line moves down to each new point and radius are mixed up
 * (issues #1554 and #1357).
 *
 * All functions taking a task index do nothing for other task types, and must
 * be called with `CritSec_TaskData` locked.
 */
#ifndef _CALC_TASK_TASKFINISH_H_
#define _CALC_TASK_TASKFINISH_H_

struct TASK_POINT;
struct sector_param;

namespace task {

/** store finish type and radius into a point which becomes a turnpoint. */
void finish_to_turnpoint(TASK_POINT& tp, const sector_param& finish);

/** finish type and radius for a turnpoint which becomes the last point. */
sector_param turnpoint_to_finish(const TASK_POINT& tp);

/**
 * call before adding or moving a point after `tp_index`, currently the last.
 * copies the finish settings to the turnpoint at `tp_index`.
 */
void release_finish(int tp_index);

/**
 * call when `tp_index` has become the last point, and keeps its own zone.
 * this restores the finish settings from the turnpoint at `tp_index`.
 */
void adopt_finish(int tp_index);

/**
 *  new last point, without own zone.
 * This resets the finish settings for the point at `tp_index`.
 *  finish line = circle and finish radius = unchanged.
 */
void reset_finish(int tp_index);

} // namespace task

#endif // _CALC_TASK_TASKFINISH_H_
