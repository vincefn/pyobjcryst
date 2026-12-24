#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <ObjCryst/ObjCryst/ZScatterer.h>
#include "helpers_nb.hpp"

namespace nb = nanobind;
using namespace ObjCryst;

void wrap_zatom(nb::module_& m)
{
    nb::class_<ZAtom>(m, "ZAtom", intrusive_holder<ZAtom>(), nb::is_weak_referenceable())
        .def("GetClassName", &ZAtom::GetClassName)
        .def("GetName", &ZAtom::GetName)
        .def("SetName", &ZAtom::SetName)
        .def("GetZScatterer", nb::overload_cast<>(&ZAtom::GetZScatterer))
        .def("GetZBondAtom", &ZAtom::GetZBondAtom)
        .def("GetZAngleAtom", &ZAtom::GetZAngleAtom)
        .def("GetZDihedralAngleAtom", &ZAtom::GetZDihedralAngleAtom)
        .def("GetZBondLength", &ZAtom::GetZBondLength)
        .def("GetZAngle", &ZAtom::GetZAngle)
        .def("GetZDihedralAngle", &ZAtom::GetZDihedralAngle)
        .def("GetOccupancy", &ZAtom::GetOccupancy)
        .def("GetScatteringPower", &ZAtom::GetScatteringPower)
        .def("SetZBondLength", &ZAtom::SetZBondLength)
        .def("SetZAngle", &ZAtom::SetZAngle)
        .def("SetZDihedralAngle", &ZAtom::SetZDihedralAngle)
        .def("SetOccupancy", &ZAtom::SetOccupancy)
        .def("SetScatteringPower", &ZAtom::SetScatteringPower)
        ;
}
