// The program for the T-Beam Supreme in an emulated ESP32-S3. It is the one of the board, down to the
// drivers. The chips around the processor are simulated, because the emulator has no pins.

#include <algorithm>
#include <array>
#include <string>

#include "chip.hpp"
#include "device_kit/psa_aes_gcm.hpp"
#include "driver/uart.h"
#include "esp32s3/rom/ets_sys.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "simulated_supreme.hpp"
#include "soc/timer_group_reg.h"

namespace {

constexpr uart_port_t kBench = UART_NUM_1;

// On the board the second processor core stays off. The emulator always runs it, in a loop that never
// waits, so it would never skip the time in which the first core has nothing to do.
IRAM_ATTR void Park() {
    while (true) {
        asm volatile("waiti 15");  // sleeps until an interrupt that nothing can block
    }
}

// QEMU has one watchdog for several chips, and takes over the settings only when this bit is written.
// The ESP32-S3 doesn't have it, so ESP-IDF doesn't write it, and the watchdog would never go off.
void ApplyWatchdogSettings() {
    constexpr std::uint32_t kConfigUpdate = 1U << 22U;
    constexpr std::uint32_t kKey = 0x50D83AA1;
    REG_WRITE(TIMG_WDTWPROTECT_REG(0), kKey);
    REG_WRITE(TIMG_WDTCONFIG0_REG(0), REG_READ(TIMG_WDTCONFIG0_REG(0)) | kConfigUpdate);
    REG_WRITE(TIMG_WDTWPROTECT_REG(0), 0);
}

void StartLine() {
    uart_config_t config{};
    config.baud_rate = 3'000'000;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_driver_install(kBench, 4096, 0, 0, nullptr, 0));
    ESP_ERROR_CHECK(uart_param_config(kBench, &config));
}

std::string AskBench(const std::string& question) {
    const std::string line = question + '\n';
    uart_write_bytes(kBench, line.data(), line.size());
    std::string answer;
    while (true) {
        std::array<char, 128> bytes{};
        // Never sleeps: the emulator would skip that time, and the watchdog would go off while the
        // bench is still thinking.
        const int count = uart_read_bytes(kBench, bytes.data(), bytes.size(), 0);
        if (count > 0) {
            answer.append(bytes.data(), static_cast<std::size_t>(count));
            if (answer.back() == '\n') {
                answer.pop_back();
                return answer;
            }
        }
    }
}

// For docs/test-report-m8.md.
std::string Figures(std::uint64_t boot_micros, std::uint64_t longest_step) {
    return "program " + std::to_string(sizeof(Supreme)) + " heap " +
           std::to_string(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) + " least " +
           std::to_string(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)) + " stack " +
           std::to_string(uxTaskGetStackHighWaterMark(nullptr)) + " start " +
           std::to_string(boot_micros) + " step " + std::to_string(longest_step);
}

}  // namespace

extern "C" void app_main() {
    ApplyWatchdogSettings();
    ets_set_appcpu_boot_addr(reinterpret_cast<std::uint32_t>(&Park));
    StartLine();
    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));

    static ChipClock clock;
    static ChipDelay delay;
    static DataPartition flash;
    static SimulatedSupreme board(AskBench, clock, delay, flash);
    board.Boot(static_cast<int>(esp_reset_reason()));
    const std::uint64_t from = clock.NowMicros();
    board.Program().Begin(ChipSha256, device_kit::PsaAes256Gcm(), ChipNumber());
    const std::uint64_t start = clock.NowMicros() - from;
    std::uint64_t longest = 0;
    for (std::uint32_t step = 1;; ++step) {
        board.Tick();
        const std::uint64_t before = clock.NowMicros();
        board.Program().Step();
        longest = std::max(longest, clock.NowMicros() - before);
        esp_task_wdt_reset();
        if (step % 1200 == 0) {
            board.Note(Figures(start, longest));
            longest = 0;
        }
    }
}
