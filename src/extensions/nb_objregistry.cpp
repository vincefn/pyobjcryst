/*
 * pyobjcryst nanobind port — ObjRegistry<T> bindings
 */

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <nanobind/make_iterator.h>

#undef B0
#include <ObjCryst/RefinableObj/RefinableObj.h>
#include <ObjCryst/ObjCryst/Atom.h>
#include <ObjCryst/ObjCryst/Crystal.h>
#include <ObjCryst/ObjCryst/DiffractionDataSingleCrystal.h>
#include <ObjCryst/ObjCryst/PowderPattern.h>
#include <ObjCryst/ObjCryst/Scatterer.h>
#include <ObjCryst/ObjCryst/ScatteringCorr.h>
#include <ObjCryst/ObjCryst/ZScatterer.h>

#include "helpers_nb.hpp"
#include "nb_intrusive.hpp"

namespace nb = nanobind;
using namespace ObjCryst;

namespace {

// During the staged migration only these heap-owned types use intrusive
// holders. The old policy remains in place for other types until their C++
// ownership edges migrate. Real dynamic_casts are essential here: texture
// corrections have the RefinableObj base at a nonzero offset.
nb::object wrap_refinable_registry_value(RefinableObj& object, nb::handle owner = {})
{
    if (auto* p = dynamic_cast<Radiation*>(&object)) return wrap_intrusive(*p);
    if (auto* p = dynamic_cast<TextureMarchDollase*>(&object)) return wrap_intrusive(*p);
    if (auto* p = dynamic_cast<TextureEllipsoid*>(&object)) return wrap_intrusive(*p);
    if (owner.is_valid())
        return nb::cast(&object, nb::rv_policy::reference_internal, owner);
    return nb::cast(&object, nb::rv_policy::reference);
}

// A lazy iterator over RefinableObjRegistry; direct nanobind pointer
// iteration would skip the required adjusted casts above.
struct RefinableRegistryIterator {
    ObjRegistry<RefinableObj>* registry;
    unsigned int index = 0;
    bool exhausted = false;
};

template <class T>
nb::list _getObjSlice(ObjRegistry<T>& reg, nb::slice s)
{
    nb::list l;
    for (auto it = reg.begin(); it != reg.end(); ++it) {
        if constexpr (std::is_same_v<T, RefinableObj>)
            l.append(wrap_refinable_registry_value(**it));
        else
            l.append(nb::cast(*it, nb::rv_policy::reference));
    }
    // Apply slice using Python
    return nb::cast<nb::list>(nb::object(l).attr("__getitem__")(s));
}

template <class T>
MonteCarloObj& _getObjCastMonteCarlo(ObjRegistry<T>& reg, const unsigned int i)
{
    T* obj = &reg.GetObj(i);
    MonteCarloObj* p = dynamic_cast<MonteCarloObj*>(obj);
    if (!p) throw ObjCryst::ObjCrystException("Cannot cast to MonteCarloObj");
    return *p;
}

template <>
MonteCarloObj& _getObjCastMonteCarlo<ZAtom>(ObjRegistry<ZAtom>& reg, const unsigned int i)
{
    throw ObjCryst::ObjCrystException("Cannot cast a ZAtom to a MonteCarloObj");
}

template <class T>
void wrapObjRegistry(nb::class_<ObjRegistry<T>>& c)
{
    c
    .def("Register", &ObjRegistry<T>::Register)
    .def("DeRegister",
         nb::overload_cast<T&>(&ObjRegistry<T>::DeRegister))
    .def("DeRegister",
         nb::overload_cast<const std::string&>(&ObjRegistry<T>::DeRegister))
    .def("DeRegisterAll", &ObjRegistry<T>::DeRegisterAll)
    .def("GetNb",   &ObjRegistry<T>::GetNb)
    .def("Print",   &ObjRegistry<T>::Print)
    .def("SetName", &ObjRegistry<T>::SetName)
    .def("GetName", &ObjRegistry<T>::GetName)
    .def("Find",
         nb::overload_cast<const std::string&>(&ObjRegistry<T>::Find, nb::const_))
    .def("Find",
         nb::overload_cast<const std::string&, const std::string&, const bool>(
             &ObjRegistry<T>::Find, nb::const_))
    .def("Find",
         nb::overload_cast<const T&>(&ObjRegistry<T>::Find, nb::const_))
    .def("GetRegistryClock", &ObjRegistry<T>::GetRegistryClock,
         nb::rv_policy::reference_internal)
    .def("__str__", [](ObjRegistry<T>& r){ return obj_str(r); })
    .def("__len__", &ObjRegistry<T>::GetNb)
    .def("__getitem__", &_getObjSlice<T>)
    .def("_getObjCastMonteCarlo", &_getObjCastMonteCarlo<T>,
         nb::rv_policy::reference_internal)
    ;

    if constexpr (std::is_same_v<T, RefinableObj>) {
        nb::class_<RefinableRegistryIterator>(c, "iterator")
            .def("__iter__", [](nb::handle self) { return self; })
            .def("__next__", [](RefinableRegistryIterator& it) {
                if (it.exhausted || it.index >= it.registry->GetNb()) {
                    it.exhausted = true;
                    throw nb::stop_iteration();
                }
                return wrap_refinable_registry_value(it.registry->GetObj(it.index++));
            });
        c.def("GetObj", [](nb::handle self, unsigned int i) {
             return wrap_refinable_registry_value(nb::cast<ObjRegistry<T>&>(self).GetObj(i), self);
         })
         .def("GetObj", [](nb::handle self, const std::string& name) {
             return wrap_refinable_registry_value(nb::cast<ObjRegistry<T>&>(self).GetObj(name), self);
         })
         .def("GetObj", [](nb::handle self, const std::string& name, const std::string& cls) {
             return wrap_refinable_registry_value(nb::cast<ObjRegistry<T>&>(self).GetObj(name, cls), self);
         })
         .def("__getitem__", [](nb::handle self, unsigned int i) {
             return wrap_refinable_registry_value(nb::cast<ObjRegistry<T>&>(self).GetObj(i), self);
         })
         .def("__iter__", [](ObjRegistry<T>& r) {
             return RefinableRegistryIterator{&r};
         }, nb::keep_alive<0,1>());
    } else {
        c.def("GetObj", nb::overload_cast<const unsigned int>(&ObjRegistry<T>::GetObj),
              nb::rv_policy::reference_internal)
         .def("GetObj", nb::overload_cast<const std::string&>(&ObjRegistry<T>::GetObj),
              nb::rv_policy::reference_internal)
         .def("GetObj", nb::overload_cast<const std::string&, const std::string&>(&ObjRegistry<T>::GetObj),
              nb::rv_policy::reference_internal)
         .def("__getitem__", nb::overload_cast<const unsigned int>(&ObjRegistry<T>::GetObj),
              nb::rv_policy::reference_internal)
         .def("__iter__", [](ObjRegistry<T>& r) {
             return nb::make_iterator(nb::find(nb::type<ObjRegistry<T>>()), "iterator", r.begin(), r.end());
         }, nb::keep_alive<0,1>());
    }
}

} // namespace

