#include <cstdio>
import std;
import aurora.abi;

int main() {
    const auto product = aurora::abi::aurora_abi_product_version();
    const auto info = aurora::abi::aurora_abi_info();
    const auto version = std::format("{}.{}.{}", product.major, product.minor, product.patch);
    if (product.abi_version != 2 || info.abi_version != 2 ||
        !info.product_version || version != info.product_version ||
        version != aurora::abi::aurora_abi_version_string()) return 1;
    std::printf("%s\n", version.c_str());
}
