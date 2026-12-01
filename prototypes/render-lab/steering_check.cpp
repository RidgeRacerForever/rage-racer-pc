// Check the rendered chase-camera body against the recorded physics endpoints
// of the Mythical Coast steering scenario, including the 120 Hz in-between poses.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>

struct Pose { double x, z, yaw; };

static double field(const std::string& line, const char* name) {
    const auto pos = line.find(std::string(" ") + name + "=");
    if (pos == std::string::npos) throw std::runtime_error(name);
    return std::stod(line.substr(line.find('=', pos) + 1));
}

static bool check(std::istream& input) {
    std::map<int, Pose> physics;
    unsigned left = 0, right = 0, samples = 0;
    double maxPosition = 0, maxAngle = 0;
    for (std::string line; std::getline(input, line);) {
        if (line.starts_with("racetrace ")) {
            const int frame = static_cast<int>(field(line, "frame"));
            if (frame >= 472 && frame <= 630)
                physics[frame] = {field(line,"x"), -field(line,"z"),
                                  180.0 - field(line,"yaw") * 360.0 / 4096.0};
            continue;
        }
        if (!line.starts_with("chase-pose ")) continue;
        const int tick = static_cast<int>(field(line,"tick"));
        if (tick < 473 || tick > 630) continue;
        const auto& previous = physics.at(tick-1);
        const auto& current = physics.at(tick);
        const double t = field(line,"t");
        const double angle = std::remainder(current.yaw - previous.yaw, 360.0);
        const double positionError = std::hypot(field(line,"body_x") - std::lerp(previous.x,current.x,t),
                                                field(line,"body_z") - std::lerp(previous.z,current.z,t));
        const double angleError = std::abs(std::remainder(field(line,"body_yaw_deg") - previous.yaw - t*angle, 360.0));
        if (!(t >= 0 && t <= 1 && std::isfinite(positionError) && std::isfinite(angleError))) return false;
        maxPosition = std::max(positionError,maxPosition);
        maxAngle = std::max(angleError,maxAngle);
        if (t > 0.1 && t < 0.9) {
            left += angle < -0.08;
            right += angle > 0.08;
        }
        ++samples;
    }
    std::printf("steering poses=%u intermediate turns=%u/%u max_position_error=%.4f max_yaw_error_deg=%.5f\n",
                samples,left,right,maxPosition,maxAngle);
    // The trace rounds t to three decimals and position to three decimals.
    return physics.size() == 159 && left && right && maxPosition < 0.03 && maxAngle < 0.003;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ifstream input(argv[1]);
    try {
        return input && check(input) ? 0 : 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr,"Incomplete steering trace: %s\n",e.what());
        return 1;
    }
}
