// Aurora UI: minimal OLE/ActiveX control host (client-site based).
//
// This intentionally implements a small subset: create a control by ProgID,
// attach a client site, activate it and close it. Advanced in-place menus and
// accelerator merging are future work.
module;

#include <windows.h>
#include <ole2.h>
#include <oleauto.h>

module aurora.com;

import std;
import aurora.core;
import aurora.ui;

namespace aurora {

struct ActiveXHost::Impl {
    IOleObject* object = nullptr;
    class ClientSite* site = nullptr;
    HWND parent = nullptr;
    RECT bounds{};
    bool created = false;
};

class ClientSite final : public IOleClientSite {
public:
    explicit ClientSite(ActiveXHost::Impl* host) : host_(host) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IOleClientSite)) {
            *object = static_cast<IOleClientSite*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
            delete this;
        }
        return remaining;
    }

    HRESULT STDMETHODCALLTYPE SaveObject() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetMoniker(DWORD, DWORD, IMoniker** moniker) override {
        if (moniker != nullptr) {
            *moniker = nullptr;
        }
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE GetContainer(IOleContainer** container) override {
        if (container != nullptr) {
            *container = nullptr;
        }
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE ShowObject() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnShowWindow(BOOL) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE RequestNewObjectLayout() override { return E_NOTIMPL; }

private:
    ULONG references_ = 1;
    ActiveXHost::Impl* host_ = nullptr;
};

ActiveXHost::ActiveXHost() : Widget("ActiveXHost"), impl_(std::make_unique<Impl>()) {}

ActiveXHost::~ActiveXHost() {
    close();
}

bool ActiveXHost::create(std::string_view prog_id) {
    close();
    if (prog_id.empty() || window() == nullptr) {
        return false;
    }
    const std::wstring wide = utf8ToWide(prog_id);
    CLSID class_id{};
    if (FAILED(::CLSIDFromProgID(wide.c_str(), &class_id))) {
        return false;
    }
    if (FAILED(::CoCreateInstance(class_id, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(
                                      &impl_->object))) ||
        impl_->object == nullptr) {
        close();
        return false;
    }
    impl_->parent = static_cast<HWND>(window()->nativeHandle());
    impl_->site = new ClientSite(impl_.get());
    (void)impl_->object->SetClientSite(impl_->site);
    (void)::OleSetContainedObject(impl_->object, TRUE);
    (void)impl_->object->SetHostNames(L"Aurora UI", L"ActiveX");
    const Point origin = mapToWindow({0.0f, 0.0f});
    impl_->bounds = {static_cast<LONG>(origin.x), static_cast<LONG>(origin.y),
                     static_cast<LONG>(origin.x + rect().width),
                     static_cast<LONG>(origin.y + rect().height)};
    const HRESULT activated =
        impl_->object->DoVerb(OLEIVERB_SHOW, nullptr, impl_->site, 0, impl_->parent,
                              &impl_->bounds);
    if (FAILED(activated)) {
        close();
        return false;
    }
    impl_->created = true;
    return true;
}

void ActiveXHost::close() {
    if (impl_ == nullptr) {
        return;
    }
    if (impl_->object != nullptr) {
        (void)impl_->object->Close(static_cast<DWORD>(OLEIVERB_HIDE));
        impl_->object->Release();
        impl_->object = nullptr;
    }
    if (impl_->site != nullptr) {
        impl_->site->Release();
        impl_->site = nullptr;
    }
    impl_->created = false;
}

bool ActiveXHost::isCreated() const noexcept {
    return impl_ != nullptr && impl_->created;
}

Size ActiveXHost::sizeHint() const {
    return {480.0f, 320.0f};
}

void ActiveXHost::paintEvent(PaintEvent& event) {
    event.painter().fillRect(rect(), theme().palette.surface);
}

void ActiveXHost::resizeEvent(ResizeEvent& event) {
    Widget::resizeEvent(event);
}

}  // namespace aurora
