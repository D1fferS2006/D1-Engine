// tests/assets/registry_test.cpp
//
// The registry is the one part of step 19 with a right answer, and none of it
// needs a window: what is tested here is counting, staleness, and what happens
// at the seams — a reload that fails, a file that is one of two, a handle used
// after its asset was let go.
//
// The asset type is a struct holding a string, loaded from a text file, for
// the same reason gfx::Camera is tested without OpenGL and TextureAtlas is
// tested without a texture. A registry that can only be exercised through a
// driver is a registry nobody checks.
//
// Keys here are absolute paths into the system temp directory. That is not a
// trick to get around the asset root — it is the documented behaviour, since
// asset_path() joins with a path that replaces the root when it is absolute,
// and a test that changed the global asset root would break whatever ran next.

#include "d1/assets/registry.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "tests/test.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

using d1::assets::Asset;
using d1::assets::AssetInfo;
using d1::assets::Registry;

namespace {

struct QuietLog {
    d1::LogLevel previous = d1::log_min_level();
    QuietLog() { d1::log_set_min_level(d1::LogLevel::Off); }
    ~QuietLog() { d1::log_set_min_level(previous); }
};

struct Blob {
    std::string text;
};

// A directory of its own per test, so two tests cannot write the same file and
// one failing cannot leave the next one loading yesterday's contents.
class Sandbox {
public:
    explicit Sandbox(const char* name)
        : root_(std::filesystem::temp_directory_path() / ("d1_registry_test_" + std::string(name))) {
        std::filesystem::remove_all(root_);
        std::filesystem::create_directories(root_);
    }
    ~Sandbox() { std::filesystem::remove_all(root_); }

    Sandbox(const Sandbox&)            = delete;
    Sandbox& operator=(const Sandbox&) = delete;

    std::string write(const char* name, std::string_view contents) const {
        const std::filesystem::path path = root_ / name;
        d1::write_text_file(path, contents);
        return path.generic_string();
    }

    std::string path_of(const char* name) const { return (root_ / name).generic_string(); }
    void        remove(const char* name) const { std::filesystem::remove(root_ / name); }

private:
    std::filesystem::path root_;
};

// Counts what it is asked to do, so a test can say "this was built once" and
// not merely "this has the right contents".
struct Recorder {
    int                      loads   = 0;
    int                      retires = 0;
    std::vector<std::string> retired_text;

    Registry<Blob> make_registry() {
        Registry<Blob> registry(
            [this](const std::filesystem::path& file, std::vector<std::filesystem::path>& reads) {
                ++loads;
                reads.push_back(file);
                const std::optional<std::string> text = d1::read_text_file(file);
                if (!text) return std::optional<Blob>{};
                if (*text == "BROKEN") return std::optional<Blob>{};  // a decode that fails
                return std::optional<Blob>{ Blob{ *text } };
            },
            [this](Blob& blob) {
                ++retires;
                retired_text.push_back(blob.text);
            });
        // Nothing here should have to wait a quarter of a second to see a save.
        registry.set_poll_interval(0.0);
        return registry;
    }
};

}  // namespace

// The whole reason the thing exists: the second request for a file already in
// memory must not go near the disk. A 512x512 PNG costs 5.8 ms to decode, so
// the difference between one build and two is a third of a frame.
D1_TEST(registry_loads_once_and_counts_every_holder) {
    Sandbox        box("load_once");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const std::string key = box.write("level.txt", "first");

    const Asset<Blob> a = registry.load(key);
    const Asset<Blob> b = registry.load(key);

    REQUIRE(a.valid());
    CHECK(a == b);
    CHECK_EQ(recorder.loads, 1);
    CHECK_EQ(registry.ref_count(a), 2);
    CHECK_EQ(registry.size(), 1u);

    const Blob* blob = registry.get(a);
    REQUIRE(blob != nullptr);
    CHECK_EQ(blob->text, "first");
    CHECK_EQ(registry.revision(a), 1u);
    CHECK_EQ(registry.info(a).watched, 1);
}

