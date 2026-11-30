#include "d1/platform/terminal.h"

#include "d1/core/log.h"

#if defined(_WIN32)

namespace d1 {

TerminalInput::~TerminalInput() = default;

bool TerminalInput::create() {
    log_warn("terminal input: not implemented on Windows yet — the debug console "
             "is window-only here");
    ok_ = false;
    return false;
}

void TerminalInput::destroy() {
    ok_ = false;
}

bool TerminalInput::poll_line(std::string&) {
    return false;
}

}  // namespace d1

#else

#include <poll.h>
#include <unistd.h>

#include <cerrno>

namespace d1 {
namespace {

constexpr int stdin_fd = 0;

}  // namespace

TerminalInput::~TerminalInput() {
    destroy();
}

bool TerminalInput::create() {
    // Deliberately not isatty(). A pipe or a here-document is a perfectly good
    // source of commands — it is how a scripted run drives the thing — and
    // refusing anything that is not an interactive terminal would rule that out
    // for no reason. The only real requirement is that the descriptor is open.
    pollfd probe{ stdin_fd, 0, 0 };
    if (poll(&probe, 1, 0) < 0 && errno == EBADF) {
        log_warn("terminal input: standard input is closed");
        ok_ = false;
        return false;
    }

    pending_.clear();
    ok_ = true;
    log_info("terminal input ready — type console commands here and press enter");
    return true;
}

void TerminalInput::destroy() {
    // Nothing to undo. The terminal was never put into a different mode, which
    // is the entire reason there is nothing to undo — see the header.
    pending_.clear();
    ok_ = false;
}

bool TerminalInput::poll_line(std::string& line) {
    if (!ok_) return false;

    // A line left over from the last read, before asking the OS for more: one
    // read() can deliver several lines at once, and dropping the rest would
    // lose commands that were pasted together.
    auto take_pending_line = [this, &line]() -> bool {
        const size_t newline = pending_.find('\n');
        if (newline == std::string::npos) return false;

        line = pending_.substr(0, newline);
        pending_.erase(0, newline + 1);

        // Input that came from a file written on Windows arrives with the \r
        // still attached, and a command named "help\r" matches nothing.
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    };

    if (take_pending_line()) return true;

    for (;;) {
        pollfd waiting{ stdin_fd, POLLIN, 0 };

        // Zero timeout: ask what is ready right now and return either way. This
        // is the whole point — a frame must not wait on a keyboard.
        const int ready = poll(&waiting, 1, 0);
        if (ready < 0) {
            if (errno == EINTR) continue;   // a signal, not a failure
            log_warn("terminal input: poll failed, giving up on it");
            ok_ = false;
            return false;
        }
        if (ready == 0) return false;       // nothing typed
        if ((waiting.revents & POLLIN) == 0) {
            // POLLHUP or POLLERR without POLLIN: the far end is gone.
            ok_ = false;
            return false;
        }

        char        buffer[512];
        const ssize_t count = read(stdin_fd, buffer, sizeof(buffer));
        if (count < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return false;
            log_warn("terminal input: read failed, giving up on it");
            ok_ = false;
            return false;
        }
        if (count == 0) {
            // End of input: ctrl-D, or a pipe that ran out. Not an error, and
            // not something to keep asking about.
            log_info("terminal input: end of input, no longer listening");
            ok_ = false;
            return false;
        }

        pending_.append(buffer, static_cast<size_t>(count));
        if (take_pending_line()) return true;

        // Read something, but no newline yet — a half-typed line. Hold it and
        // come back next frame rather than looping on a read that would block.
        return false;
    }
}

}  // namespace d1

#endif
