#include "BaseModule.hpp"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>

/**
 * ComponentA supports snapshot and restore, for the tests.
 *
 * snapshot(dest) writes dest/snapshot.json with the provider name,
 * the options and the remove_source flag.
 *
 * restore(src) reads src/snapshot.json. If the options contain
 * "new_root", it writes new_root/restored.json with the provider name,
 * the source path and the content of the snapshot.
 */
class ComponentA : public BaseComponent {

    std::string m_name;

    public:

    ComponentA(const bedrock::ComponentArgs& args)
    : BaseComponent(args), m_name(args.name) {}

    static std::shared_ptr<bedrock::AbstractComponent>
        Register(const bedrock::ComponentArgs& args) {
            return std::make_shared<ComponentA>(args);
        }

    using BaseComponent::GetDependencies;

    void snapshot(const std::string& dest_path,
                  const std::string& options_json,
                  bool remove_source) override {
        std::filesystem::create_directories(dest_path);
        nlohmann::json content = {
            {"name", m_name},
            {"options", nlohmann::json::parse(options_json)},
            {"remove_source", remove_source}
        };
        std::ofstream{dest_path + "/snapshot.json"} << content.dump();
    }

    void restore(const std::string& src_path,
                 const char* options_json) override {
        std::ifstream in{src_path + "/snapshot.json"};
        if (!in.good())
            throw bedrock::Exception{"No snapshot found in {}", src_path};
        auto snapshot = nlohmann::json::parse(in);
        auto options  = nlohmann::json::parse(options_json);
        if (!options.contains("new_root")) return;
        auto new_root = options["new_root"].get<std::string>();
        std::filesystem::create_directories(new_root);
        nlohmann::json content = {
            {"name", m_name},
            {"src_path", src_path},
            {"snapshot", snapshot}
        };
        std::ofstream{new_root + "/restored.json"} << content.dump();
    }
};

BEDROCK_REGISTER_COMPONENT_TYPE(module_a, ComponentA)
