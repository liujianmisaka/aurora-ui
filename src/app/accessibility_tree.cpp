// UI Automation tree providers.
module;

#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <uiautomationcore.h>
#include <uiautomationcoreapi.h>
#pragma warning(push)
#pragma warning(disable : 4471)
#include <uiautomationclient.h>
#pragma warning(pop)

module aurora.ui;

import std;
import :win_window;
import :uia_providers;
import :uia_items;

namespace aurora::detail {

class TreeItemProvider final : public IRawElementProviderSimple,
                               public IRawElementProviderFragment,
                               public ISelectionItemProvider,
                               public IExpandCollapseProvider, public IToggleProvider {
public:
    TreeItemProvider(Window& window, UiaProviderHost& root, TreeView* tree, TreeNode* node)
        : window_(window), root_(root), tree_(tree), path_(pathOf(node)), key_(node->key()) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown)) {
            *object = static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(this));
        } else if (riid == __uuidof(IRawElementProviderSimple)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (riid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else if (riid == __uuidof(ISelectionItemProvider)) {
            *object = static_cast<ISelectionItemProvider*>(this);
        } else if (riid == __uuidof(IToggleProvider)) {
            *object = static_cast<IToggleProvider*>(this);
        } else if (riid == __uuidof(IExpandCollapseProvider)) {
            *object = static_cast<IExpandCollapseProvider*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
#pragma warning(suppress : 5205)
            delete this;
        }
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern_id,
                                                 IUnknown** provider) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (pattern_id == UIA_TogglePatternId && tree_->isCheckable() && node()) {
            *provider = static_cast<IToggleProvider*>(this);
            AddRef();
        } else if (pattern_id == UIA_SelectionItemPatternId) {
            *provider = static_cast<ISelectionItemProvider*>(this);
            AddRef();
        } else if (pattern_id == UIA_ExpandCollapsePatternId && node() != nullptr &&
                   node()->canExpand()) {
            *provider = static_cast<IExpandCollapseProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr || node() == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        switch (property_id) {
            case UIA_IsEnabledPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = tree_->isEnabled() && node()->isEnabled() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = itemBstr(node()->text());
                return S_OK;
            case UIA_ControlTypePropertyId:
                value->vt = VT_I4;
                value->lVal = UIA_TreeItemControlTypeId;
                return S_OK;
            case UIA_SelectionItemIsSelectedPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = tree_ != nullptr && tree_->currentNode() == node() ? VARIANT_TRUE
                                                                                    : VARIANT_FALSE;
                return S_OK;
            case UIA_ExpandCollapseExpandCollapseStatePropertyId:
                value->vt = VT_I4;
                if (!node()->canExpand()) {
                    value->lVal = ExpandCollapseState_LeafNode;
                } else {
                    value->lVal = node()->isExpanded() ? ExpandCollapseState_Expanded
                                                      : ExpandCollapseState_Collapsed;
                }
                return S_OK;
            case UIA_IsOffscreenPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = tree_ == nullptr || tree_->nodeRect(node()).isEmpty()
                                     ? VARIANT_TRUE
                                     : VARIANT_FALSE;
                return S_OK;
            case UIA_BoundingRectanglePropertyId: {
                const Rect tree_bounds = tree_ != nullptr ? tree_->boundsInWindow() : Rect{};
                const Rect node_rect = tree_ != nullptr ? tree_->nodeRect(node()) : Rect{};
                const Point screen =
                    window_.contentToScreen({tree_bounds.x + node_rect.x, tree_bounds.y + node_rect.y});
                const float scale = window_.scale();
                const double values[4] = {screen.x * scale, screen.y * scale,
                                          node_rect.width * scale, node_rect.height * scale};
                SAFEARRAY* array = ::SafeArrayCreateVector(VT_R8, 0, 4);
                if (array == nullptr) {
                    return E_OUTOFMEMORY;
                }
                for (LONG index = 0; index < 4; ++index) {
                    ::SafeArrayPutElement(array, &index, const_cast<double*>(&values[index]));
                }
                value->vt = VT_ARRAY | VT_R8;
                value->parray = array;
                return S_OK;
            }
            default:
                return S_OK;
        }
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
        IRawElementProviderSimple** provider) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (fragment == nullptr || node() == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            if (node()->parent() != nullptr) {
                *fragment = new TreeItemProvider(window_, root_, tree_, node()->parent());
            } else {
                *fragment = itemFragment(root_, tree_);
            }
        } else if (direction == NavigateDirection_FirstChild ||
                   direction == NavigateDirection_LastChild) {
            const auto children = tree_->visibleChildren(*node());
            if (!children.empty()) {
                *fragment = new TreeItemProvider(window_, root_, tree_,
                                                 direction == NavigateDirection_FirstChild
                                                     ? children.front()
                                                     : children.back());
            }
        } else if (direction == NavigateDirection_NextSibling ||
                   direction == NavigateDirection_PreviousSibling) {
            if (node()->parent() != nullptr) {
                const auto siblings = tree_->visibleChildren(*node()->parent());
                for (std::size_t index = 0; index < siblings.size(); ++index) {
                    if (siblings[index] != node()) {
                        continue;
                    }
                    if (direction == NavigateDirection_NextSibling && index + 1 < siblings.size()) {
                        *fragment =
                            new TreeItemProvider(window_, root_, tree_, siblings[index + 1]);
                    } else if (direction == NavigateDirection_PreviousSibling && index > 0) {
                        *fragment =
                            new TreeItemProvider(window_, root_, tree_, siblings[index - 1]);
                    }
                    break;
                }
            }
        }
        if (*fragment != nullptr) {
            (*fragment)->AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = ::SafeArrayCreateVector(VT_I4, 0, 3);
        if (*runtime_id == nullptr) {
            return E_OUTOFMEMORY;
        }
        LONG position = 0;
        int value = UiaAppendRuntimeId;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 1;
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(tree_));
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 2;
        std::size_t path_hash = std::hash<const void*>{}(tree_);
        for (const int index : path_) {
            path_hash ^= static_cast<std::size_t>(index) + 0x9e3779b9U + (path_hash << 6U) +
                         (path_hash >> 2U);
        }
        value = static_cast<int>(path_hash);
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (rect == nullptr || tree_ == nullptr || node() == nullptr) {
            return E_INVALIDARG;
        }
        const Rect tree_bounds = tree_->boundsInWindow();
        const Rect node_rect = tree_->nodeRect(node());
        const Point screen =
            window_.contentToScreen({tree_bounds.x + node_rect.x, tree_bounds.y + node_rect.y});
        const float scale = window_.scale();
        rect->left = screen.x * scale;
        rect->top = screen.y * scale;
        rect->width = node_rect.width * scale;
        rect->height = node_rect.height * scale;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** roots) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (tree_ != nullptr) {
            tree_->setFocus();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        *root = static_cast<IRawElementProviderFragmentRoot*>(root_.fragmentRootAddRef());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Toggle() override {
        if (attachment_.expired() || !node()) return UIA_E_ELEMENTNOTAVAILABLE;
        auto state = node()->checkState();
        if (!tree_->isCheckable() || !tree_->isEnabled() || state == TreeCheckState::Disabled)
            return UIA_E_ELEMENTNOTENABLED;
        return tree_->setChecked(*node(), state != TreeCheckState::Checked) ? S_OK : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* state) override {
        if (!state) return E_INVALIDARG;
        if (attachment_.expired() || !node()) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto check = node()->checkState();
        *state = check == TreeCheckState::Checked ? ToggleState_On :
                 check == TreeCheckState::Partial ? ToggleState_Indeterminate : ToggleState_Off;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Select() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (tree_ != nullptr && node() != nullptr) {
            tree_->setCurrentNode(node());
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE; return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (tree_ != nullptr && tree_->currentNode() == node()) {
            tree_->setCurrentNode(nullptr);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* selected) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (selected == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        *selected = tree_->currentNode() == node() ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(
        IRawElementProviderSimple** container) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (container == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        *container = nullptr;
        if (IRawElementProviderFragment* fragment = itemFragment(root_, tree_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(container));
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Expand() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (node() != nullptr && tree_ != nullptr) {
            node()->setExpanded(true);
            tree_->refresh();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Collapse() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (node() != nullptr && tree_ != nullptr) {
            node()->setExpanded(false);
            tree_->refresh();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* state) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (state == nullptr || node() == nullptr) {
            return E_INVALIDARG;
        }
        if (!node()->canExpand()) {
            *state = ExpandCollapseState_LeafNode;
        } else {
            *state = node()->isExpanded() ? ExpandCollapseState_Expanded
                                         : ExpandCollapseState_Collapsed;
        }
        return S_OK;
    }

private:
    ~TreeItemProvider() = default;

    static std::vector<int> pathOf(TreeNode* node) {
        std::vector<int> path;
        while (node != nullptr && node->parent() != nullptr) {
            const auto siblings = node->parent()->children();
            const auto found = std::find(siblings.begin(), siblings.end(), node);
            if (found == siblings.end()) {
                return {};
            }
            path.push_back(static_cast<int>(std::distance(siblings.begin(), found)));
            node = node->parent();
        }
        std::reverse(path.begin(), path.end());
        return path;
    }

    [[nodiscard]] TreeNode* node() const {
        if (tree_ == nullptr) {
            return nullptr;
        }
        if (!key_.empty()) return tree_->findNode(key_);
        TreeNode* current = &tree_->root();
        for (const int index : path_) {
            const auto children = current->children();
            if (index < 0 || index >= static_cast<int>(children.size())) {
                return nullptr;
            }
            current = children[static_cast<std::size_t>(index)];
        }
        return current;
    }

    Window& window_;
    UiaProviderHost& root_;
    TreeView* tree_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(tree_);
    std::vector<int> path_;
    std::string key_;
    std::atomic<ULONG> references_{1};
};

class TreeSelectionProvider final : public ISelectionProvider {
public:
    TreeSelectionProvider(Window& window, UiaProviderHost& root, TreeView* tree)
        : window_(window), root_(root), tree_(tree) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ISelectionProvider)) {
            *object = static_cast<ISelectionProvider*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
#pragma warning(suppress : 5205)
            delete this;
        }
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY** selection) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (selection == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        TreeNode* current = tree_->currentNode();
        const LONG count = current != nullptr ? 1 : 0;
        *selection = ::SafeArrayCreateVector(VT_UNKNOWN, 0, count);
        if (*selection == nullptr) {
            return E_OUTOFMEMORY;
        }
        if (count == 1) {
            auto* item = new TreeItemProvider(window_, root_, tree_, current);
            IUnknown* unknown = static_cast<IRawElementProviderSimple*>(item);
            LONG index = 0;
            ::SafeArrayPutElement(*selection, &index, unknown);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = FALSE;
        return S_OK;
    }

private:
    ~TreeSelectionProvider() = default;
    Window& window_;
    UiaProviderHost& root_;
    TreeView* tree_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(tree_);
    std::atomic<ULONG> references_{1};
};

IUnknown* createTreeSelectionProvider(Window& window, UiaProviderHost& root, TreeView* tree) {
    return static_cast<IUnknown*>(new TreeSelectionProvider(window, root, tree));
}

}  // namespace aurora::detail
