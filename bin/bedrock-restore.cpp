/*
 * (C) 2026 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 *
 * Restore a selection of providers in a group of Bedrock daemons.
 * For Yokan, give the local destination with --config '{"new_root": "..."}'.
 */
#include "ProviderSelection.hpp"
#include <iostream>

#define VALUE(string) #string
#define TO_LITERAL(string) VALUE(string)

int main(int argc, char** argv) {
    ProviderSelectionArgs args;
    TCLAP::ValueArg<std::string> src(
        "", "src", "Source path template. Tokens: {name}, {type}, "
        "{provider_id}, {address}, {rank}", true, "", "path-template");
    try {
        TCLAP::CmdLine cmd("Restore providers of Bedrock daemons", ' ',
                           TO_LITERAL(BEDROCK_VERSION));
        args.addTo(cmd);
        cmd.add(src);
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
            auto path = bedrock::pathTemplate(src.getValue());
            for (const auto& p : collection)
                spdlog::info("Restore of provider \"{}\" (id {}) at {} from {}",
                             p.name, p.provider_id, p.address, path(p));
            collection.restore(path, args.config.getValue());
            spdlog::info("Restore of {} provider(s) completed", collection.size());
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
