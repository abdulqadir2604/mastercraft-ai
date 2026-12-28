#pragma once

#include "mastercraft/common/result.hpp"
#include "mastercraft/dsp/dsp_types.hpp"
#include "mastercraft/mastering/mastering_chain.hpp"
#include "mastercraft/rendering/offline_renderer.hpp"

#include <sqlite3.h>
#include <filesystem>
#include <string>
#include <vector>

namespace mastercraft::project {

struct ProjectRecord {
    std::string project_id;
    std::string name;
    std::filesystem::path source_audio_path;
    std::string created_at;
    std::string updated_at;
};

class IProjectRepository {
public:
    virtual ~IProjectRepository() = default;
    [[nodiscard]] virtual mastercraft::common::Result<ProjectRecord> create_project(
        const std::string& name,
        const std::filesystem::path& source_audio_path) = 0;
    [[nodiscard]] virtual mastercraft::common::Result<ProjectRecord> get_project(
        const std::string& project_id) = 0;
    [[nodiscard]] virtual mastercraft::common::Result<std::vector<ProjectRecord>> list_projects() = 0;
};

class ProjectRepository final : public IProjectRepository {
public:
    explicit ProjectRepository(std::filesystem::path db_path);
    ~ProjectRepository() override;

    mastercraft::common::Result<bool> initialize();

    [[nodiscard]] mastercraft::common::Result<ProjectRecord> create_project(
        const std::string& name,
        const std::filesystem::path& source_audio_path) override;

    [[nodiscard]] mastercraft::common::Result<ProjectRecord> get_project(
        const std::string& project_id) override;

    [[nodiscard]] mastercraft::common::Result<std::vector<ProjectRecord>> list_projects() override;

    mastercraft::common::Result<bool> save_analysis(
        const std::string& project_id,
        const mastercraft::dsp::AnalysisReport& report);

    mastercraft::common::Result<bool> save_chain(
        const std::string& project_id,
        const mastercraft::mastering::MasteringChain& chain);

    mastercraft::common::Result<nlohmann::json> load_chain_json(
        const std::string& project_id);

    mastercraft::common::Result<bool> save_render_output(
        const std::string& project_id,
        const mastercraft::rendering::RenderReport& report);

private:
    mastercraft::common::Result<bool> exec_sql(const char* sql);

    std::filesystem::path db_path_;
    sqlite3* db_{nullptr};
};

}  // namespace mastercraft::project
