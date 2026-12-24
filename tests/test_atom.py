#!/usr/bin/env python
"""Lifetime tests for Atom and its ScatteringPower (see issue #123).

An Atom keeps its ScatteringPower alive with a C++ reference, which is
also keeps the Python object.
"""

import gc
import os
import subprocess
import sys
import textwrap
import weakref

import pytest

from pyobjcryst.atom import Atom
from pyobjcryst.scatteringpower import ScatteringPowerAtom


def test_constructor_keeps_scattering_power_alive():
    sp = ScatteringPowerAtom("Ni", "Ni")
    ref = weakref.ref(sp)
    atom = Atom(0, 0, 0, "Ni", sp)
    del sp
    gc.collect()
    assert atom.GetScatteringPower() is ref()
    del atom
    assert ref() is None


def test_init_keeps_scattering_power_alive():
    sp1 = ScatteringPowerAtom("Ni", "Ni")
    sp2 = ScatteringPowerAtom("O", "O")
    refs = [weakref.ref(sp1), weakref.ref(sp2)]
    atom = Atom(0, 0, 0, "Ni", sp1)
    atom.Init(0.1, 0.2, 0.3, "O", sp2)
    del sp1, sp2
    gc.collect()
    assert refs[0]() is None
    assert atom.GetScatteringPower() is refs[1]()
    assert atom.GetScatteringPower().GetSymbol() == "O"


def test_copy_constructor_keeps_scattering_power_alive():
    sp = ScatteringPowerAtom("Ni", "Ni")
    ref = weakref.ref(sp)
    atom = Atom(0, 0, 0, "Ni", sp)
    copy = Atom(atom)
    del atom, sp
    gc.collect()
    assert copy.GetScatteringPower() is ref()
    assert copy.GetScatteringPower().GetSymbol() == "Ni"


@pytest.mark.parametrize(
    "script",
    [
        # Atom constructed from a temporary ScatteringPower.
        """
        atom = Atom(0, 0, 0, "Ni", ScatteringPowerAtom("Ni", "Ni"))
        gc.collect()
        assert atom.GetScatteringPower().GetSymbol() == "Ni"
        del atom
        """,
        # Atom re-initialized with a temporary ScatteringPower.
        """
        atom = Atom(0, 0, 0, "Ni", ScatteringPowerAtom("Ni", "Ni"))
        atom.Init(0, 0, 0, "O", ScatteringPowerAtom("O", "O"))
        gc.collect()
        assert atom.GetScatteringPower().GetSymbol() == "O"
        del atom
        """,
        # Copy outliving both the original Atom and the ScatteringPower.
        """
        sp = ScatteringPowerAtom("Ni", "Ni")
        atom = Atom(0, 0, 0, "Ni", sp)
        copy = Atom(atom)
        del sp, atom
        gc.collect()
        assert copy.GetScatteringPower().GetSymbol() == "Ni"
        del copy
        """,
        # Dummy atom (no ScatteringPower) must still work.
        """
        atom = Atom(0, 0, 0, "dummy", None)
        assert atom.IsDummy()
        assert atom.GetScatteringPower() is None
        atom.Init(0, 0, 0, "dummy2", None)
        assert atom.IsDummy()
        del atom
        """,
    ],
)
def test_scattering_power_outlived_by_atom(script):
    # Run in a subprocess so that a use-after-free crash is reported as a
    # test failure rather than killing pytest. Freed memory is scribbled
    # (macOS / glibc) to make such a crash deterministic.
    code = (
        "import gc\n"
        "from pyobjcryst.atom import Atom\n"
        "from pyobjcryst.scatteringpower import ScatteringPowerAtom\n"
        + textwrap.dedent(script)
        + "gc.collect()\n"
    )
    env = dict(os.environ, MallocScribble="1", MALLOC_PERTURB_="85")
    result = subprocess.run(
        [sys.executable, "-c", code], capture_output=True, text=True, env=env
    )
    assert result.returncode == 0, result.stderr
