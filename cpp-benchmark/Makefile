# setarch -R turns off address randomising, which the thread checker cannot handle on newer kernels.
# Inside Docker that needs --security-opt seccomp=unconfined.
CXXFLAGS = -std=c++20 -Wall -Wextra -Werror -march=x86-64-v3 -pthread
SRC = https://github.com/zalandoresearch/fashion-mnist/raw/master/data/fashion

test:
	$(CXX) $(CXXFLAGS) -O1 -g -fsanitize=address,undefined -o /tmp/search-asan test.cpp && /tmp/search-asan
	$(CXX) $(CXXFLAGS) -O1 -g -fsanitize=thread -o /tmp/search-tsan test.cpp && setarch -R /tmp/search-tsan

bench: data/train data/t10k
	@$(CXX) $(CXXFLAGS) -O3 -o /tmp/search-bench bench.cpp
	@/tmp/search-bench data/train data/t10k

data/%:
	mkdir -p data
	curl -sSfL -o $@.gz $(SRC)/$*-images-idx3-ubyte.gz
	grep $@.gz checksums.txt | sha256sum -c -
	gunzip $@.gz

.PHONY: test bench
