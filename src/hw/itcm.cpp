// Copies the audio path's code to ITCM (see .itcm_text in alt_sram.lds).
//
// It runs from .preinit_array, so before the static constructors, some of
// which are in the copied objects. This file must stay out of .itcm_text.

#include <stdint.h>
#include "stm32h7xx.h"

extern uint32_t _siitcm_text; // load address, in the image
extern uint32_t _sitcm_text;
extern uint32_t _eitcm_text;

static void itcm_copy()
{
    auto src = &_siitcm_text;
    for (auto dst = &_sitcm_text; dst < &_eitcm_text; ) *dst++ = *src++;
    __DSB();
    __ISB();
}

__attribute__((section(".preinit_array"), used))
static void (*const itcm_copy_entry)() = itcm_copy;
