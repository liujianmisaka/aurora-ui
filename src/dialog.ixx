// Aurora UI public module partition: Dialog and MessageDialog.
export module aurora:dialog;

import std;
import :core;
import :events;
import :paint;
import :theme;
import :widget;
import :controls;
import :app;

export {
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



    // Shows the dialog modally (disables `owner` or the active window) and pumps

    // a nested message loop until the dialog closes. The result defaults to

    // Rejected when the window is closed without an explicit result.

    [[nodiscard]] DialogResult exec(Window* owner = nullptr);



private:

    void activateDefaultButton();



    detail::DialogRoot* root_ = nullptr;

    ScopedConnection key_pressed_;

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


