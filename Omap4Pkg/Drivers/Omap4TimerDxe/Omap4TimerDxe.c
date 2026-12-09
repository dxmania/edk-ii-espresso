#include <PiDxe.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/PcdLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/HardwareInterrupt.h>
#include <Protocol/Timer.h>
#include <Register/Omap4430.h>

#define OMAP4_TIMER_POSTED_POLL_LIMIT  100000

STATIC EFI_TIMER_NOTIFY                 mTimerNotifyFunction;
STATIC UINT64                           mTimerPeriod;
STATIC EFI_HARDWARE_INTERRUPT_PROTOCOL  *mInterrupt;
STATIC EFI_EVENT                        mExitBootServicesEvent;
STATIC UINTN                            mTimerBase;

STATIC
VOID
TimerWritePosted (
  IN UINTN   Offset,
  IN UINT32  Value
  )
{
  UINTN  Count;

  for (Count = 0; Count < OMAP4_TIMER_POSTED_POLL_LIMIT; Count++) {
    if (MmioRead32 (mTimerBase + OMAP4_DMTIMER_TWPS) == 0) {
      break;
    }
  }

  MmioWrite32 (mTimerBase + Offset, Value);
}

STATIC
VOID
StopTimer (
  VOID
  )
{
  TimerWritePosted (OMAP4_DMTIMER_TCLR, 0);
  MmioWrite32 (mTimerBase + OMAP4_DMTIMER_IRQENABLE_CLR, OMAP4_DMTIMER_IRQ_ALL);
  MmioWrite32 (mTimerBase + OMAP4_DMTIMER_IRQSTATUS, OMAP4_DMTIMER_IRQ_ALL);
}

STATIC
EFI_STATUS
EnableTimerClock (
  VOID
  )
{
  UINTN   ClockControl;
  UINT32  Value;
  UINTN   Count;

  ClockControl = (UINTN)FixedPcdGet32 (PcdOmap4InterruptTimerClockControl);
  Value        = MmioRead32 (ClockControl);
  if ((Value & OMAP4_CM_CLKCTRL_CLKSEL) != 0) {
    // Source mux must only change while the module is disabled.
    Value &= ~(OMAP4_CM_CLKCTRL_MODULEMODE | OMAP4_CM_CLKCTRL_CLKSEL);
    MmioWrite32 (ClockControl, Value);
  }

  Value &= ~(OMAP4_CM_CLKCTRL_MODULEMODE | OMAP4_CM_CLKCTRL_CLKSEL);
  Value |= OMAP4_CM_CLKCTRL_ENABLE;
  MmioWrite32 (ClockControl, Value);

  for (Count = 0; Count < OMAP4_TIMER_INIT_POLL_LIMIT; Count++) {
    if ((MmioRead32 (ClockControl) & OMAP4_CM_CLKCTRL_IDLEST) == 0) {
      return EFI_SUCCESS;
    }
  }

  return EFI_DEVICE_ERROR;
}

