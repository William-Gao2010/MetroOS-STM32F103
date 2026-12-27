  .syntax unified
  .cpu cortex-m3
  .fpu softvfp
  .thumb

.global g_pfnVectors
.global Reset_Handler
.global Default_Handler

.section .isr_vector,"a",%progbits
.type g_pfnVectors, %object
g_pfnVectors:
  .word _estack
  .word Reset_Handler
  .word Default_Handler        /* NMI */
  .word Default_Handler        /* HardFault */
  .word Default_Handler        /* MemManage */
  .word Default_Handler        /* BusFault */
  .word Default_Handler        /* UsageFault */
  .word 0
  .word 0
  .word 0
  .word 0
  .word Default_Handler        /* SVCall */
  .word Default_Handler        /* DebugMonitor */
  .word 0
  .word Default_Handler        /* PendSV */
  .word SysTick_Handler        /* SysTick */

.section .text.Reset_Handler
.weak Reset_Handler
.type Reset_Handler, %function
Reset_Handler:
  ldr r0, =_estack
  mov sp, r0

  /* Copy .data from FLASH to RAM */
  ldr r0, =_sdata
  ldr r1, =_edata
  ldr r2, =_sidata
copy_data_loop:
  cmp r0, r1
  bge zero_bss_init
  ldr r3, [r2], #4
  str r3, [r0], #4
  b copy_data_loop

zero_bss_init:
  ldr r0, =_sbss
  ldr r1, =_ebss
  movs r2, #0
zero_bss_loop:
  cmp r0, r1
  bge call_main
  str r2, [r0], #4
  b zero_bss_loop

call_main:
  bl main
  b .

.section .text.Default_Handler,"ax",%progbits
Default_Handler:
  b .

.weak SysTick_Handler
.thumb_set SysTick_Handler, Default_Handler
