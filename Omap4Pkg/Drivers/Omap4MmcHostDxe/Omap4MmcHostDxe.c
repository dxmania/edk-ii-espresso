#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/IoLib.h>
#include <Library/PcdLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/MmcHost.h>
#include <Register/Omap4430.h>

#define MMC_BASE                ((UINTN)FixedPcdGet32 (PcdOmap4MmcBase))
#define MMC_REG(Offset)         (MMC_BASE + (Offset))
#define MMC_REFERENCE_CLOCK_HZ  96000000
#define MMC_IDENTIFY_CLOCK_HZ   400000
#define MMC_TIMEOUT_US          1000000
#define MMC_BLOCK_SIZE          512

#define SD_CMD_APP_CMD           55
#define SD_CMD_SWITCH_FUNC       6
#define SD_ACMD_SEND_SCR         51
#define MMC_CMD_SELECT_CARD      7
#define MMC_CMD_STOP_TRANSMISSION  12
#define MMC_CMD_READ_SINGLE      17
#define MMC_CMD_READ_MULTIPLE    18
#define MMC_CMD_WRITE_SINGLE     24
#define MMC_CMD_WRITE_MULTIPLE   25

typedef struct {
  VENDOR_DEVICE_PATH          Vendor;
  EFI_DEVICE_PATH_PROTOCOL    End;
} MMC_HOST_DEVICE_PATH;

STATIC MMC_HOST_DEVICE_PATH  mDevicePath = {
  {
    { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 }
    },
    { 0x3B8E6C41, 0x0F7A, 0x4E7C, { 0x9D, 0x2E, 0x51, 0xC8, 0x6A, 0x04, 0xB3, 0x17 }
    }
  },
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 }
  }
};

STATIC BOOLEAN  mAppCommand;         // previous command was CMD55
STATIC UINT32   mDataLength;         // data phase of the last command, bytes
STATIC BOOLEAN  mDataRead;
STATIC MMC_CMD  mPendingCmd;         // queued block command (0: none)
STATIC UINT32   mPendingArg;
STATIC BOOLEAN  mAutoStopped;        // last transfer ended with auto CMD12

STATIC
BOOLEAN
WaitRegister (
  IN UINTN   Register,
  IN UINT32  Mask,
  IN UINT32  Value
  )
{
  UINTN  Elapsed;

  for (Elapsed = 0; Elapsed < MMC_TIMEOUT_US; Elapsed += 10) {
    if ((MmioRead32 (Register) & Mask) == Value) {
      return TRUE;
    }

    MicroSecondDelay (10);
  }

  return FALSE;
}

STATIC
EFI_STATUS
WaitStatus (
  IN UINT32  Bits
  )
{
  UINTN   Elapsed;
  UINT32  Stat;

  for (Elapsed = 0; Elapsed < MMC_TIMEOUT_US; Elapsed += 1) {
    Stat = MmioRead32 (MMC_REG (OMAP4_MMCHS_STAT));
    if ((Stat & OMAP4_MMCHS_STAT_ERRI) != 0) {
      MmioWrite32 (MMC_REG (OMAP4_MMCHS_STAT), Stat);
      if ((Stat & (OMAP4_MMCHS_STAT_CTO | OMAP4_MMCHS_STAT_DTO)) != 0) {
        return EFI_TIMEOUT;
      }

      DEBUG ((DEBUG_ERROR, "Omap4Mmc: STAT 0x%08x\n", Stat));
      return EFI_DEVICE_ERROR;
    }

    if ((Stat & Bits) != 0) {
      MmioWrite32 (MMC_REG (OMAP4_MMCHS_STAT), Stat & Bits);
      return EFI_SUCCESS;
    }

    MicroSecondDelay (1);
  }

  return EFI_TIMEOUT;
}

