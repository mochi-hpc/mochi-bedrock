/*
 * (C) 2026 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 *
 * Command-line options that select providers in a group of Bedrock
 * daemons. The bedrock-snapshot and bedrock-restore tools use them.
 */
#ifndef __BEDROCK_BIN_PROVIDER_SELECTION_HPP
#define __BEDROCK_BIN_PROVIDER_SELECTION_HPP

#include <bedrock/Client.hpp>
#include <bedrock/ServiceGroupHandle.hpp>
#include <tclap/CmdLine.h>
#include <spdlog/spdlog.h>
#include <string>
#include <vector>

struct ProviderSelectionArgs {

    TCLAP::UnlabeledValueArg<std::string> protocol{
        "protocol", "Protocol (e.g. ofi+tcp)", true, "na+sm", "protocol"};
    TCLAP::ValueArg<std::string> logLevel{
        "v", "verbose", "Log level (trace, debug, info, warning, error, critical, off)",
        false, "info", "level"};
    TCLAP::ValueArg<std::string> flockFile{
        "f", "flock-file", "Flock file from which to read addresses of Bedrock daemons",
        false, "", "filename"};
    TCLAP::MultiArg<std::string> addresses{
        "a", "addresses", "Address of a Bedrock daemon", false, "address"};
    TCLAP::MultiArg<std::string> types{
        "", "type", "Select providers of this type", false, "type"};
    TCLAP::MultiArg<std::string> names{
        "", "name", "Select providers with this name", false, "name"};
    TCLAP::MultiArg<int> providerIds{
        "", "provider-id", "Select providers with this provider ID", false, "id"};
    TCLAP::MultiArg<std::string> providerAddresses{
        "", "address", "Select providers in the daemon with this address", false, "address"};
    TCLAP::MultiArg<std::string> tags{
        "", "tag", "Select providers that have this tag (repeat: must have all)", false, "tag"};
    TCLAP::MultiArg<std::string> anyTags{
        "", "any-tag", "Select providers that have at least one of these tags", false, "tag"};
    TCLAP::ValueArg<std::string> config{
        "", "config", "JSON configuration for the operation. "
        "The path tokens are expanded in its string values", false, "{}", "json"};

    void addTo(TCLAP::CmdLine& cmd) {
        for (TCLAP::Arg* arg : std::initializer_list<TCLAP::Arg*>{
                 &protocol, &logLevel, &flockFile, &addresses, &types, &names,
                 &providerIds, &providerAddresses, &tags, &anyTags, &config})
            cmd.add(arg);
    }

    /**
     * Makes the ProviderFilter from the selector options.
     */
    bedrock::ProviderFilter makeFilter() const {
        bedrock::ProviderFilter filter;
        if (types.isSet()) filter.types(types.getValue());
        if (names.isSet()) filter.names(names.getValue());
        if (providerIds.isSet()) {
            std::vector<uint16_t> ids;
            for (int id : providerIds.getValue()) {
                if (id < 0 || id > 65535)
                    throw bedrock::Exception{"Invalid provider ID {}", id};
                ids.push_back(static_cast<uint16_t>(id));
            }
            filter.providerIds(ids);
        }
        if (providerAddresses.isSet()) filter.addresses(providerAddresses.getValue());
        for (const auto& t : tags.getValue()) filter.tag(t);
        if (anyTags.isSet()) filter.anyTag(anyTags.getValue());
        return filter;
    }

    /**
     * Makes the ServiceGroupHandle from the -f or -a options.
     */
    bedrock::ServiceGroupHandle makeGroup(const bedrock::Client& client) const {
        if (flockFile.isSet() == addresses.isSet())
            throw bedrock::Exception{"Specify either a Flock file (-f) or addresses (-a)"};
        if (flockFile.isSet())
            return client.makeServiceGroupHandleFromFlockFile(flockFile.getValue());
        return client.makeServiceGroupHandle(addresses.getValue());
    }

    /**
     * Selects the providers. Throws if no provider matches.
     */
    bedrock::ProviderCollection select(const bedrock::Client& client) const {
        auto collection = makeGroup(client).select(makeFilter());
        if (collection.empty())
            throw bedrock::Exception{"No provider matches the selection"};
        return collection;
    }
};

#endif
