module aurora.ui;

import std;

namespace aurora {

DocumentSession::DocumentSession(std::string title, Factory factory, Dirty modified, Save save)
    : title_(std::move(title)), factory_(std::move(factory)), dirty_(std::move(modified)),
      save_(std::move(save)) {}

std::shared_ptr<DocumentSession> DocumentSession::text(std::shared_ptr<Document> doc) {
    if (!doc) return {};
    auto session = std::make_shared<DocumentSession>(doc->title(),
        [doc] { return std::make_unique<DocumentView>(doc); },
        [doc] { return doc->isModified(); }, [doc] { return doc->save(); });
    session->text_ = doc;
    session->text_change_ = doc->changed.connect([weak = std::weak_ptr(session)] {
        if (auto current = weak.lock()) current->invalidate();
    });
    return session;
}

std::string DocumentSession::title() const { return text_ ? text_->title() : title_; }
bool DocumentSession::isModified() const { return dirty_ && dirty_(); }
void DocumentSession::invalidate() {
    commands_->invalidate();
    changed.emit();
}

Status DocumentSession::save() {
    if (saving_ || !save_)
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "cannot save this document"));
    saving_ = true;
    Status result;
    try {
        result = save_();
    } catch (const std::exception& ex) {
        result = std::unexpected(Error::make(ErrorCode::Io, ex.what()));
    }
    saving_ = false;
    error_ = result ? std::string{} : result.error().message;
    invalidate();
    return result;
}

DocumentWorkspace::DocumentWorkspace(std::shared_ptr<CommandRouter> router)
    : Widget("DocumentWorkspace"), router_(router ? std::move(router) : std::make_shared<CommandRouter>()) {
    setLayout<BoxLayout>(Orientation::Vertical, 0.f);
    tabs_ = &emplaceChild<TabView>();
    tabs_->setLayoutStretch(1);
    switched_ = tabs_->currentChanged.connect([this](int) {
        if (!updating_) activate();
    });
}

DocumentWorkspace::~DocumentWorkspace() {
    switched_.disconnect();
    if (!pages_.empty()) router_->setActive(nullptr);
}

int DocumentWorkspace::open(std::shared_ptr<DocumentSession> session, std::shared_ptr<CommandTarget> view) {
    if (updating_ || !session || !session->factory_) return -1;
    auto page = session->factory_();
    if (!page) return -1;
    if (!session->commands_->contains("save")) {
        std::weak_ptr<DocumentSession> weak = session;
        session->commands_->add("save", [weak] {
            auto doc = weak.lock();
            return doc && doc->save().has_value();
        }, [weak] {
            auto doc = weak.lock();
            return doc && doc->save_ && !doc->saving_ && doc->isModified();
        });
    }
    updating_ = true;
    pages_.push_back({session, std::move(view), session->changed.connect([this] { refreshTitles(); })});
    const int index = tabs_->addTab(session->title(), std::move(page));
    tabs_->setCurrentIndex(index);
    refreshTitles();
    updating_ = false;
    activate();
    return index;
}

void DocumentWorkspace::refreshTitles() {
    for (int i = 0; i < count(); ++i) {
        auto session = pages_[i].session;
        tabs_->setTabTitle(i, session->title() + (session->isModified() ? " *" : ""));
    }
}

bool DocumentWorkspace::close(int index, ClosePolicy policy) {
    if (updating_ || index < 0 || index >= count()) return false;
    auto session = pages_[index].session;
    const bool last = std::count_if(pages_.begin(), pages_.end(), [&](const auto& page) {
        return page.session == session;
    }) == 1;
    updating_ = true;
    if (last && session->isModified() && policy != ClosePolicy::Discard) {
        if (policy != ClosePolicy::Save || !session->save() || session->isModified()) {
            updating_ = false;
            return false;
        }
    }
    if (currentIndex() == index) router_->setActive(nullptr);
    pages_.erase(pages_.begin() + index);
    tabs_->removeTab(index);
    updating_ = false;
    // Closing the active tab can keep the same ordinal and replace its document.
    activate();
    return true;
}

void DocumentWorkspace::activate() {
    const int index = currentIndex();
    if (index < 0 || index >= count()) router_->setActive(nullptr);
    else router_->setActive(pages_[index].session->commands(), pages_[index].view);
    currentChanged.emit(index);
}

int DocumentWorkspace::count() const { return static_cast<int>(pages_.size()); }
void DocumentWorkspace::setCurrentIndex(int index) { if (!updating_) tabs_->setCurrentIndex(index); }
int DocumentWorkspace::currentIndex() const { return tabs_->currentIndex(); }
Widget* DocumentWorkspace::currentView() const { return tabs_->currentPage(); }

std::shared_ptr<DocumentSession> DocumentWorkspace::currentSession() const {
    const int index = currentIndex();
    return index >= 0 && index < count() ? pages_[index].session : nullptr;
}

Status DocumentWorkspace::saveAll() {
    std::vector<std::shared_ptr<DocumentSession>> sessions;
    for (const auto& page : pages_)
        if (std::ranges::find(sessions, page.session) == sessions.end()) sessions.push_back(page.session);
    for (const auto& doc : sessions)
        if (doc->isModified())
            if (auto result = doc->save(); !result) return result;
    return {};
}

}  // namespace aurora