// Three separate guards in one place, and the third is the one mutation
// testing goes for: releasing more often than you loaded must not drive the
// count below zero, because the next load would then never free anything.
D1_TEST(registry_frees_only_when_the_last_holder_lets_go) {
    Sandbox        box("release");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const std::string key = box.write("shared.txt", "held");
    const Asset<Blob> a   = registry.load(key);
    registry.load(key);

    registry.release(a);
    CHECK_EQ(registry.ref_count(a), 1);
    CHECK(registry.get(a) != nullptr);
    CHECK_EQ(recorder.retires, 0);

    registry.release(a);
    CHECK_EQ(recorder.retires, 1);
    CHECK(registry.get(a) == nullptr);   // the handle is stale, cleanly
    CHECK_EQ(registry.size(), 0u);
    CHECK(!registry.contains(key));

    // Releasing it again, and releasing something never loaded, are both
    // nothing rather than a count that wraps around.
    registry.release(a);
    registry.release(Asset<Blob>{});
    CHECK_EQ(recorder.retires, 1);
    CHECK_EQ(registry.ref_count(a), 0);

    // And the key is free again: loading it builds a new one.
    const Asset<Blob> again = registry.load(key);
    CHECK(again.valid());
    CHECK_EQ(recorder.loads, 2);
    CHECK(!(again == a));  // a new generation, so the old handle stays stale
    CHECK(registry.get(a) == nullptr);
}

// The decision the whole design hangs off. A reload replaces the thing behind
// the name and everything holding it keeps working — so the handle survives
// and the revision, not the generation, is what moved.
D1_TEST(registry_reload_keeps_the_handle_and_counts_a_revision) {
    Sandbox        box("reload");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const std::string key = box.write("live.txt", "before");
    const Asset<Blob> a   = registry.load(key);
    REQUIRE(a.valid());
    CHECK_EQ(registry.revision(a), 1u);

    CHECK_EQ(registry.reload_changed(), 0);  // nothing has changed yet

    box.write("live.txt", "after");
    CHECK_EQ(registry.reload_changed(), 1);

    // Same handle, same generation, new contents.
    const Blob* blob = registry.get(a);
    REQUIRE(blob != nullptr);
    CHECK_EQ(blob->text, "after");
    CHECK_EQ(registry.revision(a), 2u);
    CHECK_EQ(registry.ref_count(a), 1);
    CHECK_EQ(recorder.retires, 1);
    REQUIRE_EQ(recorder.retired_text.size(), 1u);
    CHECK_EQ(recorder.retired_text[0], "before");  // retired while still itself

    // And it settles: a second poll with nothing changed rebuilds nothing.
    CHECK_EQ(registry.reload_changed(), 0);
    CHECK_EQ(registry.revision(a), 2u);
}

// An editor saving a file leaves it half-written for a millisecond or two, and
// a watch can fire in exactly that window. A registry that dropped the asset
// would blank the screen at random on every save.
D1_TEST(registry_keeps_the_last_good_value_when_a_reload_fails) {
    const QuietLog quiet;

    Sandbox        box("failed_reload");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const std::string key = box.write("fragile.txt", "good");
    const Asset<Blob> a   = registry.load(key);
    REQUIRE(a.valid());

    box.write("fragile.txt", "BROKEN");
    CHECK_EQ(registry.reload_changed(), 0);  // it tried, and it did not count

    const Blob* blob = registry.get(a);
    REQUIRE(blob != nullptr);
    CHECK_EQ(blob->text, "good");
    CHECK_EQ(registry.revision(a), 1u);
    // Nothing was retired, because nothing stopped being the live value. This
    // is what stops a failed reload silencing a playing sound.
    CHECK_EQ(recorder.retires, 0);

    // A file that disappears entirely is the same case.
    box.remove("fragile.txt");
    registry.reload_changed();
    CHECK(registry.get(a) != nullptr);
    CHECK_EQ(registry.get(a)->text, "good");

    // And when the save finishes, it recovers on the next poll.
    box.write("fragile.txt", "repaired");
    CHECK_EQ(registry.reload_changed(), 1);
    CHECK_EQ(registry.get(a)->text, "repaired");
    CHECK_EQ(registry.revision(a), 2u);
}

