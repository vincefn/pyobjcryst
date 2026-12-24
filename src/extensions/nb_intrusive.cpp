/*
 * pyobjcryst nanobind port — reference counting shared by C++ and Python
 */

#include "nb_intrusive.hpp"

#include <typeinfo>

#undef B0
#include <ObjCryst/ObjCryst/PowderPattern.h>
#include <ObjCryst/ObjCryst/ReflectionProfile.h>
#include <ObjCryst/ObjCryst/Scatterer.h>
#include <ObjCryst/ObjCryst/ScatteringPower.h>
#include <ObjCryst/RefinableObj/RefinableObj.h>

using namespace ObjCryst;

namespace {

// Objects can be released after the end of Python, e.g. by static variables.
// Py_IsInitialized() is false too early: modules are cleared after that.
void inc_ref_py(PyObject* obj) noexcept
{
    if (!nb::is_alive()) return;
    nb::gil_scoped_acquire gil;
    Py_INCREF(obj);
}

void dec_ref_py(PyObject* obj) noexcept
{
    if (!nb::is_alive()) return;
    nb::gil_scoped_acquire gil;
    Py_DECREF(obj);
}

PyObject* put(const std::type_info& type, void* p) noexcept
{
    return NB_CALL(nb_type_put)(NB_CTX, &type, nullptr, p,
                                nb::rv_policy::take_ownership, nullptr, nullptr);
}

// Wrap an object whose class is not bound with one of its bound base classes.
// The base must have the address of the whole object, as Python deletes it.
template <class Base>
bool put_as(IntrusiveBase* p, void* whole, PyObject*& wrapper) noexcept
{
    Base* base = dynamic_cast<Base*>(p);
    if (base == nullptr || static_cast<void*>(base) != whole) return false;
    wrapper = put(typeid(Base), base);
    return wrapper != nullptr;
}

} // namespace

void install_intrusive_callbacks()
{
    ObjCryst::intrusive_init(&inc_ref_py, &dec_ref_py);
}

PyObject* wrap_intrusive(const IntrusiveBase& obj, bool new_object) noexcept
{
    if (PyObject* wrapper = obj.self_py())
    {
        Py_INCREF(wrapper);
        return wrapper;
    }
    if (!new_object && !obj.has_owner())
    {
        PyErr_SetString(PyExc_RuntimeError,
                        "This ObjCryst object has no owner and cannot be used from Python");
        return nullptr;
    }
    IntrusiveBase* p = const_cast<IntrusiveBase*>(&obj);
    void* whole = dynamic_cast<void*>(p);
    PyObject* wrapper = put(typeid(*p), whole);
    if (wrapper != nullptr
        || put_as<ReflectionProfile>(p, whole, wrapper)
        || put_as<PowderPatternComponent>(p, whole, wrapper)
        || put_as<Scatterer>(p, whole, wrapper)
        || put_as<ScatteringPower>(p, whole, wrapper)
        || put_as<RefinableObj>(p, whole, wrapper)
        || put_as<RefinablePar>(p, whole, wrapper)
        || put_as<Restraint>(p, whole, wrapper))
        return wrapper;
    if (!PyErr_Occurred())
        PyErr_Format(PyExc_TypeError, "No Python type for the C++ class %s", typeid(*p).name());
    return nullptr;
}
