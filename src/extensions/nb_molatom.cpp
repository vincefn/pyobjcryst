#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <sstream>
#include <ObjCryst/ObjCryst/Molecule.h>
#include <ObjCryst/ObjCryst/ScatteringPower.h>
#include "helpers_nb.hpp"

namespace nb = nanobind;
using namespace ObjCryst;

namespace {
std::string __str__(MolAtom& a)
{
    std::ostringstream s;
    s << a.GetName() << " " << a.GetX() << " " << a.GetY() << " " << a.GetZ();
    return s.str();
}
} // namespace

void wrap_molatom(nb::module_& m)
{
    nb::class_<MolAtom>(m, "MolAtom", intrusive_holder<MolAtom>(), nb::is_weak_referenceable())
        .def(nb::init<const MolAtom&>())
        .def("GetName", nb::overload_cast<>(&MolAtom::GetName, nb::const_))
        .def("SetName", &MolAtom::SetName)
        .def("GetMolecule", nb::overload_cast<>(&MolAtom::GetMolecule))
        .def("GetX", &MolAtom::GetX)
        .def("GetY", &MolAtom::GetY)
        .def("GetZ", &MolAtom::GetZ)
        .def("GetOccupancy", &MolAtom::GetOccupancy)
        .def("SetX", &MolAtom::SetX)
        .def("SetY", &MolAtom::SetY)
        .def("SetZ", &MolAtom::SetZ)
        .def("SetOccupancy", &MolAtom::SetOccupancy)
        .def("IsDummy", &MolAtom::IsDummy)
        .def("GetScatteringPower", [](const MolAtom& a){
            return a.IsDummy() ? nullptr : &a.GetScatteringPower(); })
        .def("SetIsInRing", &MolAtom::SetIsInRing)
        .def("IsInRing", &MolAtom::IsInRing)
        .def_prop_rw("X", &MolAtom::GetX, &MolAtom::SetX)
        .def_prop_rw("Y", &MolAtom::GetY, &MolAtom::SetY)
        .def_prop_rw("Z", &MolAtom::GetZ, &MolAtom::SetZ)
        .def_prop_rw("Occupancy", &MolAtom::GetOccupancy, &MolAtom::SetOccupancy)
        .def_prop_rw("x", &MolAtom::GetX, &MolAtom::SetX)
        .def_prop_rw("y", &MolAtom::GetY, &MolAtom::SetY)
        .def_prop_rw("z", &MolAtom::GetZ, &MolAtom::SetZ)
        .def_prop_rw("occ", &MolAtom::GetOccupancy, &MolAtom::SetOccupancy)
        .def("__str__", &__str__)
        .def("int_ptr", &MolAtom::int_ptr)
        ;
}
