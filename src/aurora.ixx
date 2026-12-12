// Aurora UI compatibility facade: `import aurora;` keeps the pre-P10 API.
//
// P10 module layers:
//   aurora.core     core/i18n/system/animation
//   aurora.models   headless models, re-exported through aurora.ui
//   aurora.ui       paint/theme/layout/widget/controls/model_view/app/dialog/document/resources
//   aurora.network  HTTP/WebSocket
//   aurora.data     SQLite
//   aurora.media    audio/video
//   aurora.com      OLE/COM/ActiveX
//   aurora.webview  WebView2
export module aurora;

import std;

export import aurora.ui;
export import aurora.core;
export import aurora.network;
export import aurora.data;
export import aurora.media;
export import aurora.com;
export import aurora.webview;

// Keep optional adapters out of aurora.ui and the headless models.
export namespace aurora {
[[nodiscard]] inline UiRegistry desktopRegistry() {
    UiRegistry registry;
    registry.registerType<ActiveXHost>("activexhost").value();
    registry.registerType<VideoPlayer>("videoplayer").value();
    registry.registerType<WebView>("webview").value();
    return registry;
}
}  // namespace aurora
