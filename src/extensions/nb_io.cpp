/*
 * pyobjcryst nanobind port — IO bindings (XMLCrystTag, XMLCrystFile*)
 */

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>

#include <memory>
#include <string>
#include <sstream>
#include <vector>

#include <ObjCryst/RefinableObj/IO.h>
#include <ObjCryst/ObjCryst/IO.h>
#undef B0
#include <ObjCryst/ObjCryst/Crystal.h>
#include <ObjCryst/ObjCryst/DiffractionDataSingleCrystal.h>
#include <ObjCryst/ObjCryst/PowderPattern.h>
#include <ObjCryst/ObjCryst/ProjectRootRegistration.h>
#include <ObjCryst/RefinableObj/GlobalOptimObj.h>

#include "helpers_nb.hpp"

namespace nb = nanobind;
using namespace ObjCryst;

namespace {

void publish_root(RefinableObj& root)
{
    if (auto* c = dynamic_cast<Crystal*>(&root))
        detail::RegisterProjectRoot(*c, gCrystalRegistry);
    else if (auto* p = dynamic_cast<PowderPattern*>(&root))
        detail::RegisterProjectRoot(*p, gPowderPatternRegistry);
    else if (auto* d = dynamic_cast<DiffractionDataSingleCrystal*>(&root))
        detail::RegisterProjectRoot(*d, gDiffractionDataSingleCrystalRegistry);
    else
        throw ObjCrystException("Cannot register an object of class " + root.GetClassName());
}

} // namespace

nb::list publish_loaded(const std::vector<ObjCryst::ref<RefinableObj>>& roots)
{
    nb::list objects;
    for (const auto& root : roots) {
        publish_root(*root);
        objects.append(nb::cast(root));
    }
    return objects;
}

namespace {

// Give an optimizer to Python, with the class used there
nb::object give_optimizer(std::unique_ptr<OptimizationObj> optimizer)
{
    auto* mc = dynamic_cast<MonteCarloObj*>(optimizer.get());
    if (mc == nullptr)
        throw ObjCrystException("Cannot use this optimizer from Python: " + optimizer->GetName());
    nb::object type = nb::module_::import_("pyobjcryst.globaloptim").attr("MonteCarlo");
    nb::object result = nb::inst_take_ownership(type, mc);
    optimizer.release();
    return result;
}

nb::list _XMLCrystFileLoadAllObject(nb::object input, const bool verbose = false)
{
    MuteObjCrystUserInfo muzzle;
    CaptureStdOut gag;
    if (verbose) {
        gag.release();
        muzzle.release();
    }
    std::string s = read_pyfile_to_string(input);
    std::istringstream in(s);
    // The loaded objects can refer to those which already exist
    std::vector<ObjCryst::ref<RefinableObj>> existing;
    for (RefinableObj* obj : gTopRefinableObjRegistry)
        if (obj->has_owner()) existing.emplace_back(obj);
    LoadedObjects loaded = XMLCrystFileLoadOwnedObjects(in, existing);
    nb::list objects = publish_loaded(loaded.GetRefinableRoots());
    for (auto& optimizer : loaded.TakeOptimizerRoots()) {
        gOptimizationObjRegistry.Register(*optimizer);
        objects.append(give_optimizer(std::move(optimizer)));
    }
    return objects;
}

void _XMLCrystFileSaveGlobal(nb::object output)
{
    std::ostringstream out;
    XMLCrystFileSaveGlobal(out);
    output.attr("write")(out.str());
}

} // namespace

void wrap_io(nb::module_& m)
{
    nb::class_<XMLCrystTag>(m, "XMLCrystTag")
        .def(nb::init<const std::string&, const bool, const bool>(),
             nb::arg("tagName"), nb::arg("isEndTag") = false, nb::arg("isEmptyTag") = false)
        .def("GetName",         &XMLCrystTag::GetName)
        .def("GetClassName",    &XMLCrystTag::GetClassName)
        .def("GetNbAttribute",  &XMLCrystTag::GetNbAttribute)
        .def("AddAttribute",    &XMLCrystTag::AddAttribute,
             nb::arg("attName"), nb::arg("attValue"))
        .def("GetAttribute",    &XMLCrystTag::GetAttribute,
             nb::arg("attNum"), nb::arg("attName"), nb::arg("attValue"))
        .def("GetAttributeName", &XMLCrystTag::GetAttributeName)
        .def("GetAttributeValue",&XMLCrystTag::GetAttributeValue)
        .def("SetIsEndTag",     &XMLCrystTag::SetIsEndTag)
        .def("IsEndTag",        &XMLCrystTag::IsEndTag)
        .def("SetIsEmptyTag",   &XMLCrystTag::SetIsEmptyTag)
        .def("IsEmptyTag",      &XMLCrystTag::IsEmptyTag)
        .def("Print",           &XMLCrystTag::Print)
        .def("__str__",         [](const XMLCrystTag& t){ return obj_str(t); })
        ;

    m.def("XMLCrystFileLoadAllObject", &_XMLCrystFileLoadAllObject,
          nb::arg("file"), nb::arg("verbose") = false);
    m.def("XMLCrystFileSaveGlobal", &_XMLCrystFileSaveGlobal,
          nb::arg("file"));
}
