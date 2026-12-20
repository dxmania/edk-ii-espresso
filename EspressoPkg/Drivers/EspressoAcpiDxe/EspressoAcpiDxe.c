#include <Uefi.h>
#include <IndustryStandard/Acpi50.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Register/Omap4430.h>
#include <Protocol/AcpiTable.h>

#include "Dsdt.hex"
#include "Rmi4Touch.hex"
#include "TouchProbe.h"

#define ESPRESSO_OEM_ID            'E', 'D', 'K', '2', ' ', ' '
#define ESPRESSO_OEM_TABLE_ID      SIGNATURE_64 ('E', 'S', 'P', 'R', 'E', 'S', 'S', 'O')
#define ESPRESSO_OEM_REVISION      1
#define ESPRESSO_CREATOR_ID        SIGNATURE_32 ('E', 'D', 'K', '2')
#define ESPRESSO_CREATOR_REVISION  1

#define OMAP4_GICC_BASE  0x48240100
#define OMAP4_GICD_BASE  0x48241000

#define OMAP4_PL310_BASE  0x48242000

// OMAP4 secure monitor services for the PL310 ONLY FOR LINUX
#define OMAP4_SMC_L2X0_DEBUG  0x100
#define OMAP4_SMC_L2X0_CTRL   0x102

#define ACPI_HEADER(Signature, Type, Revision)          \
  {                                                     \
    Signature,                                          \
    sizeof (Type),                                      \
    Revision,                                           \
    0,                                                  \
    { ESPRESSO_OEM_ID },                                \
    ESPRESSO_OEM_TABLE_ID,                              \
    ESPRESSO_OEM_REVISION,                              \
    ESPRESSO_CREATOR_ID,                                \
    ESPRESSO_CREATOR_REVISION                           \
  }

#pragma pack (1)

#define ACPI_5_0_GIC_DISTRIBUTOR_TYPE  0x0C

typedef struct {
  EFI_ACPI_5_0_MULTIPLE_APIC_DESCRIPTION_TABLE_HEADER    Header;
  EFI_ACPI_5_0_GIC_STRUCTURE                             Gicc;
  EFI_ACPI_5_0_GIC_DISTRIBUTOR_STRUCTURE                 Gicd;
} ESPRESSO_MADT;

typedef struct {
  UINT32    Length;
  UINT32    VendorId;
  UINT32    SubvendorId;
  UINT16    DeviceId;
  UINT16    SubdeviceId;
  UINT16    Revision;
  UINT16    Reserved;
  UINT32    SharedInfoLength;
} CSRT_RESOURCE_GROUP_HEADER;

typedef struct {
  UINT32    Length;
  UINT16    ResourceType;
  UINT16    ResourceSubtype;
  UINT32    Uid;
} CSRT_RESOURCE_DESCRIPTOR_HEADER;

#define CSRT_RESOURCE_TYPE_TIMER     2
#define CSRT_RESOURCE_SUBTYPE_TIMER  0

typedef struct {
  CSRT_RESOURCE_GROUP_HEADER         Group;
  CSRT_RESOURCE_DESCRIPTOR_HEADER    Timer[2];
} CSRT_OMAP_TIMERS_GROUP;

#define CSRT_RESOURCE_TYPE_CACHE     4
#define CSRT_RESOURCE_SUBTYPE_CACHE  0

typedef struct {
  UINT32    Immediate;
  UINT32    R0;
  UINT32    R1;
  UINT32    R2;
  UINT32    R3;
  UINT32    R12;
} CSRT_PL310_SMC;

typedef struct {
  CSRT_RESOURCE_DESCRIPTOR_HEADER    Header;
  UINT32                             Version;      // no ACTLR call slot
  UINT32                             UseSmc;       // secure-only registers go through the monitor
  UINT64                             Base;
  CSRT_PL310_SMC                     Enable;       // control = 1
  CSRT_PL310_SMC                     Disable;      // control = 0
  CSRT_PL310_SMC                     DebugRestore; // debug control = 0
  CSRT_PL310_SMC                     DebugSet;     // debug control = 3
} CSRT_PL310_DESCRIPTOR;

typedef struct {
  CSRT_RESOURCE_GROUP_HEADER    Group;
  CSRT_PL310_DESCRIPTOR         Cache;
} CSRT_PL310_GROUP;

typedef struct {
  EFI_ACPI_DESCRIPTION_HEADER    Header;
  CSRT_OMAP_TIMERS_GROUP         Timers;
  CSRT_PL310_GROUP               L2Cache;
} ESPRESSO_CSRT;

