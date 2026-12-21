# Enclosure dry fit

The editable mechanical source is [atrium-vox-v1.sc](../hardware/cad/atrium-vox-v1.sc).
The [four printable STEP exports](../hardware/printable/) are separate from
the [electronic reference models](../hardware/electronics/). The simulator
requires none of them. This is a proposed unpowered fit check, not a verified
manufacturing process or wiring guide.

1. Open a copy of the assembly and compare the STEP exports at the same scale.
   Confirm dimensions against the actual modules before slicing. No printer
   tolerances, material, supports or fastener substitutions have been tested.
2. Check the speaker against **Speaker base.step**. Verify diaphragm clearance
   and avoid trapping leads or blocking the grille.
3. Check **Equatorial dome.step** against the display face, microphone ports
   and rear USB-C opening. Identify the microphone sound ports on the actual
   modules; do not infer channel assignment from the number of openings.
4. Dry-fit the round panel with **Display retaining yoke.step**. The design
   references a 45-degree seat and a downward connector. Check cable clearance
   and rotation without applying force to the glass.
5. Check **Internal hold-down frame.step**, board guides and connector access.
   Confirm both mic paths remain unobstructed with the case closed. Verify
   screw diameters, lengths and pilot clearances against the actual parts;
   named pilot and screw features alone are not a validated fastener list.
6. Reopen for inspection. Leave the speaker and power disconnected pending
   the [BOM](../hardware/BOM.md), [pin verification](wiring.md) and
   [staged bring-up](bring-up.md).

No tap, touch, motion or direction-sensing controls are part of this design.
The simulator uses keyboard controls. A board implementation still needs a
verified way to invoke push-to-talk and independently mute both microphones.
