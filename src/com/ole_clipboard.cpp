// Aurora UI: OLE clipboard text data object.
module;

#include <windows.h>
#include <ole2.h>

module aurora;

import std;
import :internal;

namespace aurora {

namespace {

class TextDataObject final : public IDataObject {
public:
    explicit TextDataObject(std::wstring text) : text_(std::move(text)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IDataObject)) {
            *object = static_cast<IDataObject*>(this);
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

    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* format, STGMEDIUM* medium) override {
        if (format == nullptr || medium == nullptr) {
            return E_INVALIDARG;
        }
        if (format->cfFormat != CF_UNICODETEXT || (format->tymed & TYMED_HGLOBAL) == 0) {
            return DV_E_FORMATETC;
        }
        const std::size_t bytes = (text_.size() + 1) * sizeof(wchar_t);
        HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (memory == nullptr) {
            return E_OUTOFMEMORY;
        }
        void* destination = ::GlobalLock(memory);
        if (destination == nullptr) {
            ::GlobalFree(memory);
            return E_OUTOFMEMORY;
        }
        std::memcpy(destination, text_.c_str(), bytes);
        ::GlobalUnlock(memory);
        medium->tymed = TYMED_HGLOBAL;
        medium->hGlobal = memory;
        medium->pUnkForRelease = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) override {
        return E_NOTIMPL;
    }

    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* format) override {
        if (format == nullptr) {
            return E_INVALIDARG;
        }
        return format->cfFormat == CF_UNICODETEXT && (format->tymed & TYMED_HGLOBAL) != 0
                   ? S_OK
                   : DV_E_FORMATETC;
    }

    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC* output) override {
        if (output != nullptr) {
            *output = {};
            output->ptd = nullptr;
            output->dwAspect = DVASPECT_CONTENT;
            output->lindex = -1;
            output->tymed = TYMED_HGLOBAL;
        }
        return E_NOTIMPL;
    }

    HRESULT STDMETHODCALLTYPE SetData(FORMATETC*, STGMEDIUM*, BOOL) override {
        return E_NOTIMPL;
    }

    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD, IEnumFORMATETC** formats) override {
        if (formats != nullptr) {
            *formats = nullptr;
        }
        return E_NOTIMPL;
    }

    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) override {
        return OLE_E_ADVISENOTSUPPORTED;
    }

    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override {
        return OLE_E_ADVISENOTSUPPORTED;
    }

    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override {
        return OLE_E_ADVISENOTSUPPORTED;
    }

private:
    ULONG references_ = 1;
    std::wstring text_;
};

}  // namespace

bool OleClipboard::setText(std::string_view text) {
    auto* object = new TextDataObject(utf8ToWide(text));
    const HRESULT result = ::OleSetClipboard(static_cast<IDataObject*>(object));
    object->Release();
    return SUCCEEDED(result);
}

std::optional<std::string> OleClipboard::text() {
    IDataObject* object = nullptr;
    if (FAILED(::OleGetClipboard(&object)) || object == nullptr) {
        return std::nullopt;
    }
    FORMATETC format{};
    format.cfFormat = CF_UNICODETEXT;
    format.dwAspect = DVASPECT_CONTENT;
    format.lindex = -1;
    format.tymed = TYMED_HGLOBAL;
    STGMEDIUM medium{};
    if (FAILED(object->GetData(&format, &medium))) {
        object->Release();
        return std::nullopt;
    }
    std::optional<std::string> result;
    if (medium.hGlobal != nullptr) {
        if (const auto* value = static_cast<const wchar_t*>(::GlobalLock(medium.hGlobal));
            value != nullptr) {
            result = wideToUtf8(value);
            ::GlobalUnlock(medium.hGlobal);
        }
    }
    ::ReleaseStgMedium(&medium);
    object->Release();
    return result;
}

void OleClipboard::clear() {
    (void)::OleSetClipboard(nullptr);
}

}  // namespace aurora