STATIC
VOID
ResetLines (
  IN UINT32  Lines
  )
{
  UINTN  Elapsed;


  MmioOr32 (MMC_REG (OMAP4_MMCHS_SYSCTL), Lines);
  for (Elapsed = 0; Elapsed < 1000; Elapsed++) {
    if ((MmioRead32 (MMC_REG (OMAP4_MMCHS_SYSCTL)) & Lines) != 0) {
      break;
    }

    MicroSecondDelay (1);
  }

  if (!WaitRegister (MMC_REG (OMAP4_MMCHS_SYSCTL), Lines, 0)) {
    DEBUG ((DEBUG_ERROR, "Omap4Mmc: line reset 0x%08x did not complete\n", Lines));
  }
}

STATIC
EFI_STATUS
SetClock (
  IN UINT32  Hz
  )
{
  UINT32  Divider;

  Divider = (MMC_REFERENCE_CLOCK_HZ + Hz - 1) / Hz;
  Divider = MAX (1, MIN (Divider, 0x3FF));

  MmioAnd32 (MMC_REG (OMAP4_MMCHS_SYSCTL), ~(UINT32)OMAP4_MMCHS_SYSCTL_CEN);
  MmioAndThenOr32 (
    MMC_REG (OMAP4_MMCHS_SYSCTL),
    ~(UINT32)(OMAP4_MMCHS_SYSCTL_CLKD_MASK | OMAP4_MMCHS_SYSCTL_DTO_MASK),
    (Divider << OMAP4_MMCHS_SYSCTL_CLKD_SHIFT) | OMAP4_MMCHS_SYSCTL_DTO_MAX |
    OMAP4_MMCHS_SYSCTL_ICE
    );
  if (!WaitRegister (MMC_REG (OMAP4_MMCHS_SYSCTL), OMAP4_MMCHS_SYSCTL_ICS, OMAP4_MMCHS_SYSCTL_ICS)) {
    DEBUG ((DEBUG_ERROR, "Omap4Mmc: internal clock not stable\n"));
    return EFI_DEVICE_ERROR;
  }

  MmioOr32 (MMC_REG (OMAP4_MMCHS_SYSCTL), OMAP4_MMCHS_SYSCTL_CEN);
  DEBUG ((DEBUG_INFO, "Omap4Mmc: bus clock %u Hz (divider %u)\n", MMC_REFERENCE_CLOCK_HZ / Divider, Divider));
  return EFI_SUCCESS;
}


#define ESPRESSO_VMMC_GPIO_BIT  BIT2               // GPIO 34 = bank 2, bit 2
#define ESPRESSO_VMMC_PAD       0x4A100054

STATIC
VOID
CardPowerCycle (
  VOID
  )
{
  MmioAndThenOr32 (
    OMAP4_CM_L4PER_GPIO2_CLKCTRL,
    ~(UINT32)OMAP4_CM_CLKCTRL_MODULEMODE,
    OMAP4_CM_CLKCTRL_HW_AUTO
    );
  if (!WaitRegister (OMAP4_CM_L4PER_GPIO2_CLKCTRL, OMAP4_CM_CLKCTRL_IDLEST, 0)) {
    DEBUG ((DEBUG_ERROR, "Omap4Mmc: GPIO2 clock did not come up\n"));
  }

  MmioWrite16 (ESPRESSO_VMMC_PAD, OMAP4_PADCONF_M3_OUTPUT);
  MmioWrite32 (OMAP4_GPIO2_BASE + OMAP4_GPIO_CLEARDATAOUT, ESPRESSO_VMMC_GPIO_BIT);
  MmioAnd32 (OMAP4_GPIO2_BASE + OMAP4_GPIO_OE, ~(UINT32)ESPRESSO_VMMC_GPIO_BIT);
  MicroSecondDelay (20000);           // let the card discharge
  MmioWrite32 (OMAP4_GPIO2_BASE + OMAP4_GPIO_SETDATAOUT, ESPRESSO_VMMC_GPIO_BIT);
  MicroSecondDelay (20000);           // supply ramp
}

