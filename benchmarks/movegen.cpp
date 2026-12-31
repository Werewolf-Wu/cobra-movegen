#ifdef COBRA_COL_MAJOR
#include "col/board.hpp"
#include "col/movegen.hpp"
#include "col/pathfinder.hpp"
#else
#include "row/board.hpp"
#include "row/movegen.hpp"
#include "row/pathfinder.hpp"
#endif

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <time.h>
#endif

namespace {
using namespace Cobra;
using Clock = std::chrono::steady_clock;
constexpr int count = 128;
constexpr int spawn = 21;

template <Policy::SpinRule spins, bool sonic>
struct Rules : RulesetBase {
    static constexpr auto SPINS = spins;
    static constexpr auto KICKS = Policy::KickRule::SRS_PLUS;
    static constexpr bool ENABLE_180 = true;
    static constexpr int SPAWN_Y = spawn;
    static constexpr bool SONIC_DROP = sonic;
};

struct Case {
    Board<> board{};
    Move target{};
    int height = 0;
};
using Dataset = std::array<Case, count>;

// Each aerial target has an unobstructed rotation at spawn and a straight
// drop. All policy variants therefore receive the same successful requests.
Dataset corpus() {
    Dataset cases{};
    unsigned seed = 0x43524241u;
    auto next = [&] {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    for (int i = 0; i < count; ++i) {
        auto& c = cases[static_cast<size_t>(i)];
        const int peak = (i % 4) * 5;
        const int well = int(next() % 10);
        for (int x = 0; x < COL_NB; ++x) {
            if (x == well) continue;
            const int top = peak - int(next() % 5);
            for (int y = 0; y < top; ++y)
                if (y == top - 1 || next() % 8 != 0)
                    c.board.set(x, y);
        }
        c.height = c.board.max_y();
        const Rotation r(static_cast<size_t>(i / 4 % 4));
        const int x = 1 + int(next() % 8);
        const auto space = Gen::usable_map<Board<>, Piece::T>(c.board);
        int y = spawn;
        while (y > 0 && space[r].get(x, y - 1)) --y;
        c.target = {Piece::T, r, x, y, SpinType::NONE};
    }
    return cases;
}

Dataset slot(bool miss) {
    Dataset cases{};
    for (auto& c : cases) {
        c.board.set(2, 2);
        c.board.set(4, 0);
        c.board.set(5, 1);
        c.target = {Piece::T, Rotation::NORTH, 3, 1, miss ? SpinType::FULL : SpinType::MINI};
        c.height = 3;
    }
    return cases;
}

#ifdef _WIN32
constexpr auto unit = "thread_cycles";
uint64_t cpu() {
    ULONG64 cycles{};
    if (!QueryThreadCycleTime(GetCurrentThread(), &cycles)) std::abort();
    return cycles;
}
#else
constexpr auto unit = "thread_ns";
uint64_t cpu() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) != 0) std::abort();
    return uint64_t(t.tv_sec) * 1000000000u + uint64_t(t.tv_nsec);
}
#endif

using Operation = uint32_t (*)(const Case&);
template <typename R>
uint32_t enumerate(const Case& c) {
    return static_cast<uint32_t>(MoveList<R, Piece::T, Board<>>(c.board, c.height).popcount());
}

template <typename R>
uint32_t path(const Case& c) {
    const auto trace = PathFinder::get_input<R, Piece::T>(c.board, c.target, true);
    if (trace.empty()) return 0;
    if (trace.back() != PathFinder::Input::HARD_DROP) std::abort();
    uint32_t hash = 1;
    for (auto key : trace) hash = hash * 31 + static_cast<uint32_t>(key);
    return hash | 1u;
}

struct Job {
    const char* rules;
    const char* task;
    Operation op;
    const Dataset* data;
    bool miss = false;
    std::vector<double> cpu_cost, wall_cost, latency;
    uint64_t check{};
    Job(const char* label, const char* taskName, Operation fn, const Dataset& inputs, bool misses = false)
        : rules(label), task(taskName), op(fn), data(&inputs), miss(misses) {}

