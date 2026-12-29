/* C-to-C++ constructor trampolines:
 * On PS1 (GCC 2.95), C++ constructors returned `this`. On modern Clang++ (Itanium ABI),
 * constructors return void. These thin wrappers call the __cdecl C++ constructor and return `self`. */

#include "common.h"

#define CTOR_1(c_name, asm_name) \
    extern void _raw_##c_name(void *self) __asm__(#asm_name); \
    void *c_name(void *self) { _raw_##c_name(self); return self; }

#define CTOR_2(c_name, asm_name) \
    extern void _raw_##c_name(void *self, s32 a1) __asm__(#asm_name); \
    void *c_name(void *self, s32 a1) { _raw_##c_name(self, a1); return self; }

#define CTOR_3(c_name, asm_name) \
    extern void _raw_##c_name(void *self, s32 a1, s32 a2) __asm__(#asm_name); \
    void *c_name(void *self, s32 a1, s32 a2) { _raw_##c_name(self, a1, a2); return self; }

/* Overlay task constructors */
CTOR_1(movieTaskInit, movieTaskInit)
CTOR_1(optionTaskInit, optionTaskInit)
CTOR_2(titleLogoTaskInit, titleLogoTaskInit)
CTOR_2(memoryCardTaskInit, memoryCardTaskInit)
CTOR_2(creditsTaskInit, creditsTaskInit)
CTOR_2(hanamasuTestTaskInit, hanamasuTestTaskInit)
CTOR_2(iwanagaTestTaskInit, iwanagaTestTaskInit)
CTOR_2(teradaTestTaskInit, teradaTestTaskInit)
CTOR_2(shohyamaTestTaskInit, shohyamaTestTaskInit)
CTOR_2(modelViewTaskInit, modelViewTaskInit)
CTOR_2(mapViewTaskInit, mapViewTaskInit)
CTOR_3(characterSelectTaskInit, characterSelectTaskInit)
CTOR_3(guideLogoTaskInit, guideLogoTaskInit)
CTOR_3(rankingTaskInit, rankingTaskInit)

/* Stepper constructors */
CTOR_2(stepperInit, stepperInit)
CTOR_1(stepperGroupInit, stepperGroupInit)
