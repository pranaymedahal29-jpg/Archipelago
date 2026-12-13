// Minimal parallel loop: splits [0, n) over all CPU cores.
#pragma once
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

template <class F> void parallelFor(int n, F&& f) {
    int workers = std::min(n, (int)std::max(1u, std::thread::hardware_concurrency()));
    std::atomic<int> next{0};
    auto run = [&] { for (int i; (i = next++) < n;) f(i); };
    std::vector<std::thread> t;
    for (int i = 1; i < workers; i++) t.emplace_back(run);
    run();
    for (auto& x : t) x.join();
}
