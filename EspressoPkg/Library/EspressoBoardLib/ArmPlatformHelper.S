#include <AsmMacroLib.h>

ASM_FUNC(ArmPlatformPeiBootAction)
  MOV32 (r0, FixedPcdGet32 (PcdOmap4DebugFrameBuffer))
  cmp   r0, #0
  beq   0f
  MOV32 (r0, FixedPcdGet32 (PcdOmap4DebugFrameBuffer) + FixedPcdGet32 (PcdOmap4DebugFrameBufferStride) * FixedPcdGet32 (PcdOmap4DebugFrameBufferHeight))
  mov   r1, #0
  str   r1, [r0]
0:
  bx    lr
