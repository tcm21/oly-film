"""tests/ep2_screens.py, the E-P2 pictures made in the simulator: a screen drawn there is the one read from the camera, pixel for pixel,
and the menu pictures in docs/images/ show what the plugin has now."""

import ep2_screens
import numpy as np
import pytest
from conftest import ROOT, needs_toolchain
from PIL import Image

CAMERA = ROOT.parent / "flashtest" / "ep2" / "44-screenprobe" / "result"


@needs_toolchain
def test_a_screen_is_the_cameras(tmp_path):
    """Custom Menu's first page in Japanese, with the settings the camera had in camera test 44."""
    if not (CAMERA / "SCRN11P0.BIN").is_file():
        pytest.skip("the screens read from the camera are not in ../flashtest/ep2")
    read = [(CAMERA / f"SCRN11P{part}.BIN").read_bytes() for part in (0, 4, 5)]
    [screen] = ep2_screens.run(tmp_path, ep2_screens.stock(), "ja", "#define CUSTOM_MENU")
    assert (screen.pixels == ep2_screens.layer(read[0])).all()
    assert (screen.back == np.frombuffer(read[1] + read[2], np.uint8).reshape(screen.back.shape)).all()


@needs_toolchain
def test_the_menu_pictures_are_up_to_date(tmp_path):
    pictures, _ = ep2_screens.menus(tmp_path)
    assert set(pictures) == set(ep2_screens.STEPS.values())
    for name, picture in pictures.items():
        with Image.open(ep2_screens.IMAGES / name) as kept:
            assert (np.array(kept.convert("RGB")) == np.array(picture)).all(), f"{name}: run tests/ep2_screens.py (see its text)"
