#include "wires.hpp"

#include <algorithm>
#include <array>

#include <psa/crypto.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/ring_buffer.h>

#include "echo_lite.hpp"

namespace {

const device* const kPorts[] = {DEVICE_DT_GET(DT_NODELABEL(gpio0)), DEVICE_DT_GET(DT_NODELABEL(gpio1))};
const device* const kGps = DEVICE_DT_GET(DT_ALIAS(gps));
const device* const kUsb = DEVICE_DT_GET(DT_NODELABEL(board_cdc_acm_uart));
const device* const kRadioBus = DEVICE_DT_GET(DT_ALIAS(radio_bus));
const device* const kPaperBus = DEVICE_DT_GET(DT_ALIAS(paper_bus));
const device* const kWalks = DEVICE_DT_GET(DT_ALIAS(walks));
constexpr std::size_t kWalksSize = DT_PROP(DT_ALIAS(walks), size_in_bytes);
const adc_dt_spec kCell = ADC_DT_SPEC_GET(DT_PATH(zephyr_user));

constexpr std::uint8_t kGpsPulse = 47;

void Configure(std::uint32_t pin, gpio_flags_t flags) {
    gpio_pin_configure(kPorts[pin / 32], static_cast<gpio_pin_t>(pin % 32), flags);
}
void SetPin(std::uint32_t pin, bool high) {
    gpio_pin_set_raw(kPorts[pin / 32], static_cast<gpio_pin_t>(pin % 32), high ? 1 : 0);
}
bool IsPinHigh(std::uint32_t pin) {
    return gpio_pin_get_raw(kPorts[pin / 32], static_cast<gpio_pin_t>(pin % 32)) > 0;
}

bool Transfer(const device* bus, std::uint32_t hertz, const std::uint8_t* out, std::uint8_t* in,
              std::size_t size) {
    spi_config config{};
    config.frequency = hertz;
    config.operation = SPI_WORD_SET(8) | SPI_TRANSFER_MSB | SPI_OP_MODE_CONTROLLER;
    const spi_buf sent{const_cast<std::uint8_t*>(out), size};
    const spi_buf received{in, size};
    const spi_buf_set all_sent{&sent, 1};
    const spi_buf_set all_received{&received, 1};
    return spi_transceive(bus, &config, &all_sent, in != nullptr ? &all_received : nullptr) == 0;
}

// What came in over a serial line, and what has to go out.
RING_BUF_DECLARE(gps_in, 1024);
RING_BUF_DECLARE(usb_in, 4096);
RING_BUF_DECLARE(usb_out, 4096);

void TakeIn(const device* port, ring_buf* into) {
    std::array<std::uint8_t, 64> bytes{};
    int count = 0;
    while ((count = uart_fifo_read(port, bytes.data(), static_cast<int>(bytes.size()))) > 0) {
        ring_buf_put(into, bytes.data(), static_cast<std::uint32_t>(count));
    }
}

void OnGps(const device* port, void*) {
    uart_irq_update(port);
    while (uart_irq_rx_ready(port) > 0) {
        TakeIn(port, &gps_in);
        uart_irq_update(port);
    }
}

void OnUsb(const device* port, void*) {
    uart_irq_update(port);
    while (uart_irq_is_pending(port) > 0) {
        if (uart_irq_rx_ready(port) > 0) {
            TakeIn(port, &usb_in);
        }
        if (uart_irq_tx_ready(port) > 0) {
            std::array<std::uint8_t, 64> bytes{};
            const std::uint32_t count = ring_buf_peek(&usb_out, bytes.data(), bytes.size());
            if (count == 0) {
                uart_irq_tx_disable(port);
            } else {
                const int sent = uart_fifo_fill(port, bytes.data(), static_cast<int>(count));
                ring_buf_get(&usb_out, nullptr, static_cast<std::uint32_t>(std::max(sent, 0)));
            }
        }
        uart_irq_update(port);
    }
}

std::size_t TakeOut(ring_buf* from, std::uint8_t* data, std::size_t max) {
    const unsigned key = irq_lock();
    const std::uint32_t count = ring_buf_get(from, data, static_cast<std::uint32_t>(max));
    irq_unlock(key);
    return count;
}

std::uint64_t Micros() { return k_ticks_to_us_floor64(static_cast<std::uint64_t>(k_uptime_ticks())); }

gpio_callback pulse_callback;
std::uint64_t pulse_at = 0;
std::uint32_t pulses = 0;

void OnPulse(const device*, gpio_callback*, gpio_port_pins_t) {
    pulse_at = Micros();
    ++pulses;
}

}  // namespace

