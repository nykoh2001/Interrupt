#include "main.h"
#include <stdio.h>

#define DEBOUNCE_MS 50u

volatile uint32_t ms_ticks = 0;       // incremented every 1 ms by SysTick_Handler
static volatile uint32_t last_press_ms = 0;
static volatile uint8_t first_press = 1;
static uint8_t debounce_accept(void);

int main(void)
{
	// Button input -> Interrupt -> LED output w. Debounce
	// PA0: Blue User Button
	// PG13: Internal Green LED
	// 1. Configure Clock and Button/LED GPIO
	RCC->AHB1ENR |= (1u | (1u << 6)); // Enabling AHB1 for port A, G
	RCC->APB2ENR |= 1u << 14; // Enabling APB2

	GPIOA->MODER &= ~((1u << 2) - 1u); // PA0 mode = 00 (input)

	GPIOG-> MODER &= ~(((1u << 2) - 1u) << (2 * 13));
	GPIOG->MODER |= 1u << (2 * 13); // PG13 mode = 01 (G/P output)

	// 2. SYSCFG
	// SYSCFG_EXTICR1 -> 0b0000: PA0 -> Interrupt
	SYSCFG->EXTICR[0] &= ~((1u << 4) - 1u);

	// 3. EXTI (RM - p. 386)
	EXTI->IMR |= 1u; // Unmask line 0
	EXTI->RTSR |= 1u; // Rising trigger enabled for line 0

	// TODO: NVIC_ICPR -> clear pending


	// 4. SysTick: 1 ms tick for debounce timing
	SysTick_Config(SystemCoreClock / 1000u); // tick++ for every 1ms -> decouple debouncing interval & systik load config

	// 5. NVIC (RM - p.371)
	// Enable EXTI0_IRQHandler, in position 6 - Vector Name in Startup code (l. 152)
	NVIC_EnableIRQ(EXTI0_IRQn);

  while (1)
  {
  }
}

// 6. Interrupt Handler
// TODO: EXTI10_15Handler -> priorities when there are multiple active pending bits
// Multiple calls or executions of multiple branches in a single call
void EXTI0_IRQHandler(void) {
	// clear PR first to prevent potential re-entry to write-buffer
	EXTI->PR = 1u; // clear line 0 pending flag

	if (!debounce_accept()) {
		return; // bounce, ignore
	}

	uint8_t ODR_val = (GPIOG->ODR >> 13) & 1u;
	if (ODR_val) {
		GPIOG->BSRR = (1u << (16 + 13)); // BSRR - BR13 = 1
	}
	else {
		GPIOG->BSRR = (1u << 13); // BSRR - BS13 = 1 (ft. PG13 - Green LED)
	}
}


// Returns 1 if this edge is a real press, 0 if it is bounce (within DEBOUNCE_MS of the last accepted one)
static uint8_t debounce_accept(void)
{
	uint32_t now = ms_ticks;
	if (!first_press && (now - last_press_ms) < DEBOUNCE_MS) {
		return 0;
	}
	first_press = 0;
	last_press_ms = now;
	return 1;
}
