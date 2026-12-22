/*
 * (C) 2026 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 */
#include <bedrock/ProviderCollection.hpp>
#include <bedrock/DetailedException.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace bedrock {

using json = nlohmann::json;

// ---------------------------------------------------------------------------
// ProviderInfo
// ---------------------------------------------------------------------------

std::string ProviderInfo::expand(const std::string& tmpl) const {
    const std::pair<const char*, std::string> tokens[] = {
        {"{name}",        name},
        {"{type}",        type},
        {"{provider_id}", std::to_string(provider_id)},
        {"{address}",     address},
        {"{rank}",        std::to_string(rank)}
    };
    std::string result;
    result.reserve(tmpl.size());
    size_t i = 0;
    while (i < tmpl.size()) {
        bool replaced = false;
        if (tmpl[i] == '{') {
            for (const auto& [token, value] : tokens) {
                if (tmpl.compare(i, std::char_traits<char>::length(token), token) == 0) {
                    result += value;
                    i += std::char_traits<char>::length(token);
                    replaced = true;
                    break;
                }
            }
        }
        if (!replaced) result += tmpl[i++];
    }
    return result;
}

PathFn pathTemplate(std::string tmpl) {
    return [tmpl = std::move(tmpl)](const ProviderInfo& info) {
        return info.expand(tmpl);
    };
}

// ---------------------------------------------------------------------------
// ProviderFilter
// ---------------------------------------------------------------------------

template <typename T>
static void addTo(std::optional<std::set<T>>& s, T v) {
    if (!s) s.emplace();
    s->insert(std::move(v));
}

template <typename T>
static void addAllTo(std::optional<std::set<T>>& s, std::vector<T> v) {
    if (!s) s.emplace();
    s->insert(std::make_move_iterator(v.begin()), std::make_move_iterator(v.end()));
}

ProviderFilter& ProviderFilter::name(std::string n) { addTo(m_names, std::move(n)); return *this; }
ProviderFilter& ProviderFilter::names(std::vector<std::string> n) { addAllTo(m_names, std::move(n)); return *this; }
ProviderFilter& ProviderFilter::type(std::string t) { addTo(m_types, std::move(t)); return *this; }
ProviderFilter& ProviderFilter::types(std::vector<std::string> t) { addAllTo(m_types, std::move(t)); return *this; }
ProviderFilter& ProviderFilter::providerId(uint16_t id) { addTo(m_provider_ids, id); return *this; }
ProviderFilter& ProviderFilter::providerIds(std::vector<uint16_t> ids) { addAllTo(m_provider_ids, std::move(ids)); return *this; }
ProviderFilter& ProviderFilter::address(std::string a) { addTo(m_addresses, std::move(a)); return *this; }
ProviderFilter& ProviderFilter::addresses(std::vector<std::string> a) { addAllTo(m_addresses, std::move(a)); return *this; }
ProviderFilter& ProviderFilter::tag(std::string t) { m_all_tags.insert(std::move(t)); return *this; }
ProviderFilter& ProviderFilter::anyTag(std::vector<std::string> t) { addAllTo(m_any_tags, std::move(t)); return *this; }

