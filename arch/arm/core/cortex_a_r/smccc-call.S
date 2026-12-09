/*
 * Copyright The Zephyr Project Contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * This file implements the common calling mechanism to be used with the Secure
 * Monitor Call (SMC) and Hypervisor Call (HVC) in the AArch32 state (SMC32).
 * Arguments a0-a3 arrive in r0-r3, a4-a7 and the result pointer on the stack.
 * The call takes its arguments in r0-r7 and returns its results in r0-r7.
 *
 * See https://developer.arm.com/docs/den0028/latest
 */

#include <zephyr/toolchain.h>
#include <zephyr/linker/sections.h>

_ASM_FILE_PROLOGUE

	.arch_extension sec
	.arch_extension virt

.macro SMCCC instr
	push	{r4-r7}
	add	r12, sp, #16
	ldm	r12, {r4-r7}
	\instr	#0
	ldr	r12, [sp, #32]
	stm	r12, {r0-r7}
	pop	{r4-r7}
	bx	lr
.endm

/*
 * The SMC instruction is used to generate a synchronous exception that is
 * handled by the Secure Monitor running in Monitor mode.
 */
GTEXT(arm_smccc_smc)
SECTION_FUNC(TEXT, arm_smccc_smc)
	SMCCC	smc

/*
 * The HVC instruction is used to generate a synchronous exception that is
 * handled by a hypervisor running in Hyp mode.
 */
GTEXT(arm_smccc_hvc)
SECTION_FUNC(TEXT, arm_smccc_hvc)
	SMCCC	hvc