STATIC_ASSERT (OFFSET_OF (CSRT_PL310_DESCRIPTOR, Base) == 20, "PL310 descriptor base offset");
STATIC_ASSERT (OFFSET_OF (CSRT_PL310_DESCRIPTOR, DebugSet) == 100, "PL310 descriptor call slots");
STATIC_ASSERT (sizeof (CSRT_PL310_DESCRIPTOR) == 124, "PL310 descriptor size");

#pragma pack ()

STATIC EFI_ACPI_5_0_FIXED_ACPI_DESCRIPTION_TABLE  mFadt = {
  ACPI_HEADER (
    EFI_ACPI_5_0_FIXED_ACPI_DESCRIPTION_TABLE_SIGNATURE,
    EFI_ACPI_5_0_FIXED_ACPI_DESCRIPTION_TABLE,
    EFI_ACPI_5_0_FIXED_ACPI_DESCRIPTION_TABLE_REVISION
    ),
};

STATIC ESPRESSO_MADT  mMadt = {
  {
    ACPI_HEADER (
      EFI_ACPI_5_0_MULTIPLE_APIC_DESCRIPTION_TABLE_SIGNATURE,
      ESPRESSO_MADT,
      EFI_ACPI_5_0_MULTIPLE_APIC_DESCRIPTION_TABLE_REVISION
      ),
    0,                                // LocalApicAddress (should be none on ARM)
    0                                 // flags
  },
  {
    EFI_ACPI_5_0_GIC,
    sizeof (EFI_ACPI_5_0_GIC_STRUCTURE),
    0,
    0,                                // GicId: CPU interface 0
    0,                                // AcpiProcessorUid
    EFI_ACPI_5_0_GIC_ENABLED,
    0,                                // ParkingProtocolVersion (no secondary CPUs yet)
    0,                                // PerformanceInterruptGsiv
    0,                                // ParkedAddress
    OMAP4_GICC_BASE
  },
  {
    ACPI_5_0_GIC_DISTRIBUTOR_TYPE,
    sizeof (EFI_ACPI_5_0_GIC_DISTRIBUTOR_STRUCTURE),
    0,
    0,                                // GicId
    OMAP4_GICD_BASE,
    0,                                // SystemVectorBase
    0
  }
};

STATIC ESPRESSO_CSRT  mCsrt = {
  ACPI_HEADER (EFI_ACPI_5_0_CORE_SYSTEM_RESOURCE_TABLE_SIGNATURE, ESPRESSO_CSRT, 0),
  {
    {
      sizeof (CSRT_OMAP_TIMERS_GROUP),
      SIGNATURE_32 ('T', 'X', 'N', 'W'),
      0,                              // SubvendorId
      0x0001,                         // DeviceId for timers
      0,                              // SubdeviceId
      0,                              // Revision
      0,
      0                               // SharedInfoLength
    },
    {
      { sizeof (CSRT_RESOURCE_DESCRIPTOR_HEADER), CSRT_RESOURCE_TYPE_TIMER, CSRT_RESOURCE_SUBTYPE_TIMER, 0 },
      { sizeof (CSRT_RESOURCE_DESCRIPTOR_HEADER), CSRT_RESOURCE_TYPE_TIMER, CSRT_RESOURCE_SUBTYPE_TIMER, 1 }
    }
  },
  {
    {
      sizeof (CSRT_PL310_GROUP),
      SIGNATURE_32 ('A', 'R', 'M', 'H'),
      0,                              // SubvendorId
      0x0310,                         // DeviceId for PL310 L2 cache
      0,                              // SubdeviceId
      0,                              // Revision
      0,
      0                               // SharedInfoLength
    },
    {
      { sizeof (CSRT_PL310_DESCRIPTOR), CSRT_RESOURCE_TYPE_CACHE, CSRT_RESOURCE_SUBTYPE_CACHE, 0 },
      1,
      1,
      OMAP4_PL310_BASE,
      { 0, 1, 0, 0, 0, OMAP4_SMC_L2X0_CTRL },
      { 0, 0, 0, 0, 0, OMAP4_SMC_L2X0_CTRL },
      { 0, 0, 0, 0, 0, OMAP4_SMC_L2X0_DEBUG },
      { 0, 3, 0, 0, 0, OMAP4_SMC_L2X0_DEBUG }
    }
  }
};

