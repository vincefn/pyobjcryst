"""Lifetime tests of the objects shared by C++ and Python.

An object has a single reference counter for both languages: it must
live as long as either side uses it, have only one Python wrapper, and
be released without the help of the garbage collector.
"""

import gc
import gzip
import io
import os
import re
import subprocess
import sys
import textwrap
import weakref

import numpy as np
import pytest
from testutils import makeC60, makeMnO6

from pyobjcryst import ObjCrystException
from pyobjcryst._pyobjcryst import _RefinablePar
from pyobjcryst.atom import Atom
from pyobjcryst.crystal import Crystal, create_crystal_from_cif
from pyobjcryst.diffractiondatasinglecrystal import (
    DiffractionDataSingleCrystal,
    create_singlecrystaldata_from_cif,
)
from pyobjcryst.globaloptim import MonteCarlo
from pyobjcryst.globals import (
    gCrystalRegistry,
    gDiffractionDataSingleCrystalRegistry,
    gOptimizationObjRegistry,
    gPowderPatternRegistry,
    gRefinableObjRegistry,
    gScattererRegistry,
)
from pyobjcryst.io import (
    xml_cryst_file_load_all_object,
    xml_cryst_file_save_global,
)
from pyobjcryst.lsq import LSQ
from pyobjcryst.molecule import (
    ImportFenskeHallZMatrix,
    Molecule,
    StretchModeBondLength,
    StretchModeTorsion,
)
from pyobjcryst.powderpattern import (
    PowderPattern,
    create_powderpattern_from_cif,
)
from pyobjcryst.refinableobj import RefinableObj
from pyobjcryst.scatteringpower import (
    ScatteringPowerAtom,
    gScatteringPowerRegistry,
)
from pyobjcryst.zscatterer import ZScatterer

CIF = "tests/testdata/paracetamol.cif"


@pytest.fixture
def no_gc():
    """Disable the garbage collector: only counters release objects."""
    gc.collect()
    gc.disable()
    yield
    gc.enable()


def make_crystal():
    crystal = Crystal(5, 6, 7, "P1")
    power = ScatteringPowerAtom("C", "C")
    crystal.AddScatteringPower(power)
    crystal.AddScatterer(Atom(0.1, 0.2, 0.3, "C1", power))
    return crystal


def make_molecule():
    """Crystal with a molecule of 5 atoms, all bonded in a chain."""
    crystal = Crystal(20, 20, 20, "P1")
    power = ScatteringPowerAtom("C", "C")
    crystal.AddScatteringPower(power)
    mol = Molecule(crystal, "chain")
    crystal.AddScatterer(mol)
    atoms = [
        mol.AddAtom(1.2 * i, 0.5 * (i % 2), 0.1 * i, power, f"C{i}")
        for i in range(5)
    ]
    for a, b in zip(atoms[:-1], atoms[1:]):
        mol.AddBond(a, b, 1.5, 0.01, 0.02)
    mol.AddBondAngle(*atoms[:3], 1.9, 0.01, 0.02)
    mol.AddDihedralAngle(*atoms[:4], 1.0, 0.01, 0.02)
    mol.AddRigidGroup(atoms[2:])
    return crystal, mol


def make_pattern(crystal):
    pattern = PowderPattern()
    x = np.deg2rad(np.linspace(5, 60, 501))
    pattern.SetPowderPatternX(x)
    pattern.SetPowderPatternObs(np.ones_like(x))
    pattern.SetWavelength(1.54)
    background = pattern.AddPowderPatternBackground()
    background.SetInterpPoints(np.deg2rad([5.0, 30.0, 60.0]), np.ones(3))
    return pattern, background, pattern.AddPowderPatternDiffraction(crystal)


# --- One wrapper for each object


