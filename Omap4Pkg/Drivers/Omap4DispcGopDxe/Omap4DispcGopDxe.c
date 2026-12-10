#include <PiDxe.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/FrameBufferBltLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/Omap4DispcLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/GraphicsOutput.h>

#pragma pack (1)
typedef struct {
  VENDOR_DEVICE_PATH          Vendor;
  EFI_DEVICE_PATH_PROTOCOL    End;
} OMAP4_DISPC_DEVICE_PATH;
#pragma pack ()

STATIC OMAP4_DISPC_DEVICE_PATH  mDevicePath = {
  {
    {
      HARDWARE_DEVICE_PATH,
      HW_VENDOR_DP,
      { (UINT8)sizeof (VENDOR_DEVICE_PATH), (UINT8)(sizeof (VENDOR_DEVICE_PATH) >> 8) }
    },
    // {8D0C7B2A-5E61-4F38-9C1A-2B7E4D9F3A65}
    { 0x8d0c7b2a, 0x5e61, 0x4f38, { 0x9c, 0x1a, 0x2b, 0x7e, 0x4d, 0x9f, 0x3a, 0x65 }
    }
  },
  {
    END_DEVICE_PATH_TYPE,
    END_ENTIRE_DEVICE_PATH_SUBTYPE,
    { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 }
  }
};

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL          mGop;
STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE     mGopMode;
STATIC EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  mModeInfo;
STATIC FRAME_BUFFER_CONFIGURE                *mBltConfig;

STATIC
EFI_STATUS
EFIAPI
GopQueryMode (
  IN  EFI_GRAPHICS_OUTPUT_PROTOCOL          *This,
  IN  UINT32                                ModeNumber,
  OUT UINTN                                 *SizeOfInfo,
  OUT EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  **Info
  )
{
  if ((SizeOfInfo == NULL) || (Info == NULL) || (ModeNumber != 0)) {
    return EFI_INVALID_PARAMETER;
  }

  *Info = AllocateCopyPool (sizeof (mModeInfo), &mModeInfo);
  if (*Info == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  *SizeOfInfo = sizeof (mModeInfo);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
GopBlt (
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL       *This,
  IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL      *BltBuffer OPTIONAL,
  IN EFI_GRAPHICS_OUTPUT_BLT_OPERATION  BltOperation,
  IN UINTN                              SourceX,
  IN UINTN                              SourceY,
  IN UINTN                              DestinationX,
  IN UINTN                              DestinationY,
  IN UINTN                              Width,
  IN UINTN                              Height,
  IN UINTN                              Delta OPTIONAL
  )
{
  return FrameBufferBlt (
           mBltConfig,
           BltBuffer,
           BltOperation,
           SourceX,
           SourceY,
           DestinationX,
           DestinationY,
           Width,
           Height,
           Delta
           );
}

STATIC
EFI_STATUS
EFIAPI
GopSetMode (
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL  *This,
  IN UINT32                        ModeNumber
  )
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  Black;

  if (ModeNumber != 0) {
    return EFI_UNSUPPORTED;
  }

  ZeroMem (&Black, sizeof (Black));
  return GopBlt (
           This,
           &Black,
           EfiBltVideoFill,
           0,
           0,
           0,
           0,
           mModeInfo.HorizontalResolution,
           mModeInfo.VerticalResolution,
           0
           );
}

STATIC
VOID
RegisterFrameBuffer (
  IN EFI_PHYSICAL_ADDRESS  Base,
  IN UINTN                 Size
  )
{
  EFI_STATUS  Status;

  Status = gDS->AddMemorySpace (
                  EfiGcdMemoryTypeMemoryMappedIo,
                  Base,
                  Size,
                  EFI_MEMORY_UC | EFI_MEMORY_WC | EFI_MEMORY_XP
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "%a: AddMemorySpace: %r\n", __func__, Status));
    return;
  }

  Status = gDS->SetMemorySpaceAttributes (Base, Size, EFI_MEMORY_UC | EFI_MEMORY_XP);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "%a: SetMemorySpaceAttributes: %r\n", __func__, Status));
  }
}

EFI_STATUS
EFIAPI
Omap4DispcGopInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  OMAP4_DISPC_GFX_LAYER  Layer;
  RETURN_STATUS          Status;
  UINTN                  FrameBufferSize;
  UINTN                  ConfigSize;
  EFI_HANDLE             Handle;

  Status = Omap4DispcGetGfxLayer (&Layer);
  if (RETURN_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "%a: no usable DISPC graphics layer: %r\n", __func__, Status));
    return EFI_UNSUPPORTED;
  }

  DEBUG ((
    DEBUG_INFO,
    "%a: framebuffer 0x%x, %ux%u, stride %u, format 0x%x\n",
    __func__,
    Layer.FrameBufferBase,
    Layer.Width,
    Layer.Height,
    Layer.Stride,
    Layer.Format
    ));

  Status = Omap4DispcSetGfxXrgb ();
  if (RETURN_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "%a: could not switch layer to XRGB: %r\n", __func__, Status));
  }

  FrameBufferSize = ALIGN_VALUE (Layer.Stride * Layer.Height, EFI_PAGE_SIZE);
  RegisterFrameBuffer (Layer.FrameBufferBase, FrameBufferSize);

  mModeInfo.Version              = 0;
  mModeInfo.HorizontalResolution = Layer.Width;
  mModeInfo.VerticalResolution   = Layer.Height;
  mModeInfo.PixelFormat          = PixelBlueGreenRedReserved8BitPerColor;
  mModeInfo.PixelsPerScanLine    = Layer.Stride / 4;

  mGopMode.MaxMode         = 1;
  mGopMode.Mode            = 0;
  mGopMode.Info            = &mModeInfo;
  mGopMode.SizeOfInfo      = sizeof (mModeInfo);
  mGopMode.FrameBufferBase = Layer.FrameBufferBase;
  mGopMode.FrameBufferSize = Layer.Stride * Layer.Height;

  ConfigSize = 0;
  Status     = FrameBufferBltConfigure ((VOID *)Layer.FrameBufferBase, &mModeInfo, NULL, &ConfigSize);
  ASSERT (Status == RETURN_BUFFER_TOO_SMALL);
  mBltConfig = AllocatePool (ConfigSize);
  if (mBltConfig == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = FrameBufferBltConfigure ((VOID *)Layer.FrameBufferBase, &mModeInfo, mBltConfig, &ConfigSize);
  if (RETURN_ERROR (Status)) {
    FreePool (mBltConfig);
    return EFI_DEVICE_ERROR;
  }

  mGop.QueryMode = GopQueryMode;
  mGop.SetMode   = GopSetMode;
  mGop.Blt       = GopBlt;
  mGop.Mode      = &mGopMode;

  Omap4DispcConsoleStop ();

  Handle = NULL;
  return gBS->InstallMultipleProtocolInterfaces (
                &Handle,
                &gEfiGraphicsOutputProtocolGuid,
                &mGop,
                &gEfiDevicePathProtocolGuid,
                &mDevicePath,
                NULL
                );
}