// A shader is two files behind one name, which is the only thing that actually
// makes it a special case. Both watches must be read before anything is
// rebuilt: stopping at the first one that fired leaves the second file's
// timestamp unread, and it reports the same save again on the next poll.
D1_TEST(registry_polls_every_watched_file_before_rebuilding_once) {
    Sandbox  box("two_files");
    int      loads = 0;
    Registry<Blob> registry(
        [&](const std::filesystem::path& file, std::vector<std::filesystem::path>& reads) {
            ++loads;
            std::filesystem::path head = file;
            std::filesystem::path tail = file;
            head += ".head";
            tail += ".tail";
            reads.push_back(head);
            reads.push_back(tail);
            const std::optional<std::string> a = d1::read_text_file(head);
            const std::optional<std::string> b = d1::read_text_file(tail);
            if (!a || !b) return std::optional<Blob>{};
            // Rejected on contents rather than on the file being absent. A
            // file that vanishes is never reported as changed by FileWatch, so
            // deleting one cannot exercise a watch at all.
            if (*a == "BROKEN" || *b == "BROKEN") return std::optional<Blob>{};
            return std::optional<Blob>{ Blob{ *a + "/" + *b } };
        });
    registry.set_poll_interval(0.0);

    box.write("pair.head", "one");
    box.write("pair.tail", "two");

    const Asset<Blob> a = registry.load(box.path_of("pair"));
    REQUIRE(a.valid());
    CHECK_EQ(registry.get(a)->text, "one/two");
    CHECK_EQ(registry.info(a).watched, 2);

    // One save touches both halves, the way writing a shader pair does.
    box.write("pair.head", "ONE");
    box.write("pair.tail", "TWO");

    CHECK_EQ(registry.reload_changed(), 1);
    CHECK_EQ(loads, 2);
    CHECK_EQ(registry.get(a)->text, "ONE/TWO");

    // The seam: if only the first watch had been read, the second would fire
    // here and rebuild for a save that was already handled.
    CHECK_EQ(registry.reload_changed(), 0);
    CHECK_EQ(loads, 2);

    // And changing only the second half still reloads.
    box.write("pair.tail", "three");
    CHECK_EQ(registry.reload_changed(), 1);
    CHECK_EQ(registry.get(a)->text, "ONE/three");

    // The case the short-circuit actually shows up in, which the checks above
    // could not see: a rebuild that **fails** keeps its watches rather than
    // replacing them, so a watch left unread reports the same save again. One
    // save of a shader that does not compile should try once, not once per
    // file.
    const QuietLog quiet;
    box.write("pair.head", "BROKEN");   // both halves saved, one of them bad
    box.write("pair.tail", "four");
    const int before = loads;

    CHECK_EQ(registry.reload_changed(), 0);
    CHECK_EQ(loads, before + 1);        // it tried once

    // And does not try again for the same save. This is the check the
    // short-circuit actually fails: a rebuild that fails keeps its watches, so
    // a watch whose timestamp was never read fires on the next poll and the
    // rebuild happens once per file instead of once. One press of Ctrl-S on a
    // shader that does not compile should print its errors once.
    CHECK_EQ(registry.reload_changed(), 0);
    CHECK_EQ(loads, before + 1);
    CHECK_EQ(registry.get(a)->text, "ONE/three");
}

// Two spellings of one path are one file, and a registry that believed
// otherwise would decode it twice and hot-reload only one of the two copies.
D1_TEST(registry_treats_two_spellings_of_a_path_as_one_asset) {
    Sandbox        box("normalise");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const std::string key = box.write("tiles.txt", "shared");

    const Asset<Blob> plain  = registry.load(key);
    const Asset<Blob> dotted = registry.load(key.substr(0, key.rfind('/') + 1) + "./tiles.txt");
    const Asset<Blob> around =
        registry.load(key.substr(0, key.rfind('/') + 1) + "nowhere/../tiles.txt");

    CHECK(plain == dotted);
    CHECK(plain == around);
    CHECK_EQ(recorder.loads, 1);
    CHECK_EQ(registry.ref_count(plain), 3);
    CHECK_EQ(registry.size(), 1u);
}

