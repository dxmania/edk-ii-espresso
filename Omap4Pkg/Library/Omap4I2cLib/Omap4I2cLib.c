#include <Uefi.h>
#include <Library/IoLib.h>
#include <Library/Omap4I2cLib.h>
#include <Library/TimerLib.h>
#include <Register/Omap4430.h>

#define I2C_PSC   (24 - 1)
#define I2C_SCLL  (20 - 7)
#define I2C_SCLH  (20 - 5)

#define I2C_TIMEOUT_US  10000

STATIC
EFI_STATUS
WaitBusFree (
  IN UINTN  Base
  )
{
  UINTN  Elapsed;

  for (Elapsed = 0; Elapsed < I2C_TIMEOUT_US; Elapsed += 10) {
    if ((MmioRead32 (Base + OMAP4_I2C_IRQSTATUS_RAW) & OMAP4_I2C_STAT_BB) == 0) {
      return EFI_SUCCESS;
    }

    MicroSecondDelay (10);
  }

  return EFI_TIMEOUT;
}

EFI_STATUS
Omap4I2cOpen (
  OUT OMAP4_I2C_BUS  *Bus,
  IN  UINTN          Base
  )
{
  UINTN  Elapsed;

  Bus->Base      = Base;
  Bus->SavedSysc = MmioRead32 (Base + OMAP4_I2C_SYSC) & ~(UINT32)OMAP4_I2C_SYSC_SRST;

  // reset only completes while the module is enabled
  MmioWrite32 (Base + OMAP4_I2C_CON, 0);
  MmioWrite32 (Base + OMAP4_I2C_SYSC, OMAP4_I2C_SYSC_SRST);
  MmioWrite32 (Base + OMAP4_I2C_CON, OMAP4_I2C_CON_EN);
  for (Elapsed = 0; (MmioRead32 (Base + OMAP4_I2C_SYSS) & OMAP4_I2C_SYSS_RDONE) == 0; Elapsed += 10) {
    if (Elapsed >= I2C_TIMEOUT_US) {
      Omap4I2cClose (Bus);
      return EFI_TIMEOUT;
    }

    MicroSecondDelay (10);
  }

  MmioWrite32 (Base + OMAP4_I2C_CON, 0);
  MmioWrite32 (Base + OMAP4_I2C_SYSC, OMAP4_I2C_SYSC_NO_IDLE);
  MmioWrite32 (Base + OMAP4_I2C_IRQENABLE_CLR, 0xFFFF);
  MmioWrite32 (Base + OMAP4_I2C_PSC, I2C_PSC);
  MmioWrite32 (Base + OMAP4_I2C_SCLL, I2C_SCLL);
  MmioWrite32 (Base + OMAP4_I2C_SCLH, I2C_SCLH);
  MmioWrite32 (Base + OMAP4_I2C_CON, OMAP4_I2C_CON_EN);
  return EFI_SUCCESS;
}

VOID
Omap4I2cClose (
  IN OMAP4_I2C_BUS  *Bus
  )
{
  MmioWrite32 (Bus->Base + OMAP4_I2C_IRQSTATUS, 0xFFFF);
  MmioWrite32 (Bus->Base + OMAP4_I2C_CON, 0);
  MmioWrite32 (Bus->Base + OMAP4_I2C_SYSC, Bus->SavedSysc);
}

STATIC
EFI_STATUS
Message (
  IN     UINTN    Base,
  IN     UINT8    Address,
  IN OUT UINT8    *Buffer,
  IN     UINTN    Length,
  IN     BOOLEAN  Write,
  IN     BOOLEAN  Stop
  )
{
  UINTN   Index;
  UINTN   Idle;
  UINT32  Control;
  UINT32  Status;

  Control = OMAP4_I2C_CON_EN | OMAP4_I2C_CON_MST | OMAP4_I2C_CON_STT;
  if (Write) {
    Control |= OMAP4_I2C_CON_TRX;
  }

  if (Stop) {
    Control |= OMAP4_I2C_CON_STP;
  }

  // both FIFO thresholds at one byte
  MmioWrite32 (Base + OMAP4_I2C_BUF, OMAP4_I2C_BUF_TXFIFO_CLR | OMAP4_I2C_BUF_RXFIFO_CLR);
  MmioWrite32 (Base + OMAP4_I2C_IRQSTATUS, 0xFFFF);
  MmioWrite32 (Base + OMAP4_I2C_SA, Address);
  MmioWrite32 (Base + OMAP4_I2C_CNT, (UINT32)Length);
  MmioWrite32 (Base + OMAP4_I2C_CON, Control);

  Index = 0;
  Idle  = 0;
  while (Idle < I2C_TIMEOUT_US) {
    Status = MmioRead32 (Base + OMAP4_I2C_IRQSTATUS_RAW);

    if ((Status & OMAP4_I2C_STAT_AL) != 0) {
      return EFI_DEVICE_ERROR;
    }

    if ((Status & OMAP4_I2C_STAT_NACK) != 0) {
      MmioWrite32 (Base + OMAP4_I2C_IRQSTATUS, OMAP4_I2C_STAT_NACK);
      MmioOr32 (Base + OMAP4_I2C_CON, OMAP4_I2C_CON_STP);
      WaitBusFree (Base);
      return EFI_NOT_FOUND;
    }

    if (!Write && ((Status & OMAP4_I2C_STAT_RRDY) != 0) && (Index < Length)) {
      Buffer[Index++] = (UINT8)MmioRead32 (Base + OMAP4_I2C_DATA);
      MmioWrite32 (Base + OMAP4_I2C_IRQSTATUS, OMAP4_I2C_STAT_RRDY);
      Idle = 0;
      continue;
    }

    if (Write && ((Status & OMAP4_I2C_STAT_XRDY) != 0) && (Index < Length)) {
      MmioWrite32 (Base + OMAP4_I2C_DATA, Buffer[Index++]);
      MmioWrite32 (Base + OMAP4_I2C_IRQSTATUS, OMAP4_I2C_STAT_XRDY);
      Idle = 0;
      continue;
    }

    if ((Status & OMAP4_I2C_STAT_ARDY) != 0) {
      MmioWrite32 (Base + OMAP4_I2C_IRQSTATUS, OMAP4_I2C_STAT_ARDY);
      return (Index == Length) ? EFI_SUCCESS : EFI_DEVICE_ERROR;
    }

    MicroSecondDelay (5);
    Idle += 5;
  }

  return EFI_TIMEOUT;
}

EFI_STATUS
Omap4I2cTransfer (
  IN  OMAP4_I2C_BUS  *Bus,
  IN  UINT8          Address,
  IN  CONST UINT8    *WriteBuffer  OPTIONAL,
  IN  UINTN          WriteLength,
  OUT UINT8          *ReadBuffer   OPTIONAL,
  IN  UINTN          ReadLength
  )
{
  EFI_STATUS  Status;

  if ((WriteLength == 0) && (ReadLength == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = WaitBusFree (Bus->Base);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (WriteLength != 0) {
    Status = Message (Bus->Base, Address, (UINT8 *)WriteBuffer, WriteLength, TRUE, ReadLength == 0);
  }

  if (!EFI_ERROR (Status) && (ReadLength != 0)) {
    Status = Message (Bus->Base, Address, ReadBuffer, ReadLength, FALSE, TRUE);
  }

  return Status;
}
