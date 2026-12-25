**Added:**

* ``multiple`` option for ``create_powderpattern_from_cif()`` and ``create_singlecrystaldata_from_cif()``, to get all the objects of a CIF file.

**Changed:**

* ``xml_cryst_file_load_all_object()`` also returns the ``MonteCarlo`` objects, and ``create_crystal_from_cif(multiple=True)`` returns a list. The loaded objects belong to the caller, and are no longer kept alive until the end of Python.

**Deprecated:**

* <news item>

**Removed:**

* <news item>

**Fixed:**

* Memory growing when loading many XML files, or CIF files with several structures.

**Security:**

* <news item>
