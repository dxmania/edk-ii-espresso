#include <Uefi.h>
#include <Library/Omap4RuntimeMmioLib.h>

extern UINTN  mOmap4PrmRstCtrl;

EFI_STATUS
EFIAPI
Omap4ResetSystemLibRuntimeConstructor (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  return Omap4RegisterRuntimeMmio (&mOmap4PrmRstCtrl, sizeof (UINT32));
}
