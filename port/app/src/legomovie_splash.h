#pragma once
// The card shown while the game starts (app/splash): PROJECT Marea and its Discord, in Russian on a Russian console and in
// English elsewhere. The game loads behind it, so it costs no time; any button puts it away.
#include <functional>
#include <memory>

#include <rex/ui/imgui_dialog.h>
#include <rex/ui/immediate_drawer.h>

namespace legomovie {

// Null when the card is off (startup_card) or this build has none. Made on the UI thread with the other dialogs; shows
// itself from Begin on and lets go of its picture when it is over.
class StartupCard : public rex::ui::ImGuiDialog {
 public:
  using rex::ui::ImGuiDialog::ImGuiDialog;
  virtual void Begin() = 0;
};
std::unique_ptr<StartupCard> MakeStartupCard(rex::ui::ImGuiDrawer* drawer,
                                             std::function<rex::ui::ImmediateDrawer*()> immediate_drawer);

}  // namespace legomovie
