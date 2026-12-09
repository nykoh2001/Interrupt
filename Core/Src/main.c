#include "main.h"
#include <stdio.h>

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


	// 4. NVIC (RM - p.387)
	// Enable EXTI0_IRQHandler, in position 6 - Vector Name in Startup code (l. 152)
	NVIC_EnableIRQ(EXTI0_IRQn);

	// 6. Debounce
	// TODO: Implement
  while (1)
  {
  }
}

// 5. Interrupt Handler
void EXTI0_IRQHandler(void) {
	// clear PR first to prevent potential re-entry to write-buffer
	EXTI->PR = 1u; // clear line 0 pending flag

	uint8_t ODR_val = (GPIOG->ODR >> 13) & 1u;
	if (ODR_val) {
		GPIOG->BSRR = (1u << (16 + 13)); // BSRR - BR13 = 1
	}
	else {
		GPIOG->BSRR = (1u << 13); // BSRR - BS13 = 1 (ft. PG13 - Green LED)
	}
}
