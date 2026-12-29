/* Symbol aliases bridging GCC 2.95 __asm__("name") labels (no leading '_')
 * with x86-32 Windows COFF C linkage (leading '_'). */

.text

.macro ALIAS_SYM c_sym, asm_sym
.globl \c_sym
\c_sym:
    jmp \asm_sym
.endm

.macro ALIAS_DATA c_sym, asm_sym
.globl \c_sym
.set \c_sym, \asm_sym
.endm

/* Data vtable alias removed (patched in sequencer.c) */

/* Overlay task constructors and Stepper constructors are now wrapped in pc_ctor_trampolines.c
 * so they return `this` to C callers (GCC 2.95 ABI). */

/* Non-constructor Stepper methods defined in stepper.cpp with __asm__("name") */
ALIAS_SYM _stepperBlur, stepperBlur
ALIAS_SYM _stepperCloseGroup, stepperCloseGroup
ALIAS_SYM _stepperGroupAddChild, stepperGroupAddChild
ALIAS_SYM _stepperGroupCountChildren, stepperGroupCountChildren
ALIAS_SYM _stepperGroupDrawIfOpen, stepperGroupDrawIfOpen
ALIAS_SYM _stepperGroupGetCloseValue, stepperGroupGetCloseValue
ALIAS_SYM _stepperGroupInputIfOpen, stepperGroupInputIfOpen
ALIAS_SYM _stepperRefresh, stepperRefresh
ALIAS_SYM _stepperStepDown, stepperStepDown
ALIAS_SYM _stepperStepUp, stepperStepUp

/* operatorVecNew -> __builtin_new */
ALIAS_SYM __builtin_vec_new, __builtin_new

/* PS1 crt0 static constructor/destructor hooks (handled natively by C++ runtime on PC) */
.globl _GLOBAL_.I.fileRefInit
_GLOBAL_.I.fileRefInit:
    ret
.globl _GLOBAL_.D.fileRefInit
_GLOBAL_.D.fileRefInit:
    ret
.globl _GLOBAL_.I.meshSceneInit
_GLOBAL_.I.meshSceneInit:
    ret
.globl _GLOBAL_.D.meshSceneInit
_GLOBAL_.D.meshSceneInit:
    ret

/* GCC 2.95 C++ vtable / destructor stubs for Milestone 1 */
.globl _._12StepperGroup
_._12StepperGroup:
    ret

.data
.p2align 3
.globl _vt.7Stepper
_vt.7Stepper:
    .space 64

/* D_1: a symbol at absolute address 1, as the PS1 linker script put it */
.globl _D_1
.set _D_1, 1