STATIC
VOID
BoardInit (
  VOID
  )
{
  UINTN   Index;
  UINTN   Pad;
  UINT32  Pbias;

  for (Index = 0; Index < OMAP4_SDMMC1_PAD_COUNT; Index++) {
    Pad = OMAP4_CONTROL_PADCONF_SDMMC1_CLK + Index * 2;
    MmioWrite16 (Pad, (Index == 0) ? OMAP4_PADCONF_M0_INPUT_PULLDOWN : OMAP4_PADCONF_M0_INPUT_PULLUP);
  }

  CardPowerCycle ();

  Pbias = MmioRead32 (OMAP4_CONTROL_PBIASLITE);
  Pbias |= OMAP4_PBIAS_MMC1_VMODE_3V | OMAP4_PBIAS_MMC1_PBIASLITE_PWRDNZ | OMAP4_PBIAS_MMC1_PWRDNZ;
  MmioWrite32 (OMAP4_CONTROL_PBIASLITE, Pbias);
  MicroSecondDelay (100);
}

STATIC
EFI_STATUS
ControllerInit (
  VOID
  )
{
  UINTN       ClockControl;
  EFI_STATUS  Status;

  BoardInit ();

  ClockControl = FixedPcdGet32 (PcdOmap4MmcClockControl);
  MmioAndThenOr32 (
    ClockControl,
    ~(UINT32)(OMAP4_CM_CLKCTRL_MODULEMODE | OMAP4_CM_MMC_CLKSEL_96M),
    OMAP4_CM_CLKCTRL_ENABLE | OMAP4_CM_MMC_CLKSEL_96M
    );
  if (!WaitRegister (ClockControl, OMAP4_CM_CLKCTRL_IDLEST, 0)) {
    DEBUG ((DEBUG_ERROR, "Omap4Mmc: module clock did not come up (CLKCTRL 0x%08x)\n", MmioRead32 (ClockControl)));
    return EFI_DEVICE_ERROR;
  }

  MmioOr32 (MMC_REG (OMAP4_MMCHS_SYSCONFIG), OMAP4_MMCHS_SYSCONFIG_SOFTRESET);
  if (!WaitRegister (MMC_REG (OMAP4_MMCHS_SYSSTATUS), OMAP4_MMCHS_SYSSTATUS_RESETDONE, OMAP4_MMCHS_SYSSTATUS_RESETDONE)) {
    DEBUG ((DEBUG_ERROR, "Omap4Mmc: soft reset did not complete\n"));
    return EFI_DEVICE_ERROR;
  }

  ResetLines (OMAP4_MMCHS_SYSCTL_SRA);

  MmioOr32 (MMC_REG (OMAP4_MMCHS_CON), OMAP4_MMCHS_CON_CDP);

  MmioOr32 (MMC_REG (OMAP4_MMCHS_CAPA), OMAP4_MMCHS_CAPA_VS30 | OMAP4_MMCHS_CAPA_VS18);
  MmioWrite32 (MMC_REG (OMAP4_MMCHS_HCTL), OMAP4_MMCHS_HCTL_SDVS_3V0);
  MmioOr32 (MMC_REG (OMAP4_MMCHS_HCTL), OMAP4_MMCHS_HCTL_SDBP);
  if (!WaitRegister (MMC_REG (OMAP4_MMCHS_HCTL), OMAP4_MMCHS_HCTL_SDBP, OMAP4_MMCHS_HCTL_SDBP)) {
    DEBUG ((DEBUG_ERROR, "Omap4Mmc: bus power (SDBP) did not turn on; I/O supply/PBIAS?\n"));
    return EFI_DEVICE_ERROR;
  }

  Status = SetClock (MMC_IDENTIFY_CLOCK_HZ);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  MmioWrite32 (MMC_REG (OMAP4_MMCHS_IE), OMAP4_MMCHS_IE_ALL);
  MmioWrite32 (MMC_REG (OMAP4_MMCHS_ISE), 0);
  MmioWrite32 (MMC_REG (OMAP4_MMCHS_STAT), MAX_UINT32);

  // 80 clocks of initialisation stream before the first command (which chould be CMD0 after bus poweron)
  MmioOr32 (MMC_REG (OMAP4_MMCHS_CON), OMAP4_MMCHS_CON_INIT);
  MmioWrite32 (MMC_REG (OMAP4_MMCHS_CMD), 0);
  Status = WaitStatus (OMAP4_MMCHS_STAT_CC);
  MmioAnd32 (MMC_REG (OMAP4_MMCHS_CON), ~(UINT32)OMAP4_MMCHS_CON_INIT);
  MmioWrite32 (MMC_REG (OMAP4_MMCHS_STAT), MAX_UINT32);

  DEBUG ((
    DEBUG_INFO,
    "Omap4Mmc: controller up (init stream %r) HCTL 0x%08x SYSCTL 0x%08x PSTATE 0x%08x CAPA 0x%08x\n",
    Status,
    MmioRead32 (MMC_REG (OMAP4_MMCHS_HCTL)),
    MmioRead32 (MMC_REG (OMAP4_MMCHS_SYSCTL)),
    MmioRead32 (MMC_REG (OMAP4_MMCHS_PSTATE)),
    MmioRead32 (MMC_REG (OMAP4_MMCHS_CAPA))
    ));
  return EFI_SUCCESS;
}

