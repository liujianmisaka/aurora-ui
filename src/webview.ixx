// Aurora UI module partition: embedded WebView2.
export module aurora.webview;

import std;
import aurora.core;
import aurora.ui;

export {
namespace aurora {

// WebView2-backed browser widget. The WebView2 SDK and Loader DLL are optional
// build dependencies; isAvailable() reports whether the runtime was found.
class WebView final : public Widget {
public:
    struct Impl;

    WebView();
    ~WebView() override;

    [[nodiscard]] bool isAvailable() const;
    [[nodiscard]] bool isReady() const;
    [[nodiscard]] std::string currentUrl() const;

    void navigate(std::string url);
    void setHtml(std::string html);
    void reload();

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(bool)> readyChanged;
    Signal<void(std::string)> navigationCompleted;

protected:
    void resizeEvent(ResizeEvent& event) override;

private:
    std::shared_ptr<Impl> impl_;
};

}  // namespace aurora
}

