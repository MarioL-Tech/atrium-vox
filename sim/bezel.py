"""Print-fit estimate only. No photo calibration or panel driver required."""
import argparse
import math
from pathlib import Path


def limit(radius, depth, offset, ring):
    """Last angle from the screen normal with the entire outer edge visible."""
    gap = radius - ring - offset
    return None if gap < 0 else math.degrees(math.atan2(gap, depth))


def shift(depth, offset, angle):
    return offset + depth * math.tan(math.radians(angle))


def visible(radius, displacement, ring):
    """Visible fraction of the circumference, not fraction of lit pixels."""
    if ring + displacement <= radius:
        return 1.0
    if displacement == 0 or abs(ring - displacement) >= radius:
        return 0.0
    cosine = (radius**2 - ring**2 - displacement**2) / (2 * ring * displacement)
    return 1 - math.acos(max(-1, min(1, cosine))) / math.pi


def comparison(opening, depth, offset, angles):
    radius = opening / 2
    rings = (("B   /   Current", 118 * 32.4 / 240), ("C   /   Inset", 16.2 - 1.5))
    svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="1080" height="800" viewBox="0 0 1080 800">',
           '<rect width="1080" height="800" fill="#101627"/>',
           '<g font-family="DejaVu Sans,sans-serif" fill="#f3f6ff">']

    def label(x, y, text, size=17, color="#f3f6ff", align="middle"):
        svg.append(f'<text x="{x}" y="{y}" text-anchor="{align}" font-size="{size}" fill="{color}">{text}</text>')

    label(45, 50, "ATRIUM VOX   /   Ring visibility", 28, align="start")
    label(45, 86, f"Opening Ø{opening:g} mm    ·    Screen depth {depth:g} mm    ·    Offset {offset:g} mm toward viewer",
          18, "#b8c5dd", "start")
    for col, angle in enumerate(angles):
        label(322 + col*286, 139, f"{angle:g}° off axis", 18, "#7af2e4")
    for row, (name, ring) in enumerate(rings):
        y = 274 + 284*row
        label(38, y-18, name, 20, align="start")
        label(38, y+14, f"Ø{2*ring:.2f} mm", 16, "#b8c5dd", "start")
        maximum = limit(radius, depth, offset, ring)
        result = "clips head-on" if maximum is None else f"clear to {maximum:.1f}°"
        label(38, y+41, result, 15, "#b8c5dd", "start")
        print(f"{name}: {result}")
        for col, angle in enumerate(angles):
            x = 322 + col*286
            delta = shift(depth, offset, angle)
            scale = math.cos(math.radians(angle))
            pct = visible(radius, delta, ring) * 100
            margin = radius - ring - delta
            print(f"  {angle:g}°: {margin:+.2f} mm radial margin, {pct:.1f}% outer edge visible")
            ident = f"clip{row}{col}"
            svg.extend([
                f'<g transform="translate({x} {y}) scale({6.35*scale} 6.35)">',
                f'<clipPath id="{ident}"><circle r="{radius}"/></clipPath>',
                f'<circle r="{radius+1.6}" fill="#dbe1eb"/>',
                f'<g clip-path="url(#{ident})"><circle r="{radius}" fill="#273447"/>',
                f'<g transform="translate({delta} 0)">',
                '<circle r="16.2" fill="#0a0e1f"/>',
                f'<circle r="{ring-.135}" stroke-width=".27" stroke="#20b5af" fill="none"/>',
                '<ellipse cx="-5.265" cy="-1" rx="2.36" ry="4.46" fill="#26e9e1"/>',
                '<ellipse cx="5.265" cy="-1" rx="2.36" ry="4.46" fill="#26e9e1"/>',
                '</g></g></g>'])
            label(x, y+144, f"{pct:.1f}% visible    /    {margin:+.2f} mm", 16,
                  "#7af2e4" if margin >= 0 else "#ffc37f")
    label(45, 752, "Geometric estimate   ·   Visible fraction of the outer ring edge, not brightness or pixel area.",
          17, "#b8c5dd", "start")
    label(45, 780, "Angles are relative to the screen normal. Check with paper inserts before changing the print.",
          16, "#b8c5dd", "start")
    return "\n".join(svg + ['</g></svg>'])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--opening", type=float, default=33.4, help="round aperture diameter in mm")
    parser.add_argument("--depth", type=float, default=1.6, help="pixel plane to outer lip in mm")
    parser.add_argument("--offset", type=float, default=0, help="worst-direction centering error in mm")
    parser.add_argument("--angles", nargs=3, type=float, default=[0, 30, 45], help="three angles in degrees")
    args = parser.parse_args()
    if not (28 <= args.opening <= 36 and 0 <= args.depth <= 10 and 0 <= args.offset <= 3
            and all(0 <= angle <= 80 for angle in args.angles)):
        parser.error("Expected opening 28–36 mm, depth 0–10 mm, offset 0–3 mm, angles 0–80°")
    path = Path(__file__).resolve().parents[1] / "build/print-check/ring-comparison.svg"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(comparison(args.opening, args.depth, args.offset, args.angles), encoding="utf-8")
    print(path)
