#ifndef OMAP4_RUNTIME_MMIO_LIB_H_
#define OMAP4_RUNTIME_MMIO_LIB_H_

#include <Uefi/UefiBaseType.h>

EFI_STATUS
EFIAPI
Omap4RegisterRuntimeMmio (
  IN OUT UINTN  *Address,
  IN     UINTN  Length
  );

#endif
