// examples/02_core/main.cpp
//
// Step 2 — the core utilities, exercised.
//
// No window and no OpenGL: this one runs in the terminal. It is here to prove
// each piece works, and to show what each one is actually for.

#include "d1/core/assert.h"
#include "d1/core/clock.h"
#include "d1/core/event.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/random.h"
#include "d1/core/slot_map.h"

#include <filesystem>
#include <string>

int main() {
    // ---------------------------------------------------------------- log
    d1::log_info("d1 core, step 2");
    d1::log_trace("trace is the quietest level");
    d1::log_warn("warnings go to stderr and flush immediately");
    d1::log_error("so do errors, in case the next thing is a crash");

    d1::log_set_min_level(d1::LogLevel::Info);
    d1::log_trace("this line is dropped - min level is Info");
    d1::log_set_min_level(d1::LogLevel::Trace);

    // -------------------------------------------------------------- assert
    // Passing asserts are silent. A failing one prints the condition, the file
    // and the line, then stops the program.
    const int health = 100;
    D1_ASSERT(health > 0, "health should be positive, got {}", health);
    D1_CHECK(health <= 100);
    d1::log_info("asserts passed (a failing one would have stopped us here)");

    // --------------------------------------------------------------- clock
    d1::Clock clock;
    // volatile, and read back afterwards, so the compiler cannot decide the
    // loop has no effect and delete the thing we are trying to time.
    volatile double busy = 0.0;
    for (int i = 0; i < 2'000'000; ++i) busy += double(i) * 0.5;
    const double busy_ms = clock.elapsed() * 1000.0;
    d1::log_info("Clock: that loop took {:.3f} ms (sum {:.0f})", busy_ms, double(busy));

    // A fixed-timestep loop, run for a simulated second. delta varies; the
    // number of physics steps does not.
    d1::FrameTimer timer(1.0 / 60.0);
    int frames = 0, fixed_steps = 0;
    while (timer.total() < 0.25) {
        timer.begin_frame();
        while (timer.step_fixed()) ++fixed_steps;
        ++frames;
    }
    d1::log_info("FrameTimer: {} frames -> {} fixed steps of {:.2f} ms (alpha now {:.2f})",
                 frames, fixed_steps, timer.fixed_dt() * 1000.0, timer.alpha());

    // ---------------------------------------------------------------- file
    const std::filesystem::path tmp =
        std::filesystem::temp_directory_path() / "d1_core_example.txt";
    if (d1::write_text_file(tmp, "written by 02_core\n")) {
        if (auto text = d1::read_text_file(tmp)) {
            d1::log_info("file: wrote and read back {} bytes", text->size());
        }
    }
    if (auto missing = d1::read_binary_file("definitely/not/here.bin"); !missing) {
        d1::log_info("file: a missing file returns empty rather than throwing");
    }
    std::filesystem::remove(tmp);

    // -------------------------------------------------------------- random
    // Same seed, same numbers — every run, every machine, every compiler.
    d1::Random rng(12345);
    d1::log_info("random(seed 12345): {} {} {}",
                 rng.range_int(1, 6), rng.range_int(1, 6), rng.range_int(1, 6));
    d1::Random again(12345);
    D1_CHECK(again.range_int(1, 6) == d1::Random(12345).range_int(1, 6));
    d1::log_info("random: the same seed reproduced the same roll");

    // ------------------------------------------------------------ slot map
    d1::SlotMap<std::string> enemies;
    const d1::Handle goblin = enemies.insert("goblin");
    const d1::Handle troll  = enemies.insert("troll");
    d1::log_info("slotmap: {} live, goblin = '{}'", enemies.size(), *enemies.get(goblin));

    // The point of the whole class: kill the goblin, and a handle someone else
    // is still holding reports that it is gone instead of pointing at garbage.
    enemies.remove(goblin);
    D1_CHECK(enemies.get(goblin) == nullptr);
    d1::log_info("slotmap: after removal the old handle returns null, not garbage");

    // The freed slot gets reused — and the stale handle still does not match it.
    const d1::Handle orc = enemies.insert("orc");
    D1_CHECK(orc.index == goblin.index);
    D1_CHECK(enemies.get(goblin) == nullptr);
    d1::log_info("slotmap: slot {} reused by '{}', stale handle still rejected",
                 orc.index, *enemies.get(orc));

    // And the handle to something that was never touched is unaffected by any
    // of it — which is the half that makes the class usable rather than merely
    // safe.
    D1_CHECK(enemies.get(troll) != nullptr);
    d1::log_info("slotmap: the troll's handle never noticed, still '{}'",
                 *enemies.get(troll));

    enemies.for_each([](d1::Handle h, std::string& name) {
        d1::log_trace("  live: slot {} gen {} = {}", h.index, h.generation, name);
    });

    // --------------------------------------------------------------- event
    d1::Event<int, const std::string&> on_damage;
    const d1::Handle hud = on_damage.subscribe([](int amount, const std::string& who) {
        d1::log_info("  hud: {} took {} damage", who, amount);
    });
    on_damage.subscribe([](int amount, const std::string&) {
        if (amount > 20) d1::log_info("  audio: play a big hit");
    });

    d1::log_info("event: emitting to {} listeners", on_damage.listener_count());
    on_damage.emit(35, "troll");

    on_damage.unsubscribe(hud);
    d1::log_info("event: hud unsubscribed, {} left", on_damage.listener_count());
    on_damage.emit(5, "troll");

    d1::log_info("all seven core utilities work");
    return 0;
}
