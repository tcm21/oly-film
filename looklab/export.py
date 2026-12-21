"""A look as a .cube: from the E-P2's stock JPEG (sRGB, P / Natural, contrast 0) to its JPEG with
the look at FILM STRENGTH 100%.

The cube is what the camera does with the look, by the model in camera.py, not the recipe the look
came from: the plugin applies only the matrix, the warmth (the white balance gains), the picture
mode fields, Highlight and Shadow, and the toning. Grain, halation, Color Chrome, the white balance
shift and the colour maps are not modelled, and notes() says so.
"""

import numpy as np

from .camera import SATURATION, Camera
from .cube import Cube, grid
from .looks import Look

SIZES = (17, 33, 65)
_NO_LOOK = Look("Off", "Off", "", "OFF", (4096, 0, 0, 0, 4096, 0, 0, 0, 4096), {}, {}, (0, 0), 0,
                None, 0, 0, 0, (0,) * 6, None)


def render(camera: Camera, look: Look, rgb) -> np.ndarray:
    """The look's output for stock JPEG values.

    The model run with no look does not quite return its input at the edges of sRGB, where it clips.
    That difference is taken out, so no look is exactly the identity. A black-and-white look (three
    equal matrix rows) keeps the model's answer, which is exactly grey: the difference would tint it.
    """
    if look.matrix[:3] == look.matrix[3:6] == look.matrix[6:]:
        return camera.look(rgb, look)
    return np.clip(rgb + camera.look(rgb, look) - camera.look(rgb, _NO_LOOK), 0, 1)


def notes(look: Look) -> list[str]:
    """What a user of the cube should know: comment lines for the file."""
    out = ["E-P2 film look, from the stock JPEG (P / Natural, sRGB) to the look's, FILM STRENGTH 100%",
           "a model of the camera: its white balance and matrix are those of the test shots"]
    if look.picture.get("saturation", 0) not in SATURATION:
        out.append(f"saturation {look.picture['saturation']:+d} is not modelled")
    left = [name for name, there in (
        ("white balance shift", any(look.wb_shift)),
        ("Color Chrome", bool(look.cce)),
        ("film grain", bool(look.grain_level)),
        ("halation", bool(look.halation)),
        ("fitted colour maps", look.maps is not None)) if there]
    if left:
        out.append(f"not in the camera, so not here: {', '.join(left)}")
    return out


def cube(camera: Camera, look: Look, size: int = 33) -> Cube:
    return Cube(render(camera, look, grid(size)), f"E-P2 {look.label}")
