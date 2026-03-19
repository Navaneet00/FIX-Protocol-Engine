#pragma once
#include <chrono>
#include <thread>
#include <vector>
#include <intrin.h>
#include <iostream>
#include <iomanip>
#include <algorithm>
using namespace std;

// rdtsc - read CPU cycle counter directly
inline uint64_t rdtsc(){
    return __rdtsc();
}

// Convert cycles to nanoseconds - Calibrate by measuring known sleep duration
double getCyclesPerNs(){
    static double cpns = 0;
    if(cpns > 0) return cpns;

    // Measure 100ms sleep in cycles
    uint64_t start = rdtsc();
    this_thread::sleep_for(chrono::milliseconds(100)); // Sleep for 100 milliseconds
    uint64_t end = rdtsc();

    cpns = (double)(end - start) / 100000000.0;
    return cpns;
}

inline double cyclesToNs(uint64_t cycles) {
    return cycles / getCyclesPerNs();
}


// Latency stats - percentile reporting
class LatencyStats{
    vector<double> samples;
    string name;

    public:

    LatencyStats(const string& n) : name(n) {}

    void record(uint64_t start, uint64_t end){
        samples.push_back(cyclesToNs(end-start));
    }

    void report(){
        if(samples.empty()) return;
        sort(samples.begin(), samples.end());

        size_t n = samples.size();

        // Set formatting: fixed decimal point with 1-digit precision
        cout << fixed << setprecision(1);

        cout << "\n─── Latency Report: " << name << " ───\n";
        cout << "  Samples:  " << n << "\n";
        cout << "  Min:      " << samples[0] << " ns\n";
        cout << "  p50:      " << samples[n * 50 / 100] << " ns\n";
        cout << "  p95:      " << samples[n * 95 / 100] << " ns\n";
        cout << "  p99:      " << samples[n * 99 / 100] << " ns\n";
        cout << "  p999:     " << samples[n * 999 / 1000] << " ns\n";
        cout << "  Max:      " << samples[n - 1] << " ns\n";
        cout << "────────────────────────────────\n";
    }
};