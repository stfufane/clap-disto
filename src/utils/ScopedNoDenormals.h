#pragma once

#include <cstdint>

#if defined(__SSE__) || defined(__x86_64__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#include <xmmintrin.h>
#define STFEFANE_DENORMALS_SSE 1
#elif defined(__aarch64__) && !defined(_MSC_VER)
#define STFEFANE_DENORMALS_ARM64 1
#endif

namespace stfefane::utils {

/**
 * Enables flush-to-zero / denormals-are-zero for the lifetime of the object, then restores the previous mode.
 * Denormal numbers (tiny values in filter tails/feedback) can be 10-100x slower to compute on some CPUs.
 * Put one at the top of the audio callback.
 */
class ScopedNoDenormals {
public:
    ScopedNoDenormals() noexcept {
#if STFEFANE_DENORMALS_SSE
        mPrevious = _mm_getcsr();
        _mm_setcsr(static_cast<unsigned int>(mPrevious) | 0x8040u); // FTZ (bit 15) | DAZ (bit 6)
#elif STFEFANE_DENORMALS_ARM64
        asm volatile("mrs %0, fpcr" : "=r"(mPrevious));
        const uint64_t fz = mPrevious | (1ull << 24); // FZ bit
        asm volatile("msr fpcr, %0" : : "r"(fz));
#endif
    }

    ~ScopedNoDenormals() noexcept {
#if STFEFANE_DENORMALS_SSE
        _mm_setcsr(static_cast<unsigned int>(mPrevious));
#elif STFEFANE_DENORMALS_ARM64
        asm volatile("msr fpcr, %0" : : "r"(mPrevious));
#endif
    }

    ScopedNoDenormals(const ScopedNoDenormals&) = delete;
    ScopedNoDenormals& operator=(const ScopedNoDenormals&) = delete;

private:
    [[maybe_unused]] uint64_t mPrevious = 0;
};

} // namespace stfefane::utils
