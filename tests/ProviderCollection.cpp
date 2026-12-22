#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_all.hpp>
#include <bedrock/Server.hpp>
#include <bedrock/Client.hpp>
#include <bedrock/ServiceGroupHandle.hpp>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <set>
#include <unistd.h>

using json = nlohmann::json;
namespace fs = std::filesystem;
using bedrock::ProviderFilter;
using bedrock::ProviderInfo;

static const char* config = R"({
    "libraries": ["./libModuleA.so", "./libModuleB.so"],
    "providers": [
        {"name": "a1", "type": "module_a", "provider_id": 1, "tags": ["shard", "primary"]},
        {"name": "a2", "type": "module_a", "provider_id": 2, "tags": ["shard"]},
        {"name": "a3", "type": "module_a", "provider_id": 3, "tags": ["scratch"]},
        {"name": "b1", "type": "module_b", "provider_id": 4}
    ]
})";

static std::set<std::string> namesOf(const bedrock::ProviderCollection& c) {
    std::set<std::string> result;
    for (const auto& p : c) result.insert(p.name);
    return result;
}

static json readJSON(const fs::path& path) {
    std::ifstream in{path};
    return json::parse(in);
}

TEST_CASE("ProviderInfo::expand", "[provider-collection]") {
    ProviderInfo info{"kv", "yokan", 42, "na+sm://1-2", 3, {}};
    REQUIRE(info.expand("/pfs/{name}-{type}-{provider_id}-{rank}")
            == "/pfs/kv-yokan-42-3");
    REQUIRE(info.expand("{address}") == "na+sm://1-2");
    // Unknown tokens and other braces stay unchanged
    REQUIRE(info.expand("{\"x\": \"{rank}\"} {other} {") == "{\"x\": \"3\"} {other} {");
}

TEST_CASE("ProviderFilter::matches", "[provider-collection]") {
    ProviderInfo info{"kv", "yokan", 2, "addr1", 0, {"shard", "primary"}};
    REQUIRE(ProviderFilter{}.matches(info));
    REQUIRE(ProviderFilter{}.type("yokan").matches(info));
    REQUIRE_FALSE(ProviderFilter{}.type("warabi").matches(info));
    REQUIRE(ProviderFilter{}.types({"warabi", "yokan"}).matches(info));
    REQUIRE(ProviderFilter{}.name("kv").providerId(2).address("addr1").matches(info));
    REQUIRE_FALSE(ProviderFilter{}.name("kv").providerId(3).matches(info));
    REQUIRE(ProviderFilter{}.providerIds({1, 2}).matches(info));
    REQUIRE(ProviderFilter{}.addresses({"addr0", "addr1"}).matches(info));
    REQUIRE(ProviderFilter{}.names({"x", "kv"}).matches(info));
    // tag(): all the tags are necessary
    REQUIRE(ProviderFilter{}.tag("shard").tag("primary").matches(info));
    REQUIRE_FALSE(ProviderFilter{}.tag("shard").tag("scratch").matches(info));
    // anyTag(): one tag is sufficient
    REQUIRE(ProviderFilter{}.anyTag({"scratch", "primary"}).matches(info));
    REQUIRE_FALSE(ProviderFilter{}.anyTag({"scratch", "other"}).matches(info));
}

