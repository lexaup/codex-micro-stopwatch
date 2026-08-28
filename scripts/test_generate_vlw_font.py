import struct
import unittest
from pathlib import Path

from generate_vlw_font import generate_vlw


class GenerateVlwFontTest(unittest.TestCase):
    def test_embeds_only_requested_unique_glyphs(self) -> None:
        font_path = Path("/System/Library/Fonts/Supplemental/Arial.ttf")
        payload = generate_vlw(font_path, 18, "CABA")
        glyph_count = struct.unpack(">i", payload[:4])[0]
        self.assertEqual(glyph_count, 3)


if __name__ == "__main__":
    unittest.main()
