#include <cstdlib>
#include <chrono>
#include <thread>
#include <string_view>

// Intentionally misbehaving preview host. Only linked into the CTest fixture.
int main() {
    char mode[32]{};
    size_t size{};
    (void)getenv_s(&size, mode, sizeof(mode), "AURORA_FIXTURE");
    if (std::string_view(mode) == "timeout") std::this_thread::sleep_for(std::chrono::seconds(30));
    std::_Exit(77);
}
