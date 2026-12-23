#include <cstdint>
#include <vector>

int main() {
    std::vector<std::vector<uint8_t>> chunks;
    while (true) {
        chunks.emplace_back(1024 * 1024, 1);
    }
    return 0;
}
