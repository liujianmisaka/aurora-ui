// Aurora UI public module interface (source of truth for the public API).
//
// The public API is split into layered module partitions:
//   aurora:core       value types, errors, signals, constraints
//   aurora:events     event types and event payloads
//   aurora:i18n       translation catalogs
//   aurora:system     Timer/clipboard/diagnostics/shell services
//   aurora:animation  easing and value animations
//   aurora:paint      Font/Image/Path/Painter
//   aurora:theme      Theme and color roles
//   aurora:layout     Layout managers
//   aurora:widget     Widget base class
//   aurora:controls   standard controls
//   aurora:model_view TableView/TreeView + ItemModel
//   aurora:app        Application/Window/plugins/documents/printing
//   aurora:dialog     Dialog/MessageDialog
//   aurora:network    HTTP/WebSocket
//   aurora:data       SQLite database
//   aurora:document   Document/DocumentManager/PrintLayout
//   aurora:resources  declarative UI resources/language service
//   aurora:media      audio/video players
//   aurora:com        OLE/COM/automation/ActiveX
//   aurora:webview    WebView2 widget
//
// Consumers keep using `import aurora;` for the UI aggregate. A minimal
// dependency path is `import aurora.abi;` (C ABI only, no UI link).
// Implementation units stay in src/**/*.cpp as `module aurora;` units.
export module aurora;

import std;

export import :core;
export import :events;
export import :i18n;
export import :system;
export import :animation;
export import :paint;
export import :theme;
export import :layout;
export import :widget;
export import :controls;
export import :model_view;
export import :app;
export import :network;
export import :data;
export import :document;
export import :resources;
export import :media;
export import :com;
export import :webview;
export import :dialog;





