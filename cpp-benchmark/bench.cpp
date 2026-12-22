// bench <base images> <query images>, both in the IDX format Fashion-MNIST ships in.
#include "search.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>

static Vectors load(const char *path) {
    std::ifstream f(path, std::ios::binary);
    auto number = [&] { std::uint8_t b[4]{}; f.read(reinterpret_cast<char *>(b), 4); return b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; };
    if (number() != 0x803) throw std::runtime_error(std::string(path) + " is not an IDX image file");
    std::size_t n = number(), rows = number(), cols = number();
    Vectors v{rows * cols, std::vector<std::uint8_t>(n * rows * cols)};
    if (!f.read(reinterpret_cast<char *>(v.data.data()), std::streamsize(v.data.size())))
        throw std::runtime_error(std::string(path) + " is cut short");
    return v;
}

static Vectors part(const Vectors &v, std::size_t from, std::size_t n) {
    return {v.dim, {v.data.begin() + from * v.dim, v.data.begin() + (from + n) * v.dim}};
}

struct Timed { double ms; std::vector<Hits> hits; };
template <class Search> static Timed run(const Vectors &q, unsigned threads, Search s) {
    auto start = std::chrono::steady_clock::now();
    auto hits = in_parallel(q, threads, s);
    std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
    return {took.count() / double(q.size()), std::move(hits)};
}

int main(int argc, char **argv) try {
    if (argc != 3) { std::fputs("usage: bench base queries\n", stderr); return 2; }
    constexpr std::size_t K = 10, GROUPS = 256;
    const Vectors base = load(argv[1]), all = load(argv[2]);
    const Vectors tune = part(all, 0, 1000), test = part(all, 1000, 1000), few = part(test, 0, 100);
    const unsigned cores = std::thread::hardware_concurrency();
    auto exact = [&](Bytes q) { return flat(base, q, K); };

    std::printf("%zu images of %zu bytes, top %zu, %u threads\n\n", base.size(), base.dim, K, cores);
    std::puts("| Step | Per query | Faster than the start | Queries | Finds the true top 10 |\n|---|---|---|---|---|");
    const Timed quick = run(test, 1, exact);
    double start = 0;
    auto row = [&](const char *name, const Timed &t) {
        if (!start) start = t.ms;
        std::vector<Hits> truth(quick.hits.begin(), quick.hits.begin() + std::ptrdiff_t(t.hits.size()));
        std::printf("| %s | %.3f ms | %.0fx | %zu | %.1f%% |\n", name, t.ms, start / t.ms, t.hits.size(), 100 * recall(truth, t.hits));
    };
    {
        Naive naive(base);
        row("Plain loop, sort everything", run(few, 1, [&](Bytes q) { return naive.search(q, K); }));
        row("Keep only the best 10", run(few, 1, [&](Bytes q) { return naive.search(q, K, false); }));
    }
    row("Bytes in one block, AVX2", quick);

    auto built = std::chrono::steady_clock::now();
    Clustered index(base, GROUPS);
    std::chrono::duration<double> build = std::chrono::steady_clock::now() - built;

    // choose how many groups to look in on one set of queries, then score on another
    const auto truth = in_parallel(tune, cores, exact);
    std::size_t look = 1;
    for (; look < GROUPS; look++) {
        auto found = in_parallel(tune, cores, [&](Bytes q) { return index.search(q, K, look); });
        if (recall(truth, found) >= 0.99) break;
    }
    auto clustered = [&](Bytes q) { return index.search(q, K, look); };
    row("Clustered index", run(test, 1, clustered));
    row("AVX2, all threads", run(test, cores, exact));
    row("Clustered index, all threads", run(test, cores, clustered));
    std::printf("\nIndex: %zu groups, built in %.1f s, looks in %zu (first to reach 99%% on 1,000 other queries)\n", GROUPS, build.count(), look);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
