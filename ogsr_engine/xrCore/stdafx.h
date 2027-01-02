// stdafx.h : include file for standard system include files,
// or project specific include files that are used frequently, but
// are changed infrequently
//

#pragma once

// The unit tests compile r5_timing.cpp with their own stand-ins for the core calls it makes.
#ifndef R5_TIMING_STANDALONE
#include "xrCore.h"
#endif
