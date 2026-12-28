#include "mastercraft/project/project_repository.hpp"
#include "mastercraft/common/uuid.hpp"

#include <chrono>
#include <iomanip>
#include <sstream>

namespace mastercraft::project {

namespace {

std::string now_iso8601() {
    const auto now = std::chrono::system_clock::now();
    const auto t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_utc{};
#if defined(_WIN32)
    gmtime_s(&tm_utc, &t);
#else
    gmtime_r(&t, &tm_utc);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm_utc, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

}  // namespace

ProjectRepository::ProjectRepository(std::filesystem::path db_path)
    : db_path_(std::move(db_path)) {}

ProjectRepository::~ProjectRepository() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

mastercraft::common::Result<bool> ProjectRepository::exec_sql(const char* sql) {
    char* err_msg = nullptr;
    const int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &err_msg);
    if (rc != SQLITE_OK) {
        const std::string err = err_msg ? err_msg : "Unknown SQLite error";
        sqlite3_free(err_msg);
        return mastercraft::common::Result<bool>::err("SQLITE_EXEC_ERROR", err);
    }
    return mastercraft::common::Result<bool>::ok(true);
}

mastercraft::common::Result<bool> ProjectRepository::initialize() {
    if (db_) return mastercraft::common::Result<bool>::ok(true);

    if (db_path_.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(db_path_.parent_path(), ec);
    }

    if (sqlite3_open(db_path_.string().c_str(), &db_) != SQLITE_OK) {
        const std::string msg = db_ ? sqlite3_errmsg(db_) : "Failed to open SQLite DB";
        if (db_) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        return mastercraft::common::Result<bool>::err("SQLITE_OPEN_ERROR", msg);
    }

    constexpr const char* kSchemaSql = R"SQL(
        PRAGMA foreign_keys = ON;
        CREATE TABLE IF NOT EXISTS schema_migrations (
            version INTEGER PRIMARY KEY,
            applied_at TEXT NOT NULL
        );
        CREATE TABLE IF NOT EXISTS projects (
            project_id TEXT PRIMARY KEY,
            name TEXT NOT NULL,
            source_audio_path TEXT NOT NULL,
            created_at TEXT NOT NULL,
            updated_at TEXT NOT NULL
        );
        CREATE TABLE IF NOT EXISTS audio_analyses (
            analysis_id TEXT PRIMARY KEY,
            project_id TEXT NOT NULL REFERENCES projects(project_id) ON DELETE CASCADE,
            context TEXT NOT NULL,
            report_json TEXT NOT NULL,
            created_at TEXT NOT NULL
        );
        CREATE TABLE IF NOT EXISTS project_chains (
            project_id TEXT PRIMARY KEY REFERENCES projects(project_id) ON DELETE CASCADE,
            chain_json TEXT NOT NULL,
            updated_at TEXT NOT NULL
        );
        CREATE TABLE IF NOT EXISTS render_outputs (
            render_id TEXT PRIMARY KEY,
            project_id TEXT NOT NULL REFERENCES projects(project_id) ON DELETE CASCADE,
            output_path TEXT NOT NULL,
            samples_rendered INTEGER NOT NULL,
            passed_ceiling INTEGER NOT NULL,
            created_at TEXT NOT NULL
        );
    )SQL";

    auto res = exec_sql(kSchemaSql);
    if (res.is_err()) return res;

    const std::string mig =
        "INSERT OR IGNORE INTO schema_migrations (version, applied_at) VALUES (1, '" +
        now_iso8601() + "');";
    return exec_sql(mig.c_str());
}

