#include "search.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)

static Vectors random_rows(std::size_t n, std::size_t dim, int values, unsigned seed) {
    std::mt19937 rng(seed);
    Vectors v{dim, std::vector<std::uint8_t>(n * dim)};
    for (auto &x : v.data) x = std::uint8_t(rng() % values);
    return v;
}

template <class F> static bool refuses(F f) {
    try { f(); } catch (const std::invalid_argument &) { return true; }
    return false;
}

int main() {
    // worked out by hand: distances from (0,0) are 25, 1, 1, 130050
    Vectors v{2, {3, 4, 1, 0, 0, 1, 255, 255}};
    std::vector<std::uint8_t> zero{0, 0};
    Hits want{{1, 1}, {1, 2}, {25, 0}};
    CHECK(flat(v, zero, 3) == want);
    CHECK(Naive(v).search(zero, 3) == want && Naive(v).search(zero, 3, false) == want);
    CHECK(flat(v, zero, 10).size() == 4 && Naive(v).search(zero, 10).size() == 4 && flat(v, zero, 10)[3].first == 130050);
    CHECK(flat(v, zero, 0).empty() && Naive(v).search(zero, 0).empty());
    CHECK(flat(Vectors{}, zero, 3).empty() && Clustered(Vectors{}, 4).search(zero, 3, 4).empty());
    std::vector<std::uint8_t> three{0, 0, 0};
    CHECK(refuses([&] { flat(v, three, 1); }) && refuses([&] { Naive(v).search(three, 1); }));
    CHECK(refuses([&] { Clustered(v, 2).search(three, 1, 1); }));

    // every exact method agrees, also with many ties (only 3 different values) and awkward lengths
    for (auto [dim, values] : {std::pair{1, 3}, {7, 3}, {33, 256}, {784, 256}}) {
        Vectors data = random_rows(2000, dim, values, dim), queries = random_rows(40, dim, values, 99);
        Naive naive(data);
        Clustered index(data, 20);
        CHECK(index.groups() == 20);
        std::vector<Hits> truth, some;
        for (std::size_t i = 0; i < queries.size(); i++) {
            truth.push_back(naive.search(queries[i], 10));
            CHECK(naive.search(queries[i], 10, false) == truth[i]);
            CHECK(flat(data, queries[i], 10) == truth[i]);
            CHECK(index.search(queries[i], 10, 20) == truth[i]); // looking in every group misses nothing
            some.push_back(index.search(queries[i], 10, 5));
        }
        for (unsigned threads : {0u, 1u, 3u, 16u})
            CHECK(in_parallel(queries, threads, [&](Bytes q) { return flat(data, q, 10); }) == truth);
        CHECK(recall(truth, truth) == 1 && recall(truth, some) > 0.25 && recall(truth, some) <= 1);
    }

    // one group: its centre is the average row, here (259/4, 260/4) rounded
    CHECK((Clustered(v, 1).centres().data == std::vector<std::uint8_t>{65, 65}));

    // groups that really exist are found: 4 far apart clumps, one look is enough
    Vectors clumps = random_rows(400, 8, 5, 7);
    for (std::size_t i = 0; i < clumps.data.size(); i++) clumps.data[i] += std::uint8_t(i / 8 % 4 * 60);
    Clustered index(clumps, 12, 3);
    for (std::size_t i = 0; i < 400; i++) CHECK(index.search(clumps[i], 1, 1)[0].first == 0);

    CHECK(recall({{{1, 1}, {2, 2}}}, {{{2, 2}, {9, 9}}}) == 0.5);
    std::puts("ok");
}