std::uint64_t ChipClock::NowMicros() { return Micros(); }

void ChipDelay::WaitMs(std::uint32_t milliseconds) {
    k_sleep(K_MSEC(static_cast<std::int32_t>(milliseconds)));
}

// --- Pins ---

Output::Output(std::uint8_t pin, bool high) : pin_(pin) {
    Configure(pin, high ? GPIO_OUTPUT_HIGH : GPIO_OUTPUT_LOW);
}
void Output::Set(bool high) { SetPin(pin_, high); }

Input::Input(std::uint8_t pin, bool pulls_up) : pin_(pin) {
    Configure(pin, pulls_up ? GPIO_INPUT | GPIO_PULL_UP : GPIO_INPUT);
}
bool Input::IsHigh() { return IsPinHigh(pin_); }

// --- SPI ---

bool PaperSpi::Exchange(const std::uint8_t* out, std::uint8_t* in, std::size_t size) {
    select_.Set(false);
    const bool is_done = Transfer(kPaperBus, 4'000'000, out, in, size);
    select_.Set(true);
    return is_done;
}

RadioSpi::RadioSpi()
    : RadioLibHal(GPIO_INPUT, GPIO_OUTPUT, 0, 1, GPIO_INT_EDGE_RISING, GPIO_INT_EDGE_FALLING) {
    Configure(EchoLite::kRadio.select, GPIO_OUTPUT_HIGH);
}
void RadioSpi::pinMode(std::uint32_t pin, std::uint32_t mode) {
    if (pin != RADIOLIB_NC) {
        Configure(pin, mode);
    }
}
void RadioSpi::digitalWrite(std::uint32_t pin, std::uint32_t value) {
    if (pin != RADIOLIB_NC) {
        SetPin(pin, value != 0);
    }
}
std::uint32_t RadioSpi::digitalRead(std::uint32_t pin) {
    return pin != RADIOLIB_NC && IsPinHigh(pin) ? 1 : 0;
}
void RadioSpi::delay(RadioLibTime_t milliseconds) {
    k_sleep(K_MSEC(static_cast<std::int32_t>(milliseconds)));
}
void RadioSpi::delayMicroseconds(RadioLibTime_t microseconds) { k_busy_wait(microseconds); }
RadioLibTime_t RadioSpi::millis() { return static_cast<RadioLibTime_t>(Micros() / 1000); }
RadioLibTime_t RadioSpi::micros() { return static_cast<RadioLibTime_t>(Micros()); }
std::int16_t RadioSpi::spiTransfer(std::uint8_t* out, std::size_t size, std::uint8_t* in) {
    return Transfer(kRadioBus, 2'000'000, out, in, size) ? RADIOLIB_ERR_NONE
                                                         : RADIOLIB_ERR_SPI_CMD_FAILED;
}

// --- GPS ---

GpsPort::GpsPort() {
    uart_irq_callback_user_data_set(kGps, OnGps, nullptr);
    uart_irq_rx_enable(kGps);
    Configure(kGpsPulse, GPIO_INPUT);
    gpio_init_callback(&pulse_callback, OnPulse, BIT(kGpsPulse % 32));
    gpio_add_callback(kPorts[kGpsPulse / 32], &pulse_callback);
    gpio_pin_interrupt_configure(kPorts[kGpsPulse / 32], kGpsPulse % 32, GPIO_INT_EDGE_RISING);
}

std::size_t GpsPort::Read(std::uint8_t* data, std::size_t max) {
    return TakeOut(&gps_in, data, max);
}

void GpsPort::Write(const std::uint8_t* data, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        uart_poll_out(kGps, data[i]);
    }
}

