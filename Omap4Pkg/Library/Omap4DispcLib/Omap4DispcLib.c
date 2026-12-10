#include <Base.h>
#include <Library/IoLib.h>
#include <Library/PcdLib.h>
#include <Library/Omap4DispcLib.h>
#include <Register/Omap4430.h>

#include "ConsoleFont.h"

#define OMAP4_DISPC_GO_POLL_LIMIT  1000000

#define FB_BASE      ((UINTN)FixedPcdGet32 (PcdOmap4DebugFrameBuffer))
#define FB_STRIDE    ((UINTN)FixedPcdGet32 (PcdOmap4DebugFrameBufferStride))
#define FB_WIDTH     ((UINTN)FixedPcdGet32 (PcdOmap4DebugFrameBufferWidth))
#define FB_HEIGHT    ((UINTN)FixedPcdGet32 (PcdOmap4DebugFrameBufferHeight))
#define FB_PORTRAIT  (FixedPcdGet32 (PcdOmap4DebugConsoleRotate) != 0)

#define CONSOLE_WIDTH      (FB_PORTRAIT ? FB_HEIGHT : FB_WIDTH)
#define CONSOLE_HEIGHT     (FB_PORTRAIT ? FB_WIDTH : FB_HEIGHT)
#define CONSOLE_COLUMNS    (CONSOLE_WIDTH / CONSOLE_FONT_WIDTH)
#define CONSOLE_ROWS       (CONSOLE_HEIGHT / CONSOLE_FONT_HEIGHT)
#define CONSOLE_FOREGROUND  0xFFFFFFFF
#define CONSOLE_BACKGROUND  0xFF000000
#define CONSOLE_SIGNATURE   SIGNATURE_32 ('F', 'B', 'C', 'N')
#define CONSOLE_STOPPED     SIGNATURE_32 ('F', 'B', 'C', 'X')

typedef struct {
  UINT32    Signature;
  UINT32    Column;
  UINT32    Row;
} CONSOLE_STATE;

#define CONSOLE_STATE_PTR \
  ((volatile CONSOLE_STATE *)(FB_BASE + FB_STRIDE * FB_HEIGHT))

RETURN_STATUS
EFIAPI
Omap4DispcGetGfxLayer (
  OUT OMAP4_DISPC_GFX_LAYER  *Layer
  )
{
  UINT32  Attributes;
  UINT32  Size;
  UINT32  RowInc;

  Attributes = MmioRead32 (OMAP4_DISPC_BASE + OMAP4_DISPC_GFX_ATTRIBUTES);
  if ((Attributes & OMAP4_DISPC_GFX_ENABLE) == 0) {
    return RETURN_NOT_READY;
  }

  Layer->Format = (Attributes & OMAP4_DISPC_GFX_FORMAT_MASK) >> OMAP4_DISPC_GFX_FORMAT_SHIFT;
  if ((Layer->Format != OMAP4_DISPC_FORMAT_XRGB8888) &&
      (Layer->Format != OMAP4_DISPC_FORMAT_ARGB8888))
  {
    return RETURN_UNSUPPORTED;
  }

  if (MmioRead32 (OMAP4_DISPC_BASE + OMAP4_DISPC_GFX_PIXEL_INC) != 1) {
    return RETURN_UNSUPPORTED;
  }

  Size          = MmioRead32 (OMAP4_DISPC_BASE + OMAP4_DISPC_GFX_SIZE);
  Layer->Width  = (Size & 0x7FF) + 1;
  Layer->Height = ((Size >> 16) & 0x7FF) + 1;

  RowInc        = MmioRead32 (OMAP4_DISPC_BASE + OMAP4_DISPC_GFX_ROW_INC);
  Layer->Stride = Layer->Width * 4 + (RowInc - 1);

  Layer->FrameBufferBase = (UINTN)MmioRead32 (OMAP4_DISPC_BASE + OMAP4_DISPC_GFX_BA0);
  if ((Layer->FrameBufferBase == 0) || ((Layer->Stride & 3) != 0)) {
    return RETURN_UNSUPPORTED;
  }

  return RETURN_SUCCESS;
}

