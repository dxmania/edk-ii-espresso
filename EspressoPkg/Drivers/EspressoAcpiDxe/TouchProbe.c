#include <Uefi.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/Omap4I2cLib.h>
#include <Library/TimerLib.h>
#include <Register/Omap4430.h>

#include "TouchProbe.h"

#define TOUCH_INT_PAD         0x4A10006C    // GPIO 46, active low
#define TOUCH_LDO_EN_PAD      0x4A10007C    // GPIO 54, 2.8 V analog supply
#define TOUCH_LDO_EN_BIT      BIT22         // GPIO 54 = bank 2, bit 22
#define TOUCH_I2C3_SCL_PAD    0x4A10012A
#define TOUCH_I2C3_SDA_PAD    0x4A10012C

#define RMI4_ADDRESS          0x20
#define RMI4_START_TIME_MS    300

// TWL6032 LDO6: 1.8 V digital supply
#define TWL_POWER_ADDRESS     0x48
#define TWL_LDO6_STATE        0x92
#define TWL_LDO6_VOLTAGE      0x93
#define TWL_LDO_STATE_MASK    0x03
#define TWL_LDO_STATE_ON      0x01
#define TWL_LDO_1V8           9             // 1.0 V at 1, then 100 mV steps

STATIC
EFI_STATUS
TwlWrite (
  IN OMAP4_I2C_BUS  *Bus,
  IN UINT8          Register,
  IN UINT8          Value
  )
{
  UINT8  Data[2];

  Data[0] = Register;
  Data[1] = Value;
  return Omap4I2cTransfer (Bus, TWL_POWER_ADDRESS, Data, sizeof (Data), NULL, 0);
}

// A supply that is already on is left exactly as it was found.
STATIC
EFI_STATUS
EnableDigitalSupply (
  VOID
  )
{
  OMAP4_I2C_BUS  Bus;
  EFI_STATUS     Status;
  UINT8          Register;
  UINT8          State;

  Status = Omap4I2cOpen (&Bus, OMAP4_I2C1_BASE);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Register = TWL_LDO6_STATE;
  Status   = Omap4I2cTransfer (&Bus, TWL_POWER_ADDRESS, &Register, 1, &State, 1);
  if (!EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "Touch: LDO6 state 0x%02x\n", State));
    if ((State & TWL_LDO_STATE_MASK) != TWL_LDO_STATE_ON) {
      Status = TwlWrite (&Bus, TWL_LDO6_VOLTAGE, TWL_LDO_1V8);
      if (!EFI_ERROR (Status)) {
        Status = TwlWrite (&Bus, TWL_LDO6_STATE, TWL_LDO_STATE_ON);
      }
    }
  }

  Omap4I2cClose (&Bus);
  return Status;
}

BOOLEAN
ProbeRmi4Touch (
  VOID
  )
{
  OMAP4_I2C_BUS  Bus;
  EFI_STATUS     Status;
  UINTN          Elapsed;
  UINT8          Data;

  Status = EnableDigitalSupply ();
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Touch: digital supply: %r\n", Status));
  }

  MmioWrite32 (OMAP4_GPIO2_BASE + OMAP4_GPIO_SETDATAOUT, TOUCH_LDO_EN_BIT);
  MmioAnd32 (OMAP4_GPIO2_BASE + OMAP4_GPIO_OE, ~(UINT32)TOUCH_LDO_EN_BIT);
  MmioWrite16 (TOUCH_LDO_EN_PAD, OMAP4_PADCONF_M3_OUTPUT);
  MmioWrite16 (TOUCH_INT_PAD, OMAP4_PADCONF_M3_INPUT);
  MmioWrite16 (TOUCH_I2C3_SCL_PAD, OMAP4_PADCONF_M0_INPUT_PULLUP);
  MmioWrite16 (TOUCH_I2C3_SDA_PAD, OMAP4_PADCONF_M0_INPUT_PULLUP);

  Status = Omap4I2cOpen (&Bus, OMAP4_I2C3_BASE);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Touch: I2C3: %r\n", Status));
    return FALSE;
  }

  for (Elapsed = 0; Elapsed < RMI4_START_TIME_MS; Elapsed += 20) {
    Status = Omap4I2cTransfer (&Bus, RMI4_ADDRESS, NULL, 0, &Data, 1);
    if (!EFI_ERROR (Status)) {
      break;
    }

    MicroSecondDelay (20000);
  }

  Omap4I2cClose (&Bus);
  DEBUG ((DEBUG_INFO, "Touch: RMI4 controller: %r\n", Status));
  return !EFI_ERROR (Status);
}
