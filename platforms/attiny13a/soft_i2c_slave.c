#include "soft_i2c_slave.h"
#include <avr/io.h>

/*
 * Soft I2C slave @ ~1.2 MHz. Bounded SCL waits + release-on-abort so a master
 * timeout cannot leave SDA stuck low (false ACK storm). Writes buffered until STOP.
 */

#define SCL_MASK ((uint8_t)(1U << SOFT_I2C_SCL_BIT))
#define SDA_MASK ((uint8_t)(1U << SOFT_I2C_SDA_BIT))
/* Bit-edge wait: longer than a HAL byte; abort if master dies. */
#define SCL_TO   25000U
/*
 * STOP while SCL stays high with SDA high. Must be:
 *   > one data-bit SCL-high (~50 us @ 10 kHz)  — no false STOP mid-byte
 *   < master gap before next START (HAL_Delay 5 ms on ReadReg)
 * Old TO=25000 (~200 ms) ate the following Master_Receive as a fake
 * write data byte inside the same Poll — reads always failed.
 */
#define STOP_TO  400U
#define WBUF_MAX 2U

static uint8_t s_addr;
static soft_i2c_write_byte_fn s_on_write;
static soft_i2c_read_byte_fn  s_on_read;
static soft_i2c_stop_fn       s_on_stop;
static uint8_t s_sda_last;
static uint8_t s_wbuf[WBUF_MAX];
static uint8_t s_wlen;
static uint8_t s_ab; /* set by wait_* on timeout */

static void sda_release(void) { DDRB &= (uint8_t)~SDA_MASK; }
static void sda_low(void) { PORTB &= (uint8_t)~SDA_MASK; DDRB |= SDA_MASK; }
static void scl_release(void) { DDRB &= (uint8_t)~SCL_MASK; }
static uint8_t scl_hi(void) { return (PINB & SCL_MASK) != 0U; }
static uint8_t sda_hi(void) { return (PINB & SDA_MASK) != 0U; }

static void wlo(void)
{
  uint16_t n = SCL_TO;
  while (scl_hi()) { if (--n == 0U) { s_ab = 1U; return; } }
}
static void whi(void)
{
  uint16_t n = SCL_TO;
  while (!scl_hi()) { if (--n == 0U) { s_ab = 1U; return; } }
}

/* 0=abort 1=data 2=stop — after ACK, SCL is low, SDA released */
static uint8_t next_byte_or_stop(uint8_t *msb)
{
  uint16_t idle = STOP_TO;
  uint8_t sample;
  whi(); if (s_ab) { return 0U; }
  sample = sda_hi() ? 1U : 0U;
  while (scl_hi())
  {
    sample = sda_hi() ? 1U : 0U;
    /* Sr: SDA falls while SCL high — end write txn (master will address again). */
    if (sample == 0U)
    {
      idle = STOP_TO;
      /* Still might be data MSB=0: wait for SCL↓ */
    }
    else
    {
      if (--idle == 0U) { return 2U; }
    }
  }
  *msb = sample;
  return 1U;
}

static uint8_t recv_byte(void)
{
  uint8_t v = 0U;
  uint8_t i;
  for (i = 0U; i < 8U; i++)
  {
    wlo(); if (s_ab) { return 0U; }
    sda_release();
    whi(); if (s_ab) { return 0U; }
    v = (uint8_t)((v << 1) | (sda_hi() ? 1U : 0U));
  }
  return v;
}

static uint8_t recv_from_msb(uint8_t v)
{
  uint8_t i;
  for (i = 0U; i < 7U; i++)
  {
    wlo(); if (s_ab) { return 0U; }
    sda_release();
    whi(); if (s_ab) { return 0U; }
    v = (uint8_t)((v << 1) | (sda_hi() ? 1U : 0U));
  }
  return v;
}

static void send_byte(uint8_t v)
{
  uint8_t i;
  for (i = 0U; i < 8U; i++)
  {
    wlo(); if (s_ab) { return; }
    if ((v & 0x80U) != 0U) { sda_release(); } else { sda_low(); }
    whi(); if (s_ab) { return; }
    v = (uint8_t)(v << 1);
  }
}

static void send_ack(void)
{
  wlo(); if (s_ab) { return; }
  sda_low();
  whi(); if (s_ab) { return; }
  wlo(); if (s_ab) { return; }
  sda_release();
}

static void flush_writes(void)
{
  uint8_t i;
  if (s_on_write != 0)
  {
    for (i = 0U; i < s_wlen; i++) { s_on_write(s_wbuf[i]); }
  }
  s_wlen = 0U;
}

void SoftI2c_Init(uint8_t addr7,
                  soft_i2c_write_byte_fn on_write,
                  soft_i2c_read_byte_fn on_read,
                  soft_i2c_stop_fn on_stop)
{
  s_addr = (uint8_t)(addr7 & 0x7FU);
  s_on_write = on_write;
  s_on_read = on_read;
  s_on_stop = on_stop;
  s_wlen = 0U;
  PORTB &= (uint8_t)~(SCL_MASK | SDA_MASK);
  sda_release();
  scl_release();
  s_sda_last = sda_hi() ? 1U : 0U;
}

void SoftI2c_Poll(void)
{
  uint8_t now = sda_hi() ? 1U : 0U;
  uint8_t byte;
  uint8_t msb;
  uint8_t w;

  if (!((s_sda_last != 0U) && (now == 0U) && scl_hi()))
  {
    s_sda_last = now;
    return;
  }
  s_sda_last = 0U;
  s_wlen = 0U;
  s_ab = 0U;

  byte = recv_byte();
  if (s_ab) { goto done; }
  if ((byte >> 1) != s_addr) { goto done; } /* SDA released = NACK */

  if ((byte & 1U) == 0U)
  {
    send_ack();
    if (s_ab) { goto done; }
    for (;;)
    {
      w = next_byte_or_stop(&msb);
      if (w == 0U) { goto done; }
      if (w == 2U) { break; }
      byte = recv_from_msb(msb);
      if (s_ab) { goto done; }
      send_ack();
      if (s_ab) { goto done; }
      if (s_wlen < WBUF_MAX) { s_wbuf[s_wlen++] = byte; }
    }
    flush_writes();
  }
  else
  {
    /* ACK address immediately (same as write). on_read() must NOT run before
     * ACK — at 1.2 MHz it misses the ACK clock and Master_Receive sees NACK. */
    send_ack();
    if (s_ab) { goto done; }
    for (;;)
    {
      byte = (s_on_read != 0) ? s_on_read() : 0xFFU;
      send_byte(byte);
      if (s_ab) { goto done; }
      wlo(); if (s_ab) { goto done; }
      sda_release();
      whi(); if (s_ab) { goto done; }
      if (sda_hi()) { break; } /* master NACK */
    }
  }
  if (s_on_stop != 0) { s_on_stop(); }
done:
  s_wlen = 0U;
  sda_release();
  scl_release();
  s_sda_last = sda_hi() ? 1U : 0U;
}