// Assets that were built rather than loaded — a generated texture, a sound
// synthesised in code — come in this way, and replacing one has to behave like
// a reload rather than like a second asset.
D1_TEST(registry_accepts_assets_that_were_built_rather_than_loaded) {
    Sandbox        box("insert");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const Asset<Blob> made = registry.insert("generated/noise", Blob{ "v1" });
    REQUIRE(made.valid());
    CHECK_EQ(recorder.loads, 0);         // nothing was read
    CHECK_EQ(registry.info(made).watched, 0);  // and nothing is watched
    CHECK_EQ(registry.revision(made), 1u);
    // Exactly one holder, the same as a load. Zero would mean the first
    // release() freed something nobody had let go of.
    CHECK_EQ(registry.ref_count(made), 1);

    const Asset<Blob> replaced = registry.insert("generated/noise", Blob{ "v2" });
    CHECK(replaced == made);             // same handle, as a reload would be
    CHECK_EQ(registry.get(made)->text, "v2");
    CHECK_EQ(registry.revision(made), 2u);
    CHECK_EQ(recorder.retires, 1);
    CHECK_EQ(recorder.retired_text[0], "v1");

    // It does not grow a watch it cannot have, and reloading it is a no-op
    // rather than a load of a file that is not there.
    CHECK_EQ(registry.reload_changed(), 0);

    // And inserting over something that *was* loaded has to take its watches
    // away with it. Leaving them would let the file on disk quietly reload
    // over the top of what was just put there — the insert would look like it
    // worked and then undo itself a quarter of a second later.
    const std::string key     = box.write("replaced.txt", "from disk");
    const Asset<Blob> loaded  = registry.load(key);
    REQUIRE_EQ(registry.info(loaded).watched, 1);

    const Asset<Blob> overridden = registry.insert(key, Blob{ "by hand" });
    CHECK(overridden == loaded);
    CHECK_EQ(registry.info(loaded).watched, 0);
    CHECK_EQ(registry.get(loaded)->text, "by hand");

    box.write("replaced.txt", "from disk again");
    CHECK_EQ(registry.reload_changed(), 0);
    CHECK_EQ(registry.get(loaded)->text, "by hand");
}

// Everything a handle can be asked after its asset is gone. Each of these is a
// place where returning a pointer into a freed slot would look like it worked.
D1_TEST(registry_answers_safely_for_a_handle_it_no_longer_has) {
    Sandbox        box("stale");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const std::string key = box.write("gone.txt", "here");
    const Asset<Blob> a   = registry.load(key);
    registry.release(a);

    CHECK(registry.get(a) == nullptr);
    CHECK(static_cast<const Registry<Blob>&>(registry).get(a) == nullptr);
    CHECK_EQ(registry.revision(a), 0u);
    CHECK_EQ(registry.ref_count(a), 0);
    CHECK_EQ(registry.info(a).watched, 0);
    CHECK(registry.info(a).key.empty());
    CHECK(!registry.reload(a));

    registry.retain(a);                  // nothing to retain
    CHECK_EQ(registry.ref_count(a), 0);

    // A default handle has never named anything and must answer the same way.
    const Asset<Blob> never;
    CHECK(!never.valid());
    CHECK(registry.get(never) == nullptr);
    CHECK(!registry.reload(never));
}

// A key that fails to load is not remembered, which is the cost the header
// charges for having no half-alive state: no handle that is valid but empty,
// and no slot holding a default-constructed asset. What it buys instead is
// that a retry actually retries.
D1_TEST(registry_does_not_remember_a_key_that_failed_to_load) {
    const QuietLog quiet;

    Sandbox        box("failed_load");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const std::string key = box.path_of("never_written.txt");

    CHECK(!registry.load(key).valid());
    CHECK_EQ(registry.size(), 0u);
    CHECK(!registry.contains(key));
    CHECK_EQ(recorder.loads, 1);

    // Asking again asks the disk again rather than answering from a cache of
    // the failure. That is what makes the next line work.
    CHECK(!registry.load(key).valid());
    CHECK_EQ(recorder.loads, 2);

    box.write("never_written.txt", "here now");
    const Asset<Blob> a = registry.load(key);
    REQUIRE(a.valid());
    CHECK_EQ(registry.get(a)->text, "here now");
    CHECK_EQ(registry.revision(a), 1u);
    CHECK_EQ(registry.ref_count(a), 1);
}

