// Aurora UI umbrella header.
#pragma once

// core
#include "aurora/core/error.hpp"
#include "aurora/core/event.hpp"
#include "aurora/core/signal.hpp"
#include "aurora/core/strings.hpp"
#include "aurora/core/types.hpp"

// application / windowing
#include "aurora/app/application.hpp"
#include "aurora/app/clipboard.hpp"
#include "aurora/app/timer.hpp"
#include "aurora/app/window.hpp"

// painting
#include "aurora/paint/font.hpp"
#include "aurora/paint/image.hpp"
#include "aurora/paint/painter.hpp"

// theme
#include "aurora/theme/theme.hpp"

// layout
#include "aurora/layout/box_layout.hpp"
#include "aurora/layout/flow_layout.hpp"
#include "aurora/layout/grid_layout.hpp"
#include "aurora/layout/layout.hpp"

// widgets
#include "aurora/widgets/button.hpp"
#include "aurora/widgets/checkbox.hpp"
#include "aurora/widgets/combo_box.hpp"
#include "aurora/widgets/dialog.hpp"
#include "aurora/widgets/group_box.hpp"
#include "aurora/widgets/label.hpp"
#include "aurora/widgets/list_box.hpp"
#include "aurora/widgets/menu_bar.hpp"
#include "aurora/widgets/panel.hpp"
#include "aurora/widgets/progress_bar.hpp"
#include "aurora/widgets/radio_button.hpp"
#include "aurora/widgets/scroll_bar.hpp"
#include "aurora/widgets/scroll_view.hpp"
#include "aurora/widgets/separator.hpp"
#include "aurora/widgets/slider.hpp"
#include "aurora/widgets/spacer.hpp"
#include "aurora/widgets/status_bar.hpp"
#include "aurora/widgets/tab_view.hpp"
#include "aurora/widgets/text_box.hpp"
#include "aurora/widgets/widget.hpp"
