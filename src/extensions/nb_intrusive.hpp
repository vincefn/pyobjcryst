/*
 * pyobjcryst nanobind port — reference counting shared by C++ and Python
 *
 * Objects derived from ObjCryst::IntrusiveBase live as long as Python or another
 * C++ object uses them, and keep the same wrapper, without nb::keep_alive or a
 * return policy.
 *
 * The references of C++ to a wrapped object are counted apart from those of
 * Python, so we know when Python stops using a wrapper. If C++ still uses the
 * object, the wrapper then sleeps: C++ keeps it with a single Python reference.
 * While it is used by Python (awake), the wrapper of an atom, bond, phase,
 * parameter... also keeps its parent. It drops it when it goes to sleep, so this
 * makes no cycle with the reference of the parent to its part.
 *
 * This header must be included in every file which binds these types, since
 * it changes how they are converted to Python.
 */
#ifndef PYOBJCRYST_NB_INTRUSIVE_HPP
#define PYOBJCRYST_NB_INTRUSIVE_HPP

#include <type_traits>

#include <nanobind/nanobind.h>
#include <ObjCryst/RefinableObj/IntrusiveRef.h>

namespace nb = nanobind;

// Install the callbacks of the counter, before any object is wrapped.
void install_intrusive_callbacks();

// New reference to the unique wrapper of an object, created if necessary with
// the registered type closest to the dynamic type. An object without any owner
// (local variable, class member) is refused, unless new_object is true.
// Returns nullptr with a Python exception set in case of error.
// self is the object whose method returns obj, or nullptr.
PyObject* wrap_intrusive(const ObjCryst::IntrusiveBase& obj, bool new_object,
                         PyObject* self = nullptr) noexcept;

// Associate an object with its new wrapper
void associate_wrapper(ObjCryst::IntrusiveBase& obj, PyObject* wrapper) noexcept;

// Class annotation, needed for each bound class: T* is then the exact address
// used by nanobind, even if IntrusiveBase is reached through a virtual base.
template <class T>
nb::intrusive_ptr<T> intrusive_holder()
{
    static_assert(std::is_base_of_v<ObjCryst::IntrusiveBase, T>);
    return nb::intrusive_ptr<T>([](T* obj, PyObject* wrapper) noexcept {
        associate_wrapper(*obj, wrapper);
    });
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
                                          || policy == rv_policy::take_ownership,
                                  cleanup ? cleanup->self() : nullptr);
        }
        else if constexpr (std::is_lvalue_reference_v<U>)
            return wrap_intrusive(value, false, cleanup ? cleanup->self() : nullptr);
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
