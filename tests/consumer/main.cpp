import aurora;
import aurora.abi;

int main() {
    if (aurora::abi::aurora_abi_version() != 2) {
        return 1;
    }
    if (aurora::abi::aurora_abi_version_string() == nullptr) {
        return 2;
    }
    const aurora::abi::AuroraAbiInfo info = aurora::abi::aurora_abi_info();
    if (info.abi_version != aurora::abi::aurora_abi_version()) {
        return 3;
    }
    if (aurora::abi::aurora_plugin_abi_version() != 1) {
        return 4;
    }
    aurora::Application app("Aurora consumer");
    return 0;
}

