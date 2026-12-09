// Aurora UI: OLE drop target for file drag-and-drop.
module;

#include <windows.h>
#include <ole2.h>
#include <shellapi.h>

module aurora.com;

import std;
import aurora.core;
import aurora.ui;

namespace aurora {

namespace {

class DropTargetImpl final : public IDropTarget {
public:
    explicit DropTargetImpl(DropTarget& owner) : owner_(owner) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IDropTarget)) {
            *object = static_cast<IDropTarget*>(this);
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

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD, POINTL, DWORD* effect) override {
        if (effect == nullptr) {
            return E_INVALIDARG;
        }
        FORMATETC format{};
        format.cfFormat = CF_HDROP;
        format.dwAspect = DVASPECT_CONTENT;
        format.lindex = -1;
        format.tymed = TYMED_HGLOBAL;
        const bool accepts = data != nullptr && data->QueryGetData(&format) == S_OK;
        *effect = accepts ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* effect) override {
        if (effect != nullptr) {
            *effect = DROPEFFECT_COPY;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragLeave() override { return S_OK; }

    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL, DWORD* effect) override {
        if (effect != nullptr) {
            *effect = DROPEFFECT_COPY;
        }
        if (data == nullptr) {
            return S_OK;
        }
        FORMATETC format{};
        format.cfFormat = CF_HDROP;
        format.dwAspect = DVASPECT_CONTENT;
        format.lindex = -1;
        format.tymed = TYMED_HGLOBAL;
        STGMEDIUM medium{};
        if (FAILED(data->GetData(&format, &medium))) {
            return S_OK;
        }
        std::vector<std::string> files;
        if (medium.hGlobal != nullptr) {
            const UINT count = ::DragQueryFileW(static_cast<HDROP>(medium.hGlobal), 0xFFFFFFFF, nullptr, 0);
            files.reserve(count);
            for (UINT index = 0; index < count; ++index) {
                const UINT length = ::DragQueryFileW(static_cast<HDROP>(medium.hGlobal), index,
                                                    nullptr, 0);
                std::wstring path(length + 1, L'\0');
                (void)::DragQueryFileW(static_cast<HDROP>(medium.hGlobal), index, path.data(),
                                       length + 1);
                path.resize(length);
                files.push_back(wideToUtf8(path));
            }
        }
        ::ReleaseStgMedium(&medium);
        owner_.filesDropped.emit(std::move(files));
        return S_OK;
    }

private:
    ULONG references_ = 1;
    DropTarget& owner_;
};

}  // namespace

DropTarget::DropTarget() = default;

DropTarget::~DropTarget() {
    detach();
}

bool DropTarget::attach(void* window_handle) {
    detach();
    if (window_handle == nullptr) {
        return false;
    }
    auto* impl = new DropTargetImpl(*this);
    if (FAILED(::RegisterDragDrop(static_cast<HWND>(window_handle),
                                  static_cast<IDropTarget*>(impl)))) {
        impl->Release();
        return false;
    }
    target_ = impl;
    window_ = window_handle;
    return true;
}

void DropTarget::detach() {
    if (target_ != nullptr) {
        if (window_ != nullptr) {
            (void)::RevokeDragDrop(static_cast<HWND>(window_));
        }
        static_cast<DropTargetImpl*>(target_)->Release();
        target_ = nullptr;
        window_ = nullptr;
    }
}

}  // namespace aurora
