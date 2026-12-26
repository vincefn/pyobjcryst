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
* **One change can break working code: an object no longer keeps its parent.**
  Keep a reference to the ``Crystal``, ``PowderPattern`` or ``Molecule`` as long
  as you use its parts.
* Several cases which crashed or read deleted memory now work, or raise an
  ``ObjCrystException``.

==============================
Keep a reference to the parent
==============================

This worked before, and now raises an ``ObjCrystException``, because nothing
keeps the powder pattern after the first line:

.. code-block:: python

   # raises ObjCrystException
   phase = make_pattern().get_crystalline_components()[0]
   y = phase.GetPowderPatternCalc()

This works with both versions:

.. code-block:: python

   # works
   pattern = make_pattern()
   phase = pattern.get_crystalline_components()[0]
   y = phase.GetPowderPatternCalc()

The same applies to a function which returns a part of a local object:

.. code-block:: python

   # raises ObjCrystException
   def cell_parameter():
       crystal = Crystal(5, 6, 7, "P1")
       return crystal.GetPar("a")

   a = cell_parameter().GetValue()

What can be used when only the part is kept:

.. list-table::
   :header-rows: 1

   * - Part
     - Before
     - Now
   * - Phase or background of a pattern: calculated pattern, reflections
     - works, keeps the pattern
     - ``ObjCrystException``
   * - ``GetPar()`` of a pattern, crystal or molecule: value
     - works, keeps the parent
     - ``ObjCrystException``
   * - Crystal of a phase
     - works
     - works, the phase keeps its crystal
   * - Profile of a phase, radiation of a pattern
     - works
     - works
   * - Atom of a crystal: position, scattering power
     - works
     - works
   * - Atom of a crystal, created in Python: ``GetCrystal()``
     - reads deleted memory, can crash
     - ``ObjCrystException``
   * - Atom or bond of a molecule: position, length
     - works, keeps the molecule
     - works
   * - Atom of a molecule: ``GetMolecule()``
     - works, keeps the molecule
     - ``ObjCrystException``
   * - Space group, registries of a crystal
     - works, keeps the crystal
     - works, keeps the crystal
   * - ``ZScatterer(name, crystal)`` and ``ImportFenskeHallZMatrix()``: crystal
     - kept
     - not kept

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
* A stretch mode cannot change the coordinates once the crystal is deleted: this
  raises an ``ObjCrystException``.
* ``RemoveRestraint()`` returns ``None``. It used to raise a ``TypeError``
  after removing the restraint.
* Signatures give more precise types, for example ``ScatteringPower`` instead of
  ``object`` for ``GetScatteringPower()``.
* Building needs nanobind 3.1 or later.

====================
Memory, what remains
====================

Objects are deleted as soon as they are not used, without waiting for the
garbage collector. As before, an optimizer stored as an attribute of an object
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
     - 249 pass, 25 are new
   * - Same, Linux x86-64, Python 3.15 (GitHub)
     - not run
     - 249 pass
   * - Same, with address and undefined behaviour sanitizers, macOS
     - not run
     - no error
   * - Example notebooks, with short Monte-Carlo runs
     - see below
     - 6 of 6 run without error
   * - Downstream refinement package, tests using pyobjcryst
     - all pass
     - 3 fail

* 4 of the existing tests were changed: 3 expected a ``TypeError`` for a deleted
  parameter, 1 expected a copied ``Atom`` to keep the original.
* Notebooks: the 3 structure solutions were compared with the previous bindings,
  the 3 which download CIF files with a slightly older version. They find the
  same fits, space group and phase analysis. The GoF of some space groups varies
  by less than 0.01%, also between runs of the previous bindings. Monte-Carlo
  results are random, and were not compared.
* Downstream package: the 3 failures have one cause, a phase used after its
  pattern was deleted, as in the first example above. One of its functions is
  also concerned, not only its tests. Fits give the same parameters and Rwp to 10
  digits or more, the time and memory are the same.
* Not tested: Windows, other Python versions, LeakSanitizer, other packages using
  pyobjcryst such as those of diffpy.
