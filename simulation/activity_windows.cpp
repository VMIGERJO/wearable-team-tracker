// Writes what the model sees in a recording, for model/train.py. The code of the tracker prepares it,
// so that training and device can't differ.
//
//     build/activity_windows build/recordings/101.bin build/windows/101.f32
//
// Each row has the label and then the numbers of MotionWindow::Input.
#include <fstream>
#include <iostream>

#include "recording.hpp"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "activity_windows <recording> <output>\n";
        return 1;
    }
    const std::vector<RecordedSample> samples = ReadRecording(argv[1]);
    std::ofstream out(argv[2], std::ios::binary);
    Replay replay(samples);
    team_tracker::MotionWindow window;
    team_tracker::MotionWindow::Input input;
    while (replay.Second()) {
        window.Add(replay.Samples().data(), replay.Samples().size(), replay.HasStep());
        const auto label = static_cast<float>(replay.Label());
        if (label > 0 && window.Get(input)) {
            out.write(reinterpret_cast<const char*>(&label), sizeof label);
            out.write(reinterpret_cast<const char*>(input.data()), sizeof input);
        }
    }
    return out ? 0 : 1;
}
