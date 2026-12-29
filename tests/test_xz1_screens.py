"""tests/xz1_screens.py: the XZ-1's menu pictures in docs/images/ show what the plugin has now."""

import numpy as np
import xz1_screens
from conftest import needs_toolchain
from PIL import Image
from test_xz1_image import needs_stock


@needs_toolchain
@needs_stock
def test_the_menu_pictures_are_up_to_date(tmp_path):
    pictures = xz1_screens.menus(tmp_path)
    assert set(pictures) == set(xz1_screens.SHOTS)
    for name, picture in pictures.items():
        with Image.open(xz1_screens.IMAGES / name) as kept:
            assert (np.array(kept.convert("RGB")) == np.array(picture)).all(), f"{name}: run tests/xz1_screens.py"