// find() is the lookup that does not commit you to anything, and the one place
// where accidentally counting a holder would leak every asset in the game.
D1_TEST(registry_find_looks_without_taking_hold) {
    Sandbox        box("find");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const std::string key = box.write("seen.txt", "x");
    CHECK(!registry.find(key).valid());
    CHECK(!registry.contains(key));

    const Asset<Blob> a = registry.load(key);
    CHECK(registry.find(key) == a);
    CHECK(registry.contains(key));
    CHECK_EQ(registry.ref_count(a), 1);   // still one, not two
    CHECK_EQ(recorder.loads, 1);
}

// A registry with no loader is the state a sound registry is in before it has
// been told about the audio device — see library.h. It must refuse rather than
// hand back a handle to a default-constructed asset.
D1_TEST(registry_with_no_loader_refuses_rather_than_inventing) {
    const QuietLog quiet;

    Registry<Blob> registry;
    CHECK(!registry.has_loader());
    CHECK(!registry.load("anything.txt").valid());
    CHECK_EQ(registry.size(), 0u);

    // insert() still works, because it needs no loader at all.
    const Asset<Blob> made = registry.insert("built", Blob{ "made" });
    CHECK(made.valid());
    CHECK_EQ(registry.get(made)->text, "made");

    // And reloading what has no loader keeps what is there rather than
    // clearing it.
    CHECK(!registry.reload(made));
    CHECK(registry.get(made) != nullptr);
}

// The console's "reload everything" and the case where something the loader
// depends on changed rather than the file — texture_options, for instance.
D1_TEST(registry_reloads_on_demand_without_a_file_change) {
    Sandbox        box("forced");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const std::string key = box.write("forced.txt", "v1");
    const Asset<Blob> a   = registry.load(key);

    d1::write_text_file(key, "v2");
    CHECK(registry.reload(a));
    CHECK_EQ(registry.get(a)->text, "v2");
    CHECK_EQ(registry.revision(a), 2u);
    CHECK_EQ(recorder.loads, 2);
}

// A loader that names no files still gets its own key watched, which is what
// makes the single-file loaders one line long.
D1_TEST(registry_watches_the_key_when_the_loader_names_nothing) {
    Sandbox box("default_watch");
    int     loads = 0;

    Registry<Blob> registry([&](const std::filesystem::path& file,
                                std::vector<std::filesystem::path>&) {
        ++loads;
        const std::optional<std::string> text = d1::read_text_file(file);
        return text ? std::optional<Blob>{ Blob{ *text } } : std::optional<Blob>{};
    });
    registry.set_poll_interval(0.0);

    const std::string key = box.write("quiet.txt", "one");
    const Asset<Blob> a   = registry.load(key);
    REQUIRE(a.valid());
    CHECK_EQ(registry.info(a).watched, 1);

    box.write("quiet.txt", "two");
    CHECK_EQ(registry.reload_changed(), 1);
    CHECK_EQ(registry.get(a)->text, "two");
    CHECK_EQ(loads, 2);
}

// clear() is what a level teardown calls, and the ordering matters: every
// value is retired while it is still alive, because retiring a sound is what
// takes it out of the mixer.
D1_TEST(registry_clear_retires_everything_it_was_holding) {
    Sandbox        box("clear");
    Recorder       recorder;
    Registry<Blob> registry = recorder.make_registry();

    const Asset<Blob> a = registry.load(box.write("one.txt", "a"));
    const Asset<Blob> b = registry.load(box.write("two.txt", "b"));
    registry.load(box.path_of("one.txt"));  // a second holder, ignored by clear()

    int seen = 0;
    registry.for_each([&](Asset<Blob>) { ++seen; });
    CHECK_EQ(seen, 2);

    registry.clear();
    CHECK_EQ(recorder.retires, 2);
    CHECK_EQ(registry.size(), 0u);
    CHECK(registry.get(a) == nullptr);
    CHECK(registry.get(b) == nullptr);

    seen = 0;
    registry.for_each([&](Asset<Blob>) { ++seen; });
    CHECK_EQ(seen, 0);

    // And it is usable afterwards rather than left in a half-emptied state.
    const Asset<Blob> again = registry.load(box.path_of("one.txt"));
    CHECK(again.valid());
    CHECK_EQ(registry.get(again)->text, "a");
}
