/*
 * pyobjcryst nanobind port — reference counting shared by C++ and Python
 *
 * Objects derived from ObjCryst::IntrusiveBase have a single counter: once an
 * object has a Python wrapper, each ObjCryst::ref<T> is a reference to this
 * wrapper. An object and its wrapper therefore live as long as Python or
 * another C++ object uses them, without nb::keep_alive or a return policy.
 *
 * This header must be included in every file which binds these types, since
 * it changes how they are converted to Python.
 */
#ifndef PYOBJCRYST_NB_INTRUSIVE_HPP
#define PYOBJCRYST_NB_INTRUSIVE_HPP

#include <type_traits>
#include <utility>

#include <nanobind/nanobind.h>
#include <ObjCryst/RefinableObj/IntrusiveRef.h>

namespace nb = nanobind;

// Install the callbacks of the counter, before any object is wrapped.
void install_intrusive_callbacks();

// New reference to the unique wrapper of an object, created if necessary with
// the registered type closest to the dynamic type. An object without any owner
// (local variable, class member) is refused, unless new_object is true.
// Returns nullptr with a Python exception set in case of error.
PyObject* wrap_intrusive(const ObjCryst::IntrusiveBase& obj, bool new_object) noexcept;

// Class annotation, needed for each bound class: T* is then the exact address
// used by nanobind, even if IntrusiveBase is reached through a virtual base.
template <class T>
nb::intrusive_ptr<T> intrusive_holder()
{
    static_assert(std::is_base_of_v<ObjCryst::IntrusiveBase, T>);
    return nb::intrusive_ptr<T>([](T* obj, PyObject* wrapper) noexcept {
        obj->set_self_py(wrapper);
    });
}

// Let the garbage collector see the C++ references of an optimizer to the objects
// it refines, to free an object which has its own optimizer as an attribute. Each
// reference must be reported only once: see its use for LSQ and MonteCarlo.
template <class Refs>
int visit_refs(const Refs& refs, visitproc visit, void* arg)
{
    for (const auto& obj : refs) Py_VISIT(obj->self_py());
    return 0;
}

// True if the C++ object belongs to this wrapper, and not to another object
inline bool owns_cpp_object(PyObject* self)
{
    const std::pair<bool, bool> state = nb::inst_state(self);
    return state.first && state.second;
}

namespace nanobind {
namespace detail {

// Pointers and references give the unique wrapper, whatever the return policy.
// Only a value returned by a function is moved to a new Python object.
template <typename T>
struct type_caster<T, enable_if_t<std::is_base_of_v<ObjCryst::IntrusiveBase, T>>>
    : type_caster_base<T>
{
    template <typename U>
    static handle from_cpp(U&& value, rv_policy policy, cleanup_list* cleanup) noexcept
    {
        if constexpr (std::is_pointer_v<std::remove_reference_t<U>>)
        {
            if (value == nullptr) return none().release();
            return wrap_intrusive(*value, policy == rv_policy::automatic
                                          || policy == rv_policy::take_ownership);
        }
        else if constexpr (std::is_lvalue_reference_v<U>)
            return wrap_intrusive(value, false);
        else
            return type_caster_base<T>::from_cpp(std::forward<U>(value), policy, cleanup);
    }
};

template <typename T> struct type_caster<ObjCryst::ref<T>>
{
    using Caster = make_caster<T>;
    static constexpr bool IsClass = true;
    NB_TYPE_CASTER(ObjCryst::ref<T>, Caster::Name)

    bool from_python(handle src, uint32_t flags, cleanup_list* cleanup) noexcept
    {
        Caster caster;
        if (!caster.from_python(src, flags, cleanup)) return false;
        value = Value(caster.operator T*());
        return true;
    }

    static handle from_cpp(const ObjCryst::ref<T>& obj, rv_policy policy,
                           cleanup_list* cleanup) noexcept
    {
        return Caster::from_cpp(obj.get(), policy, cleanup);
    }
};

} // namespace detail
} // namespace nanobind

#endif