STATIC
EFI_STATUS
InstallTable (
  IN EFI_ACPI_TABLE_PROTOCOL  *AcpiTable,
  IN VOID                     *Table
  )
{
  EFI_ACPI_DESCRIPTION_HEADER  *Header;
  UINTN                        TableKey;
  EFI_STATUS                   Status;

  Header = Table;
  Status = AcpiTable->InstallAcpiTable (AcpiTable, Table, Header->Length, &TableKey);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: installing %-4.4a failed: %r\n", __func__, (CHAR8 *)&Header->Signature, Status));
  }

  return Status;
}

typedef struct {
  UINT32    ClkCtrl;
  UINT32    Mode;
} ESPRESSO_MODULE_CLOCK;

STATIC CONST ESPRESSO_MODULE_CLOCK  mDsdtModuleClocks[] = {
  { OMAP4_CM_WKUP_GPIO1_CLKCTRL,  OMAP4_CM_CLKCTRL_HW_AUTO },
  { OMAP4_CM_L4PER_GPIO2_CLKCTRL, OMAP4_CM_CLKCTRL_HW_AUTO },
  { OMAP4_CM_L4PER_GPIO3_CLKCTRL, OMAP4_CM_CLKCTRL_HW_AUTO },
  { OMAP4_CM_L4PER_GPIO4_CLKCTRL, OMAP4_CM_CLKCTRL_HW_AUTO },
  { OMAP4_CM_L4PER_GPIO5_CLKCTRL, OMAP4_CM_CLKCTRL_HW_AUTO },
  { OMAP4_CM_L4PER_GPIO6_CLKCTRL, OMAP4_CM_CLKCTRL_HW_AUTO },
  { OMAP4_CM_L4PER_I2C1_CLKCTRL,  OMAP4_CM_CLKCTRL_ENABLE  },
  { OMAP4_CM_L4PER_I2C2_CLKCTRL,  OMAP4_CM_CLKCTRL_ENABLE  },
  { OMAP4_CM_L4PER_I2C3_CLKCTRL,  OMAP4_CM_CLKCTRL_ENABLE  },
  { OMAP4_CM_L4PER_I2C4_CLKCTRL,  OMAP4_CM_CLKCTRL_ENABLE  },
};

STATIC
VOID
EnableDsdtModuleClocks (
  VOID
  )
{
  UINTN  Index;
  UINTN  Wait;
  UINT32 ClkCtrl;

  for (Index = 0; Index < ARRAY_SIZE (mDsdtModuleClocks); Index++) {
    ClkCtrl = mDsdtModuleClocks[Index].ClkCtrl;
    MmioAndThenOr32 (ClkCtrl, ~(UINT32)OMAP4_CM_CLKCTRL_MODULEMODE, mDsdtModuleClocks[Index].Mode);

    for (Wait = 0; Wait < 1000; Wait++) {
      if ((MmioRead32 (ClkCtrl) & OMAP4_CM_CLKCTRL_IDLEST) == 0) {
        break;
      }

      MicroSecondDelay (10);
    }

    if ((MmioRead32 (ClkCtrl) & OMAP4_CM_CLKCTRL_IDLEST) != 0) {
      DEBUG ((DEBUG_ERROR, "%a: module at CLKCTRL 0x%08x did not come up (0x%08x)\n", __func__, ClkCtrl, MmioRead32 (ClkCtrl)));
    }
  }
}

EFI_STATUS
EFIAPI
EspressoAcpiInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_ACPI_TABLE_PROTOCOL  *AcpiTable;
  EFI_STATUS               Status;

  Status = gBS->LocateProtocol (&gEfiAcpiTableProtocolGuid, NULL, (VOID **)&AcpiTable);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  EnableDsdtModuleClocks ();

  mFadt.Flags            = EFI_ACPI_5_0_HW_REDUCED_ACPI | EFI_ACPI_5_0_LOW_POWER_S0_IDLE_CAPABLE;
  mFadt.PreferredPmProfile = EFI_ACPI_5_0_PM_PROFILE_TABLET;

  Status = InstallTable (AcpiTable, dsdt_aml_code);
  if (!EFI_ERROR (Status)) {
    Status = InstallTable (AcpiTable, &mFadt);
  }

  if (!EFI_ERROR (Status)) {
    Status = InstallTable (AcpiTable, &mMadt);
  }

  if (!EFI_ERROR (Status)) {
    Status = InstallTable (AcpiTable, &mCsrt);
  }

  if (!EFI_ERROR (Status) && ProbeRmi4Touch ()) {
    Status = InstallTable (AcpiTable, rmi4touch_aml_code);
  }

  return Status;
}
