#include <Uefi.h>
#include <IndustryStandard/SmBios.h>
#include <Library/ArmLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/Smbios.h>

#define ESPRESSO_RAM_SIZE  SIZE_1GB 

STATIC EFI_SMBIOS_PROTOCOL  *mSmbios;

STATIC
EFI_SMBIOS_HANDLE
AddRecord (
  IN VOID         *Record,
  IN CONST CHAR8  **Strings,
  IN UINTN        StringCount
  )
{
  SMBIOS_STRUCTURE   *Header;
  UINTN              Size;
  UINTN              Index;
  UINT8              *Buffer;
  UINT8              *Cursor;
  EFI_SMBIOS_HANDLE  Handle;
  EFI_STATUS         Status;

  Header = Record;
  Size   = Header->Length + 1;          // the final NUL
  for (Index = 0; Index < StringCount; Index++) {
    Size += AsciiStrSize (Strings[Index]);
  }

  if (StringCount == 0) {
    Size++;                             // an empty string area is two NULs
  }

  Buffer = AllocateZeroPool (Size);
  if (Buffer == NULL) {
    return SMBIOS_HANDLE_PI_RESERVED;
  }

  CopyMem (Buffer, Record, Header->Length);
  Cursor = Buffer + Header->Length;
  for (Index = 0; Index < StringCount; Index++) {
    CopyMem (Cursor, Strings[Index], AsciiStrSize (Strings[Index]));
    Cursor += AsciiStrSize (Strings[Index]);
  }

  Handle = SMBIOS_HANDLE_PI_RESERVED;
  Status = mSmbios->Add (mSmbios, NULL, &Handle, (EFI_SMBIOS_TABLE_HEADER *)Buffer);
  FreePool (Buffer);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Smbios: type %u not added: %r\n", Header->Type, Status));
    return SMBIOS_HANDLE_PI_RESERVED;
  }

  return Handle;
}

STATIC
VOID
AddFirmwareInfo (
  VOID
  )
{
  SMBIOS_TABLE_TYPE0  Record;
  CONST CHAR8         *Strings[] = { "EDK II", "Espresso EDK II", __DATE__ };

  ZeroMem (&Record, sizeof (Record));
  Record.Hdr.Type                     = EFI_SMBIOS_TYPE_BIOS_INFORMATION;
  Record.Hdr.Length                   = sizeof (Record);
  Record.Vendor                       = 1;
  Record.BiosVersion                  = 2;
  Record.BiosReleaseDate              = 3;
  Record.BiosSize                     = 0;
  Record.ExtendedBiosSize.Size        = 2;
  Record.BiosCharacteristics.BiosCharacteristicsNotSupported = 0;
  Record.BiosCharacteristics.BiosIsUpgradable                = 1;
  Record.BiosCharacteristics.SelectableBootIsSupported       = 1;
  Record.BIOSCharacteristicsExtensionBytes[1] = BIT3;   // UEFI is supported
  Record.SystemBiosMajorRelease                 = 1;
  Record.SystemBiosMinorRelease                 = 0;
  Record.EmbeddedControllerFirmwareMajorRelease = 0xFF; // none
  Record.EmbeddedControllerFirmwareMinorRelease = 0xFF;
  AddRecord (&Record, Strings, ARRAY_SIZE (Strings));
}

STATIC
VOID
AddSystemInfo (
  VOID
  )
{
  SMBIOS_TABLE_TYPE1  Record;
  CONST CHAR8         *Strings[] = {
    "Samsung", "Galaxy Tab 2", "Not Specified", "Not Specified", "espresso", "Galaxy Tab"
  };

  ZeroMem (&Record, sizeof (Record));
  Record.Hdr.Type     = EFI_SMBIOS_TYPE_SYSTEM_INFORMATION;
  Record.Hdr.Length   = sizeof (Record);
  Record.Manufacturer = 1;
  Record.ProductName  = 2;
  Record.Version      = 3;
  Record.SerialNumber = 4;
  Record.WakeUpType   = SystemWakeupTypePowerSwitch;
  Record.SKUNumber    = 5;
  Record.Family       = 6;
  AddRecord (&Record, Strings, ARRAY_SIZE (Strings));
}

STATIC
VOID
AddChassis (
  VOID
  )
{
  UINT8               Buffer[OFFSET_OF (SMBIOS_TABLE_TYPE3, ContainedElements) + 1];
  SMBIOS_TABLE_TYPE3  *Record;
  CONST CHAR8         *Strings[] = { "Samsung" };

  ZeroMem (Buffer, sizeof (Buffer));
  Record                   = (SMBIOS_TABLE_TYPE3 *)Buffer;
  Record->Hdr.Type         = EFI_SMBIOS_TYPE_SYSTEM_ENCLOSURE;
  Record->Hdr.Length       = sizeof (Buffer);
  Record->Manufacturer     = 1;
  Record->Type             = MiscChassisTablet;
  Record->BootupState      = ChassisStateSafe;
  Record->PowerSupplyState = ChassisStateSafe;
  Record->ThermalState     = ChassisStateSafe;
  Record->SecurityStatus   = ChassisSecurityStatusNone;
  AddRecord (Record, Strings, ARRAY_SIZE (Strings));
}

