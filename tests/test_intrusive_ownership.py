"""Lifetime regressions for ObjCryst's shared native/Python counter.

These tests exercise production crystallography classes, not the
standalone counter fixture in the C++ repository.
"""

import gc
import sys
import weakref

import numpy as np
import pytest
from testutils import makeCrystal, makeScatterer

from pyobjcryst._pyobjcryst import TextureEllipsoid
from pyobjcryst.crystal import Crystal
from pyobjcryst.diffractiondatasinglecrystal import (
    DiffractionDataSingleCrystal,
    gDiffractionDataSingleCrystalRegistry,
)
from pyobjcryst.powderpattern import PowderPattern, TextureMarchDollase
from pyobjcryst.radiation import Radiation


@pytest.mark.parametrize("kind", ["powder", "single"])
def test_radiation_shared_count(kind):
    if kind == "powder":
        owner = PowderPattern()
        parent_weakref = weakref.ref(owner)
    else:
        count_before = gDiffractionDataSingleCrystalRegistry.GetNb()
        owner = DiffractionDataSingleCrystal(Crystal(3.52, 3.52, 3.52, "225"))

    registry = owner.GetSubObjRegistry()
    # Wrap via the base registry first, then via the typed getter. Both
    # must return exactly the same Python wrapper, not two owning aliases.
    rad = next(obj for obj in registry if isinstance(obj, Radiation))
    assert rad is owner.GetRadiation()
    assert any(obj is rad for obj in registry[:])
    del registry
    rad.SetWavelength(1.37)
    assert owner.GetRadiation().GetWavelength() == pytest.approx(1.37)

    refcount_before = sys.getrefcount(rad)
    w = weakref.ref(rad)
    del owner
    gc.collect()
    if kind == "powder":
        assert parent_weakref() is None
    else:
        assert gDiffractionDataSingleCrystalRegistry.GetNb() == count_before
    # Exactly one reference was the C++ owner's intrusive reference.
    assert sys.getrefcount(rad) == refcount_before - 1
    assert rad.GetWavelength() == pytest.approx(1.37)
    rad.SetWavelength(1.55)
    assert rad.GetWavelength() == pytest.approx(1.55)
    del rad
    gc.collect()
    assert w() is None


def test_cpp_owned_radiation_preserves_wrapper_identity():
    pattern = PowderPattern()
    rad = pattern.GetRadiation()
    w = weakref.ref(rad)
    del rad
    gc.collect()
    # C++ alone keeps both its object and the associated wrapper live.
    assert pattern.GetRadiation() is w()
    del pattern
    gc.collect()
    assert w() is None


def test_python_constructed_radiation_uses_wrapper_counter():
    rad = Radiation()
    w = weakref.ref(rad)
    rad.SetWavelength(1.4)
    assert rad.GetWavelength() == pytest.approx(1.4)
    del rad
    gc.collect()
    assert w() is None


def test_texture_registry_adjusts_pointer_and_detached_lifetime():
    pattern = PowderPattern()
    crystal = makeCrystal(*makeScatterer())
    pattern.SetWavelength(1.54)
    x = np.deg2rad(np.linspace(5, 120, 1001))
    pattern.SetPowderPatternX(x)
    pattern.SetPowderPatternObs(np.ones_like(x))
    d = pattern.AddPowderPatternDiffraction(crystal)
    registry = d.GetSubObjRegistry()
    texture = next(
        obj for obj in registry if isinstance(obj, TextureMarchDollase)
    )
    ellipsoid = next(
        obj for obj in registry if isinstance(obj, TextureEllipsoid)
    )
    assert texture is d.GetTextureMarchDollase()
    i = next(i for i, obj in enumerate(registry) if obj is texture)
    assert registry[i] is texture
    assert registry.GetObj(i) is texture
    assert registry.GetObj(texture.GetName()) is texture
    assert any(obj is texture for obj in registry[:])
    assert any(obj is ellipsoid for obj in registry[:])
    texture.AddPhase(1.0, 0.5, 0, 0, 1)
    assert texture.GetNbPhase() == 1
    assert ellipsoid.GetClassName() == "TextureEllipsoid"
    del registry, d

    wt = weakref.ref(texture)
    we = weakref.ref(ellipsoid)
    parent = weakref.ref(pattern)
    before = sys.getrefcount(texture)
    del pattern
    gc.collect()
    assert parent() is None
    assert sys.getrefcount(texture) == before - 1
    assert texture.GetNbPhase() == 1
    assert texture.GetMarchCoeff(0) == pytest.approx(0.5)
    # Detached corrections retain their independent parameter data.
    texture.SetPhasePar(0, 1.0, 0.8, 0, 0, 1)
    assert texture.GetMarchCoeff(0) == pytest.approx(0.8)
    assert ellipsoid.GetClassName() == "TextureEllipsoid"
    del texture, ellipsoid
    gc.collect()
    assert wt() is None
    assert we() is None
