// good chunk of info required to build this table was done by the nura project

DefinitionBlock ("Dsdt.aml", "DSDT", 2, "EDK2  ", "ESPRESSO", 1)
{
  Scope (\_SB)
  {
    Name (EXTD, 1)

    Method (EXST)
    {
      If (EXTD) {
        Return (0x0F)
      }
      Return (0)
    }

    Device (CPU0)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 0)
    }

    Device (SDHC)
    {
      Name (_HID, "TXNW0073")
      Name (_UID, 1)

      Method (_STA)
      {
        Return (0x0F)
      }

      Name (_CRS, ResourceTemplate ()
      {
        Memory32Fixed (ReadWrite, 0x4809C000, 0x00000400)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 115 }
      })

      // mark boot sd card as non removable
      Device (SDMM)
      {
        Name (_ADR, 0)

        Method (_RMV)
        {
          Return (0)
        }
      }
    }

    Device (GPI1)
    {
      Name (_HID, "TXNW0201")
      Name (_UID, 0)

      Method (_STA)
      {
        Return (EXST ())
      }

      Name (_CRS, ResourceTemplate ()
      {
        Memory32Fixed (ReadWrite, 0x4A310000, 0x00001000)   // GPIO1 wakeup
        Memory32Fixed (ReadWrite, 0x48055000, 0x00001000)   // GPIO2
        Memory32Fixed (ReadWrite, 0x48057000, 0x00001000)   // GPIO3
        Memory32Fixed (ReadWrite, 0x48059000, 0x00001000)   // GPIO4
        Memory32Fixed (ReadWrite, 0x4805B000, 0x00001000)   // GPIO5
        Memory32Fixed (ReadWrite, 0x4805D000, 0x00001000)   // GPIO6
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 61 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 62 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 63 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 64 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 65 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 66 }
      })
    }

    Device (I2C1)
    {
      Name (_HID, "TXNW0202")
      Name (_UID, 1)

      Method (_STA)
      {
        Return (EXST ())
      }

      Name (_CRS, ResourceTemplate ()
      {
        Memory32Fixed (ReadWrite, 0x48070000, 0x00000100)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 88 }
      })
    }

    Device (I2C2)
    {
      Name (_HID, "TXNW0202")
      Name (_UID, 2)

      Method (_STA)
      {
        Return (EXST ())
      }

      Name (_CRS, ResourceTemplate ()
      {
        Memory32Fixed (ReadWrite, 0x48072000, 0x00000100)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 89 }
      })
    }

    // Touchscreen bus: Melfas MMS136 (0x48) or Synaptics RMI4 (0x20), by model.
    Device (I2C3)
    {
      Name (_HID, "TXNW0202")
      Name (_UID, 3)

      Method (_STA)
      {
        Return (EXST ())
      }

      Name (_CRS, ResourceTemplate ()
      {
        Memory32Fixed (ReadWrite, 0x48060000, 0x00000100)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 93 }
      })
    }

    Device (I2C4)
    {
      Name (_HID, "TXNW0202")
      Name (_UID, 4)

      Method (_STA)
      {
        Return (EXST ())
      }

      Name (_CRS, ResourceTemplate ()
      {
        Memory32Fixed (ReadWrite, 0x48350000, 0x00000100)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 94 }
      })
    }

    Device (PMIC)
    {
      Name (_HID, "TXNW9801")
      Name (_UID, 0)

      Method (_STA)
      {
        Return (EXST ())
      }

      Name (_CRS, ResourceTemplate ()
      {
        I2cSerialBus (0x48, ControllerInitiated, 400000, AddressingMode7Bit,
                      "\\_SB.I2C1", 0, ResourceConsumer, , )
        I2cSerialBus (0x49, ControllerInitiated, 400000, AddressingMode7Bit,
                      "\\_SB.I2C1", 0, ResourceConsumer, , )
      })
    }

    Device (PGPI)
    {
      Name (_HID, "TXNW9802")
      Name (_UID, 0)

      Method (_STA)
      {
        Return (0)
      }

      Name (_CRS, ResourceTemplate ()
      {
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 39 }
      })
    }
  }
}
