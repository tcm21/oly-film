"""Three rows in Shooting Menu 1 of the E-P2 1.3: FILM LOOK (Off and eight look slots, with the
slot names), FILM STRENGTH (100% to 10% and Off) and FILM GRAIN (Off, Low, Standard, High).

Each row is a camera setting that no code is known to use, with the row, pop-up and current-value
elements the firmware already has for it: 266 the look, 281 the strength, 89 the grain. filmlook
shows the current picture mode's look and grain in 266 and 89; the strength row does nothing any more. The E-P2 form of pen-ep-mods' E-P1
PEAKING row (research_notes/E-P1 focus peaking/stubs/stageB_menu_row.py, MIT; see NOTICE.md). The
map of the sites is in docs/menurow.md. Every stock byte is asserted before anything is written.
"""
import struct

B = 0x6F181420  # block 0 load address

# Shooting Menu 1 is the first group of the top menu's screens 1 to 4 (one per kind of shooting
# mode). Screen descriptor: {states, template, state table, p3, p4, flag}, 24 bytes a screen.
DESCRIPTORS = 0x6F4A5F74  # screen 1
SCREENS = (1, 2, 3, 4)
STOCK_ITEMS = {
    1: [34, 2030, 175, 315, 14, 398],
    2: [34, 2030, 315, 14, 398],
    3: [34, 14, 398],
    4: [34, 175, 315, 14, 398],
}
STOCK_STATES = {1: 44, 2: 50, 3: 34, 4: 42}

LOOK, STRENGTH, GRAIN = 266, 281, 89
SETTINGS = (LOOK, STRENGTH, GRAIN)  # in the order of the rows
# the firmware's own pieces for each: the row element, the value list record
# {u16 setting, u16 0x80, u32 values, u32 0, u16 count, u16 ...} and the record of which element
# shows each value {u32 setting, u32 list, u32 count}
OWN = {LOOK: (589, 0x6F4D578C, 0x6F48EAB8),
       STRENGTH: (683, 0x6F4D5BEC, 0x6F48EB48),
       GRAIN: (263, 0x6F4D52F0, 0x6F48E738)}

ELEMENTS, EMPTY = 0x6F487FF0, 0x6F4878D4
F0, F1 = 0x6F338430, 0x6F33C400  # free: 0xFF and no pointer into it

# The settings' defaults, two identical tables of {u16 value, u16 0} a setting. 266 and 281 are 0;
# 89's is 1, which would be grain LOW after a RESET (test 37), so it becomes 0.
DEFAULTS = (0x6F490CCC, 0x6F4CE560)
STOCK_DEFAULTS = {LOOK: 0, STRENGTH: 0, GRAIN: 1}

# a state is 13 words: up, handler, down, handler, left, handler, right, handler, OK, handler,
# back, handler, a constant. These are the handlers of Shooting Menu 1's rows with a pop-up.
H_ROW_MOVE, H_OPEN, H_BACK = 0x6F3BA878, 0x6F3BA25F, 0x6F3BA0C2
H_LIST_UP, H_LIST_DOWN, H_LIST_LEFT, H_LIST_OK = 0x6F3BA41A, 0x6F3BA3EC, 0x6F3BA5C2, 0x6F3BA55E

# texts: GUI id = text number + 58
TEXTS = {"English": (0x2CAC3C, 0xAFBF4660),  # table offset in block 1, RAM address of block 1
         "Japanese": (0x299CE4 - 16 * 277, 0xAFCA1E60)}
TEXT_OFF, TEXT_LOW, TEXT_STANDARD, TEXT_HIGH = 103, 325, 176, 324
# Strings of direct printing that are replaced, as runs of strings that lie back to back. Some
# have no element of their own (code indexes them), so at worst printing's lists show these names.
RUNS = ((295, 309), (291, 293), (310, 310), (312, 313))
SLOT_CHARS = 8  # the plugin rewrites each slot's record with a name of this many characters
# menu value 1..8 -> text number, in filmlook's order (slot 1 first; its FL_TEXT_SLOT1 is 295);
# the image's names are the plugin's default slots
SLOTS = [(295, "PORTRA"), (296, "VELVIA"), (297, "TRI-X"), (298, "GOLD"), (299, "K64"),
         (300, "CL.NEG"), (301, "CINE800"), (302, "ACROS R")]
LABELS = {LOOK: (305, "FILM LOOK"), STRENGTH: (303, "FILM STRENGTH"), GRAIN: (304, "FILM GRAIN")}
# menu value 0 is 100%, as a new or reset setting is likely 0
PERCENT = dict(zip((306, 307, 308, 309, 291, 292, 293, 310, 312, 313),
                   (f"{n}%" for n in range(100, 0, -10))))

