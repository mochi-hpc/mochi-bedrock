/*
 * (C) 2026 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 */
#ifndef __PY_BEDROCK_EXCEPTION_HPP
#define __PY_BEDROCK_EXCEPTION_HPP

#include <pybind11/pybind11.h>
#include <pybind11/gil_safe_call_once.h>
#include <bedrock/Exception.hpp>

/**
 * Translates bedrock::Exception into mochi.bedrock.exception.BedrockException
 * and sets the module's "Exception" attribute to this class.
 *
 * pybind11 exception translators are global. If each module registered its
 * own class, the module imported last would decide the Python type of all
 * the errors. A single Python class avoids this problem.
 */
inline void registerBedrockException(pybind11::module_& m) {
    namespace py11 = pybind11;
    PYBIND11_CONSTINIT static py11::gil_safe_call_once_and_store<py11::object> storage;
    auto& cls = storage.call_once_and_store_result([]() {
        return py11::module_::import("mochi.bedrock.exception").attr("BedrockException");
    }).get_stored();
    m.attr("Exception") = cls;
    py11::register_exception_translator([](std::exception_ptr p) {
        try {
            if (p) std::rethrow_exception(p);
        } catch (const bedrock::Exception& ex) {
            py11::set_error(storage.get_stored(), ex.what());
        }
    });
}

#endif
