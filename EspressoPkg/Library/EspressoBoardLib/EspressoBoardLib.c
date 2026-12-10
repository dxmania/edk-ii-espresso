#include <PiPei.h>
#include <Library/ArmPlatformLib.h>
#include <Library/ArmLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/PcdLib.h>

#define ESPRESSO_BOOTFB_BASE  0xBEF00000
#define ESPRESSO_BOOTFB_SIZE  0x00800000

#define ESPRESSO_SBOOT_REBOOT_MODE        0x4A326FE8
#define ESPRESSO_SBOOT_REBOOT_MODE_MAGIC  0x12345670

STATIC ARM_MEMORY_REGION_DESCRIPTOR  mVirtualMemoryMap[] = {
  // System RAM
  {
    FixedPcdGet64 (PcdSystemMemoryBase),
    FixedPcdGet64 (PcdSystemMemoryBase),
    FixedPcdGet64 (PcdSystemMemorySize),
    ARM_MEMORY_REGION_ATTRIBUTE_WRITE_BACK
  },
  // SBoot framebuffer
  {
    ESPRESSO_BOOTFB_BASE,
    ESPRESSO_BOOTFB_BASE,
    ESPRESSO_BOOTFB_SIZE,
    ARM_MEMORY_REGION_ATTRIBUTE_UNCACHED_UNBUFFERED
  },
  // L3 interconnect
  {
    0x44000000,
    0x44000000,
    0x04000000,
    ARM_MEMORY_REGION_ATTRIBUTE_DEVICE
  },
  // L4 peripherals, MPU private peripherals (GIC), L4_CFG, L4_WKUP
  {
    0x48000000,
    0x48000000,
    0x08000000,
    ARM_MEMORY_REGION_ATTRIBUTE_DEVICE
  },
  // L3 peripherals (SGX, DSS L3 view, IVA)
  {
    0x50000000,
    0x50000000,
    0x08000000,
    ARM_MEMORY_REGION_ATTRIBUTE_DEVICE
  },
  { 0, 0, 0, 0 }
};

STATIC
VOID
ClearSbootRebootMode (
  VOID
  )
{
  UINT32  Mode;

  Mode = MmioRead32 (ESPRESSO_SBOOT_REBOOT_MODE);
  if ((Mode & ESPRESSO_SBOOT_REBOOT_MODE_MAGIC) == ESPRESSO_SBOOT_REBOOT_MODE_MAGIC) {
    MmioWrite32 (ESPRESSO_SBOOT_REBOOT_MODE, 0);
    DEBUG ((DEBUG_INFO, "SBoot reboot mode 0x%08x cleared so the next reset boots Android\n", Mode));
  }
}

RETURN_STATUS
ArmPlatformInitialize (
  IN UINTN  MpId
  )
{
  (VOID)MpId;

  ClearSbootRebootMode ();
  return RETURN_SUCCESS;
}

EFI_BOOT_MODE
ArmPlatformGetBootMode (
  VOID
  )
{
  return BOOT_WITH_FULL_CONFIGURATION;
}

VOID
ArmPlatformGetVirtualMemoryMap (
  OUT ARM_MEMORY_REGION_DESCRIPTOR  **VirtualMemoryMap
  )
{
  *VirtualMemoryMap = mVirtualMemoryMap;
}

VOID
ArmPlatformGetPlatformPpiList (
  OUT UINTN                   *PpiListSize,
  OUT EFI_PEI_PPI_DESCRIPTOR  **PpiList
  )
{
  *PpiListSize = 0;
  *PpiList     = NULL;
}
