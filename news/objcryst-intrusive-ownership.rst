**Added:**

* <news item>

**Changed:**

* Python and ObjCryst++ now share one reference counter for all objects, which always have a unique Python wrapper (ObjCryst issue #107).
* Objects removed from their parent, or outliving it, stay valid. Accessing the deleted parent raises an ``ObjCrystException``.
* Accessing the value of a parameter which was deleted with its object raises an ``ObjCrystException`` instead of a ``TypeError``.
* An error while loading an XML file no longer leaves partially loaded objects.
* ``Crystal.XMLInput()`` always replaces the scattering powers.
* Building requires nanobind 3.1 or later.

**Deprecated:**

* <news item>

**Removed:**

* <news item>

**Fixed:**

* Reference cycles and memory leaks between objects used from both Python and C++.

**Security:**

* <news item>
