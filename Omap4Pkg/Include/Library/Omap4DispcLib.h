#ifndef OMAP4_DISPC_LIB_H_
#define OMAP4_DISPC_LIB_H_

#include <Base.h>

typedef struct {
  UINTN     FrameBufferBase;
  UINT32    Width;            // pixels
  UINT32    Height;           // pixels
  UINT32    Stride;           // bytes per row
  UINT32    Format;           // OMAP4_DISPC_FORMAT_*
} OMAP4_DISPC_GFX_LAYER;

RETURN_STATUS
EFIAPI
Omap4DispcGetGfxLayer (
  OUT OMAP4_DISPC_GFX_LAYER  *Layer
  );

RETURN_STATUS
EFIAPI
Omap4DispcSetGfxXrgb (
  VOID
  );

VOID
EFIAPI
Omap4DispcConsoleWrite (
  IN CONST UINT8  *Buffer,
  IN UINTN        Length
  );

VOID
EFIAPI
Omap4DispcConsoleStop (
  VOID
  );

#endif
