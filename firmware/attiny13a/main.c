#include "board.h"
#include "soft_i2c_slave.h"
#include "tnb_slave_lite.h"

#include <avr/io.h>

/*
 * 主循环以 SoftI2c_Poll 为主。空闲时用忙等计数近似 1s 心跳
 * （内部 RC 精度有限，uptime 仅作健康示意）。
 *
 * F_CPU 编译符号为 9600000，但默认 lfuse=0x7A 实际 ≈1.2 MHz（CKDIV8）。
 * soft-I2C 以指令周期跑，与 F_CPU 宏无关；主机侧需降速（约 20 kHz）。
 */
#ifndef F_CPU
#define F_CPU 9600000UL
#endif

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

    /* 粗略空闲节拍：约数百万次空转 ~1s（随优化变化，可接受） */
    if (++idle >= 600000UL)
    {
      idle = 0U;
      TnbLite_Tick1s();
    }
  }
  return 0;
}
