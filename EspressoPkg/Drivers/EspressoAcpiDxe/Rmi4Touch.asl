// Synaptics RMI4 touchscreen only installed when the controller answers on the bus

DefinitionBlock ("Rmi4Touch.aml", "SSDT", 2, "EDK2  ", "ESPRMI4", 1)
{
  External (\_SB, DeviceObj)
  External (\_SB.EXST, MethodObj)
  External (\_SB.GPI1, DeviceObj)
  External (\_SB.I2C3, DeviceObj)

  Scope (\_SB)
  {
    Device (TCH0)
    {
      Name (_HID, "MSHW1003")
      Name (_UID, 0)

      Method (_STA)
      {
        Return (\_SB.EXST ())
      }

      Name (_CRS, ResourceTemplate ()
      {
        I2cSerialBus (0x20, ControllerInitiated, 400000, AddressingMode7Bit,
                      "\\_SB.I2C3", 0, ResourceConsumer, , )
        GpioInt (Level, ActiveLow, Exclusive, PullDefault, 0,
                 "\\_SB.GPI1", 0, ResourceConsumer, , ) { 46 }
      })
    }
  }
}