def test_same_wrapper_from_all_accessors():
    crystal = make_crystal()
    atom = crystal.GetScatt("C1")
    power = crystal.GetScatteringPower("C")
    assert crystal.GetScatt(0) is atom
    assert crystal.GetScatterer("C1") is atom
    assert crystal.GetScattererRegistry()[0] is atom
    assert crystal.GetScattererRegistry().GetObj("C1") is atom
    assert crystal.GetSubObjRegistry().GetObj("C1") is atom
    assert atom.GetCrystal() is crystal
    assert atom.GetScatteringPower() is power
    assert crystal.GetScatteringPowerRegistry()[0] is power
    assert crystal.GetScatteringComponentList()[0].mpScattPow is power
    assert crystal.GetPar("a") is crystal.GetPar("a")
    assert crystal in list(gCrystalRegistry)
    assert atom in list(gScattererRegistry)
    assert power in list(gScatteringPowerRegistry)
    assert crystal in list(gRefinableObjRegistry)


def test_same_wrapper_from_molecule():
    crystal, mol = make_molecule()
    atom = mol.GetAtom("C0")
    bond = mol.GetBond(0)
    assert crystal.GetScatterer("chain") is mol
    assert mol.GetCrystal() is crystal
    assert mol.GetAtom(0) is mol[0] is mol.FindAtom("C0") is atom
    assert mol.GetAtomList()[0] is atom
    assert atom.GetMolecule() is bond.GetMolecule() is mol
    assert bond.GetAtom1() is bond[0] is atom
    assert mol.GetBondList()[0] is bond
    assert mol.FindBond(atom, mol[1]) is bond
    assert mol.GetBondAngle(0).GetAtom1() is atom
    assert mol.GetDihedralAngle(0).GetAtom1() is atom
    assert atom in mol.GetConnectivityTable()


def test_same_wrapper_from_powder_pattern():
    crystal = make_crystal()
    pattern, background, diffraction = make_pattern(crystal)
    assert pattern.GetPowderPatternComponent(0) is background
    assert pattern.GetPowderPatternComponent(1) is diffraction
    assert background.GetParentPowderPattern() is pattern
    assert diffraction.GetParentPowderPattern() is pattern
    assert diffraction.GetCrystal() is crystal
    assert diffraction.GetProfile() is diffraction.GetProfile()
    assert diffraction in list(pattern.GetSubObjRegistry())
    assert pattern in list(gPowderPatternRegistry)


def test_python_subclass_and_attributes_survive_in_cpp(no_gc):
    class MyPower(ScatteringPowerAtom):
        def describe(self):
            return "mine " + self.tag

    crystal = Crystal(5, 6, 7, "P1")
    power = MyPower("C", "C")
    power.tag = "tagged"
    crystal.AddScatteringPower(power)
    del power
    power = crystal.GetScatteringPower("C")
    assert type(power) is MyPower
    assert power.describe() == "mine tagged"


# --- Everything is released, without the garbage collector


def test_crystal_released_by_counter(no_gc):
    crystal = make_crystal()
    atom = crystal.GetScatt("C1")
    refs = [
        weakref.ref(o)
        for o in (
            crystal,
            atom,
            atom.GetScatteringPower(),
            crystal.GetPar("a"),
        )
    ]
    list(crystal.GetScattererRegistry())
    list(crystal.GetSubObjRegistry())
    del crystal, atom
    assert [r() for r in refs] == [None] * len(refs)


@pytest.mark.parametrize("keep", ["crystal", "mol"])
def test_molecule_released_by_counter(no_gc, keep):
    crystal, mol = make_molecule()
    refs = [weakref.ref(o) for o in (crystal, mol)]
    refs += [weakref.ref(o) for o in mol.GetAtomList()]
    refs += [weakref.ref(o) for o in mol.GetBondList()]
    refs += [weakref.ref(mol.GetBondAngle(0))]
    refs += [weakref.ref(mol.GetDihedralAngle(0))]
    refs += [weakref.ref(mol.GetRigidGroupList()[0])]
    if keep == "crystal":
        del mol
        assert all(r() is not None for r in refs)
        del crystal
    else:
        del crystal
        assert refs[0]() is None
        assert all(r() is not None for r in refs[1:])
        del mol
    assert [r() for r in refs] == [None] * len(refs)


def test_molecules_of_helpers_released(no_gc):
    for make in (makeC60, makeMnO6):
        crystal = make()
        refs = [weakref.ref(crystal), weakref.ref(crystal.GetScatt(0))]
        del crystal
        assert [r() for r in refs] == [None, None]


