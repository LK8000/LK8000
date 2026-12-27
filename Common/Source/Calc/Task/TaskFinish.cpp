/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   TaskFinish.cpp
 */

#include "TaskFinish.h"
#include "Task.h"
#include "externs.h"

namespace {

// first point is the start, it never uses finish settings.
bool is_aat_type_point(int tp_index) {
  return (gTaskType == task_type_t::GP || gTaskType == task_type_t::AAT) &&
         tp_index > 0 && tp_index < MAXTASKPOINTS;
}

} // namespace

void task::finish_to_turnpoint(TASK_POINT& tp, const sector_param& finish) {
  if (tp.AATType == sector_type_t::DAe) {
    return; // fixed size zone, can't be a finish
  }
  if (tp.AATType == sector_type_t::ESS_CIRCLE) {
    tp.AATCircleRadius = finish.radius; // can't be a finish type, don't lose it
    return;
  }
  if (finish.type == sector_type_t::SECTOR) {
    tp.AATType = sector_type_t::SECTOR;
    tp.AATSectorRadius = finish.radius;
    return;
  }
  // race turnpoint can't be a line
  tp.AATType = sector_type_t::CIRCLE;
  tp.AATCircleRadius = finish.radius;
}

sector_param task::turnpoint_to_finish(const TASK_POINT& tp) {
  if (tp.AATType == sector_type_t::SECTOR) {
    return { sector_type_t::SECTOR, tp.AATSectorRadius };
  }
  return { sector_type_t::CIRCLE, tp.AATCircleRadius };
}

void task::release_finish(int tp_index) {
  if (is_aat_type_point(tp_index)) {
    finish_to_turnpoint(Task[tp_index], { FinishLine, FinishRadius });
  }
}

void task::adopt_finish(int tp_index) {
  if (is_aat_type_point(tp_index)) {
    const sector_param finish = turnpoint_to_finish(Task[tp_index]);
    FinishLine = finish.type;
    FinishRadius = finish.radius;
  }
}

void task::reset_finish(int tp_index) {
  if (is_aat_type_point(tp_index)) {
    FinishLine = sector_type_t::CIRCLE;
    Task[tp_index].AATType = sector_type_t::CIRCLE;
    Task[tp_index].AATCircleRadius = FinishRadius;
  }
}

#ifndef DOCTEST_CONFIG_DISABLE
#include <doctest/doctest.h>

TEST_CASE("TaskFinish") {
  TASK_POINT tp = {};
  tp.AATType = sector_type_t::CIRCLE;
  tp.AATCircleRadius = 1000;
  tp.AATSectorRadius = 3000;

  SUBCASE("turnpoint keeps its zone when it is last for a while") {
    task::finish_to_turnpoint(tp, task::turnpoint_to_finish(tp));
    CHECK(tp.AATType == sector_type_t::CIRCLE);
    CHECK(tp.AATCircleRadius == 1000);
    CHECK(tp.AATSectorRadius == 3000);
  }

  SUBCASE("radius edited while last is kept") {
    task::finish_to_turnpoint(tp, { sector_type_t::CIRCLE, 400 });
    CHECK(tp.AATCircleRadius == 400);
  }

  SUBCASE("line never stays in the middle of the task") {
    tp.AATType = sector_type_t::LINE; // as loaded from task file
    task::finish_to_turnpoint(tp, { sector_type_t::LINE, 200 });
    CHECK(tp.AATType == sector_type_t::CIRCLE);
    CHECK(tp.AATCircleRadius == 200);
    tp.AATType = sector_type_t::LINE;
    CHECK(task::turnpoint_to_finish(tp).type == sector_type_t::CIRCLE);
  }

  SUBCASE("sector") {
    tp.AATType = sector_type_t::SECTOR;
    const sector_param finish = task::turnpoint_to_finish(tp);
    CHECK(finish.type == sector_type_t::SECTOR);
    CHECK(finish.radius == 3000);
    task::finish_to_turnpoint(tp, { sector_type_t::SECTOR, 2000 });
    CHECK(tp.AATSectorRadius == 2000);
    CHECK(tp.AATCircleRadius == 1000);
  }

  SUBCASE("ESS is not lost") {
    tp.AATType = sector_type_t::ESS_CIRCLE;
    const sector_param finish = task::turnpoint_to_finish(tp);
    CHECK(finish.type == sector_type_t::CIRCLE);
    CHECK(finish.radius == 1000);
    task::finish_to_turnpoint(tp, finish);
    CHECK(tp.AATType == sector_type_t::ESS_CIRCLE);
    CHECK(tp.AATCircleRadius == 1000);
  }
}
#endif
