"""Walk the menu rows of a built image the way the menu links its tables, and check the loader, the
plugin and where the image differs from stock; for a camera without menu rows (the XZ-1), `run_plain` checks all
but the rows. Moved from the old E-P2 project notes (menurow/check.py).
"""
import struct
import tomllib

from . import cameras, container, menurow
from .image import B, EP2, LOAD, ROOT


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


    def pairs(a):
        out = []
        while W(a) != 2000:
            out.append(W(a))
            a += 4
        return out


    # Shooting Menu 1 of the top menu's screens 1-4: the three rows at the end of the first group
    UP, DOWN, LEFT, RIGHT, OK, BACK = 0, 2, 4, 6, 8, 10
    rows = list(menurow.SETTINGS)
    for screen in menurow.SCREENS:
        n, template, states, p3, p4, _ = W(menurow.DESCRIPTORS + 24 * (screen - 1), 6)
        stock_n, items = menurow.STOCK_STATES[screen], menurow.STOCK_ITEMS[screen]
        assert n == stock_n + 6, screen
        state = [W(states + 52 * i, 13) for i in range(n)]
        for i, st in enumerate(state):  # every target is a state of this screen
            for k in (UP, DOWN, LEFT, RIGHT, OK, BACK):
                assert st[k] & 0xFFFF == 0xFFFF or (st[k] & ~0x200000) < n, (screen, i, k, hex(st[k]))

        # the added states use the handlers and last word of a pop-up row the screen has in stock
        def kind(i, fields):
            return [state[i][k] for k in fields]

        row_fields, list_fields = (1, 3, 7, 9, 11, 12), (1, 3, 5, 7, 9, 11, 12)
        stock_kinds = [(kind(i, row_fields), kind(state[i][RIGHT], list_fields)) for i in range(5, stock_n)
                       if state[i][7] == menurow.H_OPEN and state[i][RIGHT] < stock_n]
        for k in range(3):
            row = stock_n + 2 * k
            assert (kind(row, row_fields), kind(row + 1, list_fields)) in stock_kinds, (screen, k)

        _, a_items, count, a_flags = W(W(template), 4)
        assert H(a_items, count) == items + rows, screen
        assert H(a_flags, count) == [1] * count, screen

        # down from the group's first row passes every row once and comes back, up is its reverse
        seen, i = [], 5
        for _ in range(count):
            seen.append(i)
            j = state[i][DOWN]
            assert state[j][UP] == i, (screen, i, j)
            i = j
        assert i == 5 and seen == list(range(5, 5 + len(items))) + [stock_n + 2 * k for k in range(3)]

        smap, p3s, p4s = W(template + 40), pairs(p3), pairs(p4)
        for k, setting in enumerate(rows):
            row, lst = stock_n + 2 * k, stock_n + 2 * k + 1
            assert state[row][RIGHT] == state[row][OK] == lst and state[row][LEFT] == 0
            assert state[lst][UP] == state[lst][DOWN] == 0x200000 | lst
            assert state[lst][LEFT] == state[lst][OK] == state[lst][BACK] == row
            position = len(items) + k + 1
            assert W(smap + 4 * row, 2) == [0x10000 | position << 8, 0x10000 | position << 8 | 1]
            assert row << 16 | setting in p3s and lst << 16 | setting in p4s

    # a reset or new camera gets 0 for all three: FILM LOOK OFF, 100%, grain OFF
    for table_at in menurow.DEFAULTS:
        assert [W(table_at + 4 * s) for s in menurow.SETTINGS] == [0, 0, 0], hex(table_at)

    # the Custom Menu is stock again
    assert b0[0x6F4A5FD4 - B:0x6F4A5FD4 - B + 24] == stock.blocks[0].body[0x6F4A5FD4 - B:0x6F4A5FD4 - B + 24]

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

        print(f"Shooting Menu 1, setting {setting}: {both(label)}: " + ", ".join(both(r[4]) for r in texts))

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
