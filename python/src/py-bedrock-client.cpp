/*
 * (C) 2018 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 */
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/operators.h>
#include <bedrock/Client.hpp>
#include <bedrock/ServiceHandle.hpp>
#include <bedrock/ServiceGroupHandle.hpp>
#include <bedrock/ProviderCollection.hpp>
#include <bedrock/Exception.hpp>
#include "BedrockException.hpp"

namespace py11 = pybind11;
using namespace pybind11::literals;
using namespace bedrock;

struct margo_instance;
typedef struct margo_instance* margo_instance_id;
typedef py11::capsule pymargo_instance_id;

#define MID2CAPSULE(__mid)   py11::capsule((void*)(__mid), "margo_instance_id")
#define CAPSULE2MID(__caps)  (margo_instance_id)(__caps)

PYBIND11_MODULE(pybedrock_client, m) {
    m.doc() = "Bedrock client C++ extension";
    registerBedrockException(m);
    py11::class_<Client>(m, "Client")
        .def(py11::init<pymargo_instance_id>())
        .def_property_readonly("margo_instance_id",
            [](const Client& client) {
                return MID2CAPSULE(client.engine().get_margo_instance());
            })
        .def("make_service_handle",
             &Client::makeServiceHandle,
             "Create a ServiceHandle instance",
             "address"_a,
             "provider_id"_a=0)
        .def("make_service_group_handle",
             [](const Client& client,
                const std::vector<std::string>& addresses,
                uint16_t provider_id) {
                return client.makeServiceGroupHandle(addresses, provider_id);
             },
             "Create a ServiceGroupHandle instance",
             "addresses"_a,
             "provider_id"_a=0)
        .def("make_service_group_handle_from_flock_file",
             [](const Client& client,
                const std::string& groupfile,
                uint16_t provider_id) {
                return client.makeServiceGroupHandleFromFlockFile(groupfile, provider_id);
             },
             "Create a ServiceGroupHandle instance",
             "group_file"_a,
             "provider_id"_a=0);
    py11::class_<ServiceHandle>(m, "ServiceHandle")
        .def_property_readonly("client", &ServiceHandle::client)
        .def_property_readonly("address", [](const ServiceHandle& sh) {
                return static_cast<std::string>(sh.providerHandle());
            })
        .def_property_readonly("provider_id", [](const ServiceHandle& sh) {
                return sh.providerHandle().provider_id();
            })
        .def("get_config",
             [](const ServiceHandle& sh) {
                std::string config;
                sh.getConfig(&config);
                return config;
             })
        .def("query_config",
            [](const ServiceHandle& sh, const std::string& script) {
                std::string result;
                sh.queryConfig(script, &result);
                return result;
            }, "script"_a)
        .def("load_module",
            [](const ServiceHandle& sh,
               const std::string& path) {
                    sh.loadModule(path);
            }, "path"_a)
        .def("add_provider",
            [](const ServiceHandle& sh,
               const std::string& description) {
                    uint16_t provider_id_out;
                    sh.addProvider(description, &provider_id_out);
                    return provider_id_out;
            }, "description"_a)
        .def("add_pool", [](const ServiceHandle& sh, const std::string& config) {
                sh.addPool(config);
            },
            "description"_a)
        .def("remove_pool", [](const ServiceHandle& sh, const std::string& pool_name) {
                sh.removePool(pool_name);
            },
            "name"_a)
        .def("add_xstream", [](const ServiceHandle& sh, const std::string& config) {
                sh.addXstream(config);
            },
            "description"_a)
        .def("remove_xstream", [](const ServiceHandle& sh, const std::string& es_name) {
                sh.removeXstream(es_name);
            },
            "name"_a)
        .def("snapshot_provider",
             [](const ServiceHandle& sh, const std::string& provider,
                const std::string& dest_path, const std::string& config,
                bool remove_source) {
                sh.snapshotProvider(provider, dest_path, config, remove_source);
             },
             "provider"_a, "dest_path"_a, "config"_a="{}", "remove_source"_a=false)
        .def("restore_provider",
             [](const ServiceHandle& sh, const std::string& provider,
                const std::string& src_path, const std::string& config) {
                sh.restoreProvider(provider, src_path, config);
             },
             "provider"_a, "src_path"_a, "config"_a="{}")
    ;
    py11::class_<ProviderInfo>(m, "ProviderInfo")
        .def_readonly("name", &ProviderInfo::name)
        .def_readonly("type", &ProviderInfo::type)
        .def_readonly("provider_id", &ProviderInfo::provider_id)
        .def_readonly("address", &ProviderInfo::address)
        .def_readonly("rank", &ProviderInfo::rank)
        .def_readonly("tags", &ProviderInfo::tags)
        .def("expand", &ProviderInfo::expand, "template"_a)
        .def("__repr__", [](const ProviderInfo& p) {
                std::string tags;
                for(const auto& t : p.tags) tags += (tags.empty() ? "'" : ", '") + t + "'";
                return fmt::format(
                    "ProviderInfo(name='{}', type='{}', provider_id={}, "
                    "address='{}', rank={}, tags={{{}}})",
                    p.name, p.type, p.provider_id, p.address, p.rank, tags);
            })
    ;
    py11::class_<ProviderFilter>(m, "ProviderFilter")
        .def(py11::init<>())
        .def("names", &ProviderFilter::names, py11::return_value_policy::reference_internal)
        .def("types", &ProviderFilter::types, py11::return_value_policy::reference_internal)
        .def("provider_ids", &ProviderFilter::providerIds, py11::return_value_policy::reference_internal)
        .def("addresses", &ProviderFilter::addresses, py11::return_value_policy::reference_internal)
        .def("tag", &ProviderFilter::tag, py11::return_value_policy::reference_internal)
        .def("any_tag", &ProviderFilter::anyTag, py11::return_value_policy::reference_internal)
        .def("matches", &ProviderFilter::matches)
    ;
    py11::class_<ProviderCollection>(m, "ProviderCollection")
        .def(py11::init<>())
        .def("__len__", &ProviderCollection::size)
        .def("__getitem__", &ProviderCollection::operator[])
        .def("__iter__", [](const ProviderCollection& c) {
                return py11::make_iterator(c.begin(), c.end());
            }, py11::keep_alive<0, 1>())
        .def(py11::self | py11::self)
        .def(py11::self & py11::self)
        .def(py11::self - py11::self)
        // The string overloads come first: a str is a path template.
        .def("snapshot",
             [](const ProviderCollection& c, const std::string& dest,
                const std::string& config, bool remove_source) {
                c.snapshot(pathTemplate(dest), config, remove_source);
             },
             "dest"_a, "config"_a="{}", "remove_source"_a=false)
        .def("snapshot",
             [](const ProviderCollection& c, const PathFn& dest,
                const std::string& config, bool remove_source) {
                c.snapshot(dest, config, remove_source);
             },
             "dest"_a, "config"_a="{}", "remove_source"_a=false)
        .def("restore",
             [](const ProviderCollection& c, const std::string& src,
                const std::string& config) {
                c.restore(pathTemplate(src), config);
             },
             "src"_a, "config"_a="{}")
        .def("restore",
             [](const ProviderCollection& c, const PathFn& src,
                const std::string& config) {
                c.restore(src, config);
             },
             "src"_a, "config"_a="{}")
    ;
    py11::class_<ServiceGroupHandle>(m, "ServiceGroupHandle")
        .def("refresh", &ServiceGroupHandle::refresh)
        .def_property_readonly("size", &ServiceGroupHandle::size)
        .def_property_readonly("client", &ServiceGroupHandle::client)
        .def("__getitem__", &ServiceGroupHandle::operator[])
        .def("get_config",
             [](const ServiceGroupHandle& sh) {
                std::string config;
                sh.getConfig(&config);
                return config;
             })
        .def("query_config",
            [](const ServiceGroupHandle& sh, const std::string& script) {
                std::string result;
                sh.queryConfig(script, &result);
                return result;
            }, "script"_a)
        .def("providers", &ServiceGroupHandle::providers)
        .def("select",
             py11::overload_cast<const ProviderFilter&>(&ServiceGroupHandle::select, py11::const_),
             "filter"_a)
        .def("select",
             py11::overload_cast<const std::function<bool(const ProviderInfo&)>&>(
                &ServiceGroupHandle::select, py11::const_),
             "predicate"_a)
    ;
}