# the texts of each row's values, in value order
VALUES = {
    LOOK: [TEXT_OFF + 58] + [t + 58 for t, _ in SLOTS],
    STRENGTH: [t + 58 for t in PERCENT] + [TEXT_OFF + 58],
    GRAIN: [t + 58 for t in (TEXT_OFF, TEXT_LOW, TEXT_STANDARD, TEXT_HIGH)],
}
# element ids that point at the empty list, for the value elements
FREE = [1236, 1237, 1238, 1239, 1240, 1241, 538, 539, *range(3980, 3996)]


def apply(b0: bytearray, b1: bytearray) -> list[str]:
    """Add the rows to block 0 `b0` and the names to block 1 `b1` (both edited in place); returns
    a report of what changed."""
    report = []

    def rd(a, n):
        return bytes(b0[a - B:a - B + n])

    def u32(a):
        return struct.unpack_from("<I", b0, a - B)[0]

    def u16(a):
        return struct.unpack_from("<H", b0, a - B)[0]

    def words(a, n):
        return list(struct.unpack_from(f"<{n}I", b0, a - B))

    P = lambda *v: struct.pack(f"<{len(v)}I", *v)  # noqa: E731
    W = lambda *v: struct.pack(f"<{len(v)}H", *v)  # noqa: E731

    def element(e):
        return u32(ELEMENTS + 4 * e)

    def records(e):
        """Display list: 24-byte records, command 0 ends it."""
        out, a = [], element(e)
        while True:
            r = list(struct.unpack_from("<12H", b0, a - B + 24 * len(out)))
            out.append(r)
            if r[0] == 0:
                return out

    def list2000(a):
        out = [u32(a)]
        while out[-1] != 2000:
            out.append(u32(a + 4 * len(out)))
        return out

    # --- everything is planned first: (address, stock, new, what) and the new data
    assert rd(F0, F1 - F0) == b"\xff" * (F1 - F0)
    cursor, new, edits = F0, {}, []

    def put(name, data, align=4):
        nonlocal cursor
        cursor = (cursor + align - 1) // align * align
        new[name] = (cursor, data)
        cursor += len(data)
        return new[name][0]

    # --- texts
    def record(name, chars):
        """{u16 length, u16 style 1 (Latin), UTF-16, u16 0}, padded to chars characters."""
        assert len(name) <= chars
        return (struct.pack("<2H", len(name), 1) + name.encode("utf-16-le")).ljust(4 + 2 * chars, b"\0") + b"\0\0"

    def text_at(table, i):
        """String i: parts {u16 length, u16 style, UTF-16}, ended by a zero length."""
        at, ram = table
        o = struct.unpack_from("<I", b1, at + 16 * i)[0] - ram
        out = ""
        while n := struct.unpack_from("<H", b1, o)[0]:
            out += b1[o + 4:o + 4 + 2 * n].decode("utf-16-le")
            o += 4 + 2 * n
        return out

    ids = [i for first, last in RUNS for i in range(first, last + 1)]
    names = [(t, name) for t, name in LABELS.values()] + list(PERCENT.items())
    assert len(set(ids)) == len(ids) and {t for t, _ in names + SLOTS} <= set(ids)
    text_writes = []  # (offset in block 1, bytes)
    for lang, table in TEXTS.items():
        at, ram = table
        assert text_at(table, TEXT_OFF) == "OFF", lang
        assert text_at(table, LABELS[LOOK][0]).startswith('4"×8"'), lang

        def offset(i):
            return struct.unpack_from("<I", b1, at + 16 * i)[0] - ram

        spans, taken = [], set()
        for first, last in RUNS:
            where = [offset(i) for i in range(first, last + 2)]
            assert where == sorted(where), (lang, first)
            lo, hi = where[0], where[-1]
            # no other entry points into the run
            inside = [i for i in range(1, 720) if lo <= offset(i) < hi]
            assert inside == list(range(first, last + 1)), (lang, first, inside)
            spans.append([lo, hi, b""])

        pointers = {}
        for i, name in SLOTS:  # the first run, back to back, 22 B each: what the plugin expects
            pointers[i] = ram + spans[0][0] + len(spans[0][2])
            spans[0][2] += record(name, SLOT_CHARS)
        for i, name in [*names, (None, "-")]:  # each into the first run with room
            data = record(name, len(name))
            span = next(s for s in spans if len(s[2]) + len(data) <= s[1] - s[0])
            if i is None:  # the strings that are gone show "-"
                for gone in ids:
                    pointers.setdefault(gone, ram + span[0] + len(span[2]))
            else:
                pointers[i] = ram + span[0] + len(span[2])
                taken.add(i)
            span[2] += data
        for lo, hi, run in spans:
            text_writes.append((lo, run.ljust(hi - lo, b"\0")))
        text_writes += [(at + 16 * i, P(pointer)) for i, pointer in pointers.items()]
        used, room = sum(len(s[2]) for s in spans), sum(s[1] - s[0] for s in spans)
        report.append(f"{lang}: {used} of {room} B used for the names")

    # --- the rows of each screen's Shooting Menu 1
    for s in SCREENS:
        desc = DESCRIPTORS + 24 * (s - 1)
        n, template, states, p3, p4, _ = words(desc, 6)
        items, group = STOCK_ITEMS[s], u32(template)
        count, m = len(items), len(SETTINGS)
        g_items, g_count, g_flags = words(group + 4, 3)
        smap = u32(template + 40)
        assert n == STOCK_STATES[s] and g_count == count, s
        assert [u16(g_items + 2 * k) for k in range(count)] == items, s
        assert [u16(g_flags + 2 * k) for k in range(count)] == [1] * count, s
        assert words(smap + 4 * 5, count) == [0x10000 | (k + 1) << 8 for k in range(count)], s

        table = [words(states + 52 * i, 13) for i in range(n)]
        first_row, last_row = 5, 4 + count
        assert table[0][6] == first_row
        # the new states are this screen's own kind: it has a pop-up row with these handlers
        row_words = [H_ROW_MOVE, H_ROW_MOVE, H_OPEN, H_OPEN, H_BACK, 0x6D]
        list_words = [H_LIST_UP, H_LIST_DOWN, H_LIST_LEFT, 0, H_LIST_OK, H_LIST_LEFT, 0x6D]
        assert any([t[k] for k in (1, 3, 7, 9, 11, 12)] == row_words
                   and [table[t[6]][k] for k in (1, 3, 5, 7, 9, 11, 12)] == list_words
                   for t in table if t[7] == H_OPEN), s
        assert (table[first_row][0], table[last_row][2]) == (last_row, first_row), s
        new_rows = [n + 2 * k for k in range(m)]
        table[last_row][2] = new_rows[0]
        table[first_row][0] = new_rows[-1]
        for k, row in enumerate(new_rows):
            lst = row + 1
            up = new_rows[k - 1] if k else last_row
            down = new_rows[k + 1] if k + 1 < m else first_row
            table.append([up, H_ROW_MOVE, down, H_ROW_MOVE, 0, 0, lst, H_OPEN, lst, H_OPEN, 0xFFFF, H_BACK, 0x6D])
            own = 0x200000 | lst
            table.append([own, H_LIST_UP, own, H_LIST_DOWN, row, H_LIST_LEFT, 0xFFFF, 0, row, H_LIST_OK,
                          row, H_LIST_LEFT, 0x6D])
        n_states = len(table)

        row_map = [w for k in range(m) for w in (0x10000 | (count + k + 1) << 8, 0x10000 | (count + k + 1) << 8 | 1)]
        rows_p3, rows_p4 = list2000(p3), list2000(p4)
        a_states = put(f"states{s}", b"".join(P(*state) for state in table))
        a_map = put(f"statemap{s}", rd(smap, 4 * n) + P(*row_map))
        a_p3 = put(f"p3_{s}", P(*rows_p3[:-1], *(row << 16 | i for row, i in zip(new_rows, SETTINGS)), 2000))
        a_p4 = put(f"p4_{s}", P(*rows_p4[:-1], *((row + 1) << 16 | i for row, i in zip(new_rows, SETTINGS)), 2000))
        a_items = put(f"items{s}", rd(g_items, 2 * count) + W(*SETTINGS), 2)
        a_flags = put(f"flags{s}", rd(g_flags, 2 * count) + W(*[1] * m), 2)
        edits += [
            (desc, P(n), P(n_states), f"screen {s}: {n} -> {n_states} states"),
            (desc + 8, P(states), P(a_states), f"screen {s}: state table"),
            (desc + 12, P(p3), P(a_p3), f"screen {s}: row state -> setting"),
            (desc + 16, P(p4), P(a_p4), f"screen {s}: list state -> setting"),
            (template + 40, P(smap), P(a_map), f"screen {s}: state map"),
            (group + 4, P(g_items, count, g_flags), P(a_items, count + m, a_flags),
             f"screen {s}: Shooting Menu 1, {count} -> {count + m} rows"),
        ]

    # --- the rows' own elements: value list, value elements, pop-up, label
    e592 = rd(element(592), 48)
    assert records(592)[0][:5] == [8, 45, 220, 16, TEXT_OFF + 58] and len(records(592)) == 2
    assert all(element(e) == EMPTY for e in FREE)
    free = list(FREE)

    def value_element(setting, value, text):
        e = free.pop(0)
        a = put(f"value{e}", e592[:8] + W(text) + e592[10:])
        edits.append((ELEMENTS + 4 * e, P(EMPTY), P(a), f"free element {e}: setting {setting} value {value}"))
        return e

    # the paged form of element 807 (AF AREA, 11 entries, 5 a page): frame, title, two sets of
    # cursor records, the texts, and the page arrows (element 52)
    template = records(807)
    assert [r[0] for r in template] == [21, 3, *[8] * 33, 21, 0]
    assert template[0][:2] == [21, 62] and template[35][:2] == [21, 52]
    for k in range(11):
        a, b, t = template[2 + k], template[13 + k], template[24 + k]
        assert a[:7] == b[:7] == [8, 43, 150, 38 + 32 * (k % 5), k, 2, 5], k
        assert t[:4] == [8, 45, 216, 54 + 32 * (k % 5)] and t[5:8] == [5, k, 2], k

    def with_words(r, changes):
        r = list(r)
        for k, v in changes.items():
            r[k] = v
        return r

    for setting in SETTINGS:
        values = VALUES[setting]
        count = len(values)
        assert count <= 11  # the two sets of the template
        row, value_list, shown_by = OWN[setting]
        row_records = records(row)
        assert row_records[0][:5] == [8, 43, 0, 0, setting], setting
        assert row_records[1][:5] == [8, 45, 6, 16, 749], setting  # a blank label
        assert row_records[2][:2] == [8, 49], setting
        popup = row_records[2][5]
        label = LABELS[setting][0] + 58

        assert u32(value_list) == 0x800000 | setting and u16(value_list + 12) == 2, setting
        old_values = u32(value_list + 4)
        assert rd(old_values, 2) == b"\0\1", setting
        assert (u32(shown_by), u32(shown_by + 8)) == (setting, 2), setting

        a_values = put(f"values_{setting}", bytes(range(count)))
        shown = [value_element(setting, v, text) for v, text in enumerate(values)]
        a_op52 = put(f"op52_{setting}",
                     b"".join(struct.pack("<HHIHH", 1, 0, v, e, 0) for v, e in enumerate(shown)))

        pop = [template[0], with_words(template[1], {1: label})]
        for first in (2, 13):
            pop += [with_words(template[first], {3: 38 + 32 * (k % 5), 4: k}) for k in range(count)]
        pop += [with_words(template[24], {3: 54 + 32 * (k % 5), 4: text, 6: k}) for k, text in enumerate(values)]
        pop += [template[35], [0] * 12]
        a_popup = put(f"popup_{setting}", b"".join(W(*r) for r in pop))
        edits += [
            (value_list + 4, P(old_values), P(a_values), f"setting {setting}: values 0..{count - 1}"),
            (value_list + 12, W(2), W(count), f"setting {setting}: value count"),
            (shown_by + 4, P(u32(shown_by + 4), 2), P(a_op52, count), f"setting {setting}: value -> element"),
            (ELEMENTS + 4 * popup, P(element(popup)), P(a_popup), f"setting {setting}: pop-up {popup}"),
            (element(row) + 24 + 8, W(749), W(label), f"setting {setting}: row label"),
        ]
    for table_at in DEFAULTS:
        for setting, value in STOCK_DEFAULTS.items():
            assert words(table_at + 4 * setting, 1) == [value], (hex(table_at), setting)
        edits.append((table_at + 4 * GRAIN, W(1), W(0), f"setting {GRAIN}: default 1 -> 0"))
    assert cursor <= F1, f"menu data is {cursor - F0} B, the room is {F1 - F0}"

    for a, old, repl, what in edits:
        assert len(old) == len(repl) and rd(a, len(old)) == old, (hex(a), what)
    for o, data in text_writes:
        b1[o:o + len(data)] = data
    for a, old, repl, what in edits:
        b0[a - B:a - B + len(repl)] = repl
    for a, data in new.values():
        b0[a - B:a - B + len(data)] = data

    for name, (a, data) in new.items():
        report.append(f"  {name:10} {a:08X} {len(data):5} B")
    for a, old, repl, what in edits:
        report.append(f"  {a:08X} {old.hex()} -> {repl.hex()}  {what}")
    report.append(f"menu data {cursor - F0} of {F1 - F0} B at {F0:08X}")
    return report

