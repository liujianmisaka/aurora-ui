// Aurora UI: late-bound OLE automation (IDispatch).
module;

#include <windows.h>
#include <ole2.h>
#include <oleauto.h>

module aurora.com;

import std;
import aurora.core;
import aurora.ui;

namespace aurora {

namespace {

std::string variantToString(const VARIANT& value) {
    switch (value.vt) {
        case VT_BSTR:
            return value.bstrVal != nullptr ? wideToUtf8(value.bstrVal) : std::string();
        case VT_I1:
            return std::to_string(value.cVal);
        case VT_I2:
            return std::to_string(value.iVal);
        case VT_I4:
            return std::to_string(value.lVal);
        case VT_I8:
            return std::to_string(value.llVal);
        case VT_UI4:
            return std::to_string(value.ulVal);
        case VT_R4:
            return std::format("{}", value.fltVal);
        case VT_R8:
            return std::format("{}", value.dblVal);
        case VT_BOOL:
            return value.boolVal == VARIANT_TRUE ? "true" : "false";
        case VT_EMPTY:
        case VT_NULL:
            return {};
        default:
            return {};
    }
}

BSTR toBstr(std::string_view text) {
    const std::wstring wide = utf8ToWide(text);
    return ::SysAllocString(wide.c_str());
}

}  // namespace

AutomationObject::AutomationObject(void* dispatch) : dispatch_(dispatch) {}

AutomationObject::~AutomationObject() {
    if (dispatch_ != nullptr) {
        static_cast<IDispatch*>(dispatch_)->Release();
        dispatch_ = nullptr;
    }
}

AutomationObject::AutomationObject(AutomationObject&& other) noexcept
    : dispatch_(std::exchange(other.dispatch_, nullptr)) {}

AutomationObject& AutomationObject::operator=(AutomationObject&& other) noexcept {
    if (this != &other) {
        if (dispatch_ != nullptr) {
            static_cast<IDispatch*>(dispatch_)->Release();
        }
        dispatch_ = std::exchange(other.dispatch_, nullptr);
    }
    return *this;
}

std::optional<std::string> AutomationObject::property(std::string_view name) const {
    if (dispatch_ == nullptr) {
        return std::nullopt;
    }
    auto* dispatch = static_cast<IDispatch*>(dispatch_);
    const std::wstring wide = utf8ToWide(name);
    LPOLESTR names[] = {const_cast<LPOLESTR>(wide.c_str())};
    DISPID id = DISPID_UNKNOWN;
    if (FAILED(dispatch->GetIDsOfNames(IID_NULL, names, 1, LOCALE_USER_DEFAULT, &id))) {
        return std::nullopt;
    }
    DISPPARAMS parameters{};
    VARIANT result;
    ::VariantInit(&result);
    if (FAILED(dispatch->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_PROPERTYGET,
                                &parameters, &result, nullptr, nullptr))) {
        return std::nullopt;
    }
    std::optional<std::string> value = variantToString(result);
    ::VariantClear(&result);
    return value;
}

bool AutomationObject::setProperty(std::string_view name, std::string value) {
    if (dispatch_ == nullptr) {
        return false;
    }
    auto* dispatch = static_cast<IDispatch*>(dispatch_);
    const std::wstring wide = utf8ToWide(name);
    LPOLESTR names[] = {const_cast<LPOLESTR>(wide.c_str())};
    DISPID id = DISPID_UNKNOWN;
    if (FAILED(dispatch->GetIDsOfNames(IID_NULL, names, 1, LOCALE_USER_DEFAULT, &id))) {
        return false;
    }
    VARIANT argument;
    ::VariantInit(&argument);
    argument.vt = VT_BSTR;
    argument.bstrVal = toBstr(value);
    DISPID dispid_put = DISPID_PROPERTYPUT;
    DISPPARAMS parameters{};
    parameters.cArgs = 1;
    parameters.rgvarg = &argument;
    parameters.cNamedArgs = 1;
    parameters.rgdispidNamedArgs = &dispid_put;
    const HRESULT result = dispatch->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT,
                                            DISPATCH_PROPERTYPUT, &parameters, nullptr, nullptr,
                                            nullptr);
    ::VariantClear(&argument);
    return SUCCEEDED(result);
}

Result<std::string> AutomationObject::invoke(std::string_view method,
                                             std::vector<std::string> arguments) const {
    if (dispatch_ == nullptr) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "automation object is empty"));
    }
    auto* dispatch = static_cast<IDispatch*>(dispatch_);
    const std::wstring wide = utf8ToWide(method);
    LPOLESTR names[] = {const_cast<LPOLESTR>(wide.c_str())};
    DISPID id = DISPID_UNKNOWN;
    if (FAILED(dispatch->GetIDsOfNames(IID_NULL, names, 1, LOCALE_USER_DEFAULT, &id))) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "automation member not found"));
    }
    std::vector<VARIANT> storage(arguments.size());
    std::vector<VARIANT> ordered(arguments.size());
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        ::VariantInit(&storage[index]);
        storage[index].vt = VT_BSTR;
        storage[index].bstrVal = toBstr(arguments[arguments.size() - 1 - index]);
        ordered[index] = storage[index];
    }
    DISPPARAMS parameters{};
    parameters.cArgs = static_cast<UINT>(ordered.size());
    parameters.rgvarg = ordered.empty() ? nullptr : ordered.data();
    VARIANT result;
    ::VariantInit(&result);
    EXCEPINFO exception{};
    const HRESULT invoke_result = dispatch->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT,
                                                   DISPATCH_METHOD, &parameters, &result,
                                                   &exception, nullptr);
    std::string text;
    if (SUCCEEDED(invoke_result)) {
        text = variantToString(result);
    }
    ::VariantClear(&result);
    for (VARIANT& value : storage) {
        ::VariantClear(&value);
    }
    if (FAILED(invoke_result)) {
        return std::unexpected(Error::make(ErrorCode::Win32, "automation invoke failed"));
    }
    return text;
}

Result<AutomationObject> OleAutomation::create(std::string_view prog_id) {
    if (prog_id.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "empty ProgID"));
    }
    const std::wstring wide = utf8ToWide(prog_id);
    CLSID class_id{};
    if (FAILED(::CLSIDFromProgID(wide.c_str(), &class_id))) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "ProgID not registered"));
    }
    IDispatch* dispatch = nullptr;
    if (FAILED(::CoCreateInstance(class_id, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dispatch))) ||
        dispatch == nullptr) {
        return std::unexpected(Error::make(ErrorCode::Win32, "CoCreateInstance failed"));
    }
    return AutomationObject(dispatch);
}

}  // namespace aurora
