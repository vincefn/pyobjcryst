/*
 * pyobjcryst nanobind port — reference counting shared by C++ and Python
 */

#include "nb_intrusive.hpp"

#include <typeinfo>
#include <unordered_map>

#undef B0
#include <ObjCryst/ObjCryst/Crystal.h>
#include <ObjCryst/ObjCryst/Molecule.h>
#include <ObjCryst/ObjCryst/PowderPattern.h>
#include <ObjCryst/ObjCryst/ReflectionProfile.h>
#include <ObjCryst/ObjCryst/Scatterer.h>
#include <ObjCryst/ObjCryst/ScatteringPower.h>
#include <ObjCryst/ObjCryst/ZScatterer.h>
#include <ObjCryst/RefinableObj/RefinableObj.h>

using namespace ObjCryst;

namespace {

// State of a wrapper. All of this is protected by the GIL.
struct Wrapper
{
    size_t cpp_refs = 0;         // references from C++
    bool asleep = false;         // only used by C++, which has one Python reference
    bool deleting = false;
    PyObject* parent = nullptr;  // reference to the wrapper of the parent
};

// Never deleted, as objects can be released by static variables
std::unordered_map<PyObject*, Wrapper>& wrappers()
{
    static auto* map = new std::unordered_map<PyObject*, Wrapper>;
    return *map;
}

Wrapper* find_wrapper(PyObject* obj) noexcept
{
    auto it = wrappers().find(obj);
    return it == wrappers().end() ? nullptr : &it->second;
}

// Python uses this wrapper again, or C++ does not use it any more
void wake(PyObject* obj, Wrapper& w) noexcept
{
    // Python calls tp_finalize only once, unless this bit is cleared (in _gc_prev)
    if (PyObject_IS_GC(obj) && PyObject_GC_IsFinalized(obj))
        reinterpret_cast<uintptr_t*>(obj)[-1] &= ~uintptr_t(1);
    if (!w.asleep) return;
    w.asleep = false;
    Py_DECREF(obj);
}

// Objects can be released after the end of Python, e.g. by static variables.
// Py_IsInitialized() is false too early: modules are cleared after that.
void inc_ref_py(PyObject* obj) noexcept
{
    if (!nb::is_alive()) return;
    nb::gil_scoped_acquire gil;
    ++wrappers()[obj].cpp_refs;
}

void dec_ref_py(PyObject* obj) noexcept
{
    if (!nb::is_alive()) return;
    nb::gil_scoped_acquire gil;
    Wrapper* w = find_wrapper(obj);
    if (w != nullptr && --w->cpp_refs == 0 && w->asleep) wake(obj, *w);
}

// Python does not use this wrapper any more, but C++ does. The caller has given
// C++ its Python reference. Releasing the parent can delete the wrapper.
void sleep(Wrapper& w) noexcept
{
    PyObject* parent = w.parent;
    w.parent = nullptr;
    w.asleep = true;
    Py_XDECREF(parent);
}

destructor nanobind_dealloc = nullptr;
traverseproc nanobind_traverse = nullptr;
inquiry nanobind_clear = nullptr;

// The garbage collector can release a parent which has its part as attribute
int traverse(PyObject* self, visitproc visit, void* arg)
{
    if (Wrapper* w = find_wrapper(self)) Py_VISIT(w->parent);
    return nanobind_traverse(self, visit, arg);
}

int clear(PyObject* self)
{
    if (Wrapper* w = find_wrapper(self)) Py_CLEAR(w->parent);
    return nanobind_clear(self);
}

// tp_dealloc of the types of nanobind
void dealloc(PyObject* self)
{
    Wrapper* w = find_wrapper(self);
    if (w == nullptr) return nanobind_dealloc(self);
    if (w->cpp_refs > 0)
    {
        Py_SET_REFCNT(self, 1);
        return sleep(*w);
    }
    PyObject* parent = w->parent;
    w->parent = nullptr;
    w->deleting = true;
    nanobind_dealloc(self);
    wrappers().erase(self);
    Py_XDECREF(parent);
}

// __del__ of Python classes derived from ours
std::unordered_map<PyTypeObject*, destructor>& python_finalizers()
{
    static auto* map = new std::unordered_map<PyTypeObject*, destructor>;
    return *map;
}

// tp_finalize, called for Python classes derived from ours before their
// attributes are cleared, and by the garbage collector
void finalize(PyObject* self)
{
    Wrapper* w = find_wrapper(self);
    if (w != nullptr && w->cpp_refs > 0)
    {
        if (w->asleep) return;
        Py_INCREF(self);
        sleep(*w);
        if (w->cpp_refs > 0) return;
    }
    auto it = python_finalizers().find(Py_TYPE(self));
    if (it != python_finalizers().end() && it->second != nullptr) it->second(self);
}

// Install the functions above, once for each type
void prepare_type(PyTypeObject* type) noexcept
{
    if (nanobind_dealloc == nullptr)
    {
        auto* t = reinterpret_cast<PyTypeObject*>(nb::type<RefinableObj>().ptr());
        nanobind_dealloc = t->tp_dealloc;
        nanobind_traverse = t->tp_traverse;
        nanobind_clear = t->tp_clear;
    }
    for (PyTypeObject* t = type; t != nullptr; t = t->tp_base)
    {
        if (t->tp_dealloc == &dealloc) break;
        if (t->tp_dealloc == nanobind_dealloc)
        {
            t->tp_dealloc = &dealloc;
            t->tp_finalize = &finalize;
            if (t->tp_traverse == nanobind_traverse) t->tp_traverse = &traverse;
            if (t->tp_clear == nanobind_clear) t->tp_clear = &clear;
        }
        else if (nb::type_check(nb::handle(reinterpret_cast<PyObject*>(t)))
                 && t->tp_finalize != &finalize)
        {
            python_finalizers()[t] = t->tp_finalize;
            t->tp_finalize = &finalize;
        }
    }
}

// Parent of a part, if it is in one. For a parameter, it is the object which
// gave it to Python (self).
IntrusiveBase* find_parent(IntrusiveBase* p) noexcept
{
    try
    {
        if (auto* o = dynamic_cast<Scatterer*>(p))
            return o->HasCrystal() ? &o->GetCrystal() : nullptr;
        if (auto* o = dynamic_cast<PowderPatternComponent*>(p))
            return o->HasParentPowderPattern() ? &o->GetParentPowderPattern() : nullptr;
        if (auto* o = dynamic_cast<MolAtom*>(p))
            return o->HasMolecule() ? &o->GetMolecule() : nullptr;
        if (auto* o = dynamic_cast<MolBond*>(p))
            return o->HasMolecule() ? &o->GetMolecule() : nullptr;
        if (auto* o = dynamic_cast<MolBondAngle*>(p))
            return o->HasMolecule() ? &o->GetMolecule() : nullptr;
        if (auto* o = dynamic_cast<MolDihedralAngle*>(p))
            return o->HasMolecule() ? &o->GetMolecule() : nullptr;
        if (auto* o = dynamic_cast<ZAtom*>(p))
            return o->HasZScatterer() ? &o->GetZScatterer() : nullptr;
    }
    catch (...) {}
    return nullptr;
}

// Keep the parent of an object which is given to Python
void keep_parent(IntrusiveBase* p, PyObject* wrapper, PyObject* self) noexcept
{
    PyObject* parent = nullptr;
    if (dynamic_cast<RefinablePar*>(p) != nullptr)
    {
        if (self != nullptr && self != wrapper && find_wrapper(self) != nullptr)
            parent = Py_NewRef(self);
    }
    else if (IntrusiveBase* o = find_parent(p))
    {
        Wrapper* w = o->self_py() ? find_wrapper(o->self_py()) : nullptr;
        if (o->has_owner() && !(w && w->deleting)) parent = wrap_intrusive(*o, false);
        if (parent == nullptr) PyErr_Clear();
    }
    if (parent == nullptr) return;
    Wrapper* w = find_wrapper(wrapper);
    if (w == nullptr) return Py_DECREF(parent);
    PyObject* old = w->parent;
    w->parent = parent;
    Py_XDECREF(old);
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

void associate_wrapper(IntrusiveBase& obj, PyObject* wrapper) noexcept
{
    prepare_type(Py_TYPE(wrapper));
    wrappers()[wrapper] = Wrapper();
    obj.set_self_py(wrapper);
    // For objects created in Python with their parent, such as ZScatterer
    IntrusiveBase* parent = find_parent(&obj);
    if (parent != nullptr && parent->self_py() != nullptr)
        keep_parent(&obj, wrapper, nullptr);
}

PyObject* wrap_intrusive(const IntrusiveBase& obj, bool new_object, PyObject* self) noexcept
{
    if (PyObject* wrapper = obj.self_py())
    {
        Py_INCREF(wrapper);
        Wrapper* w = find_wrapper(wrapper);
        if (w == nullptr) return wrapper;
        IntrusiveBase* p = const_cast<IntrusiveBase*>(&obj);
        if (w->parent == nullptr) keep_parent(p, wrapper, self);
        else if (IntrusiveBase* parent = find_parent(p))
        {
            // The part was moved to another parent
            if (parent->self_py() != w->parent) keep_parent(p, wrapper, self);
        }
        wake(wrapper, *w);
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
    {
        if (find_wrapper(wrapper)->parent == nullptr) keep_parent(p, wrapper, self);
        return wrapper;
    }
    if (!PyErr_Occurred())
        PyErr_Format(PyExc_TypeError, "No Python type for the C++ class %s", typeid(*p).name());
    return nullptr;
}
