#pragma once

#include <sys/types.h>

#include <string>
#include <vector>

#include "bench.hpp"

// Runs an emulated chip as a program of its own, and talks to its second serial port.
class Emulator : public Processor {
public:
    // `command` starts QEMU, up to the option for that serial port. `socket_path` must be free.
    Emulator(std::vector<std::string> command, const std::string& socket_path);
    ~Emulator() override;

    void PowerOn() override;
    // Stops the program at once, as a power cut stops the chip. The flash stays in its file.
    void CutPower() override;

    // Waits for a line from the chip. Throws std::runtime_error if none comes for five minutes.
    std::string Receive() override;
    void Send(const std::string& line) override;

private:
    std::vector<std::string> command_;
    std::string path_;
    int listener_ = -1;
    int connection_ = -1;
    pid_t process_ = -1;
    std::string received_;
};