def test_powder_pattern_released_by_counter(no_gc):
    crystal = make_crystal()
    pattern, background, diffraction = make_pattern(crystal)
    pattern.GetPowderPatternCalc()
    refs = [
        weakref.ref(o)
        for o in (
            pattern,
            background,
            diffraction,
            diffraction.GetProfile(),
            pattern.GetRadiation(),
        )
    ]
    crystal_ref = weakref.ref(crystal)
    del pattern, background, diffraction
    assert [r() for r in refs] == [None] * len(refs)
    assert crystal_ref() is crystal
    del crystal
    assert crystal_ref() is None


def test_optimizers_release_their_objects(no_gc):
    crystal = make_crystal()
    ref = weakref.ref(crystal)
    mc = MonteCarlo()
    mc.AddRefinableObj(crystal)
    lsq = LSQ()
    lsq.SetRefinedObj(crystal)
    lsq.PrepareRefParList()
    del crystal
    assert ref() is not None
    assert mc.GetFullRefinableObj().GetNbPar() > 0
    del mc
    assert ref() is not None
    assert lsq.GetCompiledRefinedObj().GetNbPar() > 0
    del lsq
    gc.collect()
    assert ref() is None


class SingleCrystalData(DiffractionDataSingleCrystal):
    """A Python subclass, which accepts new attributes."""


def refine_with_lsq(obj):
    lsq = LSQ()
    lsq.SetRefinedObj(obj, 0, True, True)
    lsq.PrepareRefParList(True)
    obj.compiled = lsq.GetCompiledRefinedObj()
    return lsq


def refine_with_mc(obj):
    mc = MonteCarlo()
    mc.AddRefinableObj(obj)
    return mc


def refine_with_mc_lsq(obj):
    mc = refine_with_mc(obj)
    mc.InitLSQ()
    return mc


@pytest.mark.parametrize(
    "refine", [refine_with_lsq, refine_with_mc, refine_with_mc_lsq]
)
@pytest.mark.parametrize("kind", ["crystal", "pattern", "single crystal"])
def test_optimizer_as_attribute(refine, kind):
    """The garbage collector frees an object which has its optimizer."""
    gc.collect()
    count = gRefinableObjRegistry.GetNb()
    obj = crystal = make_crystal()
    if kind == "pattern":
        obj = make_pattern(crystal)[0]
    elif kind == "single crystal":
        obj = SingleCrystalData(crystal)
    obj.optimizer = refine(obj)
    ref = weakref.ref(obj)
    # Used by python, then only by its own optimizer
    gc.collect()
    assert ref() is obj and obj.optimizer is not None
    del obj, crystal
    gc.collect()
    assert ref() is None
    assert gRefinableObjRegistry.GetNb() == count


def test_optimizer_references_reported_once():
    """More references than the real ones could free a used object."""
    pattern = make_pattern(make_crystal())[0]
    mc = refine_with_mc(pattern)
    assert gc.get_referents(mc).count(pattern) == 1
    mc.InitLSQ()
    assert gc.get_referents(mc).count(pattern) == 2
    assert gc.get_referents(mc.GetLSQObj()).count(pattern) == 0
    lsq = refine_with_lsq(pattern)
    assert gc.get_referents(lsq).count(pattern) == 1
    assert gc.get_referents(LSQ()).count(pattern) == 0


def test_garbage_collector_keeps_used_objects():
    crystal = make_crystal()
    lsq = refine_with_lsq(make_pattern(crystal)[0])
    mc = refine_with_mc_lsq(make_pattern(crystal)[0])
    mc.itself = mc
    mc_lsq = mc.GetLSQObj()
    del mc
    # The patterns are only used by the optimizers
    for i in range(3):
        gc.collect()
    for optimizer in (lsq, mc_lsq):
        optimizer.PrepareRefParList(True)
        assert optimizer.GetCompiledRefinedObj().GetNbPar() > 0
        assert optimizer.ChiSquare() >= 0
    del lsq, optimizer, mc_lsq
    gc.collect()
    assert crystal.GetScatt("C1").X == pytest.approx(0.1)