STATIC
VOID
AddProcessorInfo (
  VOID
  )
{
  SMBIOS_TABLE_TYPE4  Record;
  UINT32              Midr;
  CONST CHAR8         *Strings[] = {
    "Soldered",                        // 1: SocketDesignation
    "Texas Instruments Inc.",          // 2: ProcessorManufacturer
    "OMAP4 Dual-Core ARM Cortex A9",   // 3: ProcessorVersion
    "Not Specified",                   // 4: SerialNumber
    "Not Specified",                   // 5: AssetTag
    "OMAP4"                            // 6: PartNumber
  };

  Midr = (UINT32)ArmReadMidr ();

  ZeroMem (&Record, sizeof (Record));
  Record.Hdr.Type              = EFI_SMBIOS_TYPE_PROCESSOR_INFORMATION;
  Record.Hdr.Length            = sizeof (Record);
  Record.Socket                = 1;
  Record.ProcessorType         = CentralProcessor;
  Record.ProcessorFamily       = ProcessorFamilyIndicatorFamily2;
  Record.ProcessorManufacturer = 2;
  Record.ProcessorVersion      = 3;
  CopyMem (&Record.ProcessorId, &Midr, sizeof (Midr));
  Record.ExternalClock         = 38;   // 38.4 MHz system clock
  Record.MaxSpeed              = 1000; // 1000 MHz
  Record.CurrentSpeed          = 1000; // 1000 MHz
  Record.Status                = BIT6 | 0x01; // Socket Populated (BIT6) + CPU Enabled (1)
  Record.ProcessorUpgrade      = ProcessorUpgradeNone;
  Record.L1CacheHandle         = 0xFFFF; // Not provided
  Record.L2CacheHandle         = 0xFFFF; // Not provided
  Record.L3CacheHandle         = 0xFFFF; // Not provided
  Record.SerialNumber          = 4;
  Record.AssetTag              = 5;
  Record.PartNumber            = 6;
  Record.CoreCount             = 2;
  Record.EnabledCoreCount      = 2;
  Record.ThreadCount           = 2;
  // BIT3: Multi-Core, BIT5: Execute Protection, BIT7: Power/Performance Control
  Record.ProcessorCharacteristics = BIT3 | BIT5 | BIT7;
  Record.ProcessorFamily2      = ProcessorFamilyARMv7;
  Record.CoreCount2            = 2;
  Record.EnabledCoreCount2     = 2;
  Record.ThreadCount2          = 2;

  AddRecord (&Record, Strings, ARRAY_SIZE (Strings));
}

STATIC
VOID
AddMemory (
  VOID
  )
{
  SMBIOS_TABLE_TYPE16  Array;
  SMBIOS_TABLE_TYPE17  Device;
  SMBIOS_TABLE_TYPE19  Mapped;
  EFI_SMBIOS_HANDLE    ArrayHandle;
  UINT64               Base;
  CONST CHAR8          *DeviceStrings[] = { "LPDDR2", "Bank 0" };

  Base = FixedPcdGet64 (PcdSystemMemoryBase);

  ZeroMem (&Array, sizeof (Array));
  Array.Hdr.Type                    = EFI_SMBIOS_TYPE_PHYSICAL_MEMORY_ARRAY;
  Array.Hdr.Length                  = sizeof (Array);
  Array.Location                    = MemoryArrayLocationSystemBoard;
  Array.Use                         = MemoryArrayUseSystemMemory;
  Array.MemoryErrorCorrection       = MemoryErrorCorrectionNone;
  Array.MaximumCapacity             = (UINT32)(ESPRESSO_RAM_SIZE / SIZE_1KB);
  Array.MemoryErrorInformationHandle = 0xFFFE;      // not provided
  Array.NumberOfMemoryDevices       = 1;
  ArrayHandle                       = AddRecord (&Array, NULL, 0);

  ZeroMem (&Device, sizeof (Device));
  Device.Hdr.Type                     = EFI_SMBIOS_TYPE_MEMORY_DEVICE;
  Device.Hdr.Length                   = sizeof (Device);
  Device.MemoryArrayHandle            = ArrayHandle;
  Device.MemoryErrorInformationHandle = 0xFFFE;
  Device.TotalWidth                   = 32;
  Device.DataWidth                    = 32;
  Device.Size                         = (UINT16)(ESPRESSO_RAM_SIZE / SIZE_1MB);
  Device.FormFactor                   = MemoryFormFactorChip;
  Device.DeviceLocator                = 1;
  Device.BankLocator                  = 2;
  Device.MemoryType                   = MemoryTypeLpddr2;
  Device.TypeDetail.Synchronous       = 1;
  Device.Speed                        = 400;          // MT/s
  Device.ConfiguredMemoryClockSpeed   = 400;
  Device.MemoryTechnology             = MemoryTechnologyDram;
  Device.MemoryOperatingModeCapability.Bits.VolatileMemory = 1;
  Device.VolatileSize                 = ESPRESSO_RAM_SIZE;
  Device.LogicalSize                  = ESPRESSO_RAM_SIZE;
  AddRecord (&Device, DeviceStrings, ARRAY_SIZE (DeviceStrings));

  ZeroMem (&Mapped, sizeof (Mapped));
  Mapped.Hdr.Type          = EFI_SMBIOS_TYPE_MEMORY_ARRAY_MAPPED_ADDRESS;
  Mapped.Hdr.Length        = sizeof (Mapped);
  Mapped.StartingAddress   = (UINT32)(Base / SIZE_1KB);
  Mapped.EndingAddress     = (UINT32)((Base + ESPRESSO_RAM_SIZE) / SIZE_1KB - 1);
  Mapped.MemoryArrayHandle = ArrayHandle;
  Mapped.PartitionWidth    = 1;
  AddRecord (&Mapped, NULL, 0);
}

EFI_STATUS
EFIAPI
EspressoSmbiosInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  Status = gBS->LocateProtocol (&gEfiSmbiosProtocolGuid, NULL, (VOID **)&mSmbios);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AddFirmwareInfo ();
  AddSystemInfo ();
  AddChassis ();
  AddProcessorInfo ();
  AddMemory ();
  return EFI_SUCCESS;
}
