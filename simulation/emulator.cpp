#include "emulator.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <stdexcept>
#include <system_error>

namespace {

// A program that hangs keeps the emulator busy for 20 seconds of the chip, which takes longer.
constexpr int kPatienceMs = 300'000;

int Check(int result, const char* what) {
    if (result < 0) {
        throw std::system_error(errno, std::generic_category(), what);
    }
    return result;
}

void WaitFor(int file, const char* what) {
    pollfd waiting{file, POLLIN, 0};
    if (Check(poll(&waiting, 1, kPatienceMs), "poll") == 0) {
        throw std::runtime_error(what);
    }
}

}  // namespace

Emulator::Emulator(std::vector<std::string> command, const std::string& socket_path)
    : command_(std::move(command)), path_(socket_path) {
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path_.size() >= sizeof(address.sun_path)) {
        throw std::invalid_argument("the path of the socket is too long");
    }
    path_.copy(address.sun_path, path_.size());
    listener_ = Check(socket(AF_UNIX, SOCK_STREAM, 0), "socket");
    Check(fcntl(listener_, F_SETFD, FD_CLOEXEC), "fcntl");
    Check(bind(listener_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)), "bind");
    Check(listen(listener_, 1), "listen");
    command_.insert(command_.end(), {"-serial", "unix:" + path_});
}

Emulator::~Emulator() {
    CutPower();
    close(listener_);
    unlink(path_.c_str());
}

void Emulator::PowerOn() {
    std::vector<char*> arguments;
    for (std::string& argument : command_) {
        arguments.push_back(argument.data());
    }
    arguments.push_back(nullptr);
    process_ = Check(fork(), "fork");
    if (process_ == 0) {
        // Standard output belongs to the tests.
        dup2(open("/dev/null", O_RDONLY), STDIN_FILENO);
        dup2(STDERR_FILENO, STDOUT_FILENO);
        execvp(arguments[0], arguments.data());
        _exit(127);
    }
    WaitFor(listener_, "the emulator did not start");
    connection_ = Check(accept(listener_, nullptr, nullptr), "accept");
    Check(fcntl(connection_, F_SETFD, FD_CLOEXEC), "fcntl");
}

void Emulator::CutPower() {
    if (process_ > 0) {
        kill(process_, SIGKILL);
        waitpid(process_, nullptr, 0);
        process_ = -1;
        close(connection_);
        received_.clear();
    }
}

std::string Emulator::Receive() {
    while (true) {
        const std::size_t end = received_.find('\n');
        if (end != std::string::npos) {
            const std::string line = received_.substr(0, end);
            received_.erase(0, end + 1);
            return line;
        }
        WaitFor(connection_, "the chip is silent");
        std::array<char, 4096> bytes{};
        const ssize_t count = read(connection_, bytes.data(), bytes.size());
        if (count <= 0) {
            throw std::runtime_error("the emulator stopped");
        }
        received_.append(bytes.data(), static_cast<std::size_t>(count));
    }
}

void Emulator::Send(const std::string& line) {
    const std::string whole = line + '\n';
    if (write(connection_, whole.data(), whole.size()) != static_cast<ssize_t>(whole.size())) {
        throw std::runtime_error("the emulator does not listen");
    }
}
