# Interrupt

## 0. Intro
Board: STM32F429I-DISC1
[Reference Manual(RM)](https://github.com/user-attachments/files/36097117/1.RM0090-stm32f429.pdf)


Bare-metal button-interrupt demo for the STM32F429I-DISC1. Pressing the blue
user button (PA0) raises an EXTI interrupt, and the handler toggles the green LED
(PG13) after software debouncing. No HAL; only CMSIS headers are used.

## 1. Implementation flow

Initialisation in `main()`, in order:

1. **RCC:** enable GPIOA, GPIOG (`AHB1ENR` bits 0, 6) and SYSCFG (`APB2ENR` bit 14).
2. **GPIO:** PA0 as input (`MODER` = 00); PG13 as general-purpose output (`MODER` = 01).
3. **SYSCFG:** `EXTICR1[3:0]` = 0000 routes port A to EXTI line 0.
4. **EXTI:** unmask line 0 (`IMR`), select rising-edge trigger (`RTSR`).
5. **SysTick:** `SysTick_Config(SystemCoreClock / 1000)` creates a 1 ms tick that increments `ms_ticks`.
6. **NVIC:** `NVIC_EnableIRQ(EXTI0_IRQn)` enables IRQ 6.

After that, `main()` idles in `while (1)`; all work happens in interrupts.

## 2. ISR registration and calling

### Registration (what connects a handler to an interrupt)

```
 Flash: vector table (Core/Startup/startup_stm32f429zitx.s)
 ┌─────────────────────────────────────────────────────────┐
 │ +0x00  initial stack pointer                            │
 │ +0x04  Reset_Handler                                    │
 │  ...                                                    │
 │ +0x3C  SysTick_Handler   (weak alias to Default_Handler)│ ─► overridden in stm32f4xx_it.c
 │  ...                                                    │
 │ +0x58  EXTI0_IRQHandler  (weak alias, IRQ position 6)   │ ─► overridden in main.c
 └─────────────────────────────────────────────────────────┘
```

- The vector table lists a handler name for every interrupt. Each name is a *weak*
  symbol that defaults to `Default_Handler` (an infinite loop).
- Defining a function with the exact same name in C (`EXTI0_IRQHandler`,
  `SysTick_Handler`) gives the linker a strong symbol, which replaces the weak one.
  A typo in the name means the handler is never called.
- Registration is therefore done at link time. At run time, the only step is
  enabling the interrupt in the NVIC (`NVIC_EnableIRQ`).
- `debounce_accept()` is a plain `static` function. It is not in the vector table;
  it is called by `EXTI0_IRQHandler`.

### Calling (what happens on each button edge)

```
 PA0 pin        EXTI              NVIC               CPU
   │ rising edge ─►│ PR bit0 = 1     │                  │
   │               │ (IMR + RTSR ok) │                  │
   │               │ ── request ────►│ IRQ6 pending ───►│ stack context,
   │               │                 │                  │ read vector +0x58
   │               │                 │                  ▼
   │               │                 │         EXTI0_IRQHandler()
   │               │◄────────────────┼──────── 1. EXTI->PR = 1  (clear flag)
   │               │                 │                  ├─ 2. debounce_accept()
   │               │                 │                  │      too soon? ─► return
   │               │                 │                  └─ 3. toggle PG13 (BSRR)
   ▼               ▼                 ▼                  ▼ unstack, resume main loop
```

- **Step 1** clears the pending flag. `PR` is write-1-to-clear and is not cleared
  by hardware on exit; skipping it makes the ISR re-enter endlessly.
- **Step 2** decides whether the edge is a real press (see below).
- **Step 3** reads `ODR` bit 13 and writes `BSRR` (BS13 to set, BR13 to reset), so
  the write is atomic.

SysTick is the second interrupt in the system. It fires every 1 ms and only
increments `ms_ticks`. It has the lowest priority, so it never preempts the EXTI
handler, and `ms_ticks` stays stable while the EXTI handler reads it.

## 3. Debouncing

### What it is

A mechanical button does not make clean contact. When the contacts close, they
physically bounce for roughly 1–10 ms (sometimes longer), so the electrical signal
flips several times before settling:

```
 ideal:   ____________┌────────────────
 actual:  ____________┌┐┌┐┌─┐┌─────────
                      └ bounce window ┘
```

Debouncing is ignoring those extra transitions so that one physical press counts
as one event.

### Why it is required

The MCU samples edges far faster than the bounce lasts, so one press produces
several rising edges, and therefore several EXTI interrupts. With a "set LED on"
action this is harmless, but with a toggle each bounce flips the LED again: an odd
number of bounces toggles it, an even number leaves it unchanged. The result is
an LED that responds randomly to presses.

### How it works here

Timestamp-based filtering, using the SysTick millisecond counter:

```
 ms_ticks :   0   1   2   3  ...  50  ...  120
 edges    :   ↑   ↑↑  ↑                       ↑
 verdict  :   ✔   ✘✘  ✘                       ✔
             accept ignore (within 50 ms)    accept
             last=0                          last=120
```

`debounce_accept()` works as follows:

1. Read `now = ms_ticks`.
2. If this is not the first press and `now - last_press_ms < DEBOUNCE_MS` (50 ms),
   return 0: the edge is bounce and the handler returns without touching the LED.
3. Otherwise store `last_press_ms = now` and return 1: it is a real press, so the
   handler toggles the LED.

Details:
- Bounce edges cluster within a few ms of the first edge, so they fall inside the
  50 ms window; a deliberate second press comes later than that and is accepted.
- The unsigned subtraction `now - last_press_ms` stays correct when `ms_ticks`
  wraps around.
- `first_press` lets a press in the first 50 ms after boot be accepted.
- Only the rising edge (press) triggers the interrupt, so release bounce never
  reaches the handler.
- `ms_ticks`, `last_press_ms` and `first_press` are `volatile` because they are
  shared between interrupt context and the compiler's optimised code.
- The handler does no waiting; it just compares two numbers and returns, which
  keeps the ISR short.
