#pragma once
// The portable stmlib declarations carry GNU inline and RAM placement hints.
// Only the DSP translation units receive this header on the MSVC toolchain.
#if defined(_MSC_VER) && !defined(__clang__)
#define __attribute__(hint)
#endif
