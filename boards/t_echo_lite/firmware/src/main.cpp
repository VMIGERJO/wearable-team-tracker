// The program for a real T-Echo Lite. The chips and the logic are put together in echo_lite.cpp, and
// this file gives them the real wires.
#include <algorithm>

#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>

#include "device_kit/psa_aes_gcm.hpp"
#include "echo_lite.hpp"
#include "wires.hpp"

namespace {

const device* const kWatchdog = DEVICE_DT_GET(DT_ALIAS(watchdog0));

int StartWatchdog() {
    wdt_timeout_cfg config{};
    config.window.max = 20'000;
    config.flags = WDT_FLAG_RESET_SOC;
    const int channel = wdt_install_timeout(kWatchdog, &config);
    wdt_setup(kWatchdog, WDT_OPT_PAUSE_HALTED_BY_DBG);
    return channel;
}

}  // namespace

int main() {
    const int channel = StartWatchdog();

    static Output parts_power(30, true);  // 3.3 V for the chips around the processor
    static ChipClock clock;
    static ChipDelay delay;
    delay.WaitMs(50);
    static WalksFlash flash;
    static PaperSpi paper;
    static Output paper_panel(44, false);  // BS1: low chooses an SPI bus with four wires
    static Output paper_data(21, true);
    static Output paper_reset(28, true);
    static Input paper_busy(3);
    static RadioSpi radio;
    static GpsPort gps;
    static UsbPort usb;
    static Input button(24, true);
    static Cell cell;
    static EchoLite board({{paper, paper_data, paper_reset, paper_busy},
                           gps, radio, flash, usb, button, cell, clock, delay});

    board.Begin(ChipSha256, device_kit::PsaAes256Gcm(), ChipNumber());
    std::int64_t next = k_uptime_get();
    while (true) {
        next = std::max(next + static_cast<std::int64_t>(EchoLite::kStep), k_uptime_get());
        k_sleep(K_TIMEOUT_ABS_MS(next));
        std::uint64_t pulse = 0;
        if (gps.TakePulse(pulse)) {
            board.OnPulse(pulse);
        }
        board.Step();
        wdt_feed(kWatchdog, channel);
    }
}