def test_parameters_of_compiled_list():
    # The compiled list contains C++ proxies, a class without a binding
    crystal = make_crystal()
    pattern = make_pattern(crystal)[0]
    lsq = LSQ()
    lsq.SetRefinedObj(pattern, 0, True, True)
    lsq.PrepareRefParList()
    mc = MonteCarlo()
    mc.AddRefinableObj(pattern)
    for obj in (lsq.GetCompiledRefinedObj(), mc.GetFullRefinableObj()):
        assert obj.GetNbPar() > 0
        for i in range(obj.GetNbPar()):
            par = obj.GetPar(i)
            assert isinstance(par, _RefinablePar)
            assert obj.GetPar(i) is par
            assert par.IsLimited() in (True, False)


def test_cif_crystal_released(no_gc):
    count = gCrystalRegistry.GetNb()
    crystal = create_crystal_from_cif(CIF)
    assert gCrystalRegistry.GetNb() == count + 1
    refs = [weakref.ref(crystal)]
    refs += [weakref.ref(a) for a in crystal.GetScattererRegistry()]
    del crystal
    assert [r() for r in refs] == [None] * len(refs)
    assert gCrystalRegistry.GetNb() == count


# --- Retained objects stay valid


def test_children_outlive_their_parents(no_gc):
    crystal, mol = make_molecule()
    atom = mol.GetAtom("C0")
    bond = mol.GetBond(0)
    par = mol.GetPar(0)
    del crystal
    with pytest.raises(ObjCrystException):
        mol.GetCrystal()
    del mol
    assert atom.GetName() == "C0"
    assert atom.X == pytest.approx(0)
    assert atom.GetScatteringPower().GetSymbol() == "C"
    assert bond.GetAtom1() is atom
    assert bond.GetAtom2().GetName() == "C1"
    with pytest.raises(ObjCrystException):
        atom.GetMolecule()
    with pytest.raises(ObjCrystException):
        par.GetValue()


def test_components_outlive_powder_pattern(no_gc):
    crystal = make_crystal()
    pattern, background, diffraction = make_pattern(crystal)
    ref = weakref.ref(crystal)
    del pattern, crystal
    assert background.GetClassName() == "PowderPatternBackground"
    with pytest.raises(ObjCrystException):
        background.GetParentPowderPattern()
    with pytest.raises(ObjCrystException):
        diffraction.GetParentPowderPattern()
    # The diffraction phase keeps its crystal
    assert diffraction.GetCrystal() is ref()
    assert diffraction.GetCrystal().GetNbScatterer() == 1


@pytest.mark.parametrize("computed", [False, True])
def test_components_without_powder_pattern(no_gc, computed):
    # Whatever needs the deleted pattern raises, even if already computed
    pattern, background, diffraction = make_pattern(make_crystal())
    if computed:
        pattern.Prepare()
        assert diffraction.GetPowderPatternCalc().sum() > 0
        assert background.GetPowderPatternCalc().sum() > 0
    del pattern
    lsq = LSQ()
    lsq.SetRefinedObj(diffraction, 0, True, True)
    for function in (
        diffraction.GetPowderPatternCalc,
        diffraction.GetFhklCalcSq,
        diffraction.GetTheta,
        diffraction.GetWavelength,
        diffraction.GetRadiation,
        lambda: diffraction.GetReflProfile(0),
        lambda: diffraction.SetExtractionMode(True, True),
        lambda: diffraction.ExtractLeBail(1),
        lambda: lsq.Refine(1, True, True),
        background.GetPowderPatternCalc,
        background.OptimizeBayesianBackground,
    ):
        with pytest.raises(ObjCrystException, match="which was deleted"):
            function()
    # The data of the components themselves are still available
    assert diffraction.GetProfile() is diffraction.GetProfile()
    assert diffraction.GetNbPar() > 0
    assert list(background.GetInterpPointsY()) == [1, 1, 1]


