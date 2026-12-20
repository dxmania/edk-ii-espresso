#ifndef OMAP4_I2C_LIB_H_
#define OMAP4_I2C_LIB_H_

#include <Uefi.h>

typedef struct {
  UINTN     Base;
  UINT32    SavedSysc;
} OMAP4_I2C_BUS;

EFI_STATUS
Omap4I2cOpen (
  OUT OMAP4_I2C_BUS  *Bus,
  IN  UINTN          Base
  );

VOID
Omap4I2cClose (
  IN OMAP4_I2C_BUS  *Bus
  );

EFI_STATUS
Omap4I2cTransfer (
  IN  OMAP4_I2C_BUS  *Bus,
  IN  UINT8          Address,
  IN  CONST UINT8    *WriteBuffer  OPTIONAL,
  IN  UINTN          WriteLength,
  OUT UINT8          *ReadBuffer   OPTIONAL,
  IN  UINTN          ReadLength
  );

#endif
