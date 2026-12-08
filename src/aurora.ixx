// Aurora UI public module interface (source of truth for the public API).
//
// The public API is split into layered module partitions:
//   aurora:core       value types, errors, signals, constraints
//   aurora:events     event types and event payloads\n//   aurora:i18n       translation catalogs
//   aurora:system     Timer/clipboard services\n//   aurora:animation  easing and value animations
//   aurora:paint      Font/Image/Path/Painter
//   aurora:theme      Theme and color roles
//   aurora:layout     Layout managers
//   aurora:widget     Widget base class
//   aurora:controls   standard controls
//   aurora:model_view TableView/TreeView
//   aurora:app        Application/Window
//   aurora:dialog     Dialog/MessageDialog
//
// Consumers keep using `import aurora;`; implementation units stay in
// src/**/*.cpp as `module aurora;` units.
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





