#include "mastercraft/common/config.hpp"
#include "mastercraft/common/logger.hpp"
#include "mastercraft/common/result.hpp"
#include "mastercraft/common/uuid.hpp"

#include <gtest/gtest.h>
#include <filesystem>
#include <regex>

namespace {

using namespace mastercraft::common;

TEST(ResultTest, OkAndErrHoldExpectedValues) {
    auto okRes = Result<int>::ok(42);
    EXPECT_TRUE(okRes.is_ok());
    EXPECT_FALSE(okRes.is_err());
    EXPECT_EQ(okRes.value(), 42);

    auto errRes = Result<int>::err("E_FAIL", "Something failed");
    EXPECT_TRUE(errRes.is_err());
    EXPECT_FALSE(errRes.is_ok());
    EXPECT_EQ(errRes.error().code, "E_FAIL");
    EXPECT_EQ(errRes.error().message, "Something failed");
}

TEST(UuidTest, GeneratesValidRfc4122V4Format) {
    const auto u1 = generate_uuid_v4();
    const auto u2 = generate_uuid_v4();
    EXPECT_NE(u1, u2);

    const std::regex uuid_v4_regex(
        "^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$");
    EXPECT_TRUE(std::regex_match(u1, uuid_v4_regex));
    EXPECT_TRUE(std::regex_match(u2, uuid_v4_regex));
}

TEST(ConfigTest, SaveAndLoadRoundTrip) {
    const auto tempPath = std::filesystem::temp_directory_path() / "mastercraft_test_config.json";
    std::filesystem::remove(tempPath);

    AppConfig cfg;
    cfg.default_sample_rate_hz = 96000.0;
    cfg.default_buffer_size = 256;
    cfg.vst3_search_paths.emplace_back("/usr/lib/vst3");

    auto saveRes = save_config(tempPath, cfg);
    ASSERT_TRUE(saveRes.is_ok());

    auto loadRes = load_config(tempPath);
    ASSERT_TRUE(loadRes.is_ok());
    EXPECT_DOUBLE_EQ(loadRes.value().default_sample_rate_hz, 96000.0);
    EXPECT_EQ(loadRes.value().default_buffer_size, 256);
    ASSERT_EQ(loadRes.value().vst3_search_paths.size(), 1u);
    EXPECT_EQ(loadRes.value().vst3_search_paths[0], "/usr/lib/vst3");

    std::filesystem::remove(tempPath);
}

TEST(ConfigTest, MissingFileReturnsError) {
    auto res = load_config("/nonexistent/path/mastercraft_missing.json");
    EXPECT_TRUE(res.is_err());
    EXPECT_EQ(res.error().code, "CONFIG_NOT_FOUND");
}

}  // namespace