def test_refined_powder_pattern_stays_for_its_components(no_gc):
    pattern, background, diffraction = make_pattern(make_crystal())
    ref = weakref.ref(pattern)
    lsq = LSQ()
    lsq.SetRefinedObj(pattern, 0, True, True)
    del pattern
    assert diffraction.GetPowderPatternCalc().size == 501
    del lsq
    assert ref() is None
    message = "PowderPatternDiffraction.* needs its PowderPattern, which was"
    with pytest.raises(ObjCrystException, match=message):
        diffraction.GetPowderPatternCalc()


def test_removed_molecule_parts_stay_valid():
    crystal, mol = make_molecule()
    bond = mol.GetBond(3)
    angle = mol.GetBondAngle(0)
    dihedral = mol.GetDihedralAngle(0)
    group = mol.GetRigidGroupList()[0]
    mol.RemoveBondAngle(angle)
    mol.RemoveDihedralAngle(dihedral)
    mol.RemoveRigidGroup(group)
    mol.RemoveBond(bond)
    del crystal, mol
    gc.collect()
    assert bond.GetName() == "C3-C4"
    assert angle.GetAtom2().GetName() == "C1"
    assert dihedral.GetAtom4().GetName() == "C3"
    assert group.GetName()


def test_removed_scatterer_can_be_used_again():
    first = make_crystal()
    atom = first.GetScatt("C1")
    power = first.GetScatteringPower("C")
    first.RemoveScatterer(atom)
    first.RemoveScatteringPower(power)
    del first
    gc.collect()
    second = Crystal(8, 8, 8, "P1")
    second.AddScatteringPower(power)
    second.AddScatterer(atom)
    assert second.GetScatt("C1") is atom
    assert atom.GetCrystal() is second


def test_single_crystal_data_keep_their_crystal(no_gc):
    crystal = make_crystal()
    ref = weakref.ref(crystal)
    data = DiffractionDataSingleCrystal(crystal)
    del crystal
    assert data.GetCrystal() is ref()
    data.GenHKLFullSpace2(0.4, True)
    assert len(data.GetFhklCalcSq()) > 0
    del data
    assert ref() is None


def test_stretch_modes_keep_the_molecule(no_gc):
    crystal, mol = make_molecule()
    ref = weakref.ref(mol)
    c0, c1, c2 = mol[0], mol[1], mol[2]
    length = StretchModeBondLength(c0, c1, mol.GetBond(0))
    length.AddAtoms(iter((c1, c2)))
    torsion = StretchModeTorsion(c1, c2, None)
    torsion.AddAtoms([mol[3], mol[4]])
    length.Stretch(0.1)
    torsion.Stretch(0.1)
    del mol, crystal, c0, c1, c2
    # The coordinates of the molecule cannot change without its crystal
    with pytest.raises(ObjCrystException):
        length.Stretch(0.1)
    assert {a.GetName() for a in length.GetAtoms()} == {"C1", "C2"}
    assert ref() is not None
    del length, torsion
    assert ref() is None


def test_scattering_components_keep_their_power(no_gc):
    crystal = make_crystal()
    components = list(crystal.GetScatteringComponentList())
    del crystal
    assert components[0].mpScattPow.GetSymbol() == "C"


def test_z_scatterer_and_molecule_from_z_matrix(no_gc):
    crystal = Crystal(10, 10, 10, "P1")
    z = ZScatterer("z", crystal)
    z.ImportFenskeHallZMatrix("tests/testdata/cime.fhz")
    crystal.AddScatterer(z)
    mol = ImportFenskeHallZMatrix(crystal, "tests/testdata/cime.fhz")
    refs = [weakref.ref(crystal), weakref.ref(z), weakref.ref(mol)]
    assert mol.GetCrystal() is crystal
    del crystal
    assert refs[0]() is None
    assert z.GetNbComponent() == mol.GetNbAtoms() == 17
    del z, mol
    assert [r() for r in refs] == [None] * 3


def test_parameter_owned_by_python(no_gc):
    obj = RefinableObj()
    obj.SetName("obj")
    crystal = make_crystal()
    par = crystal.GetPar("a")
    ref = weakref.ref(par)
    obj.AddPar(par)
    del par, crystal
    assert ref() is not None
    with pytest.raises(ObjCrystException):
        obj.GetPar("a").GetValue()
    del obj
    assert ref() is None


