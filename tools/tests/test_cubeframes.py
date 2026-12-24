import os
import sys

import numpy as np
import pytest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import cubeframes as cf  # noqa: E402


def test_roundtrip(tmp_path):
    frames = np.random.randint(0, 256, size=(4, 10, 10, 10, 3), dtype=np.uint8)
    p = tmp_path / "a.cube"
    cf.write_cube(str(p), frames, frame_ms=40, loop=False)
    back, ms, loop = cf.read_cube(str(p))
    assert ms == 40 and loop is False
    assert np.array_equal(back, frames)


def test_layout(tmp_path):
    frames = np.zeros((1, 10, 10, 10, 3), dtype=np.uint8)
    frames[0, 1, 2, 3] = (11, 22, 33)  # indexé [z, y, x]
    p = tmp_path / "b.cube"
    cf.write_cube(str(p), frames, frame_ms=100)
    data = p.read_bytes()
    assert data[:4] == b"CUBE" and data[4] == 1 and data[5] == 1
    off = 16 + (3 + 20 + 100) * 3
    assert data[off:off + 3] == bytes([11, 22, 33])
    assert len(data) == 16 + 3000


def test_rejects_bad_shape(tmp_path):
    with pytest.raises(ValueError):
        cf.write_cube(str(tmp_path / "c.cube"), np.zeros((2, 10, 10, 3)), frame_ms=100)


def test_read_rejects_truncated(tmp_path):
    p = tmp_path / "d.cube"
    cf.write_cube(str(p), np.zeros((2, 10, 10, 10, 3), dtype=np.uint8), frame_ms=100)
    p.write_bytes(p.read_bytes()[:-10])
    with pytest.raises(ValueError):
        cf.read_cube(str(p))


def test_demo_is_valid(tmp_path):
    p = tmp_path / "demo.cube"
    cf.main(["demo", str(p)])
    frames, ms, loop = cf.read_cube(str(p))
    assert frames.shape == (120, 10, 10, 10, 3) and loop
    assert frames.max() > 0


def test_from_function(tmp_path):
    frames = cf.from_function(lambda x, y, z, t: (x * 25, 0, 0), n_frames=3, frame_ms=50)
    assert frames.shape == (3, 10, 10, 10, 3)
    assert tuple(frames[0, 0, 0, 4]) == (100, 0, 0)


def test_upload_target_dir():
    assert cf.target_dir("a.cube") == "frames"
    assert cf.target_dir("b.lua") == "scripts"
    assert cf.target_dir("index.html") == "www"