mastercraft::common::Result<ProjectRecord> ProjectRepository::create_project(
    const std::string& name,
    const std::filesystem::path& source_audio_path) {
    if (!db_) {
        return mastercraft::common::Result<ProjectRecord>::err("DB_NOT_INITIALIZED", "Database not initialized.");
    }

    ProjectRecord rec;
    rec.project_id = mastercraft::common::generate_uuid_v4();
    rec.name = name;
    rec.source_audio_path = source_audio_path;
    rec.created_at = now_iso8601();
    rec.updated_at = rec.created_at;

    sqlite3_stmt* stmt = nullptr;
    constexpr const char* kSql =
        "INSERT INTO projects (project_id, name, source_audio_path, created_at, updated_at) VALUES (?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(db_, kSql, -1, &stmt, nullptr) != SQLITE_OK) {
        return mastercraft::common::Result<ProjectRecord>::err("SQLITE_PREPARE_ERROR", sqlite3_errmsg(db_));
    }

    sqlite3_bind_text(stmt, 1, rec.project_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, rec.name.c_str(), -1, SQLITE_TRANSIENT);
    const std::string src = rec.source_audio_path.string();
    sqlite3_bind_text(stmt, 3, src.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, rec.created_at.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, rec.updated_at.c_str(), -1, SQLITE_TRANSIENT);

    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        return mastercraft::common::Result<ProjectRecord>::err("SQLITE_INSERT_ERROR", sqlite3_errmsg(db_));
    }
    return mastercraft::common::Result<ProjectRecord>::ok(std::move(rec));
}

mastercraft::common::Result<ProjectRecord> ProjectRepository::get_project(const std::string& project_id) {
    if (!db_) {
        return mastercraft::common::Result<ProjectRecord>::err("DB_NOT_INITIALIZED", "Database not initialized.");
    }

    sqlite3_stmt* stmt = nullptr;
    constexpr const char* kSql =
        "SELECT project_id, name, source_audio_path, created_at, updated_at FROM projects WHERE project_id = ?;";
    if (sqlite3_prepare_v2(db_, kSql, -1, &stmt, nullptr) != SQLITE_OK) {
        return mastercraft::common::Result<ProjectRecord>::err("SQLITE_PREPARE_ERROR", sqlite3_errmsg(db_));
    }

    sqlite3_bind_text(stmt, 1, project_id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return mastercraft::common::Result<ProjectRecord>::err("PROJECT_NOT_FOUND", "Project not found: " + project_id);
    }

    ProjectRecord rec;
    rec.project_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    rec.name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    rec.source_audio_path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
    rec.created_at = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
    rec.updated_at = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
    sqlite3_finalize(stmt);

    return mastercraft::common::Result<ProjectRecord>::ok(std::move(rec));
}

mastercraft::common::Result<std::vector<ProjectRecord>> ProjectRepository::list_projects() {
    if (!db_) {
        return mastercraft::common::Result<std::vector<ProjectRecord>>::err(
            "DB_NOT_INITIALIZED", "Database not initialized.");
    }

    sqlite3_stmt* stmt = nullptr;
    constexpr const char* kSql =
        "SELECT project_id, name, source_audio_path, created_at, updated_at FROM projects ORDER BY updated_at DESC;";
    if (sqlite3_prepare_v2(db_, kSql, -1, &stmt, nullptr) != SQLITE_OK) {
        return mastercraft::common::Result<std::vector<ProjectRecord>>::err(
            "SQLITE_PREPARE_ERROR", sqlite3_errmsg(db_));
    }

    std::vector<ProjectRecord> list;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        ProjectRecord rec;
        rec.project_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        rec.name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        rec.source_audio_path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        rec.created_at = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        rec.updated_at = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
        list.push_back(std::move(rec));
    }
    sqlite3_finalize(stmt);
    return mastercraft::common::Result<std::vector<ProjectRecord>>::ok(std::move(list));
}

mastercraft::common::Result<bool> ProjectRepository::save_analysis(
    const std::string& project_id,
    const mastercraft::dsp::AnalysisReport& report) {
    if (!db_) return mastercraft::common::Result<bool>::err("DB_NOT_INITIALIZED", "Database not initialized.");

    sqlite3_stmt* stmt = nullptr;
    constexpr const char* kSql =
        "INSERT INTO audio_analyses (analysis_id, project_id, context, report_json, created_at) VALUES (?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(db_, kSql, -1, &stmt, nullptr) != SQLITE_OK) {
        return mastercraft::common::Result<bool>::err("SQLITE_PREPARE_ERROR", sqlite3_errmsg(db_));
    }

    const std::string aid = mastercraft::common::generate_uuid_v4();
    const std::string json_str = report.to_json().dump();
    const std::string ts = now_iso8601();

    sqlite3_bind_text(stmt, 1, aid.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, project_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, report.processing_context.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, json_str.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, ts.c_str(), -1, SQLITE_TRANSIENT);

    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        return mastercraft::common::Result<bool>::err("SQLITE_INSERT_ERROR", sqlite3_errmsg(db_));
    }
    return mastercraft::common::Result<bool>::ok(true);
}

