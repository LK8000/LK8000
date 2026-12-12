#ifndef LK8000_DEBUG_H
#define LK8000_DEBUG_H
/*
 * Use this place to activate DEBUG options, please explain their usage
 *
 * This file is included automatically by options.h.
 * It works only in TESTBENCH mode
 */

#if TESTBENCH
/*
#define DEBUG_ROTARY      // write in DEBUG.TXT located in the same place of .exe , append mode
#define DEBUG_DEV_COM     // log device communication through DevBase class methods
#define DEBUG_BESTALTERNATE     // full bestalternate messages inside DEBUG.TXT in home directory
*/

#define DEBUGNPM          // port monitor and hearthbeats in Parser

// #define DEBUG_GDL90_DRIVER // log GDL90 driver messages in RUNTIME.log
// #define DEBUG_ACD_DRIVER // log Air Control Display driver messages in RUNTIME.log

// #define DEBUG_COMPORT_WRITE // log ComPort::Write() calls in RUNTIME.log

#define DEBUG_TOPOLOGY 
#define DEBUG_STF // log SpeedToFly calculations in RUNTIME.log
    
#endif

#endif
