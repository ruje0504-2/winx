# Iowa / Aula battery provider (local candidate)

`switchb01battery.c` reuses the Hoag SwitchBattery implementation. Its distinct
INF matches SWOA0315 (Iowa, PdBoard=2) and SWOA0316 (Aula, PdBoard=3). It checks
HIDREV and ODM4 before admitting exactly two SPB resources: MAX17050 at I2C1
0x36, followed by BQ24193 at 0x6b. A Lite ID or mismatched board is rejected.

The opt-in Iowa/OLED GPU firmware profile publishes BAT0 and its I2C1 dependency.
Battery class status, relative SOC, voltage, temperature, external power and
charging indication reuse the existing callbacks. Failure to read the gauge
is returned; unavailable charger status is reported as on battery. Charge
current, voltage, cell-age calibration and gauge programming are not changed.
The existing bounded BQ REG05 termination/timer policy is reapplied on resume.
This is not a complete charging algorithm or a claim of hardware acceptance.

Sources pinned for this candidate:

- Switchroot DTS `cf785c4c176499b301170d79fe57b77f365b73cd`,
  `kernel-dts/nx-platforms/tegra210b01-nx-pmic.dtsi`, included by both
  `tegra210b01-modin-power-tree.dtsi` and `tegra210b01-fric-power-tree.dtsi`.
- The separate Vali power tree overrides PD and charging limits. Its values
  remain separate in the shared implementation; Iowa and Aula do not use
  `SwBatLite`.
- Switchroot kernel `2d0059fd3167a8df756de2aa0489d4aa70a9fc15`,
  `drivers/misc/bm92txx.c`: port power reservation and current bins. The
  shared helper now represents the distinct B01 PD tables, with host tests.

This GPU profile does **not** publish BM92T as a third battery resource or
enable PD/OTG policy. XUSB, PX3 VBUS source, PK5 VCONN, wake/IRQ and their
handoff need a board-specific integration; an unexpected third resource is
rejected here. The prepared PD table alone does not establish that integration.
The existing SwBatt alternative is retained separately. Do not run its direct
I2C owner alongside this SPB driver on the same controllers.

Offline checks: `tests/test-b01.py`, plus the shared Hoag battery
`tests/test_usb_pd.c`, `test-charge-policy.py` and `test-irp-ownership.py`.
These execute production functions with explicit host substitutes, not Windows
PnP or physical batteries. Use the ARM64 target build and per-board hardware
receipts to track the remaining validation.