# --- Files and the end of the process


def registered():
    return (
        len(gCrystalRegistry),
        len(gPowderPatternRegistry),
        len(gDiffractionDataSingleCrystalRegistry),
        len(gOptimizationObjRegistry),
    )


def two_blocks(first, second):
    """A CIF file with two data blocks."""
    text = ""
    for name, block in (("one", first), ("two", second)):
        text += re.sub(r"(?m)^data_\S*", "data_" + name, block, count=1) + "\n"
    return io.BytesIO(text.encode())


@pytest.fixture
def project(tmp_path, no_gc):
    """An XML file with a crystal, a pattern using it, and an
    optimizer."""
    crystal = create_crystal_from_cif(CIF)
    pattern = PowderPattern()
    pattern.SetPowderPatternX(np.linspace(0.1, 1, 101))
    pattern.SetPowderPatternObs(np.ones(101))
    pattern.AddPowderPatternDiffraction(crystal)
    mc = MonteCarlo()
    mc.AddRefinableObj(crystal)
    mc.AddRefinableObj(pattern)
    path = str(tmp_path / "project.xml")
    xml_cryst_file_save_global(path)
    return path


def test_xml_objects_belong_to_the_caller(project):
    before = registered()
    objects = xml_cryst_file_load_all_object(project)
    names = [o.GetClassName() for o in objects]
    assert names[:2] == ["Crystal", "PowderPattern"]
    assert type(objects[2]) is MonteCarlo
    assert registered() != before
    del objects
    assert registered() == before


def test_xml_result_ignored(project):
    before = registered()
    xml_cryst_file_load_all_object(project)
    assert registered() == before


def test_xml_optimizer_keeps_its_objects(project):
    before = registered()
    mc = xml_cryst_file_load_all_object(project)[-1]
    assert registered() == tuple(n + d for n, d in zip(before, (1, 1, 0, 1)))
    mc.Optimize(10)
    del mc
    assert registered() == before


def test_xml_uses_the_last_existing_crystal():
    # Several existing crystals can have the name used by the file.
    crystals = [Crystal(5, 6, 7, "P1") for i in range(2)]
    for crystal in crystals:
        crystal.SetName("same")
    xml = b"""<ObjCryst>
        <DiffractionDataSingleCrystal Name="data" Crystal="same">
        </DiffractionDataSingleCrystal></ObjCryst>"""
    (data,) = xml_cryst_file_load_all_object(io.BytesIO(xml))
    assert data.GetCrystal() is crystals[1]


def test_xml_gz(project, tmp_path, no_gc):
    path = str(tmp_path / "project.xmlgz")
    with open(project, "rb") as xml, gzip.open(path, "wb") as xmlgz:
        xmlgz.write(xml.read())
    assert len(xml_cryst_file_load_all_object(path)) == 3


def test_cif_with_several_crystals(no_gc):
    before = registered()
    with open(CIF) as f:
        text = f.read()
    crystals = create_crystal_from_cif(two_blocks(text, text), multiple=True)
    assert len(crystals) == 2
    assert [c.GetNbScatterer() > 0 for c in crystals] == [True, True]
    last = crystals.pop()
    del crystals
    assert registered()[0] == before[0] + 1
    assert last.GetNbScatterer() > 0
    del last
    assert registered() == before
    # The same result type with one structure
    assert len(create_crystal_from_cif(CIF, multiple=True)) == 1
    assert registered() == before


def test_cif_with_several_single_crystal_data(no_gc):
    crystal = create_crystal_from_cif(CIF)
    before = registered()
    hkl = """data_x
        loop_
        _refln_index_h
        _refln_index_k
        _refln_index_l
        _refln_F_squared_meas
        _refln_F_squared_sigma
        1 1 1 %d 1
        2 0 0 20 1
        """
    cif = [textwrap.dedent(hkl % n) for n in (10, 30)]
    data = create_singlecrystaldata_from_cif(
        two_blocks(*cif), crystal, multiple=True
    )
    assert sorted(d.GetIobs()[0] for d in data) == [10, 30]
    del data
    assert registered() == before
    last = create_singlecrystaldata_from_cif(two_blocks(*cif), crystal)
    assert last.GetIobs()[0] == 30
    assert registered()[2] == before[2] + 1


