/*
 * cmsis compiler intrinsics for the webassembly build. there are no hardware
 * interrupts in the browser: the freertos port raises wasm_port_ipsr while
 * javascript calls into the firmware, which is what FURI_IS_IRQ_MODE() sees.
 * gpl-3.0-or-later.
 */
#pragma once

#include <stdint.h>

#ifndef __ASM
#define __ASM __asm
#endif
#ifndef __INLINE
#define __INLINE inline
#endif
#ifndef __STATIC_INLINE
#define __STATIC_INLINE static inline
#endif
#ifndef __STATIC_FORCEINLINE
#define __STATIC_FORCEINLINE __attribute__((always_inline)) static inline
#endif
#ifndef __NO_RETURN
#define __NO_RETURN __attribute__((__noreturn__))
#endif
#ifndef __USED
#define __USED __attribute__((used))
#endif
#ifndef __WEAK
#define __WEAK __attribute__((weak))
#endif
#ifndef __PACKED
#define __PACKED __attribute__((packed, aligned(1)))
#endif
#ifndef __PACKED_STRUCT
#define __PACKED_STRUCT struct __attribute__((packed, aligned(1)))
#endif
#ifndef __ALIGNED
#define __ALIGNED(x) __attribute__((aligned(x)))
#endif
#ifndef __RESTRICT
#define __RESTRICT __restrict
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern volatile uint32_t wasm_port_ipsr;
extern volatile uint32_t wasm_port_primask;

__STATIC_FORCEINLINE uint32_t __get_IPSR(void) {
    return wasm_port_ipsr;
}

__STATIC_FORCEINLINE uint32_t __get_PRIMASK(void) {
    return wasm_port_primask;
}

__STATIC_FORCEINLINE void __set_PRIMASK(uint32_t value) {
    wasm_port_primask = value;
}

__STATIC_FORCEINLINE uint32_t __get_BASEPRI(void) {
    return 0;
}

__STATIC_FORCEINLINE void __disable_irq(void) {
    wasm_port_primask = 1;
}

__STATIC_FORCEINLINE void __enable_irq(void) {
    wasm_port_primask = 0;
}

__STATIC_FORCEINLINE void __DSB(void) {
}
__STATIC_FORCEINLINE void __ISB(void) {
}
__STATIC_FORCEINLINE void __DMB(void) {
}
__STATIC_FORCEINLINE void __NOP(void) {
}
__STATIC_FORCEINLINE void __WFI(void) {
}
__STATIC_FORCEINLINE void __WFE(void) {
}
__STATIC_FORCEINLINE void __SEV(void) {
}

__STATIC_FORCEINLINE uint32_t __CLZ(uint32_t value) {
    return value ? (uint32_t)__builtin_clz(value) : 32U;
}

__STATIC_FORCEINLINE uint32_t __RBIT(uint32_t value) {
    uint32_t result = 0;
    for(int i = 0; i < 32; i++) {
        result = (result << 1) | (value & 1U);
        value >>= 1;
    }
    return result;
}

#define __BKPT(value) __builtin_trap()

#ifdef __cplusplus
}
#endif
