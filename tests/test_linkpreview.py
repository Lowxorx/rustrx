# SPDX-License-Identifier: GPL-3.0-or-later
"""qml/linkpreview.js, which link of a message gets the preview card, run
under node (skipped without it). Each case names the bug it catches."""

import json
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
NODE = shutil.which("node")
needs_node = pytest.mark.skipif(not NODE, reason="node not installed")


def first_link(html):
    src = (ROOT / "qml/linkpreview.js").read_text(encoding="utf-8").replace(".pragma library", "")
    script = src + "\nprocess.stdout.write(JSON.stringify(firstLink(%s)))" % json.dumps(html)
    out = subprocess.run([NODE, "-e", script], capture_output=True, text=True, check=True)
    return json.loads(out.stdout)


@needs_node
@pytest.mark.parametrize("html, link", [
    # the first web link
    ('see <a href="https://a.example/x">a</a> and <a href="https://b.example">b</a>', "https://a.example/x"),
    # a mention or room link first: the next one (planted-bug: no matrix.to
    # check, and every mention asks the server for a preview)
    ('<a href="https://matrix.to/#/@a:b.org">A</a> <a href="http://c.example/">c</a>', "http://c.example/"),
    ('<a href="https://matrix.to/#/!r:b.org">room</a>', ""),
    # the address as it was sent (planted-bug: "&amp;" left in, another page)
    ('<a href="https://a.example/?x=1&amp;y=2">l</a>', "https://a.example/?x=1&y=2"),
    # no web link: a spoiler, mail, a place, a file
    ('<a href="rustrx:spoiler">███</a>', ""),
    ('<a href="mailto:a@b.example">m</a> <a href="geo:1,2">g</a>', ""),
    ('<a href="file:///etc/passwd">f</a>', ""),
    # a scheme without a host
    ('<a href="https://">x</a>', ""),
    ("plain text https://not.a.link.example", ""),
    ("", ""),
])
def test_first_link(html, link):
    assert first_link(html) == link
