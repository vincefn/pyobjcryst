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
* **Two changes can break working code:**

  1. An object no longer keeps its parent. Keep a reference to the ``Crystal``,
     ``PowderPattern`` or ``Molecule`` as long as you use its parts.
  2. Objects loaded from a file belong to the caller. Keep the result of the
     loading function: the global registries do not keep the objects alive.

* The rule is the same everywhere: an object exists as long as Python, or
  another object which owns it, uses it. ``del x`` only removes one reference.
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

=====================================
Keep the objects you load from a file
=====================================

All loading functions now return all the objects they create, and nothing else
keeps them. Before, the objects of an XML file, and all but one of a CIF file
with several structures, stayed in memory until the end of Python.

The global registries (``gCrystalRegistry``...) list the existing objects, but do
not keep them alive. This worked before, and now raises an
``ObjCrystException``, because the result is not used:

.. code-block:: python

   # raises ObjCrystException
   xml_cryst_file_load_all_object("project.xml")
   crystal = gCrystalRegistry[0]

This works with both versions:

.. code-block:: python

   # works
   objects = xml_cryst_file_load_all_object("project.xml")
   crystal = gCrystalRegistry[0]

What is returned:

.. list-table::
   :header-rows: 1

   * - Function
     - Before
     - Now
   * - ``xml_cryst_file_load_all_object()``
     - list of crystals, patterns and single crystal data
     - same list, followed by the ``MonteCarlo`` objects
   * - ``create_crystal_from_cif()``
     - first structure
     - no change
   * - ``create_crystal_from_cif(multiple=True)``
     - one ``Crystal``
     - list of all crystals, even if there is only one
   * - ``create_powderpattern_from_cif()``
     - one pattern
     - no change, or a list of all patterns with ``multiple=True``
   * - ``create_singlecrystaldata_from_cif()``
     - last dataset
     - no change, or a list of all datasets with ``multiple=True``

* Code which unpacks the XML result, or uses its last item, must take the
  ``MonteCarlo`` objects into account.
* A ``MonteCarlo`` object keeps the crystals and patterns it refines: delete it
  too to free them.
* The low-level functions of ``pyobjcryst._pyobjcryst`` (``CreateCrystalFromCIF``,
  ``CreateSingleCrystalDataFromCIF``, ``XMLCrystFileLoadAllObject``, and
  ``CreatePowderPatternFromCIF`` without a pattern) always return a list.

Many files can be loaded in a loop, for example to find the phases of a pattern:

.. code-block:: python

   # works
   for name in cif_files:
       crystal = create_crystal_from_cif(name)  # the previous one is deleted

=============
Other changes
=============

* The value of a parameter deleted with its object raises an
  ``ObjCrystException``, instead of a ``TypeError`` with a ``RuntimeWarning``.
* All the parameters are ``RefinablePar`` objects. Before, those created in C++ were
  ``_RefinablePar``, which is now another name for the same class.
* Objects removed from their parent stay valid, and can be added again.
* ``crystal.XMLInput()`` always replaces the scattering powers: use
  ``crystal.GetScatteringPower()`` again after it. Before, an equivalent one was
  kept in some cases, but ignored the colour and fixed parameters of the XML.
* A copied ``Atom`` keeps its scattering power, but no longer the original atom.
* An error while loading an XML file leaves no object in the global registries.
  Before, the crystals already read stayed there.
* A CIF file with several structures gives one ``Crystal`` for each, with
  ``multiple=True``.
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
garbage collector. The exception is an optimizer stored as an attribute of the
object it refines, which makes a cycle. Before, it was never released. Now the
garbage collector releases it, for ``LSQ`` and ``MonteCarlo``:

.. code-block:: python

   # works
   pattern = make_pattern()
   pattern.lsq = LSQ()
   pattern.lsq.SetRefinedObj(pattern, 0, True, True)
   del pattern  # released by the next garbage collection

* Python does not know how much memory C++ uses, and can wait for many patterns
  before a collection. In a loop over large patterns, call ``gc.collect()`` or
  delete the attribute (``del pattern.lsq``).
* This does not work for an attribute of a part of the refined object, such as
  ``crystal.lsq`` for a least squares refinement of the pattern of this crystal.
  This is still never released: delete the attribute.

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
     - 283 pass, 47 are new
   * - Same, Linux x86-64, Python 3.15 (GitHub)
     - not run
     - 256 pass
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
* Loading 300 times a CIF file with two structures, or an XML file, without
  garbage collection: the memory grows by 1 and 2 MB, instead of 86 and 182 MB.
* Downstream package: the 3 failures have one cause, a phase used after its
  pattern was deleted, as in the first example above. One of its functions is
  also concerned, not only its tests. Fits give the same parameters and Rwp to 10
  digits or more, in the same time. Its patterns, which store their ``LSQ``, are
  now released: 1 left after 94 fits, instead of 94.
* Not tested: Windows, other Python versions, LeakSanitizer, other packages using
  pyobjcryst such as those of diffpy.