bool GpsPort::TakePulse(std::uint64_t& at) {
    const unsigned key = irq_lock();
    const std::uint32_t number = pulses;
    at = pulse_at;
    irq_unlock(key);
    const bool is_new = number != taken_;
    taken_ = number;
    return is_new;
}

// --- USB ---

UsbPort::UsbPort() {
    uart_irq_callback_user_data_set(kUsb, OnUsb, nullptr);
    uart_irq_rx_enable(kUsb);
}

std::size_t UsbPort::Read(std::uint8_t* data, std::size_t max) {
    return TakeOut(&usb_in, data, max);
}

bool UsbPort::Write(const std::uint8_t* data, std::size_t size) {
    std::uint32_t is_open = 0;
    if (uart_line_ctrl_get(kUsb, UART_LINE_CTRL_DTR, &is_open) != 0 || is_open == 0) {
        return false;
    }
    const unsigned key = irq_lock();
    const bool fits = ring_buf_space_get(&usb_out) >= size;
    if (fits) {
        ring_buf_put(&usb_out, data, static_cast<std::uint32_t>(size));
    }
    irq_unlock(key);
    uart_irq_tx_enable(kUsb);
    return fits;
}

// --- Battery ---

Cell::Cell() { is_ready_ = adc_is_ready_dt(&kCell) && adc_channel_setup_dt(&kCell) == 0; }

bool Cell::ReadMillivolts(std::uint16_t& millivolts) {
    std::int16_t raw = 0;
    adc_sequence sequence{};
    sequence.buffer = &raw;
    sequence.buffer_size = sizeof raw;
    if (!is_ready_ || adc_sequence_init_dt(&kCell, &sequence) != 0) {
        return false;
    }
    enable_.Set(true);  // the two resistors take current, so only now
    k_busy_wait(200);
    const bool is_read = adc_read_dt(&kCell, &sequence) == 0;
    enable_.Set(false);
    std::int32_t value = raw;
    if (!is_read || adc_raw_to_millivolts_dt(&kCell, &value) != 0) {
        return false;
    }
    millivolts = static_cast<std::uint16_t>(std::max<std::int32_t>(2 * value, 0));
    return true;
}

// --- Flash ---

std::size_t WalksFlash::Size() const { return kWalksSize; }

bool WalksFlash::Read(std::size_t offset, std::uint8_t* data, std::size_t size) {
    return flash_read(kWalks, static_cast<off_t>(offset), data, size) == 0;
}

// The chip's driver writes whole words from word-aligned memory. Writing a byte of ones changes
// nothing in flash, so the rest of a word is filled up with those.
bool WalksFlash::Write(std::size_t offset, const std::uint8_t* data, std::size_t size) {
    alignas(4) std::array<std::uint8_t, 256> words{};
    while (size > 0) {
        const std::size_t before = offset % 4;
        const std::size_t part = std::min(size, words.size() - before);
        words.fill(0xFF);
        std::copy_n(data, part, words.begin() + static_cast<std::ptrdiff_t>(before));
        if (flash_write(kWalks, static_cast<off_t>(offset - before), words.data(),
                        (before + part + 3) / 4 * 4) != 0) {
            return false;
        }
        offset += part;
        data += part;
        size -= part;
    }
    return true;
}

bool WalksFlash::EraseSector(std::size_t offset) {
    return flash_erase(kWalks, static_cast<off_t>(offset), device_kit::kSectorSize) == 0;
}

// --- The rest ---

bool ChipSha256(const std::uint8_t* data, std::size_t size, device_kit::Digest& out) {
    std::size_t written = 0;
    return psa_crypto_init() == PSA_SUCCESS &&
           psa_hash_compute(PSA_ALG_SHA_256, data, size, out.data(), out.size(), &written) ==
               PSA_SUCCESS &&
           written == out.size();
}

std::uint64_t ChipNumber() {
    std::array<std::uint8_t, 8> bytes{};
    hwinfo_get_device_id(bytes.data(), bytes.size());
    std::uint64_t number = 0;
    for (const std::uint8_t byte : bytes) {
        number = number << 8U | byte;
    }
    return number;
}
