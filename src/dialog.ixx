// Aurora UI public module partition: Dialog and MessageDialog.
export module aurora.ui:dialog;

import std;
import :events;
import aurora.core;
import :paint;
import :theme;
import :widget;
import :basic_controls;
import :printing;
import :app;
import :resources;

export {
// ===== widgets/file_dialog.hpp =====
namespace aurora {

struct FileDialogFilter {
    std::string label;
    std::string pattern;  // e.g. "*.txt;*.md"
};

struct FileDialogOptions {
    std::string title;
    std::vector<FileDialogFilter> filters;
    std::string default_extension;
};

// Thin, blocking wrapper around the Win32 common file dialogs. Returns the
// selected UTF-8 path, or nullopt when the user cancels or the dialog fails.
class FileDialog {
public:
    FileDialog() = delete;

    [[nodiscard]] static std::optional<std::string> open(Window* owner = nullptr,
                                                         FileDialogOptions options = {});
    [[nodiscard]] static std::optional<std::string> save(Window* owner = nullptr,
                                                         FileDialogOptions options = {});
};

}  // namespace aurora

// ===== widgets/dialog.hpp =====

namespace aurora {



class Button;



namespace detail {

class DialogRoot;

}



// Modal dialog window: a normal top-level Window with a themed content area, an

// optional body widget and a bottom-right button row. exec() shows the window

// modally against an owner window and returns the DialogResult.

//

// A button added with DialogResult::Accepted becomes the default button (Enter

// activates it, rendered as the primary variant). Escape rejects through the

// standard Window modal handling.

class Dialog : public Window {

public:

    explicit Dialog(std::string title, Size size = {420.0f, 260.0f});

    ~Dialog() override;



    // Replaces the body content (owned by the dialog). A Label with wrapping is

    // the typical body for message boxes.

    void setBodyWidget(std::unique_ptr<Widget> body);

    [[nodiscard]] Widget* bodyWidget() const noexcept;



    // Appends a button to the bottom-right row. The dialog owns the button;

    // clicking it stores `result` and closes the dialog.

    Button& addButton(std::string text, DialogResult result);

    // Appends a button that does not close the dialog (page navigation etc.).
    Button& addActionButton(std::string text);
    // Host an ordinary panel as a dialog. A rejected submission keeps it open.
    [[nodiscard]] static Result<std::unique_ptr<Dialog>> fromForm(
        const UiRegistry& registry, const UiNode& root, std::shared_ptr<UiBindingContext> fields,
        std::shared_ptr<CommandRouter> commands, std::function<bool()> submit);



    // Shows the dialog modally (disables `owner` or the active window) and pumps

    // a nested message loop until the dialog closes. The result defaults to

    // Rejected when the window is closed without an explicit result.

    [[nodiscard]] DialogResult exec(Window* owner = nullptr);



private:

    void activateDefaultButton();



    detail::DialogRoot* root_ = nullptr;

    ScopedConnection key_pressed_;

};

// One-page print preview: renders the source window into an ImageView and
// exposes a Print action for the caller.
class PrintPreviewDialog final : public Dialog {
public:
    explicit PrintPreviewDialog(Window& source, std::string title = "Print Preview");

    PrintPreviewDialog(std::vector<Image> pages, std::string title = "Print Preview");

    PrintPreviewDialog(Window& source, PrintPageSettings settings,
                       std::string title = "Print Preview");

    [[nodiscard]] const Image& previewImage() const;

    void setPages(std::vector<Image> pages);

    [[nodiscard]] int pageCount() const noexcept { return static_cast<int>(pages_.size()); }
    [[nodiscard]] int pageIndex() const noexcept { return page_index_; }

    void setPage(int index);

    Signal<void()> printRequested;

private:
    void updatePage();

    std::vector<Image> pages_;
    int page_index_ = 0;
    ImageView* view_ = nullptr;
};


enum class MessageBoxButtons : std::uint8_t {

    Ok,

    OkCancel,

};



// Alias kept for callers that use the singular name.

using MessageBoxButton = MessageBoxButtons;



// Static convenience dialogs built on top of Dialog.

class MessageDialog {

public:

    MessageDialog() = delete;



    [[nodiscard]] static DialogResult show(Window* owner, std::string title, std::string text,

                                           MessageBoxButtons buttons = MessageBoxButtons::Ok);

};



}  // namespace aurora



}  // export