mastercraft::common::Result<bool> ProjectRepository::save_chain(
    const std::string& project_id,
    const mastercraft::mastering::MasteringChain& chain) {
    if (!db_) return mastercraft::common::Result<bool>::err("DB_NOT_INITIALIZED", "Database not initialized.");

    sqlite3_stmt* stmt = nullptr;
    constexpr const char* kSql =
        "INSERT OR REPLACE INTO project_chains (project_id, chain_json, updated_at) VALUES (?, ?, ?);";
    if (sqlite3_prepare_v2(db_, kSql, -1, &stmt, nullptr) != SQLITE_OK) {
        return mastercraft::common::Result<bool>::err("SQLITE_PREPARE_ERROR", sqlite3_errmsg(db_));
    }

    const std::string json_str = chain.to_json().dump();
    const std::string ts = now_iso8601();
    sqlite3_bind_text(stmt, 1, project_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, json_str.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, ts.c_str(), -1, SQLITE_TRANSIENT);

    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        return mastercraft::common::Result<bool>::err("SQLITE_INSERT_ERROR", sqlite3_errmsg(db_));
    }
    return mastercraft::common::Result<bool>::ok(true);
}

mastercraft::common::Result<nlohmann::json> ProjectRepository::load_chain_json(const std::string& project_id) {
    if (!db_) {
        return mastercraft::common::Result<nlohmann::json>::err("DB_NOT_INITIALIZED", "Database not initialized.");
    }

    sqlite3_stmt* stmt = nullptr;
    constexpr const char* kSql = "SELECT chain_json FROM project_chains WHERE project_id = ?;";
    if (sqlite3_prepare_v2(db_, kSql, -1, &stmt, nullptr) != SQLITE_OK) {
        return mastercraft::common::Result<nlohmann::json>::err("SQLITE_PREPARE_ERROR", sqlite3_errmsg(db_));
    }

    sqlite3_bind_text(stmt, 1, project_id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return mastercraft::common::Result<nlohmann::json>::err("CHAIN_NOT_FOUND", "No saved chain for project.");
    }

    const std::string raw = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    sqlite3_finalize(stmt);
    try {
        return mastercraft::common::Result<nlohmann::json>::ok(nlohmann::json::parse(raw));
    } catch (const std::exception& e) {
        return mastercraft::common::Result<nlohmann::json>::err("CHAIN_JSON_ERROR", e.what());
    }
}

mastercraft::common::Result<bool> ProjectRepository::save_render_output(
    const std::string& project_id,
    const mastercraft::rendering::RenderReport& report) {
    if (!db_) return mastercraft::common::Result<bool>::err("DB_NOT_INITIALIZED", "Database not initialized.");

    sqlite3_stmt* stmt = nullptr;
    constexpr const char* kSql =
        "INSERT INTO render_outputs (render_id, project_id, output_path, samples_rendered, passed_ceiling, created_at) "
        "VALUES (?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(db_, kSql, -1, &stmt, nullptr) != SQLITE_OK) {
        return mastercraft::common::Result<bool>::err("SQLITE_PREPARE_ERROR", sqlite3_errmsg(db_));
    }

    const std::string rid = mastercraft::common::generate_uuid_v4();
    const std::string out_p = report.output_path.string();
    const std::string ts = now_iso8601();

    sqlite3_bind_text(stmt, 1, rid.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, project_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, out_p.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, report.samples_rendered);
    sqlite3_bind_int(stmt, 5, report.passed_ceiling_check ? 1 : 0);
    sqlite3_bind_text(stmt, 6, ts.c_str(), -1, SQLITE_TRANSIENT);

    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        return mastercraft::common::Result<bool>::err("SQLITE_INSERT_ERROR", sqlite3_errmsg(db_));
    }
    return mastercraft::common::Result<bool>::ok(true);
}

}  // namespace mastercraft::project
