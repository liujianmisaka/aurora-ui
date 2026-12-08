// Aurora UI module partition: COM ownership helpers.
export module aurora:com;

import std;
import :core;

export {
namespace aurora {

// Minimal COM smart pointer. T must provide AddRef()/Release().
template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;

    ComPtr(ComPtr&& other) noexcept : pointer_(other.detach()) {}
    ComPtr& operator=(ComPtr&& other) noexcept {
        if (this != &other) {
            reset();
            pointer_ = other.detach();
        }
        return *this;
    }

    explicit ComPtr(T* pointer) noexcept : pointer_(pointer) {}

    ~ComPtr() { reset(); }

    void reset() noexcept {
        if (pointer_ != nullptr) {
            pointer_->Release();
            pointer_ = nullptr;
        }
    }

    T* detach() noexcept {
        T* pointer = pointer_;
        pointer_ = nullptr;
        return pointer;
    }

    [[nodiscard]] T* get() const noexcept { return pointer_; }
    T** put() noexcept {
        reset();
        return &pointer_;
    }

    [[nodiscard]] T* operator->() const noexcept { return pointer_; }
    [[nodiscard]] T& operator*() const noexcept { return *pointer_; }
    [[nodiscard]] explicit operator bool() const noexcept { return pointer_ != nullptr; }
    [[nodiscard]] bool operator==(std::nullptr_t) const noexcept { return pointer_ == nullptr; }

private:
    T* pointer_ = nullptr;
};

// RAII for OleInitialize/OleUninitialize.
class OleScope {
public:
    OleScope();
    ~OleScope();

    OleScope(const OleScope&) = delete;
    OleScope& operator=(const OleScope&) = delete;

    [[nodiscard]] bool isValid() const noexcept { return initialized_; }

private:
    bool initialized_ = false;
};

// OLE clipboard text object (CF_UNICODETEXT via IDataObject). Requires an
// OleScope (or equivalent OLE initialization) on the calling thread.
class OleClipboard {
public:
    static bool setText(std::string_view text);
    static std::optional<std::string> text();
    static void clear();
};

// OLE drop target for a native window handle. Emits dragged file paths.
class DropTarget {
public:
    DropTarget();
    ~DropTarget();

    DropTarget(const DropTarget&) = delete;
    DropTarget& operator=(const DropTarget&) = delete;

    bool attach(void* window_handle);
    void detach();
    [[nodiscard]] bool isAttached() const noexcept { return target_ != nullptr; }

    Signal<void(std::vector<std::string>)> filesDropped;

private:
    void* target_ = nullptr;
    void* window_ = nullptr;
};

}  // namespace aurora
}
