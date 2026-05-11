/*
 * frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-fodder
 *
 * Licensed under the GNU General Public License v3.0 or later.
 * See LICENSE for the full license text.
 */

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace {
void *allocate_or_throw(std::size_t size, const void *caller) {
    if (size == 0) {
        size = 1;
    }

    void *ptr = std::malloc(size);
    if (ptr) {
        return ptr;
    }

    std::printf("[new] fail size=%lu caller=%p\n", static_cast<unsigned long>(size), caller);
    throw std::bad_alloc();
}
}

void *operator new(std::size_t size) {
    return allocate_or_throw(size, __builtin_return_address(0));
}

void *operator new[](std::size_t size) {
    return allocate_or_throw(size, __builtin_return_address(0));
}

void *operator new(std::size_t size, const std::nothrow_t &) noexcept {
    try {
        return operator new(size);
    }
    catch (...) {
        return nullptr;
    }
}

void *operator new[](std::size_t size, const std::nothrow_t &) noexcept {
    try {
        return operator new[](size);
    }
    catch (...) {
        return nullptr;
    }
}

void operator delete(void *ptr) noexcept {
    std::free(ptr);
}

void operator delete[](void *ptr) noexcept {
    std::free(ptr);
}

void operator delete(void *ptr, std::size_t) noexcept {
    std::free(ptr);
}

void operator delete[](void *ptr, std::size_t) noexcept {
    std::free(ptr);
}

void operator delete(void *ptr, const std::nothrow_t &) noexcept {
    std::free(ptr);
}

void operator delete[](void *ptr, const std::nothrow_t &) noexcept {
    std::free(ptr);
}