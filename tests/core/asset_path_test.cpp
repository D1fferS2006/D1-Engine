// tests/core/asset_path_test.cpp
//
// asset_path() and asset_label() are pure path arithmetic — no disk is touched
// by either — so they are cheap to pin down exactly. The asset root is set and
// restored around each test so that the value CMake baked in is never disturbed
// for whatever runs next.

#include "d1/core/file.h"
#include "tests/test.h"

#include <filesystem>
#include <string>

namespace {

// Sets the asset root for as long as it is alive, then puts it back.
struct ScopedAssetRoot {
    std::filesystem::path previous = d1::asset_root();
    explicit ScopedAssetRoot(std::filesystem::path root) { d1::set_asset_root(std::move(root)); }
    ~ScopedAssetRoot() { d1::set_asset_root(previous); }
};

}  // namespace

D1_TEST(asset_path_joins_onto_the_root) {
    const ScopedAssetRoot root("/engine/assets");

    CHECK_EQ(d1::asset_path("shaders/flat.vert").generic_string(),
             std::string("/engine/assets/shaders/flat.vert"));
}

D1_TEST(asset_root_can_be_moved_at_runtime) {
    // What a shipped game does at startup: point at a folder beside the binary
    // instead of at the repository this was built from.
    const ScopedAssetRoot root("/opt/mygame/data");

    CHECK_EQ(d1::asset_root().generic_string(), std::string("/opt/mygame/data"));
    CHECK_EQ(d1::asset_path("fonts/ui.ttf").generic_string(),
             std::string("/opt/mygame/data/fonts/ui.ttf"));
}

D1_TEST(asset_label_shortens_a_path_under_the_root) {
    const ScopedAssetRoot root("/engine/assets");

    CHECK_EQ(d1::asset_label("/engine/assets/shaders/flat.vert"),
             std::string("shaders/flat.vert"));
}

D1_TEST(asset_label_leaves_a_path_outside_the_root_alone) {
    const ScopedAssetRoot root("/engine/assets");

    // Shortening this would produce "../../tmp/scratch.vert", which is longer
    // than what it replaced and harder to read.
    CHECK_EQ(d1::asset_label("/tmp/scratch.vert"), std::string("/tmp/scratch.vert"));
}

D1_TEST(asset_label_handles_the_root_itself) {
    const ScopedAssetRoot root("/engine/assets");

    // lexically_relative gives "." here, which is not a "..", so it is returned
    // as it is. The point of the test is that it does not crash or produce an
    // empty string that an error message would print as nothing at all.
    CHECK(!d1::asset_label("/engine/assets").empty());
}
