"""Walk the film rows' lists of a built image the way the menu links its tables, and check the loader, the
plugin and where the image differs from stock; for a camera without menu rows (the XZ-1), `run_plain` checks all
but the rows. Moved from the old E-P2 project notes (menurow/check.py).
"""
import struct
import tomllib

from . import cameras, container, menurow
from .image import B, EP2, LOAD


def run_plain(image_bin: bytes, stock_bin: bytes, payload: bytes, cam: cameras.Camera) -> None:
    """The loader's edits and the plugin are in the image, and every other byte is stock (headers and checksums
    aside, which `unpack` checks). SystemExit with the reason if not."""
    if len(image_bin) != len(stock_bin):
        raise SystemExit(f"the image is {len(image_bin)} B, stock is {len(stock_bin)} B")
    if payload[:4] != b"FNL2" or struct.unpack_from("<2I", payload, 4) != (cam.plugin_load, len(payload)):
        raise SystemExit(f"the plugin is not a FILMFX.BIN for 0x{cam.plugin_load:08X}")
    new, stock = container.unpack(image_bin).blocks, container.unpack(stock_bin).blocks
    if len(new) != len(stock):
        raise SystemExit(f"{len(new)} blocks, stock has {len(stock)}")
    want = bytearray(stock[0].body)
    edits = tomllib.loads(cam.loader_edits.read_text(encoding="utf-8"))["edit"]
    parts = [("loader", e["address"], bytes.fromhex(e["replacement"])) for e in edits]
    parts.append(("plugin", cam.plugin_load, payload))
    for name, address, data in parts:
        at = address - cam.base
        if new[0].body[at:at + len(data)] != data:
            raise SystemExit(f"the {name} at 0x{address:08X} is not in the image")
        want[at:at + len(data)] = data
        print(f"{name} at 0x{address:08X}: {len(data)} B")
    for k, block in enumerate(new):
        body = bytes(want) if k == 0 else stock[k].body
        if block.body != body:
            raise SystemExit(f"block {k} differs from stock outside the loader and the plugin")
    print("everything else is stock\nok")


