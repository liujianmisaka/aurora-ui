export module aurora.ui:deployment;

import std;

export {
namespace aurora {
struct DeploymentCheck {
    std::string name;
    bool required = true;
    bool present = false;
    std::string detail;
};

struct DeploymentReport {
    std::vector<DeploymentCheck> checks;
    [[nodiscard]] bool ready() const {
        return std::all_of(checks.begin(), checks.end(),
                           [](const DeploymentCheck& check) {
                               return !check.required || check.present;
                           });
    }
};

// Deployment dependency inspection for portable/MSIX installs.
class Deployment {
public:
    static DeploymentReport inspect();
    static std::vector<std::string> missingRequiredDependencies();
};
}  // namespace aurora
}  // export
