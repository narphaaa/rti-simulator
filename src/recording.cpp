// ============================================================================
// recording.cpp - Implementation of the Recording Reader
// ============================================================================

#include "recording.h"

#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace {

constexpr double LOST = -10.0;  // dBm. nothing real is this strong.

// every number in the text, line by line. blank lines are skipped.
std::vector<std::vector<double>> read_numbers(const std::string& text) {
    std::vector<std::vector<double>> lines(1);
    const char* p = text.c_str();
    while (*p) {
        if (*p == '\n') {
            if (!lines.back().empty()) lines.emplace_back();
            ++p;
        } else if (*p == ' ' || *p == '\t' || *p == '\r') {
            ++p;
        } else {
            char* end = nullptr;
            const double value = std::strtod(p, &end);
            if (end == p || !std::isfinite(value)) {
                throw std::invalid_argument("expected a number at '" + std::string(p).substr(0, 12) + "'");
            }
            lines.back().push_back(value);
            p = end;
        }
    }
    if (lines.back().empty()) lines.pop_back();
    return lines;
}

std::vector<Position> read_positions(const std::string& text) {
    std::vector<Position> positions;
    for (const auto& line : read_numbers(text)) {
        if (line.size() != 2) throw std::invalid_argument("a position needs an x and a y");
        positions.push_back({line[0], line[1]});
    }
    return positions;
}

} // namespace

int Recording::stream(int channel, int transmitter, int receiver) const {
    const int nodes = static_cast<int>(sensors.size());
    if (channel < 0 || channel >= channels || transmitter < 0 || transmitter >= nodes
        || receiver < 0 || receiver >= nodes || transmitter == receiver) {
        throw std::out_of_range("no such radio link");
    }
    // a radio doesn't listen to itself, so its own place is skipped
    return (channel * nodes + transmitter) * (nodes - 1) + receiver - (receiver > transmitter ? 1 : 0);
}

Recording parse_recording(const std::string& sensors, const std::string& scans) {
    Recording recording;
    recording.sensors = read_positions(sensors);
    if (recording.sensors.size() < 2) throw std::invalid_argument("a recording needs at least 2 radios");

    const auto lines = read_numbers(scans);
    if (lines.empty()) throw std::invalid_argument("the recording is empty");
    const size_t per_channel = recording.sensors.size() * (recording.sensors.size() - 1);
    const size_t streams = lines[0].size() - 1;
    if (streams == 0 || streams % per_channel != 0) {
        throw std::invalid_argument("the recording doesn't match the number of radios");
    }
    recording.channels = static_cast<int>(streams / per_channel);
    recording.strength.resize(static_cast<Eigen::Index>(streams), static_cast<Eigen::Index>(lines.size()));

    for (size_t scan = 0; scan < lines.size(); ++scan) {
        if (lines[scan].size() != streams + 1) {
            throw std::invalid_argument("scan " + std::to_string(scan + 1) + " has the wrong number of readings");
        }
        recording.times.push_back(lines[scan].back() / 1000.0);
        if (scan > 0 && recording.times[scan] < recording.times[scan - 1]) {
            throw std::invalid_argument("scan " + std::to_string(scan + 1) + " goes back in time");
        }
    }
    for (size_t s = 0; s < streams; ++s) {
        // a packet lost before any arrived takes the first one that did
        size_t first = 0;
        while (first < lines.size() && lines[first][s] > LOST) ++first;
        if (first == lines.size()) throw std::invalid_argument("one of the links never received anything");
        double last = lines[first][s];
        for (size_t scan = 0; scan < lines.size(); ++scan) {
            if (lines[scan][s] <= LOST) last = lines[scan][s];
            recording.strength(static_cast<Eigen::Index>(s), static_cast<Eigen::Index>(scan)) = last;
        }
    }
    return recording;
}

std::optional<Position> Route::at(double seconds) const {
    const double progress = (seconds - start) / seconds_per_stop;
    if (stops.size() < 2 || progress < 0.0 || progress >= static_cast<double>(stops.size() - 1)) {
        return std::nullopt;
    }
    const size_t leg = static_cast<size_t>(progress);
    const double t = progress - static_cast<double>(leg);
    const Position &a = stops[leg], &b = stops[leg + 1];
    return Position{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)};
}

Route parse_route(const std::string& spots, const std::string& order) {
    const auto places = read_positions(spots);
    Route route;
    for (const auto& line : read_numbers(order)) {
        for (double number : line) {
            if (number < 0 || number != std::floor(number) || number >= static_cast<double>(places.size())) {
                throw std::invalid_argument("the route visits a spot that doesn't exist");
            }
            route.stops.push_back(places[static_cast<size_t>(number)]);
        }
    }
    return route;
}