EFI_STATUS
EFIAPI
TimerDriverRegisterHandler (
  IN EFI_TIMER_ARCH_PROTOCOL  *This,
  IN EFI_TIMER_NOTIFY         NotifyFunction
  )
{
  if ((NotifyFunction == NULL) && (mTimerNotifyFunction == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if ((NotifyFunction != NULL) && (mTimerNotifyFunction != NULL)) {
    return EFI_ALREADY_STARTED;
  }

  mTimerNotifyFunction = NotifyFunction;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
TimerDriverSetTimerPeriod (
  IN EFI_TIMER_ARCH_PROTOCOL  *This,
  IN UINT64                   TimerPeriod
  )
{
  UINT32   Frequency;
  UINT64   Ticks;
  UINT32   Reload;
  EFI_TPL  OriginalTpl;

  StopTimer ();

  if (TimerPeriod == 0) {
    mTimerPeriod = 0;
    return EFI_SUCCESS;
  }

  Frequency = FixedPcdGet32 (PcdOmap4TimerFrequency);
  if (TimerPeriod > DivU64x32 (MAX_UINT64 - 10000000U, Frequency)) {
    Ticks = MAX_UINT32;
  } else {
    Ticks = DivU64x32 (MultU64x32 (TimerPeriod, Frequency) + 10000000U - 1, 10000000U);
    Ticks = MAX (Ticks, 1);
    Ticks = MIN (Ticks, MAX_UINT32);
  }

  OriginalTpl  = gBS->RaiseTPL (TPL_HIGH_LEVEL);
  mTimerPeriod = DivU64x32 (MultU64x32 (Ticks, 10000000U) + Frequency - 1, Frequency);
  gBS->RestoreTPL (OriginalTpl);

  Reload = (UINT32)(0 - (UINT32)Ticks);
  TimerWritePosted (OMAP4_DMTIMER_TLDR, Reload);
  TimerWritePosted (OMAP4_DMTIMER_TCRR, Reload);
  MmioWrite32 (mTimerBase + OMAP4_DMTIMER_IRQENABLE_SET, OMAP4_DMTIMER_IRQ_OVF);
  TimerWritePosted (
    OMAP4_DMTIMER_TCLR,
    OMAP4_DMTIMER_TCLR_AUTORELOAD | OMAP4_DMTIMER_TCLR_START
    );

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
TimerDriverGetTimerPeriod (
  IN  EFI_TIMER_ARCH_PROTOCOL  *This,
  OUT UINT64                   *TimerPeriod
  )
{
  if (TimerPeriod == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *TimerPeriod = mTimerPeriod;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
TimerDriverGenerateSoftInterrupt (
  IN EFI_TIMER_ARCH_PROTOCOL  *This
  )
{
  return EFI_UNSUPPORTED;
}

STATIC EFI_TIMER_ARCH_PROTOCOL  mTimer = {
  TimerDriverRegisterHandler,
  TimerDriverSetTimerPeriod,
  TimerDriverGetTimerPeriod,
  TimerDriverGenerateSoftInterrupt
};

STATIC
VOID
EFIAPI
TimerInterruptHandler (
  IN HARDWARE_INTERRUPT_SOURCE  Source,
  IN EFI_SYSTEM_CONTEXT         SystemContext
  )
{
  EFI_TPL  OriginalTpl;

  OriginalTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  MmioWrite32 (mTimerBase + OMAP4_DMTIMER_IRQSTATUS, OMAP4_DMTIMER_IRQ_OVF);
  mInterrupt->EndOfInterrupt (mInterrupt, Source);

  if (mTimerNotifyFunction != NULL) {
    mTimerNotifyFunction (mTimerPeriod);
  }

  gBS->RestoreTPL (OriginalTpl);
}

STATIC
VOID
EFIAPI
ExitBootServicesEvent (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  StopTimer ();
}

EFI_STATUS
EFIAPI
TimerInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_HANDLE  Handle;
  EFI_STATUS  Status;

  mTimerBase = (UINTN)FixedPcdGet32 (PcdOmap4InterruptTimerBase);

  Status = EnableTimerClock ();
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: GPTIMER clock did not come up\n", __func__));
    return Status;
  }

  Status = gBS->LocateProtocol (&gHardwareInterruptProtocolGuid, NULL, (VOID **)&mInterrupt);
  ASSERT_EFI_ERROR (Status);

  StopTimer ();

  Status = mInterrupt->RegisterInterruptSource (
                         mInterrupt,
                         FixedPcdGet32 (PcdOmap4InterruptTimerInterrupt),
                         TimerInterruptHandler
                         );
  ASSERT_EFI_ERROR (Status);

  Status = TimerDriverSetTimerPeriod (&mTimer, FixedPcdGet32 (PcdTimerPeriod));
  ASSERT_EFI_ERROR (Status);

  Handle = NULL;
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gEfiTimerArchProtocolGuid,
                  &mTimer,
                  NULL
                  );
  ASSERT_EFI_ERROR (Status);

  Status = gBS->CreateEvent (
                  EVT_SIGNAL_EXIT_BOOT_SERVICES,
                  TPL_NOTIFY,
                  ExitBootServicesEvent,
                  NULL,
                  &mExitBootServicesEvent
                  );
  ASSERT_EFI_ERROR (Status);

  return Status;
}
