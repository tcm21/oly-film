"""gf1_screens.py, the GF1 picture made in the simulator: the one in docs/images/ shows what the camera's code draws now."""

import gf1_screens
import numpy as np
from conftest import needs_toolchain
from PIL import Image
from test_gf1 import needs_stock


@needs_stock
@needs_toolchain
def test_the_picture_is_up_to_date(tmp_path):
    made = np.array(gf1_screens.picture(tmp_path), int)
    with Image.open(gf1_screens.IMAGES / gf1_screens.NAME) as kept:
        kept = np.array(kept.convert("RGB"), int)
    assert made.shape == kept.shape and abs(made - kept).max() <= 2, "run tests/gf1/gf1_screens.py"  # 2: rounding
