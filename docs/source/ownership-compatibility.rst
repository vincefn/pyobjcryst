##############################################
Shared reference counter: Python compatibility
##############################################

Python and ObjCryst++ now use one reference counter for each object
(`ObjCryst issue #107 <https://github.com/vincefn/objcryst/issues/107>`_).
This page lists what changes for Python code, compared to the previous
nanobind bindings.

========
In short
========

* No class or function was removed, and arguments did not change.
* Refinement results are the same, within the last digits.
* As before, a part used in Python keeps its parent: an atom or a parameter its
  crystal, a phase its powder pattern, a bond its molecule.
* Several cases which crashed or read deleted memory now work, or raise an
  ``ObjCrystException``.

======================
Parts and their parent
======================

This works, with both versions:

.. code-block:: python

   # works
   phase = make_pattern().get_crystalline_components()[0]
   y = phase.GetPowderPatternCalc()

The powder pattern is deleted with the last of its parts used in Python. What is
kept by each part:

.. list-table::
   :header-rows: 1

   * - Part
     - Before
     - Now
   * - Phase or background of a pattern
     - pattern
     - pattern
   * - Parameter of an object
     - this object
     - this object
   * - Atom, bond, angle of a molecule
     - molecule
     - molecule and its crystal
   * - Scatterer of a crystal
     - crystal, but not for a scatterer created in Python: using its deleted
       crystal could crash
     - crystal
   * - Profile of a phase, radiation of a pattern
     - parent
     - not the parent, as they do not need it

An object created in Python, then added to a parent, does not keep it until it is
asked to this parent again. Using the deleted parent raises an
``ObjCrystException``:

.. code-block:: python

   # raises ObjCrystException
   def new_atom():
       crystal = Crystal(5, 6, 7, "P1")
       power = ScatteringPowerAtom("C", "C")
       crystal.AddScatteringPower(power)
       atom = Atom(0, 0, 0, "C1", power)
       crystal.AddScatterer(atom)
       return atom  # crystal.GetScatt("C1") would keep the crystal

   new_atom().GetCrystal()

These do keep the objects they use, as before: ``LSQ`` and ``MonteCarlo`` the
refined objects, a diffraction phase or single crystal data their crystal, a
crystal its scatterers and scattering powers.

=============
Other changes
=============

* The value of a parameter deleted with its object raises an
  ``ObjCrystException``, instead of a ``TypeError`` with a ``RuntimeWarning``.
* Objects removed from their parent stay valid, and can be added again.
* A copied ``Atom`` keeps its scattering power, but no longer the original atom.
* An error while loading an XML file leaves no object in the global registries.
  Before, the crystals already read stayed there.
* A CIF file with several structures gives one ``Crystal`` for each. The last
  one is returned, all are in ``gCrystalRegistry``.
* ``Register()`` and ``DeRegister()`` raise an ``ObjCrystException`` for the
  registries managed by an object, such as ``crystal.GetScattererRegistry()``.
  Use ``AddScatterer()``, ``RemoveScatterer()``...
* ``RemoveRestraint()`` returns ``None``. It used to raise a ``TypeError``
  after removing the restraint.
* ``sys.getrefcount()`` no longer includes the references from C++.
* Signatures give more precise types, for example ``ScatteringPower`` instead of
  ``object`` for ``GetScatteringPower()``.
* Building needs nanobind 3.1 or later.

====================
Memory, what remains
====================

Objects are deleted as soon as they are not used, without waiting for the
garbage collector. The garbage collector is only needed for a parent which has
its own part as attribute, such as ``pattern.phases = [phase]``. These were never
released before.

As before, an optimizer stored as an attribute of an object
it refines makes a cycle which is never released:

.. code-block:: python

   # works
   pattern = make_pattern()
   pattern.lsq = LSQ()  # never released, neither is the pattern
   pattern.lsq.SetRefinedObj(pattern, 0, True, True)

Delete the attribute (``del pattern.lsq``), or reuse the same pattern, when
many patterns are created in one process.

===============
What was tested
===============

.. list-table::
   :header-rows: 1

   * - Test
     - Before
     - Now
   * - pyobjcryst tests, macOS arm64, Python 3.12
     - 224 pass
     - 252 pass, 28 are new
   * - Same, Linux x86-64, Python 3.15 (GitHub)
     - not run
     - 252 pass
   * - Same, with address and undefined behaviour sanitizers, macOS
     - not run
     - no error
   * - Example notebooks, with short Monte-Carlo runs
     - see below
     - 6 of 6 run without error
   * - Downstream refinement package, tests using pyobjcryst
     - all pass
     - all pass

* 8 of the existing tests were changed: 3 expected a ``TypeError`` for a deleted
  parameter, and 5 compared ``sys.getrefcount()``, one of them for a copied
  ``Atom`` which kept the original. They now check when objects are deleted.
* Notebooks: the 3 structure solutions were compared with the previous bindings,
  the 3 which download CIF files with a slightly older version. They find the
  same fits, space group and phase analysis. The GoF of some space groups varies
  by less than 0.01%, also between runs of the previous bindings. Monte-Carlo
  results are random, and were not compared.
* Downstream package: no change is needed. Fits give the same parameters and Rwp
  to 10 digits or more, the time is the same.
* Memory: after 150 fits, each with a new crystal and pattern, it increased by 2
  MB, instead of 19 MB before.
* Not tested: Windows, other Python versions, LeakSanitizer, other packages using
  pyobjcryst such as those of diffpy.