def test_cif_with_several_powder_patterns(no_gc):
    before = registered()
    head = """data_x
        _diffrn_radiation_wavelength 1.54
        loop_
        _pd_proc_2theta_corrected
        _pd_meas_counts_total
        """
    rows = [
        "".join(f"{10 + i / 10} {n + i}\n" for i in range(50))
        for n in (100, 200)
    ]
    cif = [textwrap.dedent(head) + r for r in rows]
    patterns = create_powderpattern_from_cif(two_blocks(*cif), multiple=True)
    assert [p.GetPowderPatternObs()[0] for p in patterns] == [100, 200]
    del patterns
    assert registered() == before
    one = create_powderpattern_from_cif(two_blocks(*cif))
    assert type(one) is PowderPattern


@pytest.mark.parametrize(
    "script",
    [
        # All objects of a file are returned, and still alive at the exit.
        """
        crystal, pattern, mc = xml_cryst_file_load_all_object(path)
        assert crystal is gCrystalRegistry[0]
        assert pattern is gPowderPatternRegistry[0]
        assert pattern.GetPowderPatternComponent(0).GetCrystal() is crystal
        assert mc is gOptimizationObjRegistry.GetObj(0)
        """,
        # Loaded twice, with all wrappers alive at the exit.
        """
        first = xml_cryst_file_load_all_object(path)
        second = xml_cryst_file_load_all_object(path)
        assert len(first) == len(second) == 3
        assert len({id(o) for o in first + second}) == 6
        """,
        # An invalid file does not leave any object.
        """
        text = open(path).read()
        text = text[: text.index("</PowderPattern>")]
        try:
            xml_cryst_file_load_all_object(io.BytesIO(text.encode()))
            raise AssertionError("the file should not be accepted")
        except ObjCrystException as error:
            assert "invalid ObjCryst XML" in str(error)
        assert len(gCrystalRegistry) == len(gPowderPatternRegistry) == 0
        """,
        # Several copies of one CIF file.
        """
        crystals = [create_crystal_from_cif(cif) for i in range(3)]
        assert len(gCrystalRegistry) == 3
        del crystals[1]
        assert len(gCrystalRegistry) == 2
        """,
    ],
)
def test_loaded_files_and_clean_exit(tmp_path, script):
    # Expected: normal exit, and no object reported as leaked by nanobind.
    head = f"""
        import gc, io
        import numpy as np
        from pyobjcryst import ObjCrystException
        from pyobjcryst.crystal import create_crystal_from_cif
        from pyobjcryst.globaloptim import MonteCarlo
        from pyobjcryst.globals import *
        from pyobjcryst.io import *
        from pyobjcryst.powderpattern import PowderPattern
        path, cif = {str(tmp_path / "all.xml")!r}, {CIF!r}
        crystal = create_crystal_from_cif(cif)
        pattern = PowderPattern()
        pattern.SetPowderPatternX(np.linspace(0.1, 1, 101))
        pattern.SetPowderPatternObs(np.ones(101))
        pattern.AddPowderPatternDiffraction(crystal)
        mc = MonteCarlo()
        mc.AddRefinableObj(crystal)
        mc.AddRefinableObj(pattern)
        xml_cryst_file_save_global(path)
        gc.collect()
        del mc, pattern, crystal
        assert len(gCrystalRegistry) == len(gPowderPatternRegistry) == 0
        assert len(gOptimizationObjRegistry) == 0
        """
    code = textwrap.dedent(head) + textwrap.dedent(script)
    result = subprocess.run(
        [sys.executable, "-c", code],
        capture_output=True,
        text=True,
        env=dict(os.environ, MallocScribble="1", MALLOC_PERTURB_="85"),
    )
    assert result.returncode == 0, result.stderr
    assert "leaked" not in result.stderr
