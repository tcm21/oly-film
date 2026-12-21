"""Plugins built end to end (compile, link, pack): the film-look plugin, and one that only uses the
log and cfg libraries.

Derived from fovea `tests/test_plugin_build.py` (MIT, Josef Gajdusek; see NOTICE.md)."""

import struct

from conftest import ROOT, TOOLCHAIN, needs_toolchain

from olyfw import plugin


def header(image: bytes) -> tuple:
    """(load, size, entry) of a FILMFX.BIN, its magic and word sum checked."""
    magic, load, size, entry, checksum, _ = struct.unpack_from("<5I8s", image)
    assert (magic, size) == (plugin.MAGIC, len(image))
    assert checksum == plugin.word_sum(image[plugin.HEADER_SIZE:])
    return load, size, entry


@needs_toolchain
def test_filmlook_builds(tmp_path):
    image = plugin.build(ROOT / "plugin" / "filmlook", tmp_path, TOOLCHAIN).read_bytes()
    load, _, entry = header(image)
    assert (load, entry) == (plugin.target().load, plugin.HEADER_SIZE)
    assert b"C:\\FILMFX.LOG" in image


@needs_toolchain
def test_keyprobe_builds(tmp_path):
    header(plugin.build(ROOT / "plugin" / "keyprobe", tmp_path, TOOLCHAIN).read_bytes())


@needs_toolchain
def test_log_and_cfg_link(tmp_path):
    (tmp_path / "plugin.toml").write_text("hooks = []\n")
    (tmp_path / "main.c").write_text(
        '#include "cfg.h"\n#include "log.h"\n'
        'OLY_CFG_BOOL(opt, "opt", 0);\n'
        "void plugin_main(uint32_t b, uint32_t s)\n"
        "{ oly_log_start(); oly_cfg_init();\n"
        '  oly_log("%u", opt); oly_log_flush(); }\n'
    )
    header(plugin.build(tmp_path, tmp_path / "out", TOOLCHAIN).read_bytes())
    symbols = (tmp_path / "out" / "plugin.map").read_text()
    for name in ("flog_flusher_task", "oly_cfg_init", "oly_card_io_allowed"):
        assert f" {name}\n" in symbols
