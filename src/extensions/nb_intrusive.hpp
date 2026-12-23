/* ObjCryst owns the counter; nanobind only associates its Python wrapper. */
#ifndef PYOBJCRYST_NB_INTRUSIVE_HPP
#define PYOBJCRYST_NB_INTRUSIVE_HPP

#include <nanobind/nanobind.h>
#include <ObjCryst/RefinableObj/IntrusiveRef.h>

namespace nb = nanobind;

// Register this with the exact class pointer type, including every virtual
// or non-primary C++ base that is independently registered in nanobind.
// A callback inherited from an unrelated/offset base cannot adjust 'this'.
// Add only after all exposed instances of the type are heap-owned or
// Python-constructed. Nanobind takes ownership on first wrapping.
template <class T>
nb::intrusive_ptr<T> intrusive_holder()
{
    static_assert(std::is_base_of_v<ObjCryst::IntrusiveBase, T>);
    return nb::intrusive_ptr<T>([](T* obj, PyObject* wrapper) noexcept {
        obj->set_self_py(wrapper);
    });
}

// The caller passes the correctly adjusted known C++ type. For C++-first
// objects the containing C++ owner must still hold a ref<T>; for
// Python-first objects the wrapper is already associated. Never use a
// generic virtual-base cast that lets nanobind guess a dynamic offset.
template <class T>
nb::object wrap_intrusive(T& object)
{
    if (auto* wrapper = object.self_py())
        return nb::borrow<nb::object>(wrapper);
    if (!object.ref_count())
        throw nb::value_error("Cannot take intrusive ownership of an unowned ObjCryst object");
    nb::object wrapper = nb::cast(&object, nb::rv_policy::take_ownership);
    if (object.self_py() != wrapper.ptr())
        throw nb::value_error("Incorrect intrusive holder registration for ObjCryst object");
    return wrapper;
}

inline void install_intrusive_callbacks()
{
    ObjCryst::intrusive_init(
        [](PyObject* obj) noexcept {
            nb::gil_scoped_acquire gil;
            Py_INCREF(obj);
        },
        [](PyObject* obj) noexcept {
            nb::gil_scoped_acquire gil;
            Py_DECREF(obj);
        });
}

#endif
