// Summarize completed race laps from diagnostics.frame_timing logs.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: lap-profile race.log\n");
        return 1;
    }
    std::ifstream input(argv[1]);
    if (!input) return 1;
    std::vector<double> intervals;
    std::vector<double> gpuIntervals;
    unsigned long long lastGpuEnd = 0;
    unsigned long long previous = 0, first = 0, firstTick = 0, lastTick = 0;
    unsigned ticks = 0, laps = 0, workFrames = 0;
    unsigned captures = 0;
    double prepareTotal = 0, submitTotal = 0;
    int worstPoint = 0;
    double worst = 0;
    struct Stall {
        unsigned lap, frame;
        unsigned long long start, end, gpuEnd;
        double gpuInterval, hudDuration;
    };
    std::vector<Stall> stalls;
    Stall worstInterval{};
    bool active = false;
    std::puts("lap seconds sim_Hz frames_per_second p95_ms p99_ms max_ms max_point frames_over_33ms prepare_ms submit_ms gpu_p99_ms gpu_max_ms captures");
    for (std::string line; std::getline(input, line);) {
        if (line.find("autopilot start point=") != std::string::npos) active = true;
        if (line.find("autopilot race finished=") != std::string::npos) active = false;
        if (!active) continue;
        if (line.starts_with("rage-port: modern dump frame=")) ++captures;
        unsigned frame;
        int scene, point;
        unsigned long long time;
        if (std::sscanf(line.c_str(), "benchmark-frame frame=%u scene=%d point=%d end_ns=%llu",
                        &frame, &scene, &point, &time) == 4 && scene == 12) {
            if (previous && time <= previous) continue;
            // GPU end timestamps use Metal's clock. Compare consecutive values
            // within that clock so callback scheduling cannot inflate the gap.
            auto gpuField = line.find(" gpu_end_ns=");
            unsigned long long gpuEnd = 0;
            double gpuInterval = NAN, hudDuration = NAN;
            if (gpuField != std::string::npos &&
                std::sscanf(line.c_str()+gpuField," gpu_end_ns=%llu",&gpuEnd) == 1 && gpuEnd) {
                // Snapshot IDs may skip when the renderer drops a presentation.
                // The gap between completed submissions is precisely what we measure.
                if (lastGpuEnd && gpuEnd > lastGpuEnd) {
                    gpuInterval = double(gpuEnd-lastGpuEnd) * 1e-6;
                    gpuIntervals.push_back(gpuInterval);
                }
                auto hudField = line.find(" hud_gpu_ms=");
                if (hudField != std::string::npos)
                    std::sscanf(line.c_str()+hudField, " hud_gpu_ms=%lf", &hudDuration);
            }
            if (previous) {
                double ms = double(time - previous) * 1e-6;
                intervals.push_back(ms);
                if (ms > worst) {
                    worst = ms;
                    worstPoint = point;
                    worstInterval = {laps + 1, frame, previous, time, gpuEnd, gpuInterval, hudDuration};
                }
            } else first = time;
            previous = time;
            lastGpuEnd = gpuEnd;
        } else if (std::sscanf(line.c_str(), "frame-phase frame=%u phase=service start_ns=%llu",
                               &frame, &time) == 2) {
            if (!ticks++) firstTick = time;
            lastTick = time;
        } else if (line.starts_with("modern-profile ")) {
            unsigned frames;
            double prepare, submit;
            auto p=line.find("prepare_ms="), q=line.find("submit_ms=");
            if (p!=std::string::npos && q!=std::string::npos &&
                std::sscanf(line.c_str(),"modern-profile frames=%u",&frames)==1 &&
                std::sscanf(line.c_str()+p,"prepare_ms=%lf",&prepare)==1 &&
                std::sscanf(line.c_str()+q,"submit_ms=%lf",&submit)==1) {
                prepareTotal+=prepare*frames;
                submitTotal+=submit*frames;
                workFrames+=frames;
            }
        }
        unsigned lap;
        if (std::sscanf(line.c_str(), "rage-port: autopilot lap=%u", &lap) != 1) continue;
        if (intervals.empty() || lastTick <= firstTick) return 1;
        std::sort(intervals.begin(), intervals.end());
        auto percentile = [&](double p) { return intervals[size_t(std::ceil(p * intervals.size())) - 1]; };
        double seconds = double(previous - first) * 1e-9;
        std::sort(gpuIntervals.begin(), gpuIntervals.end());
        std::printf("%u %.1f %.1f %.1f %.1f %.1f %.1f %d %zu %.2f %.2f %.1f %.1f %u\n", lap, seconds,
                    (ticks - 1) * 1e9 / double(lastTick - firstTick), intervals.size() / seconds,
                    percentile(.95), percentile(.99), worst, worstPoint,
                    size_t(intervals.end() - std::upper_bound(intervals.begin(), intervals.end(), 1000./30)),
                    workFrames ? prepareTotal/workFrames : NAN, workFrames ? submitTotal/workFrames : NAN,
                    gpuIntervals.empty() ? NAN : gpuIntervals[size_t(std::ceil(.99 * gpuIntervals.size())) - 1],
                    gpuIntervals.empty() ? NAN : gpuIntervals.back(), captures);
        stalls.push_back(worstInterval);
        intervals.clear();
        captures = 0;
        gpuIntervals.clear();
        lastGpuEnd = 0;
        worst = 0;
        previous = firstTick = lastTick = 0;
        ticks = 0;
        workFrames = 0;
        prepareTotal = submitTotal = 0;
        ++laps;
        unsigned target;
        if (std::sscanf(line.c_str(), "rage-port: autopilot lap=%u target=%u", &lap,&target) == 2 &&
            target && lap % target == 0) active = false;
    }
    // A phase can finish after the benchmark timestamp was printed. Attribute
    // only its overlap with the frame interval, independent of log ordering.
    input.clear();
    input.seekg(0);
    std::vector<std::map<std::string, double>> costs(stalls.size());
    for (std::string line; std::getline(input, line);) {
        char phase[64];
        unsigned long long start, end;
        double queued,before,after;
        if(std::sscanf(line.c_str(),"filament-handoff frame=%*u gpu_end_ns=%llu encode_to_gpu_ms=%lf gpu_before_signal_ms=%lf gpu_after_signal_ms=%lf",
                       &end,&queued,&before,&after)==4) {
            for(size_t i=0;i<stalls.size();++i) if(stalls[i].gpuEnd==end) {
                costs[i]["encode_to_gpu"]=queued;
                costs[i]["gpu_before_signal"]=before;
                costs[i]["gpu_after_signal"]=after;
            }
            continue;
        }
        if (std::sscanf(line.c_str(), "frame-phase frame=%*u phase=%63s start_ns=%llu end_ns=%llu",
                        phase, &start, &end) != 3) continue;
        for (size_t i = 0; i < stalls.size(); ++i) {
            auto a = std::max(start, stalls[i].start), b = std::min(end, stalls[i].end);
            if (a < b) costs[i][phase] += double(b - a) * 1e-6;
        }
    }
    for (size_t i = 0; i < stalls.size(); ++i) {
        const Stall& stall = stalls[i];
        std::printf("worst_frame lap=%u frame=%u host_interval_ms=%.1f gpu_interval_ms=%.1f hud_gpu_ms=%.1f",
                    stall.lap, stall.frame, double(stall.end-stall.start)*1e-6, stall.gpuInterval, stall.hudDuration);
        for (const auto& [phase, ms] : costs[i])
            if (ms >= 1.0) std::printf(" %s_ms=%.1f", phase.c_str(), ms);
        std::puts("");
    }
    return laps ? 0 : 1;
}
