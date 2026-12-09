"""Build the embedded CoS Clock UI font from the upstream Noto Sans SC TTF."""

import re
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont


def main(source: Path) -> None:
    assets = Path(__file__).resolve().parent
    addon = (assets.parent / "Addon.cpp").read_text(encoding="utf-8")
    glyphs = re.search(r'chineseGlyphs = L"([^"]+)";', addon).group(1)
    required = set(map(ord, glyphs)) | set(range(32, 127))
    omitted = set(re.findall(r"[^\x00-\x7f]", addon)) - set(glyphs)
    if omitted:
        raise ValueError(f"Add UI characters to chineseGlyphs first: {''.join(sorted(omitted))}")

    font = TTFont(source, recalcTimestamp=False)
    instantiateVariableFont(font, {"wght": 400}, inplace=True)
    names = font["name"]
    for name_id, value in {1: "CoS Clock UI", 2: "Regular", 3: "CoS Clock UI Regular",
                           4: "CoS Clock UI", 6: "CoSClockUI", 16: "CoS Clock UI", 17: "Regular"}.items():
        names.removeNames(nameID=name_id)
        names.setName(value, name_id, 3, 1, 0x409)
    options = subset.Options()
    options.name_IDs = list(range(26))
    subsetter = subset.Subsetter(options)
    subsetter.populate(unicodes=required)
    subsetter.subset(font)
    if not required.issubset(font.getBestCmap()):
        raise ValueError("The upstream font is missing required UI glyphs.")
    font.save(assets / "ClockUI.ttf")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