bool ProviderFilter::matches(const ProviderInfo& info) const {
    if (m_names && !m_names->count(info.name)) return false;
    if (m_types && !m_types->count(info.type)) return false;
    if (m_provider_ids && !m_provider_ids->count(info.provider_id)) return false;
    if (m_addresses && !m_addresses->count(info.address)) return false;
    for (const auto& t : m_all_tags)
        if (!info.tags.count(t)) return false;
    if (m_any_tags) {
        bool found = std::any_of(m_any_tags->begin(), m_any_tags->end(),
            [&](const auto& t) { return info.tags.count(t) != 0; });
        if (!found) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// ProviderCollection
// ---------------------------------------------------------------------------

const ProviderInfo& ProviderCollection::operator[](size_t i) const {
    if (i >= m_infos.size()) throw BEDROCK_DETAILED_EXCEPTION("Invalid index {}", i);
    return m_infos[i];
}

void ProviderCollection::add(const ProviderInfo& info, const ServiceHandle& handle) {
    m_infos.push_back(info);
    m_handles.push_back(handle);
}

bool ProviderCollection::contains(const ProviderInfo& info) const {
    return std::any_of(m_infos.begin(), m_infos.end(), [&](const auto& p) {
        return p.provider_id == info.provider_id && p.address == info.address;
    });
}

ProviderCollection ProviderCollection::operator|(const ProviderCollection& other) const {
    ProviderCollection result = *this;
    for (size_t i = 0; i < other.size(); ++i)
        if (!result.contains(other.m_infos[i]))
            result.add(other.m_infos[i], other.m_handles[i]);
    return result;
}

ProviderCollection ProviderCollection::operator&(const ProviderCollection& other) const {
    ProviderCollection result;
    for (size_t i = 0; i < size(); ++i)
        if (other.contains(m_infos[i]))
            result.add(m_infos[i], m_handles[i]);
    return result;
}

ProviderCollection ProviderCollection::operator-(const ProviderCollection& other) const {
    ProviderCollection result;
    for (size_t i = 0; i < size(); ++i)
        if (!other.contains(m_infos[i]))
            result.add(m_infos[i], m_handles[i]);
    return result;
}

/**
 * Expands the ProviderInfo tokens in all the string values of a JSON document.
 */
static json expandStrings(const json& j, const ProviderInfo& info) {
    if (j.is_string()) return info.expand(j.get<std::string>());
    if (j.is_object()) {
        json result = json::object();
        for (const auto& [key, value] : j.items()) result[key] = expandStrings(value, info);
        return result;
    }
    if (j.is_array()) {
        json result = json::array();
        for (const auto& value : j) result.push_back(expandStrings(value, info));
        return result;
    }
    return j;
}

static json parseConfig(const std::string& config) {
    try {
        return json::parse(config);
    } catch (const std::exception& ex) {
        throw Exception{"Invalid JSON configuration: {}", ex.what()};
    }
}

/**
 * Starts one request for each provider, then waits for all of them.
 * The start function must not block. It receives the index of the provider
 * and the AsyncRequest to fill. After all the requests completed, the function
 * throws one Exception that lists all the failures, if any.
 */
template <typename StartFn>
static void fanOut(const char* operation,
                   const std::vector<ProviderInfo>& infos,
                   StartFn&& start) {
    const auto n = infos.size();
    std::vector<AsyncRequest> reqs(n);
    std::vector<std::string>  errors(n);
    for (size_t i = 0; i < n; ++i) {
        try {
            start(i, &reqs[i]);
        } catch (const std::exception& ex) {
            errors[i] = ex.what();
        }
    }
    for (size_t i = 0; i < n; ++i) {
        if (!reqs[i].active()) continue;
        try {
            reqs[i].wait();
        } catch (const std::exception& ex) {
            errors[i] = ex.what();
        }
    }
    std::string message;
    size_t      num_failures = 0;
    for (size_t i = 0; i < n; ++i) {
        if (errors[i].empty()) continue;
        num_failures += 1;
        message += fmt::format("\n  provider \"{}\" (id {}) at {}: {}",
                               infos[i].name, infos[i].provider_id,
                               infos[i].address, errors[i]);
    }
    if (num_failures != 0)
        throw Exception{"{} failed for {} of {} provider(s):{}",
                        operation, num_failures, n, message};
}

void ProviderCollection::snapshot(const PathFn& dest,
                                  const std::string& config,
                                  bool remove_source) const {
    auto config_json = parseConfig(config);
    // Compute all the arguments first, so that an exception from dest
    // occurs before any RPC starts.
    std::vector<std::string> paths, configs;
    for (const auto& info : m_infos) {
        paths.push_back(dest(info));
        configs.push_back(expandStrings(config_json, info).dump());
    }
    fanOut("Snapshot", m_infos, [&](size_t i, AsyncRequest* req) {
        m_handles[i].snapshotProvider(m_infos[i].name, paths[i], configs[i],
                                      remove_source, req);
    });
}

void ProviderCollection::restore(const PathFn& src,
                                 const std::string& config) const {
    auto config_json = parseConfig(config);
    std::vector<std::string> paths, configs;
    for (const auto& info : m_infos) {
        paths.push_back(src(info));
        configs.push_back(expandStrings(config_json, info).dump());
    }
    fanOut("Restore", m_infos, [&](size_t i, AsyncRequest* req) {
        m_handles[i].restoreProvider(m_infos[i].name, paths[i], configs[i], req);
    });
}

} // namespace bedrock