TEST_CASE("ServiceGroupHandle provider selection and batch operations",
          "[provider-collection]") {

    bedrock::Server server("na+sm", config);
    {
        auto engine = server.getMargoManager().getThalliumEngine();
        bedrock::Client client(engine);
        auto address = static_cast<std::string>(engine.self());
        auto sgh = client.makeServiceGroupHandle({address}, 0);

        SECTION("providers()") {
            auto providers = sgh.providers();
            REQUIRE(providers.size() == 4);
            auto it = std::find_if(providers.begin(), providers.end(),
                                   [](auto& p) { return p.name == "a1"; });
            REQUIRE(it != providers.end());
            REQUIRE(it->type == "module_a");
            REQUIRE(it->provider_id == 1);
            REQUIRE(it->address == address);
            REQUIRE(it->rank == 0);
            REQUIRE(it->tags == std::set<std::string>{"shard", "primary"});
            it = std::find_if(providers.begin(), providers.end(),
                              [](auto& p) { return p.name == "b1"; });
            REQUIRE(it != providers.end());
            REQUIRE(it->tags.empty());
        }

        SECTION("select()") {
            REQUIRE(namesOf(sgh.select(ProviderFilter{}))
                    == std::set<std::string>{"a1", "a2", "a3", "b1"});
            REQUIRE(namesOf(sgh.select(ProviderFilter{}.type("module_a")))
                    == std::set<std::string>{"a1", "a2", "a3"});
            REQUIRE(namesOf(sgh.select(ProviderFilter{}.tag("shard").tag("primary")))
                    == std::set<std::string>{"a1"});
            REQUIRE(namesOf(sgh.select(ProviderFilter{}.anyTag({"primary", "scratch"})))
                    == std::set<std::string>{"a1", "a3"});
            REQUIRE(namesOf(sgh.select(ProviderFilter{}.providerId(4)))
                    == std::set<std::string>{"b1"});
            REQUIRE(sgh.select(ProviderFilter{}.address("na+sm://nowhere")).empty());
            REQUIRE(namesOf(sgh.select([](const ProviderInfo& p) { return p.provider_id % 2 == 0; }))
                    == std::set<std::string>{"a2", "b1"});
        }

        SECTION("Set algebra") {
            auto a     = sgh.select(ProviderFilter{}.type("module_a"));
            auto shard = sgh.select(ProviderFilter{}.tag("shard"));
            auto b     = sgh.select(ProviderFilter{}.type("module_b"));
            REQUIRE(namesOf(a - sgh.select(ProviderFilter{}.tag("scratch")))
                    == std::set<std::string>{"a1", "a2"});
            REQUIRE(namesOf(a & shard) == std::set<std::string>{"a1", "a2"});
            REQUIRE(namesOf(shard | b) == std::set<std::string>{"a1", "a2", "b1"});
            // a union has no duplicates
            REQUIRE((a | shard).size() == 3);
            REQUIRE((a & b).empty());
            REQUIRE_THROWS_AS(a[3], bedrock::Exception);
        }

        SECTION("Snapshot and restore") {
            auto tmp = fs::temp_directory_path()
                     / ("bedrock-test-" + std::to_string(::getpid()));
            fs::remove_all(tmp);
            auto pfs   = (tmp / "pfs").string();
            auto local = (tmp / "local").string();

            auto shards = sgh.select(ProviderFilter{}.tag("shard"));
            REQUIRE(shards.size() == 2);
            shards.snapshot(bedrock::pathTemplate(pfs + "/shard-{rank}-{provider_id}"),
                            R"({"label": "{name}"})");
            for (auto& [name, id] : {std::pair{"a1", 1}, std::pair{"a2", 2}}) {
                auto s = readJSON(pfs + "/shard-0-" + std::to_string(id) + "/snapshot.json");
                REQUIRE(s["name"] == name);
                REQUIRE(s["options"]["label"] == name);
                REQUIRE(s["remove_source"] == false);
            }
            // a3 is not tagged "shard", so it has no snapshot
            REQUIRE_FALSE(fs::exists(pfs + "/shard-0-3"));

            // restore with a callable for the source path and new_root in the config
            shards.restore([&](const ProviderInfo& p) {
                               return pfs + "/shard-" + std::to_string(p.rank)
                                    + "-" + std::to_string(p.provider_id);
                           },
                           R"({"new_root": ")" + local + R"(/{name}"})");
            for (auto name : {"a1", "a2"}) {
                auto r = readJSON(local + "/" + name + "/restored.json");
                REQUIRE(r["name"] == name);
                REQUIRE(r["snapshot"]["name"] == name);
            }

            // module_b does not support snapshot: the error lists the provider
            auto all = sgh.select(ProviderFilter{});
            try {
                all.snapshot(bedrock::pathTemplate(pfs + "/all-{name}"));
                FAIL("snapshot should have thrown");
            } catch (const bedrock::Exception& ex) {
                std::string msg = ex.what();
                REQUIRE(msg.find("1 of 4") != std::string::npos);
                REQUIRE(msg.find("\"b1\"") != std::string::npos);
            }
            // the other providers completed their snapshot
            REQUIRE(fs::exists(pfs + "/all-a3/snapshot.json"));

            // restore from a path that does not exist
            REQUIRE_THROWS_AS(shards.restore(bedrock::pathTemplate(tmp.string() + "/none")),
                              bedrock::Exception);
            // invalid JSON configuration
            REQUIRE_THROWS_AS(shards.snapshot(bedrock::pathTemplate(pfs), "{invalid"),
                              bedrock::Exception);
            // an empty collection does nothing
            REQUIRE_NOTHROW(bedrock::ProviderCollection{}.snapshot(bedrock::pathTemplate(pfs)));

            fs::remove_all(tmp);
        }
    }
    server.finalize();
}
