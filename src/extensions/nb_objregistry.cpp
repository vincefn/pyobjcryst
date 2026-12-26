/*
 * pyobjcryst nanobind port — ObjRegistry<T> bindings
 */

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>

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

namespace nb = nanobind;
using namespace ObjCryst;

namespace {

// The unique wrapper of the object, with its most derived type
template <class T>
nb::object _wrapObj(T& obj, nb::handle parent)
{
    return nb::cast(&obj, nb::rv_policy::reference_internal, parent);
}

// OptimizationObj has no Python type and does not use the shared counter
nb::object _wrapObj(OptimizationObj& obj, nb::handle parent)
{
    if (auto* mc = dynamic_cast<MonteCarloObj*>(&obj))
        return nb::cast(mc, nb::rv_policy::reference_internal, parent);
    return nb::cast(&obj, nb::rv_policy::reference_internal, parent);
}

template <class T>
using RegistryArg = nb::pointer_and_handle<ObjRegistry<T>>;

template <class T>
nb::list _getObjList(RegistryArg<T> reg)
{
    nb::list l;
    for (T* obj : *reg.p) l.append(_wrapObj(*obj, reg.h));
    return l;
}

template <class T>
nb::list _getObjSlice(RegistryArg<T> reg, nb::slice s)
{
    // Apply slice using Python
    return nb::cast<nb::list>(_getObjList<T>(reg).attr("__getitem__")(s));
}

template <class T>
nb::object _getObjIdx(RegistryArg<T> reg, const unsigned int i)
{
    return _wrapObj(reg.p->GetObj(i), reg.h);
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
    .def("GetObj", &_getObjIdx<T>)
    .def("GetObj",
         [](RegistryArg<T> r, const std::string& name) {
             return _wrapObj(r.p->GetObj(name), r.h);
         })
    .def("GetObj",
         [](RegistryArg<T> r, const std::string& name, const std::string& className) {
             return _wrapObj(r.p->GetObj(name, className), r.h);
         })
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
    .def("__getitem__", &_getObjIdx<T>)
    .def("__getitem__", &_getObjSlice<T>)
    .def("__iter__",
         [](RegistryArg<T> r) { return nb::iter(_getObjList<T>(r)); })
    .def("_getObjCastMonteCarlo", &_getObjCastMonteCarlo<T>,
         nb::rv_policy::reference_internal)
    ;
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
