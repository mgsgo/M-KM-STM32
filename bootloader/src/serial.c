/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * serial.c - serial-number words and one-time device-ID generation.
 *
 * Generation (only on parts whose UID reads invalid and whose device-ID page
 * is missing or corrupt). The algorithm is not an interface; this one mixes:
 *   - a hash of the never-initialised SRAM window 0x20002000..0x20002FFF
 *     (link.ld keeps .data/.bss below it and the stack above it, so it still
 *     holds power-up / previous-run contents at this point);
 *   - for each of the three words, 512 conversions of the internal
 *     temperature sensor (ADC1 channel 16, shortest sample time), each
 *     combined with the running SysTick counter;
 *   - a 32-bit avalanche finaliser per word.
 */
#include "serial.h"
#include "flash.h"
#include "flash_layout.h"
#include "mcu_regs.h"

#define ENTROPY_START   0x20002000ul
#define ENTROPY_END     0x20003000ul
#define ADC_SAMPLES     512u
#define ADC_EOC_POLLS   2000u

#define FNV_OFFSET      0x811C9DC5ul
#define FNV_PRIME       0x01000193ul

static uint32_t rotl32(uint32_t x, unsigned n)
{
    return (x << n) | (x >> (32u - n));
}

static uint32_t avalanche(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x85EBCA6Bul;
    x ^= x >> 13;
    x *= 0xC2B2AE35ul;
    x ^= x >> 16;
    return x;
}

static uint32_t hash_sram_window(void)
{
    uint32_t h = FNV_OFFSET;

    for (const volatile uint32_t *p = (const volatile uint32_t *)ENTROPY_START;
         p < (const volatile uint32_t *)ENTROPY_END; p++) {
        h ^= *p;
        h *= FNV_PRIME;
    }
    return h;
}

static void adc_start(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    ADC1->CR2 = ADC_CR2_ADON | ADC_CR2_TSVREFE;          /* power up */
    for (volatile unsigned i = 0u; i < 2000u; i++) {      /* > t_STAB */
    }
    ADC1->SMPR1 &= ~(7ul << ((ADC_CHANNEL_TEMP - 10u) * 3u)); /* 1.5 cycles */
    ADC1->SQR1 = 0u;                                      /* one conversion */
    ADC1->SQR3 = ADC_CHANNEL_TEMP;
    ADC1->CR2 = ADC_CR2_ADON | ADC_CR2_TSVREFE | ADC_CR2_EXTTRIG |
                ADC_CR2_EXTSEL_SWSTART;
}

static uint32_t adc_sample(void)
{
    unsigned polls = ADC_EOC_POLLS;

    ADC1->CR2 |= ADC_CR2_SWSTART;
    while ((ADC1->SR & ADC_SR_EOC) == 0u && polls != 0u)
        polls--;
    return ADC1->DR & 0xFFFFu;                           /* clears EOC */
}

static void adc_stop(void)
{
    ADC1->CR2 = 0u;
    RCC->APB2ENR &= ~RCC_APB2ENR_ADC1EN;
}

static void generate(uint32_t w[3])
{
    uint32_t seed = hash_sram_window();

    adc_start();
    for (unsigned i = 0u; i < 3u; i++) {
        uint32_t acc = seed ^ (0x9E3779B9ul * (i + 1u));

        for (unsigned k = 0u; k < ADC_SAMPLES; k++) {
            acc ^= adc_sample() ^ (SysTick->VAL << 12);
            acc = rotl32(acc * FNV_PRIME, 7u);
        }
        w[i] = avalanche(acc);
        seed = avalanche(seed + w[i]);
    }
    adc_stop();

    if (!km_uid_is_valid(w[0], w[1], w[2]))
        w[0] ^= KM_IDGEN_FIXUP_XOR;
}

/* Erase the device-ID page and write the record. Failures are ignored: the
 * words are still used for this session (spec 02 section 2.2). */
static void store(const uint32_t w[3])
{
    uint32_t rec[KM_IDREC_WORDS];

    rec[0] = KM_IDREC_MAGIC;
    rec[1] = w[0];
    rec[2] = w[1];
    rec[3] = w[2];
    rec[4] = km_idrec_check(w[0], w[1], w[2]);

    fl_unlock();
    if (fl_erase_page(KM_IDPAGE_ADDR) == FL_OK)
        (void)fl_program(KM_IDPAGE_ADDR, (const uint8_t *)rec, KM_IDREC_SIZE);
    fl_lock();
}

void serial_select(uint32_t words[3])
{
    const volatile uint32_t *page = (const volatile uint32_t *)KM_IDPAGE_ADDR;
    uint32_t rec[KM_IDREC_WORDS];

    words[0] = UID_W0;
    words[1] = UID_W1;
    words[2] = UID_W2;
    if (km_uid_is_valid(words[0], words[1], words[2]))
        return;

    for (unsigned i = 0u; i < KM_IDREC_WORDS; i++)
        rec[i] = page[i];
    if (km_idrec_is_valid(rec)) {
        words[0] = rec[1];
        words[1] = rec[2];
        words[2] = rec[3];
        return;
    }

    generate(words);
    store(words);
}