STATIC
BOOLEAN
EFIAPI
MmcIsCardPresent (
  IN EFI_MMC_HOST_PROTOCOL  *This
  )
{
  return TRUE;
}

STATIC
BOOLEAN
EFIAPI
MmcIsReadOnly (
  IN EFI_MMC_HOST_PROTOCOL  *This
  )
{
  return FALSE;                       // microSD has no write-protect switch
}

STATIC
EFI_STATUS
EFIAPI
MmcBuildDevicePath (
  IN  EFI_MMC_HOST_PROTOCOL     *This,
  OUT EFI_DEVICE_PATH_PROTOCOL  **DevicePath
  )
{
  *DevicePath = DuplicateDevicePath ((EFI_DEVICE_PATH_PROTOCOL *)&mDevicePath);
  return (*DevicePath == NULL) ? EFI_OUT_OF_RESOURCES : EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MmcNotifyState (
  IN EFI_MMC_HOST_PROTOCOL  *This,
  IN MMC_STATE              State
  )
{
  if (State == MmcHwInitializationState) {
    return ControllerInit ();
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
IssueCommand (
  IN UINT32   Index,
  IN MMC_CMD  Cmd,
  IN UINT32   Argument,
  IN UINT32   DataBlocks,
  IN UINT32   BlockLength,
  IN BOOLEAN  Read
  )
{
  UINT32      Command;
  BOOLEAN     Busy;
  EFI_STATUS  Status;

  Busy = (Index == MMC_CMD_STOP_TRANSMISSION) ||
         ((Index == MMC_CMD_SELECT_CARD) && (Argument != 0));

  Command = OMAP4_MMCHS_CMD_INDX (Index);
  if ((Cmd & MMC_CMD_WAIT_RESPONSE) == 0) {
    Command |= OMAP4_MMCHS_CMD_RSP_NONE;
  } else if ((Cmd & MMC_CMD_LONG_RESPONSE) != 0) {
    Command |= OMAP4_MMCHS_CMD_RSP_136 | OMAP4_MMCHS_CMD_CCCE;
  } else {
    Command |= Busy ? OMAP4_MMCHS_CMD_RSP_48_BUSY : OMAP4_MMCHS_CMD_RSP_48;
    if ((Cmd & MMC_CMD_NO_CRC_RESPONSE) == 0) {
      Command |= OMAP4_MMCHS_CMD_CCCE | OMAP4_MMCHS_CMD_CICE;
    }
  }

  if (DataBlocks != 0) {
    Command |= OMAP4_MMCHS_CMD_DP | OMAP4_MMCHS_CMD_BCE | (Read ? OMAP4_MMCHS_CMD_DDIR_READ : 0);
    if (DataBlocks > 1) {
      Command |= OMAP4_MMCHS_CMD_MSBS | OMAP4_MMCHS_CMD_ACEN;
    }
  }

  if (!WaitRegister (MMC_REG (OMAP4_MMCHS_PSTATE), OMAP4_MMCHS_PSTATE_CMDI, 0) ||
      (((DataBlocks != 0) || Busy) &&
       !WaitRegister (MMC_REG (OMAP4_MMCHS_PSTATE), OMAP4_MMCHS_PSTATE_DATI, 0)))
  {
    DEBUG ((DEBUG_ERROR, "Omap4Mmc: CMD%u: lines busy (PSTATE 0x%08x)\n", Index, MmioRead32 (MMC_REG (OMAP4_MMCHS_PSTATE))));
    ResetLines (OMAP4_MMCHS_SYSCTL_SRC | OMAP4_MMCHS_SYSCTL_SRD);
    return EFI_DEVICE_ERROR;
  }

  MmioWrite32 (MMC_REG (OMAP4_MMCHS_STAT), MAX_UINT32);
  if (DataBlocks != 0) {
    MmioWrite32 (MMC_REG (OMAP4_MMCHS_BLK), (DataBlocks << 16) | BlockLength);
  }

  MmioWrite32 (MMC_REG (OMAP4_MMCHS_ARG), Argument);
  MmioWrite32 (MMC_REG (OMAP4_MMCHS_CMD), Command);

  Status = WaitStatus (OMAP4_MMCHS_STAT_CC);
  if (!EFI_ERROR (Status) && Busy) {
    Status = WaitStatus (OMAP4_MMCHS_STAT_TC);
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((
      (Status == EFI_TIMEOUT) ? DEBUG_VERBOSE : DEBUG_ERROR,
      "Omap4Mmc: CMD%u(0x%08x): %r\n",
      Index,
      Argument,
      Status
      ));
    ResetLines (OMAP4_MMCHS_SYSCTL_SRC | ((DataBlocks != 0) ? OMAP4_MMCHS_SYSCTL_SRD : 0));
  } else {
    DEBUG ((DEBUG_VERBOSE, "Omap4Mmc: CMD%u(0x%08x) ok, RSP10 0x%08x\n", Index, Argument, MmioRead32 (MMC_REG (OMAP4_MMCHS_RSP10))));
  }

  return Status;
}

STATIC
BOOLEAN
IsBlockCommand (
  IN UINT32  Index
  )
{
  return (Index == MMC_CMD_READ_SINGLE) || (Index == MMC_CMD_READ_MULTIPLE) ||
         (Index == MMC_CMD_WRITE_SINGLE) || (Index == MMC_CMD_WRITE_MULTIPLE);
}

STATIC
EFI_STATUS
EFIAPI
MmcSendCommand (
  IN EFI_MMC_HOST_PROTOCOL  *This,
  IN MMC_CMD                Cmd,
  IN UINT32                 Argument
  )
{
  UINT32      Index;
  EFI_STATUS  Status;

  Index       = MMC_GET_INDX (Cmd);
  mDataLength = 0;
  mPendingCmd = 0;

  if (IsBlockCommand (Index)) {
    mPendingCmd = Cmd;
    mPendingArg = Argument;
    mDataRead   = (Index == MMC_CMD_READ_SINGLE) || (Index == MMC_CMD_READ_MULTIPLE);
    mAppCommand = FALSE;
    return EFI_SUCCESS;
  }

  if ((Index == MMC_CMD_STOP_TRANSMISSION) && mAutoStopped) {
    mAutoStopped = FALSE;
    mAppCommand  = FALSE;
    return EFI_SUCCESS;
  }

  mDataRead = TRUE;
  if ((Index == SD_CMD_SWITCH_FUNC) && !mAppCommand) {
    mDataLength = 64;
  } else if ((Index == SD_ACMD_SEND_SCR) && mAppCommand) {
    mDataLength = 8;
  }

  Status = IssueCommand (Index, Cmd, Argument, (mDataLength != 0) ? 1 : 0, mDataLength, mDataRead);
  if (EFI_ERROR (Status)) {
    mDataLength = 0;
  }

  mAppCommand = (Index == SD_CMD_APP_CMD) && !EFI_ERROR (Status);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
MmcReceiveResponse (
  IN EFI_MMC_HOST_PROTOCOL  *This,
  IN MMC_RESPONSE_TYPE      Type,
  IN UINT32                 *Buffer
  )
{
  if (Buffer == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Buffer[0] = MmioRead32 (MMC_REG (OMAP4_MMCHS_RSP10));
  if (Type == MMC_RESPONSE_TYPE_R2) {
    Buffer[1] = MmioRead32 (MMC_REG (OMAP4_MMCHS_RSP32));
    Buffer[2] = MmioRead32 (MMC_REG (OMAP4_MMCHS_RSP54));
    Buffer[3] = MmioRead32 (MMC_REG (OMAP4_MMCHS_RSP76));
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
TransferData (
  IN     BOOLEAN  Read,
  IN     UINTN    Length,
  IN OUT UINT32   *Buffer
  )
{
  EFI_STATUS  Status;
  UINT32      BlockLength;
  UINT32      Blocks;
  UINT32      Block;
  UINTN       Word;

  if (mPendingCmd != 0) {
    if ((mDataRead != Read) || (Length == 0) || ((Length % MMC_BLOCK_SIZE) != 0) ||
        ((Length / MMC_BLOCK_SIZE) > 0xFFFF))
    {
      DEBUG ((DEBUG_ERROR, "Omap4Mmc: bad %a of %u bytes for CMD%u\n", Read ? "read" : "write", Length, MMC_GET_INDX (mPendingCmd)));
      mPendingCmd = 0;
      return EFI_INVALID_PARAMETER;
    }

    BlockLength = MMC_BLOCK_SIZE;
    Blocks      = (UINT32)(Length / MMC_BLOCK_SIZE);
    Status      = IssueCommand (MMC_GET_INDX (mPendingCmd), mPendingCmd, mPendingArg, Blocks, BlockLength, Read);
    mAutoStopped = !EFI_ERROR (Status) && (Blocks > 1);
    mPendingCmd  = 0;
    if (EFI_ERROR (Status)) {
      return Status;
    }
  } else if ((mDataLength != 0) && (Length == mDataLength) && (mDataRead == Read)) {
    BlockLength = mDataLength;          // CMD6 / ACMD51: already sent
    Blocks      = 1;
  } else {
    DEBUG ((DEBUG_ERROR, "Omap4Mmc: unexpected %a of %u bytes (command set up %u)\n", Read ? "read" : "write", Length, mDataLength));
    return EFI_INVALID_PARAMETER;
  }

  Status = EFI_SUCCESS;
  for (Block = 0; (Block < Blocks) && !EFI_ERROR (Status); Block++) {
    Status = WaitStatus (Read ? OMAP4_MMCHS_STAT_BRR : OMAP4_MMCHS_STAT_BWR);
    if (EFI_ERROR (Status)) {
      break;
    }

    for (Word = 0; Word < BlockLength / 4; Word++) {
      if (Read) {
        *Buffer++ = MmioRead32 (MMC_REG (OMAP4_MMCHS_DATA));
      } else {
        MmioWrite32 (MMC_REG (OMAP4_MMCHS_DATA), *Buffer++);
      }
    }
  }

  if (!EFI_ERROR (Status)) {
    Status = WaitStatus (OMAP4_MMCHS_STAT_TC);
  }

  mDataLength = 0;
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Omap4Mmc: data %a of %u blocks failed at block %u: %r\n", Read ? "read" : "write", Blocks, Block, Status));
    ResetLines (OMAP4_MMCHS_SYSCTL_SRC | OMAP4_MMCHS_SYSCTL_SRD);
    mAutoStopped = FALSE;             // let MmcDxe's CMD12 go out
  }

  return Status;
}

STATIC
EFI_STATUS
EFIAPI
MmcReadBlockData (
  IN  EFI_MMC_HOST_PROTOCOL  *This,
  IN  EFI_LBA                Lba,
  IN  UINTN                  Length,
  OUT UINT32                 *Buffer
  )
{
  return TransferData (TRUE, Length, Buffer);
}

STATIC
EFI_STATUS
EFIAPI
MmcWriteBlockData (
  IN EFI_MMC_HOST_PROTOCOL  *This,
  IN EFI_LBA                Lba,
  IN UINTN                  Length,
  IN UINT32                 *Buffer
  )
{
  return TransferData (FALSE, Length, Buffer);
}

STATIC
EFI_STATUS
EFIAPI
MmcSetIos (
  IN EFI_MMC_HOST_PROTOCOL  *This,
  IN UINT32                 BusClockFreq,
  IN UINT32                 BusWidth,
  IN UINT32                 TimingMode
  )
{
  EFI_STATUS  Status;

  switch (BusWidth) {
    case 1:
      MmioAnd32 (MMC_REG (OMAP4_MMCHS_CON), ~(UINT32)OMAP4_MMCHS_CON_DW8);
      MmioAnd32 (MMC_REG (OMAP4_MMCHS_HCTL), ~(UINT32)OMAP4_MMCHS_HCTL_DTW_4BIT);
      break;
    case 4:
      MmioAnd32 (MMC_REG (OMAP4_MMCHS_CON), ~(UINT32)OMAP4_MMCHS_CON_DW8);
      MmioOr32 (MMC_REG (OMAP4_MMCHS_HCTL), OMAP4_MMCHS_HCTL_DTW_4BIT);
      break;
    default:
      return EFI_UNSUPPORTED;         // the microSD slot has 4 data lines
  }

  if (BusClockFreq != 0) {
    if (BusClockFreq > 25000000) {
      MmioOr32 (MMC_REG (OMAP4_MMCHS_HCTL), OMAP4_MMCHS_HCTL_HSPE);
    } else {
      MmioAnd32 (MMC_REG (OMAP4_MMCHS_HCTL), ~(UINT32)OMAP4_MMCHS_HCTL_HSPE);
    }

    Status = SetClock (BusClockFreq);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  DEBUG ((DEBUG_INFO, "Omap4Mmc: bus width %u\n", BusWidth));
  return EFI_SUCCESS;
}

STATIC
BOOLEAN
EFIAPI
MmcIsMultiBlock (
  IN EFI_MMC_HOST_PROTOCOL  *This
  )
{
  return TRUE;
}

STATIC EFI_MMC_HOST_PROTOCOL  mMmcHost = {
  MMC_HOST_PROTOCOL_REVISION,
  MmcIsCardPresent,
  MmcIsReadOnly,
  MmcBuildDevicePath,
  MmcNotifyState,
  MmcSendCommand,
  MmcReceiveResponse,
  MmcReadBlockData,
  MmcWriteBlockData,
  MmcSetIos,
  MmcIsMultiBlock
};

EFI_STATUS
EFIAPI
Omap4MmcHostInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_HANDLE  Handle;
  EFI_STATUS  Status;

  Handle = NULL;
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gEmbeddedMmcHostProtocolGuid,
                  &mMmcHost,
                  NULL
                  );
  return Status;
}
