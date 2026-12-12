module aurora.ui;

import std;

namespace aurora {

void bindCommand(Button& button, std::shared_ptr<CommandRouter> router, std::string id) {
    if (!router) {
        button.setEnabled(false);
        return;
    }
    auto refresh = [&button, weak = std::weak_ptr(router), id] {
        auto owner = weak.lock();
        button.setEnabled(owner && owner->canExecute(id));
    };
    ScopedConnection connection = router->changed.connect(refresh);
    button.clicked.connect([router = std::move(router), id = std::move(id),
                            connection = std::move(connection)] {
        if (connection.connected()) router->execute(id);
    });
    refresh();
}

}  // namespace aurora
