/*
 * (C) 2026 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 */
#ifndef __BEDROCK_PROVIDER_COLLECTION_HPP
#define __BEDROCK_PROVIDER_COLLECTION_HPP

#include <bedrock/ServiceHandle.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace bedrock {

class ServiceGroupHandle;

/**
 * @brief Description of a provider in a service group.
 * A ServiceGroupHandle makes these objects from the configuration
 * of each member of the group.
 */
struct ProviderInfo {
    std::string           name;
    std::string           type;
    uint16_t              provider_id = 0;
    std::string           address;  // Address of the process that holds the provider.
    uint64_t              rank = 0; // Index of the process in the group.
    std::set<std::string> tags;

    /**
     * @brief Replaces the tokens {name}, {type}, {provider_id},
     * {address} and {rank} in the template with the values of this
     * provider. The function keeps all other text unchanged.
     *
     * @param tmpl Template string.
     *
     * @return The expanded string.
     */
    std::string expand(const std::string& tmpl) const;
};

/**
 * @brief Function that gives a path for a provider.
 */
using PathFn = std::function<std::string(const ProviderInfo&)>;

/**
 * @brief Makes a PathFn that expands a template with ProviderInfo::expand.
 */
PathFn pathTemplate(std::string tmpl);

/**
 * @brief A ProviderFilter matches a ProviderInfo.
 *
 * The filter does an AND of all the dimensions that are set.
 * A dimension that is not set matches all the providers.
 * For name, type, provider ID and address, the filter accepts a
 * provider if its value is one of the values given (OR).
 * Each call to tag() adds a tag that the provider must have (AND).
 * anyTag() gives a set of tags; the provider must have at least one
 * of them (OR).
 */
class ProviderFilter {

  public:
    ProviderFilter& name(std::string n);
    ProviderFilter& names(std::vector<std::string> n);
    ProviderFilter& type(std::string t);
    ProviderFilter& types(std::vector<std::string> t);
    ProviderFilter& providerId(uint16_t id);
    ProviderFilter& providerIds(std::vector<uint16_t> ids);
    ProviderFilter& address(std::string a);
    ProviderFilter& addresses(std::vector<std::string> a);
    ProviderFilter& tag(std::string t);
    ProviderFilter& anyTag(std::vector<std::string> t);

    /**
     * @brief Returns true if the provider satisfies the filter.
     */
    bool matches(const ProviderInfo& info) const;

  private:
    std::optional<std::set<std::string>> m_names;
    std::optional<std::set<std::string>> m_types;
    std::optional<std::set<uint16_t>>    m_provider_ids;
    std::optional<std::set<std::string>> m_addresses;
    std::set<std::string>                m_all_tags;
    std::optional<std::set<std::string>> m_any_tags;
};

/**
 * @brief A ProviderCollection is an ordered set of providers that
 * ServiceGroupHandle::select() returns. Two entries are the same
 * provider if they have the same address and provider ID.
 *
 * The batch operations send one RPC for each provider. They start
 * all the RPCs, then wait for all of them. The waits yield to
 * Argobots, thus the RPCs run concurrently. If one or more RPCs
 * fail, the operation waits for all the RPCs and then throws one
 * Exception that lists all the failures.
 */
class ProviderCollection {

    friend class ServiceGroupHandle;

  public:
    using const_iterator = std::vector<ProviderInfo>::const_iterator;

    ProviderCollection() = default;

    size_t size() const { return m_infos.size(); }
    bool empty() const { return m_infos.empty(); }
    const ProviderInfo& operator[](size_t i) const;
    const_iterator begin() const { return m_infos.begin(); }
    const_iterator end() const { return m_infos.end(); }

    /**
     * @brief Union. The result has the entries of this collection,
     * then the entries of other that are not in this collection.
     */
    ProviderCollection operator|(const ProviderCollection& other) const;

    /**
     * @brief Intersection. The result keeps the order of this collection.
     */
    ProviderCollection operator&(const ProviderCollection& other) const;

    /**
     * @brief Difference. The result keeps the order of this collection.
     */
    ProviderCollection operator-(const ProviderCollection& other) const;

    /**
     * @brief Snapshot all the providers in the collection.
     *
     * @param dest Function that gives the destination path of each provider.
     * @param config JSON configuration. The tokens of ProviderInfo::expand
     * are expanded in each string value, for each provider.
     * @param remove_source Whether to remove the source state.
     */
    void snapshot(const PathFn& dest,
                  const std::string& config = "{}",
                  bool remove_source = false) const;

    /**
     * @brief Restore all the providers in the collection.
     *
     * @param src Function that gives the source path of each provider.
     * @param config JSON configuration. The tokens of ProviderInfo::expand
     * are expanded in each string value, for each provider.
     */
    void restore(const PathFn& src,
                 const std::string& config = "{}") const;

  private:
    std::vector<ProviderInfo>  m_infos;
    std::vector<ServiceHandle> m_handles; // m_handles[i] holds m_infos[i]

    void add(const ProviderInfo& info, const ServiceHandle& handle);
    bool contains(const ProviderInfo& info) const;
};

} // namespace bedrock

#endif