void wrap_objregistry(nb::module_& m)
{
    {
        nb::class_<ObjRegistry<Crystal>> c(m, "CrystalRegistry", nb::dynamic_attr());
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<Crystal>(c);
    }
    {
        nb::class_<ObjRegistry<PowderPattern>> c(m, "PowderPatternRegistry", nb::dynamic_attr());
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<PowderPattern>(c);
    }
    {
        nb::class_<ObjRegistry<DiffractionDataSingleCrystal>> c(m, "DiffractionDataSingleCrystalRegistry", nb::dynamic_attr());
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<DiffractionDataSingleCrystal>(c);
    }
    {
        nb::class_<ObjRegistry<OptimizationObj>> c(m, "OptimizationObjRegistry", nb::dynamic_attr());
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<OptimizationObj>(c);
    }
    {
        nb::class_<ObjRegistry<RefinableObj>> c(m, "RefinableObjRegistry", nb::dynamic_attr());
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<RefinableObj>(c);
    }
    {
        nb::class_<ObjRegistry<RefObjOpt>> c(m, "RefObjOptRegistry", nb::dynamic_attr());
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<RefObjOpt>(c);
    }
    {
        nb::class_<ObjRegistry<Scatterer>> c(m, "ScattererRegistry");
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<Scatterer>(c);
    }
    {
        nb::class_<ObjRegistry<ScatteringPower>> c(m, "ScatteringPowerRegistry");
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<ScatteringPower>(c);
    }
    {
        nb::class_<ObjRegistry<ScatteringPowerAtom>> c(m, "ScatteringPowerAtomRegistry");
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<ScatteringPowerAtom>(c);
    }
    {
        nb::class_<ObjRegistry<ZAtom>> c(m, "ZAtomRegistry");
        c.def(nb::init<const std::string&>());
        wrapObjRegistry<ZAtom>(c);
    }
}
