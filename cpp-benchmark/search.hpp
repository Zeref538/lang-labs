// Nearest neighbour search over byte vectors, from the plain way to a clustered index.
// Distances are exact integers and ties go to the lower id, so every exact method must give the same answer.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <random>
#include <span>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

using Bytes = std::span<const std::uint8_t>;
using Hit = std::pair<std::int32_t, std::int32_t>; // squared distance, id
using Hits = std::vector<Hit>;

struct Vectors { // all rows in one block of memory
    std::size_t dim = 0;
    std::vector<std::uint8_t> data;
    std::size_t size() const { return dim ? data.size() / dim : 0; }
    Bytes operator[](std::size_t i) const { return {data.data() + i * dim, dim}; }
};

inline void same_length(std::size_t a, std::size_t b) {
    if (a != b) throw std::invalid_argument("query and data have different lengths");
}

// The compiler turns this loop into AVX2. It may not do that to the float loop in Naive,
// because adding floats in another order changes the answer.
inline std::int32_t distance(Bytes a, Bytes b) {
    std::int32_t sum = 0;
    for (std::size_t i = 0; i < a.size(); i++) {
        std::int32_t d = std::int32_t(a[i]) - b[i];
        sum += d * d;
    }
    return sum;
}

class Best { // keeps the k nearest, worst one on top
public:
    explicit Best(std::size_t k) : k_(k) { heap_.reserve(k + 1); }
    void offer(Hit h) {
        if (heap_.size() == k_ && (k_ == 0 || h >= heap_.front())) return;
        heap_.push_back(h);
        std::push_heap(heap_.begin(), heap_.end());
        if (heap_.size() > k_) { std::pop_heap(heap_.begin(), heap_.end()); heap_.pop_back(); }
    }
    Hits sorted() && { std::sort_heap(heap_.begin(), heap_.end()); return std::move(heap_); }
private:
    std::size_t k_;
    Hits heap_;
};

// 1. The baseline: a vector of float vectors, one loop, sort everything.
class Naive {
public:
    explicit Naive(const Vectors &v) {
        for (std::size_t i = 0; i < v.size(); i++) rows_.emplace_back(v[i].begin(), v[i].end());
    }
    Hits search(Bytes q, std::size_t k, bool sort_all = true) const {
        Hits all;
        Best best(k);
        for (std::size_t i = 0; i < rows_.size(); i++) {
            same_length(q.size(), rows_[i].size());
            float sum = 0;
            for (std::size_t j = 0; j < q.size(); j++) {
                float d = rows_[i][j] - q[j];
                sum += d * d;
            }
            Hit h{std::int32_t(sum), std::int32_t(i)};
            if (sort_all) all.push_back(h);
            else best.offer(h);
        }
        if (!sort_all) return std::move(best).sorted(); // 2. keep ten, not sixty thousand
        std::sort(all.begin(), all.end());
        all.resize(std::min(k, all.size()));
        return all;
    }
private:
    std::vector<std::vector<float>> rows_;
};

// 3. Bytes in one block, integer maths the compiler can vectorise.
inline Hits flat(const Vectors &v, Bytes q, std::size_t k) {
    if (v.size()) same_length(q.size(), v.dim);
    Best best(k);
    for (std::size_t i = 0; i < v.size(); i++) best.offer({distance(q, v[i]), std::int32_t(i)});
    return std::move(best).sorted();
}

// 4. Any search, many queries at once: each thread takes the next one waiting.
template <class Search>
std::vector<Hits> in_parallel(const Vectors &queries, unsigned threads, Search search) {
    std::vector<Hits> out(queries.size());
    std::atomic<std::size_t> next{0};
    std::vector<std::jthread> pool;
    for (unsigned t = 0; t < std::max(1u, threads); t++)
        pool.emplace_back([&] {
            for (std::size_t i; (i = next++) < out.size();) out[i] = search(queries[i]);
        });
    pool.clear(); // waits for all of them
    return out;
}

// 5. Group similar rows, then look only inside the few groups nearest the query. Fast, but may miss some.
class Clustered {
public:
    Clustered(const Vectors &v, std::size_t groups, unsigned seed = 1) : dim_(v.dim) {
        groups = std::min(groups, v.size());
        centres_.dim = dim_;
        std::vector<std::size_t> pick(v.size());
        std::iota(pick.begin(), pick.end(), 0);
        std::shuffle(pick.begin(), pick.end(), std::mt19937(seed));
        for (std::size_t g = 0; g < groups; g++)
            centres_.data.insert(centres_.data.end(), v[pick[g]].begin(), v[pick[g]].end());

        // k-means: put each row with its nearest centre, move each centre to the middle of its rows
        std::size_t sample = std::min(v.size(), groups * 50);
        for (int round = 0; round < 10; round++) {
            std::vector<std::int64_t> sum(groups * dim_);
            std::vector<std::int64_t> count(groups);
            for (std::size_t s = 0; s < sample; s++) {
                Bytes row = v[pick[s]];
                std::size_t g = nearest(row);
                count[g]++;
                for (std::size_t j = 0; j < dim_; j++) sum[g * dim_ + j] += row[j];
            }
            for (std::size_t g = 0; g < groups; g++)
                for (std::size_t j = 0; count[g] && j < dim_; j++)
                    centres_.data[g * dim_ + j] = std::uint8_t((sum[g * dim_ + j] + count[g] / 2) / count[g]);
        }

        members_.resize(groups);
        std::vector<std::vector<std::int32_t>> ids(groups);
        for (std::size_t i = 0; i < v.size(); i++) ids[nearest(v[i])].push_back(std::int32_t(i));
        for (std::size_t g = 0; g < groups; g++) {
            members_[g].rows.dim = dim_;
            for (auto i : ids[g])
                members_[g].rows.data.insert(members_[g].rows.data.end(), v[i].begin(), v[i].end());
            members_[g].ids = std::move(ids[g]);
        }
    }
    std::size_t groups() const { return members_.size(); }
    const Vectors &centres() const { return centres_; }
    Hits search(Bytes q, std::size_t k, std::size_t look_in) const {
        Best best(k);
        for (auto [_, g] : flat(centres_, q, look_in)) {
            const Group &group = members_[g];
            for (std::size_t i = 0; i < group.ids.size(); i++)
                best.offer({distance(q, group.rows[i]), group.ids[i]});
        }
        return std::move(best).sorted();
    }
private:
    struct Group { Vectors rows; std::vector<std::int32_t> ids; };
    std::size_t nearest(Bytes row) const { return std::size_t(flat(centres_, row, 1)[0].second); }
    std::size_t dim_;
    Vectors centres_;
    std::vector<Group> members_;
};

// Share of the true nearest rows that a search also found.
inline double recall(const std::vector<Hits> &truth, const std::vector<Hits> &found) {
    std::size_t hit = 0, total = 0;
    for (std::size_t i = 0; i < truth.size(); i++) {
        total += truth[i].size();
        for (const Hit &h : truth[i]) hit += std::count(found[i].begin(), found[i].end(), h);
    }
    return total ? double(hit) / double(total) : 1;
}
