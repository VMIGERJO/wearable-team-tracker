#include "wires.hpp"

#include <algorithm>

#include "driver/usb_serial_jtag.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "supreme.hpp"

namespace {

constexpr int kPatienceMs = 50;

constexpr gpio_num_t kMotionClock = GPIO_NUM_36;
constexpr gpio_num_t kMotionIn = GPIO_NUM_37;
constexpr gpio_num_t kMotionOut = GPIO_NUM_35;
constexpr gpio_num_t kMotionSelect = GPIO_NUM_34;
constexpr gpio_num_t kCardSelect = GPIO_NUM_47;

constexpr int kRadioClock = 12;
constexpr int kRadioIn = 13;
constexpr int kRadioOut = 11;

constexpr uart_port_t kGps = UART_NUM_1;
constexpr gpio_num_t kGpsToUs = GPIO_NUM_9;
constexpr gpio_num_t kUsToGps = GPIO_NUM_8;
constexpr gpio_num_t kGpsPulse = GPIO_NUM_6;
constexpr gpio_num_t kGpsWake = GPIO_NUM_7;

void Output(gpio_num_t pin, bool high) {
    gpio_set_level(pin, high ? 1 : 0);
    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << pin;
    config.mode = GPIO_MODE_OUTPUT;
    ESP_ERROR_CHECK(gpio_config(&config));
}

portMUX_TYPE pulse_lock = portMUX_INITIALIZER_UNLOCKED;
DRAM_ATTR std::int64_t pulse_at = 0;
DRAM_ATTR std::uint32_t pulses = 0;

// Runs from memory, because the flash can't be read while it is being written.
IRAM_ATTR void OnPulse(void*) {
    const std::int64_t now = esp_timer_get_time();
    portENTER_CRITICAL_ISR(&pulse_lock);
    pulse_at = now;
    ++pulses;
    portEXIT_CRITICAL_ISR(&pulse_lock);
}

}  // namespace

// --- I2C ---

ChipI2c::ChipI2c(i2c_port_num_t port, gpio_num_t data, gpio_num_t clock) {
    // A chip that is not there is no error here, and the log would fill up with it.
    esp_log_level_set("i2c.master", ESP_LOG_NONE);
    i2c_master_bus_config_t config{};
    config.i2c_port = port;
    config.sda_io_num = data;
    config.scl_io_num = clock;
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.flags.enable_internal_pullup = true;
    ESP_ERROR_CHECK(i2c_new_master_bus(&config, &bus_));
}

i2c_master_dev_handle_t ChipI2c::To(std::uint8_t address) {
    for (Chip& chip : chips_) {
        if (chip.handle == nullptr) {
            i2c_device_config_t config{};
            config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
            config.device_address = address;
            config.scl_speed_hz = 400'000;
            if (i2c_master_bus_add_device(bus_, &config, &chip.handle) != ESP_OK) {
                return nullptr;
            }
            chip.address = address;
        }
        if (chip.address == address) {
            return chip.handle;
        }
    }
    return nullptr;
}

bool ChipI2c::Write(std::uint8_t address, const std::uint8_t* data, std::size_t size) {
    i2c_master_dev_handle_t const chip = To(address);
    return chip != nullptr && i2c_master_transmit(chip, data, size, kPatienceMs) == ESP_OK;
}

bool ChipI2c::Read(std::uint8_t address, std::uint8_t from, std::uint8_t* data, std::size_t size) {
    i2c_master_dev_handle_t const chip = To(address);
    return chip != nullptr &&
           i2c_master_transmit_receive(chip, &from, 1, data, size, kPatienceMs) == ESP_OK;
}

// --- SPI ---

MotionSpi::MotionSpi() {
    Output(kCardSelect, true);  // leaves the wires to the motion sensor
    spi_bus_config_t bus{};
    bus.sclk_io_num = kMotionClock;
    bus.miso_io_num = kMotionIn;
    bus.mosi_io_num = kMotionOut;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO));
    spi_device_interface_config_t config{};
    config.clock_speed_hz = 4'000'000;
    config.mode = 0;
    config.spics_io_num = kMotionSelect;
    config.queue_size = 1;
    ESP_ERROR_CHECK(spi_bus_add_device(SPI3_HOST, &config, &device_));
}

bool MotionSpi::Exchange(const std::uint8_t* out, std::uint8_t* in, std::size_t size) {
    spi_transaction_t transaction{};
    transaction.length = 8 * size;
    transaction.tx_buffer = out;
    transaction.rx_buffer = in;
    return spi_device_transmit(device_, &transaction) == ESP_OK;
}

RadioSpi::RadioSpi() : EspHal(kRadioClock, kRadioIn, kRadioOut, SPI2_HOST) {
    // The chip must not think that it is selected, before the driver starts.
    Output(static_cast<gpio_num_t>(Supreme::kRadio.select), true);
}

void RadioSpi::yield() { esp_rom_delay_us(10); }

// --- GPS ---

GpsPort::GpsPort() {
    Output(kGpsWake, true);
    uart_config_t config{};
    config.baud_rate = 9600;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_driver_install(kGps, 1024, 0, 0, nullptr, 0));
    ESP_ERROR_CHECK(uart_param_config(kGps, &config));
    ESP_ERROR_CHECK(uart_set_pin(kGps, kUsToGps, kGpsToUs, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    gpio_config_t pulse{};
    pulse.pin_bit_mask = 1ULL << kGpsPulse;
    pulse.mode = GPIO_MODE_INPUT;
    pulse.intr_type = GPIO_INTR_POSEDGE;
    ESP_ERROR_CHECK(gpio_config(&pulse));
    ESP_ERROR_CHECK(gpio_install_isr_service(ESP_INTR_FLAG_IRAM));
    ESP_ERROR_CHECK(gpio_isr_handler_add(kGpsPulse, &OnPulse, nullptr));
}

std::size_t GpsPort::Read(std::uint8_t* data, std::size_t max) {
    const int count = uart_read_bytes(kGps, data, max, 0);
    return count > 0 ? static_cast<std::size_t>(count) : 0;
}

void GpsPort::Write(const std::uint8_t* data, std::size_t size) {
    uart_write_bytes(kGps, data, size);
}

bool GpsPort::TakePulse(std::uint64_t& at) {
    portENTER_CRITICAL(&pulse_lock);
    const std::uint32_t number = pulses;
    at = static_cast<std::uint64_t>(pulse_at);
    portEXIT_CRITICAL(&pulse_lock);
    const bool is_new = number != taken_;
    taken_ = number;
    return is_new;
}

// --- USB ---

UsbPort::UsbPort() {
    usb_serial_jtag_driver_config_t config{};
    config.tx_buffer_size = 4096;
    config.rx_buffer_size = 4096;
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&config));
}

std::size_t UsbPort::Read(std::uint8_t* data, std::size_t max) {
    const int count = usb_serial_jtag_read_bytes(data, max, 0);
    return count > 0 ? static_cast<std::size_t>(count) : 0;
}

bool UsbPort::Write(const std::uint8_t* data, std::size_t size) {
    return usb_serial_jtag_is_connected() &&
           usb_serial_jtag_write_bytes(data, size, pdMS_TO_TICKS(kPatienceMs)) ==
               static_cast<int>(size);
}

// --- Buttons ---

ButtonPin::ButtonPin(gpio_num_t pin) : pin_(pin) {
    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << pin;
    config.mode = GPIO_MODE_INPUT;
    config.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&config));
}
