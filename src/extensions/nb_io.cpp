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

// Objects loaded from files, which can only be found in the global registries.
// The optimizers are destroyed before the objects they use.
struct KeptObjects {
    std::vector<ObjCryst::ref<RefinableObj>> roots;
    std::vector<std::unique_ptr<OptimizationObj>> optimizers;
    void clear() { optimizers.clear(); roots.clear(); }
};

// Never destroyed: it is cleared by atexit while Python still works
KeptObjects& kept_objects()
{
    static KeptObjects* kept = new KeptObjects;
    return *kept;
}

} // namespace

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

void keep_loaded(const ObjCryst::ref<RefinableObj>& root) { kept_objects().roots.push_back(root); }

namespace {

void _XMLCrystFileLoadAllObject(nb::object input, const bool verbose = false)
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
    for (const auto& root : loaded.GetRefinableRoots()) {
        publish_root(*root);
        keep_loaded(root);
    }
    for (auto& optimizer : loaded.TakeOptimizerRoots()) {
        gOptimizationObjRegistry.Register(*optimizer);
        kept_objects().optimizers.push_back(std::move(optimizer));
    }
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
    nb::module_::import_("atexit").attr("register")(
        nb::cpp_function([]() { kept_objects().clear(); }));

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
