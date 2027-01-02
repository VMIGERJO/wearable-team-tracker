// The program for a real T-Beam Supreme. The chips and the logic are put together in supreme.cpp, and
// this file gives them the real wires.
#include "chip.hpp"
#include "device_kit/psa_aes_gcm.hpp"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "supreme.hpp"
#include "wires.hpp"

extern "C" void app_main() {
    ESP_LOGI("tracker", "started, reason %d", static_cast<int>(esp_reset_reason()));
    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));

    static ChipClock clock;
    static ChipDelay delay;
    static DataPartition flash;
    static ChipI2c power(I2C_NUM_1, GPIO_NUM_42, GPIO_NUM_41);
    static ChipI2c sensors(I2C_NUM_0, GPIO_NUM_17, GPIO_NUM_18);
    static MotionSpi motion;
    static RadioSpi radio;
    static GpsPort gps;
    static UsbPort usb;
    static ButtonPin sos(GPIO_NUM_0);
    static Supreme board({power, sensors, motion, gps, radio, flash, usb, sos, clock, delay});

    board.Begin(ChipSha256, device_kit::PsaAes256Gcm(), ChipNumber());
    TickType_t last = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(Supreme::kStep));
        std::uint64_t pulse = 0;
        if (gps.TakePulse(pulse)) {
            board.OnPulse(pulse);
        }
        board.Step();
        esp_task_wdt_reset();
    }
}
