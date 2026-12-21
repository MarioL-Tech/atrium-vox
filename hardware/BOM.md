# Electrical parts and evidence

Checked against the project archive `cad/atrium-vox-v1.sc` (document features,
appearances and thumbnail) and the STEP headers in `electronics/`. The BOM and
wiring notes were empty before this inventory. Mechanical references identify
the design, **not** populated parts, electrical nets or revisions.

| Qty | Owner-confirmed | CAD evidence | Still needed before wiring |
| --- | --- | --- | --- |
| 1 | ESP32 SuperMini | ESP32-C3 SuperMini PCB reference and matching STEP | Actual chip marking, board revision, both sides and exact pinout; C3 not electrically confirmed, no S3 assumption |
| 1 | Round display | GC9A01 PCB and faceplate; Teyleten Robot 1.28 inch GC9A01 240×240 STEP | Actual controller/module, pin order, bus, voltage, backlight circuit and orientation |
| 2 | INMP441 I²S | Left and right references and microphone STEP | Breakout revision, L/R straps, output release behavior, supply and port location |
| 1 | SPK 312815 3W | Matching reference and STEP | Rated nominal impedance in Ω, rated conditions, polarity and datasheet; 3 W is not impedance |
| TBD | Amplifier not confirmed | No identified amplifier part | Exact module, interface, acceptable load, gain, supply, mute/shutdown, clock needs |
| TBD | Power not confirmed | USB-C geometry is not a power specification | Source, voltage/current limits, regulator ratings, protection and simultaneous peak budget |
| TBD | PTT and maintained mic mute required for real capture | No verified wiring | Verify available controls and independent fail-muted isolation before capture; no new sensors specified |

Request front/back photos or supplier documentation of the board and display,
the speaker label or datasheet, amplifier model and planned power source.
Do not infer impedance from a resistance reading alone. **Never connect the
speaker to GPIO or a logic rail.**