RETURN_STATUS
EFIAPI
Omap4DispcSetGfxXrgb (
  VOID
  )
{
  UINT32  Attributes;
  UINTN   Control;
  UINTN   Count;

  Attributes = MmioRead32 (OMAP4_DISPC_BASE + OMAP4_DISPC_GFX_ATTRIBUTES);
  if ((Attributes & OMAP4_DISPC_GFX_ENABLE) == 0) {
    return RETURN_NOT_READY;
  }

  if (((Attributes & OMAP4_DISPC_GFX_FORMAT_MASK) >> OMAP4_DISPC_GFX_FORMAT_SHIFT) ==
      OMAP4_DISPC_FORMAT_XRGB8888)
  {
    return RETURN_SUCCESS;
  }

  if ((Attributes & OMAP4_DISPC_GFX_CHANNELOUT) != 0) {
    return RETURN_UNSUPPORTED;
  }

  Control = OMAP4_DISPC_BASE +
            ((((Attributes & OMAP4_DISPC_GFX_CHANNELOUT2_MASK) >> OMAP4_DISPC_GFX_CHANNELOUT2_SHIFT) == 1) ?
             OMAP4_DISPC_CONTROL2 : OMAP4_DISPC_CONTROL1);

  for (Count = 0; Count < OMAP4_DISPC_GO_POLL_LIMIT; Count++) {
    if ((MmioRead32 (Control) & OMAP4_DISPC_CONTROL_GO) == 0) {
      break;
    }
  }

  Attributes &= ~OMAP4_DISPC_GFX_FORMAT_MASK;
  Attributes |= OMAP4_DISPC_FORMAT_XRGB8888 << OMAP4_DISPC_GFX_FORMAT_SHIFT;
  MmioWrite32 (OMAP4_DISPC_BASE + OMAP4_DISPC_GFX_ATTRIBUTES, Attributes);
  MmioOr32 (Control, OMAP4_DISPC_CONTROL_GO);

  for (Count = 0; Count < OMAP4_DISPC_GO_POLL_LIMIT; Count++) {
    if ((MmioRead32 (Control) & OMAP4_DISPC_CONTROL_GO) == 0) {
      return RETURN_SUCCESS;
    }
  }

  return RETURN_TIMEOUT;
}

STATIC
VOID
ConsolePutPixel (
  IN UINTN   X,
  IN UINTN   Y,
  IN UINT32  Color
  )
{
  UINTN  Row;
  UINTN  Column;

  if (FB_PORTRAIT) {
    Row    = FB_HEIGHT - 1 - X;
    Column = Y;
  } else {
    Row    = Y;
    Column = X;
  }

  MmioWrite32 (FB_BASE + Row * FB_STRIDE + Column * 4, Color);
}

STATIC
VOID
ConsoleClearLine (
  IN UINTN  TextRow
  )
{
  UINTN  X;
  UINTN  Y;

  for (Y = TextRow * CONSOLE_FONT_HEIGHT; Y < (TextRow + 1) * CONSOLE_FONT_HEIGHT; Y++) {
    for (X = 0; X < CONSOLE_WIDTH; X++) {
      ConsolePutPixel (X, Y, CONSOLE_BACKGROUND);
    }
  }
}

STATIC
VOID
ConsoleDrawGlyph (
  IN UINTN  Column,
  IN UINTN  TextRow,
  IN UINT8  Character
  )
{
  CONST UINT8  *Glyph;
  UINTN        X;
  UINTN        Y;

  Glyph = gOmap4ConsoleFont[Character - CONSOLE_FONT_FIRST];
  for (Y = 0; Y < CONSOLE_FONT_HEIGHT; Y++) {
    for (X = 0; X < CONSOLE_FONT_WIDTH; X++) {
      ConsolePutPixel (
        Column * CONSOLE_FONT_WIDTH + X,
        TextRow * CONSOLE_FONT_HEIGHT + Y,
        ((Glyph[Y] << X) & 0x80) != 0 ? CONSOLE_FOREGROUND : CONSOLE_BACKGROUND
        );
    }
  }
}

STATIC
VOID
ConsoleNewLine (
  IN volatile CONSOLE_STATE  *State
  )
{
  State->Column = 0;
  State->Row    = (State->Row + 1) % CONSOLE_ROWS;
  ConsoleClearLine (State->Row);
  ConsoleClearLine ((State->Row + 1) % CONSOLE_ROWS);
}

VOID
EFIAPI
Omap4DispcConsoleWrite (
  IN CONST UINT8  *Buffer,
  IN UINTN        Length
  )
{
  volatile CONSOLE_STATE  *State;
  UINTN                   Index;
  UINTN                   Offset;
  UINT8                   Character;

  if (FB_BASE == 0) {
    return;
  }

  State = CONSOLE_STATE_PTR;
  if (State->Signature == CONSOLE_STOPPED) {
    return;
  }

  if ((State->Signature != CONSOLE_SIGNATURE) ||
      (State->Row >= CONSOLE_ROWS) ||
      (State->Column > CONSOLE_COLUMNS))
  {
    for (Offset = 0; Offset < FB_STRIDE * FB_HEIGHT; Offset += 4) {
      MmioWrite32 (FB_BASE + Offset, CONSOLE_BACKGROUND);
    }

    State->Column    = 0;
    State->Row       = 0;
    State->Signature = CONSOLE_SIGNATURE;
  }

  for (Index = 0; Index < Length; Index++) {
    Character = Buffer[Index];
    if (Character == '\n') {
      ConsoleNewLine (State);
      continue;
    }

    if (Character == '\r') {
      State->Column = 0;
      continue;
    }

    if (Character == '\t') {
      Character = ' ';
    } else if ((Character < CONSOLE_FONT_FIRST) ||
               (Character >= CONSOLE_FONT_FIRST + CONSOLE_FONT_GLYPHS))
    {
      Character = '?';
    }

    if (State->Column >= CONSOLE_COLUMNS) {
      ConsoleNewLine (State);
    }

    ConsoleDrawGlyph (State->Column, State->Row, Character);
    State->Column++;
  }
}

VOID
EFIAPI
Omap4DispcConsoleStop (
  VOID
  )
{
  if (FB_BASE != 0) {
    CONSOLE_STATE_PTR->Signature = CONSOLE_STOPPED;
  }
}