def run(image_bin: bytes, stock_bin: bytes, payload: bytes) -> None:
    new, stock = container.unpack(image_bin), container.unpack(stock_bin)
    b0, b1 = bytes(new.blocks[0].body), bytes(new.blocks[1].body)
    def W(a, n=1):
        v = struct.unpack_from(f"<{n}I", b0, a - B)
        return v[0] if n == 1 else list(v)


    def H(a, n=1):
        v = struct.unpack_from(f"<{n}H", b0, a - B)
        return v[0] if n == 1 else list(v)


    def records(e):
        a, out = W(0x6F487FF0 + 4 * e), []
        while H(a + 24 * len(out)) != 0:
            out.append(H(a + 24 * len(out), 12))
        return out


    def text(gui, at, ram):
        i = gui - 58
        o = struct.unpack_from("<I", b1, at + 16 * i)[0] - ram
        out = ""
        while (n := struct.unpack_from("<H", b1, o)[0]) != 0:
            out += b1[o + 4:o + 4 + 2 * n].decode("utf-16-le")
            o += 4 + 2 * n
        return out


    def both(gui):
        en, ja = text(gui, 0x2CAC3C, 0xAFBF4660), text(gui, 0x299CE4 - 16 * 277, 0xAFCA1E60)
        return en if en == ja else f"{en} / {ja}"


    rows = list(menurow.SETTINGS)
    # a reset or new camera gets 0 for both: OFF
    for table_at in menurow.DEFAULTS:
        assert [W(table_at + 4 * s) for s in menurow.SETTINGS] == [0, 0], hex(table_at)

    # every screen of the menu is stock: the plugin adds the rows to the Picture Mode pages (plugin/filmlook/pages.c)
    screens = slice(0x6F4A5F5C - B, 0x6F4A5F5C - B + 24 * 45)
    assert b0[screens] == stock.blocks[0].body[screens]

    for setting in rows:
        element, value_list, shown_by = menurow.OWN[setting]
        row = records(element)  # the row of the setting (item -> element table)
        label, popup = row[1][4], row[2][5]
        count = H(value_list + 12)
        values = list(b0[W(value_list + 4) - B:][:count])
        op = W(shown_by + 4)
        shown = {H(op + 12 * k + 4): H(op + 12 * k + 8) for k in range(W(shown_by + 8))}
        assert count == len(menurow.VALUES[setting]) and values == list(range(count))
        assert sorted(shown) == values

        pop = records(popup)
        title = pop[1][1]
        cursors = [r for r in pop if r[:2] == [8, 43]]
        texts = [r for r in pop if r[:2] == [8, 45]]
        assert pop[0][:2] == [21, 62] and pop[-1][:2] == [21, 52]
        assert [r[4] for r in cursors] == values + values and all(r[6] == 5 for r in cursors)
        assert [r[6] for r in texts] == values and all(r[5] == 5 for r in texts)
        assert [r[3] for r in texts] == [54 + 32 * (v % 5) for v in values]
        assert [r[4] for r in texts] == menurow.VALUES[setting] == [records(shown[v])[0][4] for v in values]
        assert title == label and len({both(r[4]) for r in texts}) == count

        print(f"film rows, setting {setting}: {both(label)}: " + ", ".join(both(r[4]) for r in texts))

    # filmlook's view of the names: eight 22-byte records in a row in both tables, at its addresses
    for entry0, ram, at in ((0xAFEBF29C, 0xAFBF4660, 0x2CAC3C), (0xAFF3A9F4, 0xAFCA1E60, 0x299CE4 - 16 * 277)):
        assert entry0 - ram == at
        ptrs = [struct.unpack_from("<I", b1, at + 16 * (295 + k))[0] for k in range(8)]
        assert ptrs == [ptrs[0] + 22 * k for k in range(8)] and ptrs[0] >> 24 == 0xAF and not ptrs[0] & 1
        assert [struct.unpack_from("<I", b1, at + 16 * (295 + k))[0] for k in range(8)] == ptrs
    assert [v - 58 for v in menurow.VALUES[menurow.LOOK][1:]] == list(range(295, 303))

    # the plugin in the image, where the FLASH loader copies it from
    assert b0[LOAD - B:LOAD - B + len(payload)] == payload
    # filmlook's Fn hook: the release handler is stock, the three shooting tables point at it, and
    # OFF (2000) is one of the values of Fn FUNCTION (setting 71)
    assert b0[0x6F3E0C9A - B:0x6F3E0C9A - B + 5] == bytes.fromhex("cf80f8fefc")
    for at in (0x6F4E3FB8, 0x6F4E46AC, 0x6F4E4A18):
        assert struct.unpack_from("<II", b0, at - B) == (0x0201000D, 0x6F3E0C9A), hex(at)
    assert struct.unpack_from("<10H", b0, 0x6F4CFDEA - B)[-1] == 2000
    # the setter takes the value itself unless the record's kind byte (+17) is 6 (composite: a pointer)
    for _, value_list, _ in menurow.OWN.values():
        assert b0[value_list + 17 - B] != 6
    loader = tomllib.loads(EP2.loader_edits.read_text(encoding="utf-8"))["edit"]
    for e in loader:
        want = bytes.fromhex(e["replacement"])
        assert b0[e["address"] - B:e["address"] - B + len(want)] == want

    # every changed byte is one of: menu data, menu edits, names, loader, plugin
    for k in range(len(new.blocks)):
        x, y = stock.blocks[k].body, new.blocks[k].body
        where = [i for i in range(len(x)) if x[i] != y[i]]
        if k == 0:
            inside = lambda i, a, n: a <= B + i < a + n  # noqa: E731
            groups = {
                "menu data": [i for i in where if inside(i, 0x6F338430, 0x3FD0)],
                "plugin": [i for i in where if inside(i, LOAD, len(payload))],
                "loader": [i for i in where if any(inside(i, e["address"], len(bytes.fromhex(e["replacement"]))) for e in loader)],
            }
            rest = len(where) - sum(map(len, groups.values()))
            print("block 0: " + ", ".join(f"{g} {len(v)} B" for g, v in groups.items()) + f", menu edits {rest} B")
            assert rest < 200
        elif k == 1:
            print(f"block 1: names {len(where)} B, 0x{min(where):X}-0x{max(where):X}")
        else:
            assert not where, k
    print("ok")
