/*
 * force-included in every translation unit of the webassembly build.
 * fills the gaps between newlib (what the firmware is written against) and musl.
 * gpl-3.0-or-later.
 */
#pragma once

#ifndef _ATTRIBUTE
#define _ATTRIBUTE(attrs) __attribute__(attrs)
#endif

/* cmsis device define, the firmware only uses it to shorten pointers in logs */
#ifndef SRAM_BASE
#define SRAM_BASE 0u
#endif
