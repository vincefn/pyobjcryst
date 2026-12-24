/*
 * pyobjcryst nanobind port — Atom bindings
 */

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>

#include <ObjCryst/ObjCryst/Atom.h>
#include <ObjCryst/ObjCryst/ScatteringPower.h>
#include <ObjCryst/RefinableObj/RefinableObj.h>

#include "nb_intrusive.hpp"

namespace nb = nanobind;
using namespace ObjCryst;

namespace {

// Helper to get ScatteringPower* from various Python types (ScatteringPowerAtom, etc.)
// Since these classes may use virtual inheritance, we extract the pointer via the concrete type
const ScatteringPower* getScatteringPowerPtr(nb::object obj)
{
    // Handle None -> nullptr (dummy atom)
    if (obj.is_none()) return nullptr;
    // Try ScatteringPowerAtom first (most common)
    try {
        return static_cast<const ScatteringPower*>(&nb::cast<ScatteringPowerAtom&>(obj));
    } catch (...) {}
    // Try ScatteringPower directly
    return &nb::cast<const ScatteringPower&>(obj);
}

} // namespace

void wrap_atom(nb::module_& m)
{
    nb::class_<Atom, Scatterer>(m, "Atom", intrusive_holder<Atom>(), nb::is_final())
        .def("__init__",
             [](Atom* self, const Atom& old) {
                 new (self) Atom(old);
             }, nb::arg("old"))
        .def("__init__",
             [](Atom* self, REAL x, REAL y, REAL z,
                const std::string& name, nb::object pow, REAL popu) {
                 const ScatteringPower* sp = getScatteringPowerPtr(pow);
                 new (self) Atom(x, y, z, name, sp, popu);
             },
             nb::arg("x"), nb::arg("y"), nb::arg("z"), nb::arg("name"),
             nb::arg("pow").none(), nb::arg("popu") = (REAL)1.0)
        .def("Init",
             [](Atom& self, REAL x, REAL y, REAL z,
                const std::string& name, nb::object pow, REAL popu) {
                 const ScatteringPower* sp = getScatteringPowerPtr(pow);
                 self.Init(x, y, z, name, sp, popu);
             },
             nb::arg("x"), nb::arg("y"), nb::arg("z"), nb::arg("name"),
             nb::arg("pow").none(), nb::arg("popu") = (REAL)1.0)
        .def("GetMass",   &Atom::GetMass)
        .def("GetRadius", &Atom::GetRadius)
        .def("IsDummy",   &Atom::IsDummy)
        .def("GetScatteringPower", [](const Atom& a){
            return a.IsDummy() ? nullptr : &a.GetScatteringPower(); })
        // GetName and other RefinableObj methods via Scatterer
        .def("GetName",     [](Atom& a) -> std::string { return std::string(a.GetName()); })
        .def("SetName",     [](Atom& a, const std::string& n) {
                                static_cast<RefinableObj&>(a).SetName(n); })
        ;
}
