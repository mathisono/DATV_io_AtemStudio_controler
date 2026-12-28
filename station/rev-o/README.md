# W6CX DATV · Revision O

[Wiring and logic sheets](W6CX_ATEM_Wiring_RevO.pdf) · [Editable bill of materials](W6CX_BOM_RevO.csv) · [Modulator support plan](MODULATOR_PLAN.md)

Revision O separates the **remote transmitting station** from the **W6CX repeater**. Only the received RF signal crosses between them. The remote PSM-3600 and Ellipse 2000 are alternatives. Neither is allocated to the repeater output. The previous combined signal routing on Revision N sheets 01 and 07 is superseded.

| Sheets | Field use |
|---|---|
| 01 | Site boundary and index |
| 02–04 | Remote A, B1 and B2 patches and qualification |
| 05–07 | W6CX video, control LAN, 7100 and 7000 contact pairs |
| 08–11 | Auto/Manual, SDI 7, Program and Preview logic, KEY 4 timer and PTT interlock |
| 12–14 | PC1 GPIO, future PC2 TCP, Diablo PTT actions and parked legacy serial harness |
| 15–18 | Equipment quantities by build, repeater and optional hardware |
| 19–20 | Fillable off-air checkout records |
| 21 | Technical references |
| 22–27 | Modulator controls, feedback, driver stages, restoration and fillable commissioning record |

Use one remote BOM column only. **A** uses a PSM-3600 on ASI A. **B1** uses the Ellipse external ASI option after confirming cascading and service routing. **B2** uses its local HD-SDI encoder with the correct HD permissions. Verify actual card, power adapter, output mode and cable before purchasing. Repeater quantities are separate. Do not sum alternate fit options.

The PDF has bookmarks and 81 fillable fields. Save a local copy for each test. Keep completed forms, credentials, private addresses and equipment identifiers out of this repository. Confirm the independent cutoff before connecting transmitter PTT. Ellipse remote DC can be enabled at its L-band output. Check it locally before attaching test gear.

## Editable source

The PDF, CSV and optional SVG drawings are generated from [build.mjs](build.mjs). Run `node build.mjs --svg` with a recent Node release to generate all 27 SVG sheets for vector editing. The default command `node build.mjs` regenerates the PDF and CSV beside the script. Local edits to generated files are overwritten on regeneration. Keep the drawing source as the master.

This revision changes documentation only. The [Revision N controller](../rev-n/README.md) still defines the control behavior. No live writes, deployment or transmit test are included.
