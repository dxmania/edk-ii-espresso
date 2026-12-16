#include <PiDxe.h>
#include <Guid/EventGroup.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/Omap4RuntimeMmioLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeLib.h>

#define MAX_RUNTIME_POINTERS  4

STATIC UINTN      *mPointers[MAX_RUNTIME_POINTERS];
STATIC UINTN      mPointerCount;
STATIC EFI_EVENT  mVirtualAddressChangeEvent;

STATIC
VOID
EFIAPI
ConvertPointers (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  UINTN  Index;

  for (Index = 0; Index < mPointerCount; Index++) {
    EfiConvertPointer (0, (VOID **)mPointers[Index]);
  }
}

EFI_STATUS
EFIAPI
Omap4RegisterRuntimeMmio (
  IN OUT UINTN  *Address,
  IN     UINTN  Length
  )
{
  EFI_PHYSICAL_ADDRESS             Base;
  UINT64                           Size;
  EFI_GCD_MEMORY_SPACE_DESCRIPTOR  Descriptor;
  EFI_STATUS                       Status;

  if (mPointerCount == MAX_RUNTIME_POINTERS) {
    return EFI_OUT_OF_RESOURCES;
  }

  Base = *Address & ~(UINTN)EFI_PAGE_MASK;
  Size = ALIGN_VALUE (*Address + Length - Base, EFI_PAGE_SIZE);

  Status = gDS->GetMemorySpaceDescriptor (Base, &Descriptor);
  if (EFI_ERROR (Status) || (Descriptor.GcdMemoryType == EfiGcdMemoryTypeNonExistent)) {
    Status = gDS->AddMemorySpace (
                    EfiGcdMemoryTypeMemoryMappedIo,
                    Base,
                    Size,
                    EFI_MEMORY_UC | EFI_MEMORY_RUNTIME
                    );
  } else {
    Status = gDS->SetMemorySpaceCapabilities (
                    Base,
                    Size,
                    Descriptor.Capabilities | EFI_MEMORY_UC | EFI_MEMORY_RUNTIME
                    );
  }

  if (!EFI_ERROR (Status)) {
    Status = gDS->SetMemorySpaceAttributes (Base, Size, EFI_MEMORY_UC | EFI_MEMORY_RUNTIME);
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Omap4RuntimeMmio: 0x%lx not made runtime: %r\n", Base, Status));
    return Status;
  }

  if (mVirtualAddressChangeEvent == NULL) {
    Status = gBS->CreateEventEx (
                    EVT_NOTIFY_SIGNAL,
                    TPL_NOTIFY,
                    ConvertPointers,
                    NULL,
                    &gEfiEventVirtualAddressChangeGuid,
                    &mVirtualAddressChangeEvent
                    );
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  mPointers[mPointerCount++] = Address;
  return EFI_SUCCESS;
}
