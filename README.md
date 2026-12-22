# lang-labs

I mostly write Python, which hides memory, processor speed and disk writes. These three labs go underneath it: a memory allocator in C, a vector search in C++ and a REST API in Java. Each one is measured against the plain version of itself.

![The three labs running: allocator table, search table, crash test](docs/demo.gif)

The GIF replays real output from the commands below.

## Result

| Lab | Baseline | Result |
|---|---|---|
| [C allocator](c-allocator) | first fit: 20% wasted, 188 ns per call | size classes: 20% wasted, 20 ns per call (175,350 calls recorded from Python) |
| [C++ vector search](cpp-benchmark) | plain loop: 37.1 ms per search (n=100) | clustered index: 0.244 ms, 152x faster, finds 99.0% of the true top 10 (n=1,000) |
| [Java REST API](java-rest-api) | database defaults: 11 of 12 confirmed saves lost when the server is killed | shipped settings: 0 of 48 lost |

**glibc still wins on speed for the Python recording.** The standard allocator took 11 ns and wasted 13% there. My best took 20 ns and wasted 20%.

## Run it

```
(cd c-allocator && make test bench)
(cd cpp-benchmark && make test bench)
(cd java-rest-api && ./mvnw package && python3 crash_test.py)
```

The C and C++ labs need Linux with gcc 13 or newer, and the C++ one a processor with AVX2. On Windows or a Mac, run them in Docker from this folder:

```
docker run --rm --security-opt seccomp=unconfined -v "$PWD:/w" -w /w/c-allocator gcc:14 make test bench
```

Java needs version 21. To start the API: `java -jar target/applications-api-*.jar`, then open `http://127.0.0.1:8080/applications`.

## Architecture

```mermaid
flowchart LR
  subgraph C["C allocator"]
    R[real programs] -->|record.so| T[recorded calls] --> H[first fit, best fit, size classes, glibc]
  end
  subgraph P["C++ search"]
    I[60,000 images] --> E[exact search] --> K[true top 10]
    I --> X[256 groups, look in 9] --> K2[found top 10]
    K --> M[recall]
    K2 --> M
  end
  subgraph J["Java API"]
    Q[HTTP request] --> V[checks and allowed moves] --> D[(HSQLDB file)]
  end
```

- **C:** every block carries its size at both ends, so a freed block can join its neighbours at once. The only difference between the three versions is how a free block is found.
- **C++:** images are bytes in one long block, so the compiler can compare 32 at a time. The index groups similar images first and then searches only the nearest groups.
- **Java:** a job application tracker. An application can only move along allowed steps (applied, interview, offer), and a version number on each row stops two people overwriting each other.

## Evaluation

### C allocator

The calls were recorded from three real programs (compiling with gcc, running Python, a git command) and replayed. Time is the best of 8 replays on a Ryzen 5 5500, in the `gcc:14` image.

| Recording | Calls | First fit | Best fit | Size classes | glibc 2.41 |
|---|---|---|---|---|---|
| gcc | 91,481 | 18%, 9 ns | 9%, 29 ns | **6%**, 17 ns | 12%, 11 ns |
| python | 175,350 | 20%, 188 ns | 20%, 523 ns | 20%, 20 ns | **13%, 11 ns** |
| git | 15,008 | 4%, 6 ns | 4%, 7 ns | 4%, 14 ns | 4%, 14 ns |

The percentage is memory taken beyond what the program asked for.

- **The first size classes were slower than first fit.** Grouping by powers of two took 252 ns per call on the Python recording. Giving every small size its own list brought that to 20 ns with no extra memory.
- **On git there is no winner on memory.** All four waste 4%.

### C++ vector search

Finding the 10 closest of 60,000 [Fashion-MNIST](https://github.com/zalandoresearch/fashion-mnist) images (784 bytes each).

| Step | Per search | Faster than the start | Searches | Finds the true top 10 |
|---|---|---|---|---|
| Plain loop, sort everything | 37.120 ms | 1x | 100 | 100.0% |
| Keep only the best 10 | 33.919 ms | 1x | 100 | 100.0% |
| Bytes in one block, AVX2 | 5.298 ms | 7x | 1,000 | 100.0% |
| Clustered index | 0.244 ms | 152x | 1,000 | 99.0% |
| AVX2, 12 threads | 0.884 ms | 42x | 1,000 | 100.0% |
| Clustered index, 12 threads | 0.040 ms | 933x | 1,000 | 99.0% |

- The number of groups to look in was picked on 1,000 images and scored on 1,000 others.
- **Outside check:** [FAISS](https://github.com/facebookresearch/faiss) 1.16.1 on one thread took 7.09 ms for exact search. Its own 256-group index also needed 9 groups and took 0.336 ms for 99.1%. That is the same range as mine, but not a fair race: FAISS ran on 4-byte floats and mine on bytes. Run it with `faiss_check.py`.

### Java REST API

`crash_test.py` saves an application, waits for the "201 Created" reply, kills the server at once, restarts it and looks for the row.

| Database settings | Confirmed saves lost |
|---|---|
| HSQLDB default (writes up to half a second later) | 11 of 12 |
| HSQLDB, write before replying (shipped) | **0 of 48** |

The first version used H2. Its default also lost 11 of 12, and even with `WRITE_DELAY=0` it lost a save in repeated runs, so I changed databases.

23 tests, nearly all through real HTTP. They cover all 49 pairs of status changes, and 50 people changing one application at the same moment, where exactly 1 wins.

### Do the tests catch bugs?

I broke copies of the code on purpose. This is what the tests caught:

| Part | First try | After adding tests |
|---|---|---|
| C | 9 of 9 | |
| C++ | 11 of 12 | 12 of 12 |
| Java | 20 of 30 | 30 of 30 |

The Java misses were not small: deleting one application could wipe all of them, the saved link could vanish, and the API could open itself to the network, all with green tests. A first round of 10 easier bugs had scored 10 of 10. The 10 bugs that got through were then used to write the new tests, so 30 of 30 shows those holes are closed, not that no others exist.

The C and C++ tests also run under the address, undefined behaviour and (C++) thread checkers.

A harder round was then written for C and C++, 10 bugs each, one change per run. C caught 7 of 10 at first. The misses were a split that left 32 bytes unused, a request that exactly filled the arena being refused, and a best-fit tie going the other way. Three tests now catch them: 10 of 10. C++ caught 9 of 9 bugs that change any output. The tenth (a read past the end of an empty heap when k = 0) gave the same output in every test run, so it is not counted. Sample: 10 bugs per language, one run each.

## Limitations

- The allocator handles one thread and never gives memory back to the system. glibc does both, which costs it time.
- Three recordings are three programs, not all programs. Another one could rank the allocators differently.
- The search holds everything in memory and cannot add images after the index is built. Speeds are from one desktop processor.
- Killing the server is not the same as losing power. A power cut was not tested.
- The API has no login, so it only listens on the same computer. After a crash it takes about 11 seconds to start, because the database waits to be sure no other server has the file open.

## What I would do next

- Give each thread its own small cache in the allocator, which is how glibc gets to 11 ns.
- Try smaller codes for each image (product quantisation) and measure what it costs in recall.
- Put the API on Postgres and run the same crash test.

## Card summary

Python hides memory, speed and disk writes, so I built an allocator in C, a vector search in C++ and an API in Java: the search is 152x faster at 99% recall, and the API kept 48 of 48 saves through forced kills.
ML teams need people who can tell why a model server is slow or losing data, not only call it.

## License

MIT. Fashion-MNIST is by Zalando Research, also MIT, and is downloaded, not included.
