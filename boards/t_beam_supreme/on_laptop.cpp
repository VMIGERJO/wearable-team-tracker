#include <memory>

#include "device_kit/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_supreme.hpp"
#include "under_test.hpp"

namespace {

std::unique_ptr<Processor> Make() {
    const auto flash = std::make_shared<SimulatedFlash>(1024 * device_kit::kSectorSize, 1);
    return std::make_unique<LaptopProcessor>([flash](const LaptopProcessor::Ask& ask) {
        flash->RestorePower();
        SimulatedTime time;
        const auto board = std::make_unique<SimulatedSupreme>(ask, time, time, *flash);
        board->Boot(1);
        board->Program().Begin(HostSha256, device_kit::PsaAes256Gcm(), 0x7A000001);
        while (true) {
            board->Tick();
            board->Program().Step();
        }
    });
}

}  // namespace

const UnderTest kUnderTest{"t_beam_supreme on a laptop", 128, 64, false, false, 8, Make};
