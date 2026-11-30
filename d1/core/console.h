// d1/core/console.h
//
// What it does: a place to type commands at a running game, and a place for it
// to answer. Register a name and a function; typing that name calls it.
//
// Why it exists: the alternative to a console is recompiling. Changing a
// number, spawning a thing, teleporting somewhere, turning a system off to see
// whether it is the one misbehaving — each of those is either a console command
// or a thirty-second rebuild and a walk back to wherever you were. It is also
// where the answer to "what is the state of X right now" goes, which is
// otherwise a log line added and removed forever.
//
// **Commands are plain function pointers with a user pointer**, the same shape
// as platform/Window's event hook:
//
//     void spawn(void* user, int argc, const char* const* argv);
//     console.add_command("spawn", "spawn <name> [count]", spawn, &game);
//
// std::function and a template would be friendlier, and are exactly the
// machinery the code style in README.md bans. A void* is the C answer to the same
// problem, it costs one cast at the top of each handler, and it is what the
// rest of this engine already does.
//
// **No ImGui and no window.** Registering, parsing, dispatching and the output
// buffer are all plain data, so nearly all of this is tested with no context at
// all. Drawing it is platform/debug_ui.h's job.
//
// Arguments are split on whitespace, and double quotes keep spaces together:
//
//     say "hello there" 3     ->  argv = { "say", "hello there", "3" }
//
// argv[0] is the command name itself, as it is in main(), so a handler shared
// by two names can tell which one it was called as.

#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace d1 {

// argc/argv rather than a vector of strings, because a handler nearly always
// wants argv[1] and a count, and because it is the shape every programmer
// already knows the rules of.
using ConsoleCommand = void (*)(void* user, int argc, const char* const* argv);

struct ConsoleEntry {
    std::string    name;
    std::string    help;
    ConsoleCommand run  = nullptr;
    void*          user = nullptr;
};

class Console {
public:
    Console();

    // Registering a name that already exists replaces it, so a system can be
    // reloaded without its commands piling up.
    void add_command(std::string_view name, std::string_view help, ConsoleCommand handler,
                     void* user = nullptr);

    bool remove_command(std::string_view name);

    // Parses a line and runs it. Returns false if the command is unknown, in
    // which case it says so in the output rather than failing silently — a
    // console that ignores typos is maddening.
    //
    // Blank lines do nothing and return true: pressing enter twice is not an
    // error.
    bool run(std::string_view line);

    // Output. `print` adds one line; the buffer is capped, because a command in
    // a loop would otherwise eat memory until the game died.
    void print(std::string_view text);
    void clear();

    // Also send every printed line to the log, so the console can be read in
    // the terminal without the window being open — or read at all, when the
    // program is running somewhere nobody is looking at the screen.
    //
    // Off by default. It is a mirror, not a move: the in-game buffer is
    // unaffected, and `lines()` returns the same thing either way.
    void set_echo_to_log(bool enabled) { echo_to_log_ = enabled; }
    bool echo_to_log() const { return echo_to_log_; }

    std::span<const std::string> lines() const { return output_; }
    std::span<const ConsoleEntry> commands() const { return commands_; }

    // What has been typed, oldest first — for the up and down arrows. Only
    // lines that were actually run go in, and an immediate repeat is not
    // recorded twice.
    std::span<const std::string> history() const { return history_; }

    // Walks the history. `direction` is -1 for older and +1 for newer, matching
    // up and down. Returns the empty string once you walk back past the newest,
    // which is how a console gets you back to a blank line.
    std::string_view recall(int direction);
    void             reset_recall() { recall_index_ = -1; }

    // The longest prefix shared by every command starting with `prefix`, for
    // tab completion. Returns `prefix` unchanged when nothing matches.
    std::string complete(std::string_view prefix) const;

    // Splits a line the way run() does. Public because it is the part most
    // worth testing, and occasionally useful on its own.
    static std::vector<std::string> split(std::string_view line);

    static constexpr size_t max_output_lines = 512;
    static constexpr size_t max_history      = 64;

private:
    std::vector<ConsoleEntry> commands_;
    std::vector<std::string>  output_;
    std::vector<std::string>  history_;
    int                       recall_index_ = -1;
    bool                      echo_to_log_  = false;
};

}  // namespace d1
