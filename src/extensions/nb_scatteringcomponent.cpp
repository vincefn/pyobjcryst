/*
 * pyobjcryst nanobind port — ScatteringComponent bindings
 */

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>

#include <ObjCryst/ObjCryst/ScatteringPower.h>

#include "helpers_nb.hpp"

namespace nb = nanobind;
using namespace ObjCryst;

void wrap_scatteringcomponent(nb::module_& m)
{
    nb::class_<ScatteringComponent>(m, "ScatteringComponent")
        .def(nb::init<>())
        .def("Print",         &ScatteringComponent::Print)
        .def_rw("mX",         &ScatteringComponent::mX)
        .def_rw("X",          &ScatteringComponent::mX)
        .def_rw("mY",         &ScatteringComponent::mY)
        .def_rw("Y",          &ScatteringComponent::mY)
        .def_rw("mZ",         &ScatteringComponent::mZ)
        .def_rw("Z",          &ScatteringComponent::mZ)
        .def_rw("mOccupancy", &ScatteringComponent::mOccupancy)
        .def_rw("Occupancy",  &ScatteringComponent::mOccupancy)
        .def_ro("mDynPopCorr",&ScatteringComponent::mDynPopCorr)
        .def_prop_ro("mpScattPow",
            [](const ScatteringComponent& s){ return s.mpScattPow; })
        .def("__str__", [](const ScatteringComponent& s){ return obj_str(s); })
        ;
}
