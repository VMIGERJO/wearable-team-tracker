#include "chip.hpp"

#include "esp_check.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "psa/crypto.h"

std::uint64_t ChipClock::NowMicros() { return static_cast<std::uint64_t>(esp_timer_get_time()); }

void ChipDelay::WaitMs(std::uint32_t milliseconds) {
    // One tick more, because the first one may be almost over.
    vTaskDelay(pdMS_TO_TICKS(milliseconds) + 1);
}

DataPartition::DataPartition()
    : partition_(esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY,
                                          "walks")) {
    configASSERT(partition_ != nullptr);
}

bool DataPartition::Read(std::size_t offset, std::uint8_t* data, std::size_t size) {
    return esp_partition_read(partition_, offset, data, size) == ESP_OK;
}

bool DataPartition::Write(std::size_t offset, const std::uint8_t* data, std::size_t size) {
    return esp_partition_write(partition_, offset, data, size) == ESP_OK;
}

bool DataPartition::EraseSector(std::size_t offset) {
    return esp_partition_erase_range(partition_, offset, device_kit::kSectorSize) == ESP_OK;
}

bool ChipSha256(const std::uint8_t* data, std::size_t size, device_kit::Digest& out) {
    std::size_t written = 0;
    return psa_crypto_init() == PSA_SUCCESS &&
           psa_hash_compute(PSA_ALG_SHA_256, data, size, out.data(), out.size(), &written) ==
               PSA_SUCCESS &&
           written == out.size();
}

std::uint64_t ChipNumber() {
    std::array<std::uint8_t, 8> bytes{};
    ESP_ERROR_CHECK(esp_efuse_mac_get_default(bytes.data()));
    std::uint64_t number = 0;
    for (std::size_t i = 0; i < 6; ++i) {
        number = number << 8U | bytes[i];
    }
    return number;
}
