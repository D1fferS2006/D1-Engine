#include "d1/core/console.h"

#include "d1/core/log.h"

#include <algorithm>
#include <format>

namespace d1 {
namespace {

bool same_name(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const char ca = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] + 32) : a[i];
        const char cb = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] + 32) : b[i];
        if (ca != cb) return false;
    }
    return true;
}

// The one built-in worth having, because a console whose commands cannot be
// listed is a console you have to read the source to use.
void help_command(void* user, int argc, const char* const* argv) {
    Console& console = *static_cast<Console*>(user);

    if (argc >= 2) {
        for (const ConsoleEntry& entry : console.commands()) {
            if (same_name(entry.name, argv[1])) {
                console.print(std::format("{} — {}", entry.name, entry.help));
                return;
            }
        }
        console.print(std::format("no command called '{}'", argv[1]));
        return;
    }

    console.print(std::format("{} commands:", console.commands().size()));
    for (const ConsoleEntry& entry : console.commands()) {
        console.print(std::format("  {:<14} {}", entry.name, entry.help));
    }
}

void clear_command(void* user, int, const char* const*) {
    static_cast<Console*>(user)->clear();
}

}  // namespace

Console::Console() {
    add_command("help", "list commands, or 'help <name>' for one", &help_command, this);
    add_command("clear", "empty the output", &clear_command, this);
}

void Console::add_command(std::string_view name, std::string_view help, ConsoleCommand handler,
                          void* user) {
    if (name.empty() || handler == nullptr) return;

    for (ConsoleEntry& entry : commands_) {
        if (same_name(entry.name, name)) {
            entry.help = std::string(help);
            entry.run  = handler;
            entry.user = user;
            return;
        }
    }
    commands_.push_back({ std::string(name), std::string(help), handler, user });
}

bool Console::remove_command(std::string_view name) {
    for (size_t i = 0; i < commands_.size(); ++i) {
        if (same_name(commands_[i].name, name)) {
            commands_.erase(commands_.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

std::vector<std::string> Console::split(std::string_view line) {
    std::vector<std::string> out;
    std::string              current;
    bool                     in_quotes = false;
    bool                     has_token = false;

    for (const char c : line) {
        if (c == '"') {
            // A quote both starts a token and ends one, so `say ""` produces an
            // empty argument rather than no argument. That distinction matters
            // to a handler counting argc.
            in_quotes = !in_quotes;
            has_token = true;
        } else if (!in_quotes && (c == ' ' || c == '\t')) {
            if (has_token) {
                out.push_back(current);
                current.clear();
                has_token = false;
            }
        } else {
            current += c;
            has_token = true;
        }
    }
    if (has_token) out.push_back(current);
    return out;
}

bool Console::run(std::string_view line) {
    const std::vector<std::string> tokens = split(line);
    if (tokens.empty()) return true;   // enter on a blank line is not an error

    // Only remember lines that were actually run, and never the same line
    // twice in a row — scrolling back through ten copies of one command is
    // exactly what makes a history useless.
    const std::string typed(line);
    if (history_.empty() || history_.back() != typed) {
        history_.push_back(typed);
        if (history_.size() > max_history) history_.erase(history_.begin());
    }
    reset_recall();

    print(std::format("> {}", line));

    std::vector<const char*> argv;
    argv.reserve(tokens.size());
    for (const std::string& token : tokens) argv.push_back(token.c_str());

    for (const ConsoleEntry& entry : commands_) {
        if (same_name(entry.name, tokens[0])) {
            entry.run(entry.user, static_cast<int>(argv.size()), argv.data());
            return true;
        }
    }

    print(std::format("unknown command '{}' — try 'help'", tokens[0]));
    return false;
}

void Console::print(std::string_view text) {
    // log_message and not log_info: console output is data, and a line
    // containing a brace is a crash waiting to happen if it is handed to a
    // formatter as the format string. `help` prints one on its first line.
    if (echo_to_log_) log_message(LogLevel::Info, text);

    output_.push_back(std::string(text));
    // Capped, or a command printing in a loop eats memory until the game dies.
    if (output_.size() > max_output_lines) {
        output_.erase(output_.begin(),
                      output_.begin() +
                          static_cast<std::ptrdiff_t>(output_.size() - max_output_lines));
    }
}

void Console::clear() {
    output_.clear();
}

std::string_view Console::recall(int direction) {
    if (history_.empty()) return {};

    const int newest = static_cast<int>(history_.size()) - 1;
    if (recall_index_ < 0) {
        // Not walking yet: going back starts at the newest line, and going
        // forward has nowhere to go.
        if (direction >= 0) return {};
        recall_index_ = newest;
        return history_[static_cast<size_t>(recall_index_)];
    }

    recall_index_ += direction < 0 ? -1 : 1;
    if (recall_index_ < 0) recall_index_ = 0;          // stop at the oldest
    if (recall_index_ > newest) {                       // walked past the newest
        recall_index_ = -1;
        return {};                                      // back to a blank line
    }
    return history_[static_cast<size_t>(recall_index_)];
}

std::string Console::complete(std::string_view prefix) const {
    if (prefix.empty()) return std::string(prefix);

    std::string shared;
    bool        found = false;
    for (const ConsoleEntry& entry : commands_) {
        if (entry.name.size() < prefix.size()) continue;
        if (!same_name(std::string_view(entry.name).substr(0, prefix.size()), prefix)) continue;

        if (!found) {
            shared = entry.name;
            found  = true;
            continue;
        }
        // Keep only what this name still agrees with. Completing to the longest
        // shared prefix rather than to the first match is what makes tab useful
        // when several commands start the same way.
        size_t i = 0;
        while (i < shared.size() && i < entry.name.size() && shared[i] == entry.name[i]) ++i;
        shared.resize(i);
    }
    return found ? shared : std::string(prefix);
}

}  // namespace d1
