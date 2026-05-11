/*
 * frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-fodder
 *
 * Licensed under the GNU General Public License v3.0 or later.
 * See LICENSE for the full license text.
 */

#include <stdint.h>
#include <stdio.h>

#include "pico/runtime.h"
#include "pico/runtime_init.h"

typedef void (*init_func_t)(void);

void runtime_init(void) {
#if !PICO_RUNTIME_SKIP_INIT_PER_CORE_INSTALL_STACK_GUARD
    extern char __StackBottom;
    runtime_init_per_core_install_stack_guard(&__StackBottom);
#endif

    runtime_run_initializers();

    extern init_func_t __init_array_start;
    extern init_func_t __init_array_end;

    init_func_t *start = &__init_array_start;
    init_func_t *end = &__init_array_end;
    const unsigned long count = (unsigned long)(end - start);

    for (init_func_t *entry = start; entry < end; ++entry) {
        (*entry)();
    }
    printf("init_array done count=%lu\n", count);
}