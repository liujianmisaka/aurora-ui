// Minimal ABI-only consumer: no UI module, no UI link dependencies.
import aurora.abi;

int main() {
    if (aurora::abi::aurora_abi_version() != 2) {
        return 1;
    }
    if (aurora::abi::aurora_plugin_abi_version() != 1) {
        return 2;
    }
    if (aurora::abi::aurora_abi_version_string() == nullptr) {
        return 3;
    }
    return 0;
}
