#include "board.h"
#include "soft_i2c_slave.h"
#include "tnb_slave_lite.h"

#include <avr/io.h>

/*
 * SoftI2c_Poll 为主。空闲计数近似 1s 心跳（内部 RC + -Os，仅示意）。
 *
 * Makefile F_CPU=1200000 匹配默认 lfuse=0x7A（9.6 MHz÷8）。
 * soft-I2C 按指令周期跑；主机 Node Bus 宜约 10 kHz。
 */

int main(void)
{
  uint32_t idle = 0U;

  Board_Init();
  TnbLite_Init();
  SoftI2c_Init(TnbLite_Addr(),
               TnbLite_OnWriteByte,
               TnbLite_OnReadByte,
               TnbLite_OnStop);

  for (;;)
  {
    SoftI2c_Poll();

    if (++idle >= BOARD_IDLE_LOOPS_1S)
    {
      idle = 0U;
      TnbLite_Tick1s();
    }
  }
  return 0;
}
