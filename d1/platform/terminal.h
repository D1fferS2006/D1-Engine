// d1/platform/terminal.h
//
// What it does: lets you type at the terminal the program was launched from,
// while the program keeps running. Ask it once a frame whether a line is
// waiting; it answers immediately either way and never blocks.
//
// Why it exists: the debug console is a window inside the game, which means
// reading it or typing into it requires being at the screen with a mouse. That
// is fine when you are playing and useless when you are not — a program running
// on the other side of the room, a session over ssh, or somebody else driving
// the build who can see the terminal and not the window. Pair it with
// Console::set_echo_to_log(true) and the whole console works in the terminal:
// output comes out, commands go in.
//
//     d1::TerminalInput terminal;
//     terminal.create();
//     console.set_echo_to_log(true);
//
//     while (running) {
//         std::string typed;
//         while (terminal.poll_line(typed)) console.run(typed);
//         ...
//     }
//
// **It lives in platform/ because reading a file descriptor without blocking is
// an OS call** — <poll.h> here, a different mechanism on Windows. Architectural
// rule 6: nothing outside platform/ includes an OS header, so the console in
// core/ stays plain data and this is the only file that knows how the keys got
// here.
//
// **The terminal is left in its normal mode.** No raw mode, no termios, no
// restoring anything — so a crash cannot leave the user with a shell that has
// stopped echoing what they type, which is the classic way this feature goes
// wrong. The cost is that input arrives a line at a time, when enter is
// pressed, with the terminal's own editing and no tab completion. That is the
// right trade for a debug aid.
//
// **Windows is not implemented yet.** create() says so and returns false, and
// poll_line() then always returns false, so a program that uses this still
// builds and runs there with the feature simply absent. Writing the Win32 path
// now would mean shipping code nobody can run until the first Windows build at
// the end of the project, and untested code that looks finished is worse than
// an honest gap.

#pragma once

#include <string>

namespace d1 {

class TerminalInput {
public:
    TerminalInput() = default;
    ~TerminalInput();

    TerminalInput(const TerminalInput&)            = delete;
    TerminalInput& operator=(const TerminalInput&) = delete;

    // Returns false where this is not supported, or where the program has no
    // usable standard input. Either way the program should carry on without it.
    bool create();
    void destroy();

    // Fills `line` and returns true if a whole line has been typed and entered.
    // Returns false immediately when nothing is waiting — this never blocks, so
    // it is safe to call every frame.
    //
    // A partial line is held until its newline arrives. Call it in a `while`
    // rather than an `if`: several lines can be pasted at once, and one call
    // hands back one line.
    bool poll_line(std::string& line);

    // False once standard input has ended — the terminal was closed, or the
    // program was piped input that ran out. poll_line() returns nothing after
    // that, and the program should stop asking rather than treat it as an error.
    bool ok() const { return ok_; }

private:
    std::string pending_;   // characters read but not yet ended by a newline
    bool        ok_ = false;
};

}  // namespace d1
