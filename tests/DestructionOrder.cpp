#include <catch2/catch_test_macros.hpp>
#include <bedrock/Server.hpp>
#include <bedrock/ProviderManager.hpp>
#include <nlohmann/json.hpp>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using json = nlohmann::json;

static const char* logFile = "destruction-order.log";

static json makeProvider(const std::string& name, uint16_t provider_id,
                         const std::string& dependency = "") {
    json provider = {
        {"name", name},
        {"type", "module_c"},
        {"provider_id", provider_id},
        {"config", {{"destruction_log", logFile}}}
    };
    if(!dependency.empty()) {
        provider["config"]["expected_provider_dependencies"]
            = json::array({{{"name", "dep"}, {"type", "module_c"}}});
        provider["dependencies"] = {{"dep", dependency}};
    }
    return provider;
}

static std::vector<std::string> readDestructionLog() {
    std::vector<std::string> names;
    std::ifstream log{logFile};
    std::string name;
    while(std::getline(log, name)) names.push_back(name);
    return names;
}

TEST_CASE("Providers are destroyed before their dependencies", "[destruction-order]") {

    std::remove(logFile);

    // C depends on B, which depends on A
    json config;
    config["libraries"] = {"./libModuleC.so"};
    config["providers"] = json::array(
        {makeProvider("A", 1), makeProvider("B", 2, "A"), makeProvider("C", 3, "B")});
    bedrock::Server server("na+sm", config.dump());
    const std::vector<std::string> expected = {"C", "B", "A"};

    SECTION("On finalization") {
        server.finalize();
        REQUIRE(readDestructionLog() == expected);
    }

    SECTION("On finalization, with a provider added at run time") {
        server.getProviderManager().addProviderFromJSON(makeProvider("D", 4, "C"));
        server.finalize();
        REQUIRE(readDestructionLog()
                == std::vector<std::string>{"D", "C", "B", "A"});
    }

    SECTION("When dependencies are deregistered first") {
        auto manager = server.getProviderManager();
        manager.deregisterProvider("A");
        manager.deregisterProvider("B");
        // C still uses B, which still uses A
        REQUIRE(readDestructionLog().empty());
        manager.deregisterProvider("C");
        REQUIRE(readDestructionLog() == expected);
        server.finalize();
    }

    SECTION("On finalization, with a handle to a local provider") {
        // D has a handle to A, which does not keep A alive by itself
        server.getProviderManager().addProviderFromJSON(makeProvider("D", 4, "A@local"));
        server.finalize();
        REQUIRE(readDestructionLog()
                == std::vector<std::string>{"D", "C", "B", "A"});
    }
}
