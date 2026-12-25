// See legomovie_splash.h.
#include "legomovie_splash.h"

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/flags.h>
#include <rex/ui/image_decode.h>
#include <rex/ui/imgui_drawer.h>

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <vector>

#if defined(__SWITCH__)
extern "C" {
#include <switch/runtime/pad.h>
}
#endif

REXCVAR_DEFINE_BOOL(startup_card, true, "LEGO Movie", "The card shown while the game starts (PROJECT Marea). false: none")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

#if defined(__SWITCH__) && defined(LEGOMOVIE_SPLASH_DIR)
#define SPLASH_PICTURE(name, file)                                                                              \
  __asm__(".section .rodata." #name ",\"a\"\n.balign 16\n.global " #name "\n" #name ":\n.incbin \"" LEGOMOVIE_SPLASH_DIR \
          "/" file "\"\n.global " #name "_end\n" #name "_end:\n.previous\n");                                      \
  extern "C" const uint8_t name[];                                                                              \
  extern "C" const uint8_t name##_end[];
SPLASH_PICTURE(legomovie_card_en_720, "marea_en_720.jpg")
SPLASH_PICTURE(legomovie_card_en_1080, "marea_en_1080.jpg")
SPLASH_PICTURE(legomovie_card_ru_720, "marea_ru_720.jpg")
SPLASH_PICTURE(legomovie_card_ru_1080, "marea_ru_1080.jpg")

namespace legomovie {
namespace {

constexpr float kShown = 6.5f, kFadeIn = 0.35f, kFadeOut = 0.6f;
constexpr float kSkipFrom = 0.8f;  // a button still held from the launcher does not put the card away
constexpr uint32_t kRussian = 12;  // XC_LANGUAGE_RUSSIAN

class Card final : public StartupCard {
 public:
  Card(rex::ui::ImGuiDrawer* drawer, std::function<rex::ui::ImmediateDrawer*()> immediate_drawer)
      : StartupCard(drawer), immediate_drawer_(std::move(immediate_drawer)) {
    drawer->AddDialog(this);
  }
  ~Card() override { End(); }

  void Begin() override {
    active_ = true;
    padInitializeAny(&pad_);
    // The game's controller reads stay untouched meanwhile: the button that puts the card away is not the game's.
    rex::ui::SetGameInputBlocked(true);
  }

  bool WantsFrame() const override { return active_; }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!active_)
      return;
    const float w = io.DisplaySize.x > 0.0f ? io.DisplaySize.x : 1280.0f;
    const float h = io.DisplaySize.y > 0.0f ? io.DisplaySize.y : 720.0f;
    using clock = std::chrono::steady_clock;
    if (!picture_) {
      if (tried_ || !Load(h)) {
        End();
        return;
      }
      if (!picture_)  // no drawer yet: the next frame
        return;
      last_ = clock::now();
      shown_ = 0.0f;
      until_ = kShown;
      REXLOG_INFO("[card] shown, {}x{} on {:.0f}x{:.0f}", width_, height_, w, h);
    }
    // Time on the screen, not time passed: a frame held up by the loading counts for a tenth of a second at most, or the
    // card could be over before it was ever seen.
    const auto now = clock::now();
    shown_ += std::min(std::chrono::duration<float>(now - last_).count(), 0.1f);
    last_ = now;
    const float at = shown_;
    padUpdate(&pad_);
    if (padGetButtonsDown(&pad_) && at > kSkipFrom && at < until_ - kFadeOut)
      until_ = at + kFadeOut;
    if (at >= until_) {
      REXLOG_INFO("[card] over after {:.1f} s on the screen", at);
      End();
      return;
    }
    // In over black, out into whatever the game draws by then.
    const float in = std::clamp(at / kFadeIn, 0.0f, 1.0f);
    const float out = std::clamp((until_ - at) / kFadeOut, 0.0f, 1.0f);

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##startup_card", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground)) {
      ImDrawList* list = ImGui::GetWindowDrawList();
      list->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(w, h), IM_COL32(0, 0, 0, int(out * 255.0f)));
      // The whole picture, centred.
      const float scale = std::min(w / float(width_), h / float(height_));
      const float x = (w - float(width_) * scale) * 0.5f, y = (h - float(height_) * scale) * 0.5f;
      list->AddImage(reinterpret_cast<ImTextureID>(picture_.get()), ImVec2(x, y),
                     ImVec2(x + float(width_) * scale, y + float(height_) * scale), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                     IM_COL32(255, 255, 255, int(in * out * 255.0f)));
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
  }

 private:
  bool Load(float display_height) {
    rex::ui::ImmediateDrawer* drawer = immediate_drawer_ ? immediate_drawer_() : nullptr;
    if (!drawer)
      return true;
    tried_ = true;
    const bool russian = rex::system::EffectiveLanguage() == kRussian, large = display_height > 900.0f;
    const uint8_t* from = russian ? (large ? legomovie_card_ru_1080 : legomovie_card_ru_720)
                                  : (large ? legomovie_card_en_1080 : legomovie_card_en_720);
    const uint8_t* to = russian ? (large ? legomovie_card_ru_1080_end : legomovie_card_ru_720_end)
                                : (large ? legomovie_card_en_1080_end : legomovie_card_en_720_end);
    int w = 0, h = 0;
    const std::vector<uint8_t> rgba = rex::ui::DecodeImageRGBA(from, size_t(to - from), w, h);
    if (rgba.empty() || w <= 0 || h <= 0) {
      REXLOG_WARN("[card] the picture does not decode ({} bytes)", size_t(to - from));
      return false;
    }
    width_ = uint32_t(w);
    height_ = uint32_t(h);
    picture_ = drawer->CreateTexture(width_, height_, rex::ui::ImmediateTextureFilter::kLinear, false, rgba.data());
    if (!picture_)
      REXLOG_WARN("[card] no texture for the picture ({}x{})", width_, height_);
    return picture_ != nullptr;
  }

  void End() {
    if (!active_)
      return;
    active_ = false;
    picture_.reset();
    rex::ui::SetGameInputBlocked(false);
  }

  std::function<rex::ui::ImmediateDrawer*()> immediate_drawer_;
  std::unique_ptr<rex::ui::ImmediateTexture> picture_;
  uint32_t width_ = 1280, height_ = 720;
  bool active_ = false, tried_ = false;
  std::chrono::steady_clock::time_point last_{};
  float shown_ = 0.0f, until_ = kShown;
  PadState pad_{};
};

}  // namespace

std::unique_ptr<StartupCard> MakeStartupCard(rex::ui::ImGuiDrawer* drawer,
                                             std::function<rex::ui::ImmediateDrawer*()> immediate_drawer) {
  if (!REXCVAR_GET(startup_card))
    return nullptr;
  return std::make_unique<Card>(drawer, std::move(immediate_drawer));
}

}  // namespace legomovie
#else
namespace legomovie {
std::unique_ptr<StartupCard> MakeStartupCard(rex::ui::ImGuiDrawer*, std::function<rex::ui::ImmediateDrawer*()>) {
  return nullptr;
}
}  // namespace legomovie
#endif
