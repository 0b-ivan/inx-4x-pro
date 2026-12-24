#include "PasswordGeneratorActivity.h"

#include <I18n.h>
#include <esp_random.h>

#include "../../activities/util/KeyboardEntryActivity.h"
#include "../../components/UITheme.h"
#include "MappedInputManager.h"
#include "PasswordStore.h"
#include "components/GermanText.h"
#include "fontIds.h"

static const char CHARSET[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!@#$%&*";
static constexpr size_t CHARSET_LEN = sizeof(CHARSET) - 1;

void PasswordGeneratorActivity::generatePassword() {
  generatedPassword.clear();
  generatedPassword.reserve(passwordLength);
  for (int i = 0; i < passwordLength; i++) {
    generatedPassword += CHARSET[esp_random() % CHARSET_LEN];
  }
}

void PasswordGeneratorActivity::onEnter() {
  Activity::onEnter();
  state = GENERATING;
  generatePassword();
  requestUpdate();
}

void PasswordGeneratorActivity::loop() {
  if (state == SAVED) {
    int tx_, ty_;
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(tx_, ty_)) {
      finish();
    }
    return;
  }

  if (state == GENERATING) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
      if (passwordLength < 32) {
        passwordLength++;
        generatePassword();
        requestUpdate();
      }
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
      if (passwordLength > 8) {
        passwordLength--;
        generatePassword();
        requestUpdate();
      }
    }

    if (mappedInput.wasReleased(MappedInputManager::Button::PageForward)) {
      generatePassword();
      requestUpdate();
    }

    int tx_, ty_;
    if (mappedInput.wasScreenTapped(tx_, ty_) && !mappedInput.wasHeaderBackTapped()) {
      generatePassword();
      requestUpdate();
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      state = ENTER_SITE;
      startActivityForResult(
          std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, std::string(tr(STR_SITE)), "", 64),
          [this](const ActivityResult& result) {
            if (result.isCancelled) {
              state = GENERATING;
              requestUpdate();
              return;
            }
            site = std::get<KeyboardResult>(result.data).text;
            state = ENTER_USERNAME;
            startActivityForResult(
                std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, std::string(tr(STR_USERNAME)), "", 64),
                [this](const ActivityResult& result2) {
                  if (result2.isCancelled) {
                    state = GENERATING;
                    requestUpdate();
                    return;
                  }
                  username = std::get<KeyboardResult>(result2.data).text;
                  PASSWORD_STORE.addEntry(site, username, generatedPassword);
                  state = SAVED;
                  requestUpdate();
                });
          });
    }

    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      finish();
    }
  }
}

void PasswordGeneratorActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();

  renderer.clearScreen();

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_GENERATE_PASSWORD));

  if (state == SAVED) {
    renderer.drawCenteredText(UI_10_FONT_ID, pageHeight / 2, tr(STR_SAVED), true, EpdFontFamily::BOLD);
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHintsAlways(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer();
    return;
  }

  const int leftPad = metrics.contentSidePadding;
  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing + 40;
  (void)leftPad;

  std::string lengthStr = std::string(tr(STR_PASSWORD_LENGTH)) + ": " + std::to_string(passwordLength);
  renderer.drawCenteredText(UI_10_FONT_ID, y, lengthStr.c_str());
  y += 50;

  if (generatedPassword.length() <= 20) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, generatedPassword.c_str(), true, EpdFontFamily::BOLD);
  } else {
    std::string line1 = generatedPassword.substr(0, generatedPassword.length() / 2);
    std::string line2 = generatedPassword.substr(generatedPassword.length() / 2);
    renderer.drawCenteredText(UI_10_FONT_ID, y, line1.c_str(), true, EpdFontFamily::BOLD);
    y += 30;
    renderer.drawCenteredText(UI_10_FONT_ID, y, line2.c_str(), true, EpdFontFamily::BOLD);
  }

  y += 60;
  renderer.drawCenteredText(SMALL_FONT_ID, y, uiText("Tap: new password"));

  const auto labels = mappedInput.mapLabels(tr(STR_CANCEL), tr(STR_CONFIRM), "-", "+");
  mappedInput.capsulesActAs(MappedInputManager::Button::Back, MappedInputManager::Button::Confirm,
                            MappedInputManager::Button::Down, MappedInputManager::Button::Up);
  GUI.drawButtonHintsAlways(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}
