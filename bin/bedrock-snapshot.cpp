/*
 * (C) 2026 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 *
 * Snapshot a selection of providers in a group of Bedrock daemons.
 */
#include "ProviderSelection.hpp"
#include <iostream>

#define VALUE(string) #string
#define TO_LITERAL(string) VALUE(string)

int main(int argc, char** argv) {
    ProviderSelectionArgs args;
    TCLAP::ValueArg<std::string> dest(
        "", "dest", "Destination path template. Tokens: {name}, {type}, "
        "{provider_id}, {address}, {rank}", true, "", "path-template");
    TCLAP::SwitchArg removeSource(
        "", "remove-source", "Remove the source state after the snapshot", false);
    try {
        TCLAP::CmdLine cmd("Snapshot providers of Bedrock daemons", ' ',
                           TO_LITERAL(BEDROCK_VERSION));
        args.addTo(cmd);
        cmd.add(dest);
        cmd.add(removeSource);
        cmd.parse(argc, argv);
    } catch (TCLAP::ArgException& e) {
        std::cerr << "error: " << e.error() << " for arg " << e.argId() << std::endl;
        return -1;
    }
    spdlog::set_level(spdlog::level::from_str(args.logLevel.getValue()));

    try {
        auto engine = thallium::engine(args.protocol.getValue(), THALLIUM_CLIENT_MODE);
        int  ret    = 0;
        try {
            bedrock::Client client(engine);
            auto collection = args.select(client);
            auto path = bedrock::pathTemplate(dest.getValue());
            for (const auto& p : collection)
                spdlog::info("Snapshot of provider \"{}\" (id {}) at {} to {}",
                             p.name, p.provider_id, p.address, path(p));
            collection.snapshot(path, args.config.getValue(), removeSource.getValue());
            spdlog::info("Snapshot of {} provider(s) completed", collection.size());
        } catch (const std::exception& e) {
            spdlog::critical(e.what());
            ret = 1;
        }
        engine.finalize();
        return ret;
    } catch (const std::exception& e) {
        spdlog::critical(e.what());
        return 1;
    }
}
