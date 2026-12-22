"""The same search in FAISS, the usual library for this, as an outside yardstick. One thread, same queries."""
import time
import faiss
import numpy as np

read = lambda p: np.fromfile(p, np.uint8, offset=16).reshape(-1, 784).astype("float32")
base, queries = read("data/train"), read("data/t10k")
tune, test = queries[:1000], queries[1000:2000]
flat = faiss.IndexFlatL2(784)
flat.add(base)
truth = lambda q: flat.search(q, 10)[1]
recall = lambda a, b: np.mean([len(set(x) & set(y)) / 10 for x, y in zip(a, b)])


def timed(index, q):  # one query per call, like bench.cpp
    start = time.perf_counter()
    found = np.vstack([index.search(q[i:i + 1], 10)[1] for i in range(len(q))])
    return (time.perf_counter() - start) / len(q) * 1000, found


tune_truth, test_truth = truth(tune), truth(test)
faiss.omp_set_num_threads(12)
index = faiss.index_factory(784, "IVF256,Flat")
index.train(base)
index.add(base)
index.nprobe = next(p for p in range(1, 257) if [setattr(index, "nprobe", p)] and recall(tune_truth, index.search(tune, 10)[1]) >= 0.99)
faiss.omp_set_num_threads(1)
print("FAISS", faiss.__version__, "looks in", index.nprobe, "groups")
for name, i in (("exact", flat), ("clustered", index)):
    ms, found = timed(i, test)
    print(f"{name}: {ms:.3f} ms per query, {100 * recall(test_truth, found):.1f}%, n={len(test)}")