    void warmup() {
        for (const auto& c : *data) {
            const auto result = op(c);
            if ((result == 0) != miss) {
                std::fprintf(stderr, "Unexpected result for %s/%s\n", rules, task);
                std::exit(1);
            }
            check = check * 257 + result;
        }
    }

    void batch(int passes) {
        uint64_t hash = 0;
        const auto begin = Clock::now();
        const auto start = cpu();
        for (int pass = 0; pass < passes; ++pass)
            for (const auto& c : *data)
                hash = hash * 257 + op(c);
        const auto elapsed = cpu() - start;
        const auto end = Clock::now();
        uint64_t expected = 0;
        for (int pass = 0; pass < passes; ++pass) {
            for (int i = 0; i < count; ++i) expected *= 257;
            expected += check;
        }
        if (hash != expected) std::abort();
        const double n = double(passes * count);
        cpu_cost.push_back(static_cast<double>(elapsed) / n);
        wall_cost.push_back(std::chrono::duration<double, std::nano>(end - begin).count() / n);
    }

    void sample() {
        uint64_t hash = 0;
        for (const auto& c : *data) {
            const auto start = Clock::now();
            const auto result = op(c);
            const auto end = Clock::now();
            hash = hash * 257 + result;
            latency.push_back(std::chrono::duration<double, std::nano>(end - start).count());
        }
        if (hash != check) std::abort();
    }

    void report() {
        std::ranges::sort(cpu_cost);
        std::ranges::sort(wall_cost);
        std::ranges::sort(latency);
        const auto q = [&](size_t pct) { return latency[(latency.size() * pct - 1) / 100]; };
        std::printf("%s,%s,%.1f,%.1f,%.0f,%.0f,%.0f,%016llx\n", rules, task,
            cpu_cost[cpu_cost.size()/2], wall_cost[wall_cost.size()/2],
            q(50), q(95), q(99), static_cast<unsigned long long>(check));
    }
};
} // namespace

int main(int argc, char** argv) {
    int rounds = 7;
    if (argc > 1) {
        const std::string_view arg(argv[1]);
        const auto end = arg.data() + arg.size();
        const auto result = std::from_chars(arg.data(), end, rounds);
        if (result.ec != std::errc{} || result.ptr != end || rounds < 1 || rounds > 101 || rounds % 2 == 0) {
            std::fprintf(stderr, "Use an odd round count from 1 to 101.\n");
            return 2;
        }
    }
    const auto data = corpus();
    const auto miss = slot(true);
    std::vector<Job> jobs;
    auto add = [&]<typename R>(const char* label) {
        jobs.emplace_back(label, "enumerate", enumerate<R>, data);
        jobs.emplace_back(label, "path", path<R>, data);
        if constexpr (R::SPINS == Policy::SpinRule::TSPIN)
            jobs.emplace_back(label, "miss", path<R>, miss, true);
    };
    using Spin = Policy::SpinRule;
    add.template operator()<Rules<Spin::NONE, false>>("none");
    add.template operator()<Rules<Spin::TSPIN, false>>("tspin");
#ifndef COBRA_BASELINE
    const auto mini = slot(false);
    auto addMini = [&]<bool sonic>(const char* label) {
        using R = Rules<Spin::ALL_MINI_PLUS, sonic>;
        add.template operator()<R>(label);
        jobs.emplace_back(label, "miss", path<R>, miss, true);
        jobs.emplace_back(label, "two_corner", path<R>, mini);
    };
    add.template operator()<Rules<Spin::TSPIN, true>>("tspin_sonic");
    addMini.template operator()<false>("all_mini_plus");
    addMini.template operator()<true>("all_mini_plus_sonic");
#endif
    for (auto& job : jobs) job.warmup();
    for (int n = 0; n < rounds; ++n) {
        for (auto& job : jobs) job.batch(4);
        for (auto& job : jobs) job.sample();
        std::rotate(jobs.begin(), jobs.begin() + 1, jobs.end());
    }
    std::printf("rules,task,%s_per_call,wall_ns_per_call,p50_ns,p95_ns,p99_ns,checksum\n", unit);
    for (auto& job : jobs) job.report();
}
