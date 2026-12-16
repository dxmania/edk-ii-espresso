#include <Uefi.h>
#include <Library/Omap4RuntimeMmioLib.h>
#include <Register/Omap4430.h>

extern UINTN  mOmap4TimerBase;

RETURN_STATUS
EFIAPI
Omap4TimerLibConstructor (
  VOID
  );

EFI_STATUS
EFIAPI
Omap4TimerLibRuntimeConstructor (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  Status = Omap4TimerLibConstructor ();
  if (RETURN_ERROR (Status)) {
    return Status;
  }

  return Omap4RegisterRuntimeMmio (&mOmap4TimerBase, OMAP4_DMTIMER_TCRR + sizeof (UINT32));
}
