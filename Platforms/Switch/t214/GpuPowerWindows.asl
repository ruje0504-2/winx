// Iowa/Aula SwitchFan GPU capability. SPB owns both buses; GPU owns only M1.
        Device (I2C1)
        {
            Name (_HID, "SWOA0201")
            Name (_UID, One)
            Name (_CRS, ResourceTemplate () {
                Memory32Fixed (ReadWrite, 0x7000C000, 0x100)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 70 }
            })
            Method (_STA, 0, NotSerialized) { Return (\_SB.GPU0._STA ()) }
        }
        Device (I2C5)
        {
            Name (_HID, "SWOA0201")
            Name (_UID, 5)
            Name (_CRS, ResourceTemplate () {
                Memory32Fixed (ReadWrite, 0x7000D000, 0x100)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 85 }
            })
            Method (_STA, 0, NotSerialized) { Return (\_SB.GPU0._STA ()) }
        }
        Device (FAN0)
        {
#ifdef SWITCH_BOARD_IOWA
            Name (_HID, "SWOA0403")
#else
            Name (_HID, "SWOA0404")
#endif
            Name (_UID, Zero)
            Name (_DEP, Package () { \_SB.I2C1, \_SB.I2C5 })
            Name (_CRS, ResourceTemplate () {
                Memory32Fixed (ReadWrite, 0x7000A010, 4)
                I2cSerialBusV2 (0x4C, ControllerInitiated, 100000, AddressingMode7Bit, "\\_SB.I2C1", 0, ResourceConsumer, , Exclusive, )
                I2cSerialBusV2 (0x31, ControllerInitiated, 400000, AddressingMode7Bit, "\\_SB.I2C5", 0, ResourceConsumer, , Exclusive, )
                I2cSerialBusV2 (0x33, ControllerInitiated, 400000, AddressingMode7Bit, "\\_SB.I2C5", 0, ResourceConsumer, , Exclusive, )
            })
            Method (_STA, 0, NotSerialized) { Return (\_SB.GPU0._STA ()) }
        }

        // Independent battery class driver, not part of the fan/GPU endpoint.
        // No PD/OTG resource is published until the XUSB/source path is selected.
        Device (BAT0)
        {
#ifdef SWITCH_BOARD_IOWA
            Name (_HID, "SWOA0315")
#else
            Name (_HID, "SWOA0316")
#endif
            Name (_UID, Zero)
            Name (_DEP, Package () { \_SB.I2C1 })
            Name (_CRS, ResourceTemplate () {
                I2cSerialBusV2 (0x36, ControllerInitiated, 100000, AddressingMode7Bit, "\\_SB.I2C1", 0, ResourceConsumer, , Exclusive, )
                I2cSerialBusV2 (0x6B, ControllerInitiated, 100000, AddressingMode7Bit, "\\_SB.I2C1", 0, ResourceConsumer, , Exclusive, )
            })
            Method (_STA, 0, NotSerialized) { Return (\_SB.GPU0._STA ()) }
        }

#ifdef SWITCH_B01_AUDIO
        Device (AUD0)
        {
#ifdef SWITCH_BOARD_IOWA
            Name (_HID, "SWOA0C03")
#else
            Name (_HID, "SWOA0C04")
#endif
            Name (_UID, Zero)
            Name (_DEP, Package () { \_SB.I2C1 })
            Name (_CRS, ResourceTemplate () {
                Memory32Fixed (ReadWrite, 0x702D0000, 0x2000)
                Memory32Fixed (ReadWrite, 0x702E2000, 0x1000)
                I2cSerialBusV2 (0x1C, ControllerInitiated, 100000, AddressingMode7Bit, "\\_SB.I2C1", 0, ResourceConsumer, , Exclusive, )
            })
            // Runtime driver checks live APE/clocks/I2S before touching AHUB.
            Method (_STA, 0, NotSerialized) { Return (\_SB.GPU0._STA ()) }
        }
#endif
