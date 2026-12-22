"""Cross-check the display-fit estimate using direct ray samples."""
import math
from pathlib import Path
import runpy
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
model = runpy.run_path(str(root / "sim/bezel.py"))
paper = ET.parse(root / "hardware/printable/display-fit.svg")
circles = [c for c in paper.iter("{http://www.w3.org/2000/svg}circle") if c.get("stroke-width") == ".27"]
edges = [float(c.get("r")) + .135 for c in circles]
assert len(edges) == 2 and math.isclose(edges[0], 118 * 32.4 / 240) and math.isclose(edges[1], 14.7)
assert model["limit"](15, 2, 0, edges[0]) is None
assert model["visible"](15, 0, edges[0]) == 0
assert model["visible"](17, 40, edges[0]) == 0
assert model["limit"](17, 0, 0, edges[0]) == 90

samples = 8192
points = [(math.cos(i * math.tau / samples), math.sin(i * math.tau / samples))
          for i in range(samples)]
for ring in edges:
    for depth, offset in [(1.6, 0), (1.6, .3), (2.5, .15)]:
        cutoff = model["limit"](16.7, depth, offset, ring)
        for angle in (0, 15, 30, 45, 60, cutoff - .1, cutoff + .1):
            a = math.radians(angle)
            travel = depth / math.cos(a)
            hits = sum(math.hypot(x * ring + offset + travel * math.sin(a), y * ring) <= 16.7
                       for x, y in points)
            estimate = model["visible"](16.7, model["shift"](depth, offset, angle), ring)
            assert abs(estimate - hits / samples) <= 1 / samples
            assert (hits == samples) == (angle < cutoff)
ET.fromstring(model["comparison"](33.4, 1.6, 0, [0, 30, 45]))
print("PASS: outer ring edges agree with paper inserts and 42 sampled views")
