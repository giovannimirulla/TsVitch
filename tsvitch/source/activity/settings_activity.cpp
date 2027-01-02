#include <pystring.h>
#include <borealis/core/i18n.hpp>
#include <borealis/core/thread.hpp>
#include <borealis/core/application.hpp>
#include <borealis/core/cache_helper.hpp>
#include <borealis/views/applet_frame.hpp>
#include <borealis/views/dialog.hpp>
#include <borealis/views/cells/cell_bool.hpp>
#include <borealis/views/cells/cell_input.hpp>
#include <borealis/views/cells/cell_radio.hpp>
#include <borealis/views/scrolling_frame.hpp>
#include <borealis/core/box.hpp>
#include <algorithm>

#include "analytics.h"
#include "api/playlist_client.hpp"
#include "activity/settings_activity.hpp"
#include "fragment/setting_network.hpp"
#include "fragment/test_rumble.hpp"
#include "utils/config_helper.hpp"
#include "core/HistoryManager.hpp"
#include "utils/vibration_helper.hpp"
#include "utils/dialog_helper.hpp"
#include "utils/activity_helper.hpp"
#include "api/tmdb.hpp"
#include "view/text_box.hpp"
#include "view/selector_cell.hpp"
#include "view/mpv_core.hpp"

#if defined(__APPLE__) || defined(__linux__) || defined(_WIN32)
#include "borealis/platforms/desktop/desktop_platform.hpp"
#endif

#ifdef __linux__
#include "borealis/platforms/desktop/steam_deck.hpp"
#endif

using namespace brls::literals;

// Links to playlists often carry long tokens, but the keyboard of the Switch is limited to 255 bytes
#ifdef __SWITCH__
static constexpr int MAX_URL_LENGTH = 255;
#else
static constexpr int MAX_URL_LENGTH = 1024;
#endif

const std::map<std::string, std::map<std::string, std::string>> OPENSOURCE = {
    {"FFmpeg",
     {{"Official site", "https://www.ffmpeg.org"},
      {"Notes", "Copyright (c) FFmpeg developers and contributors.\nLicensed under LGPLv2.1 or later"}}},
    {"mpv",
     {{"Official site", "https://mpv.io"},
      {"Notes", "Copyright (c) mpv developers and contributors.\nLicensed under GPL-2.0 or LGPLv2.1"}}},
    {"borealis",
     {{"Official site", "https://github.com/xfangfang/borealis"},
      {"Notes",
       "Copyright (c) 2019-2022, natinusala and contributors.\nCopyright (c) xfangfang.\nLicensed under Apache-2.0 "
       "license"}}},
    {"OpenCC",
     {{"Official site", "https://github.com/xfangfang/OpenCC"},
      {"Notes", "Copyright (c) Carbo Kuo and contributors.\nLicensed under Apache-2.0 license"}}},
    {"pystring",
     {{"Official site", "https://github.com/imageworks/pystring"},
      {"Notes", "Copyright (c) imageworks and contributors.\nLicensed under BCD-3-Clause license"}}},
    {"QR-Code-generator",
     {{"Official site", "https://www.nayuki.io/page/qr-code-generator-library"},
      {"GitHub", "https://github.com/nayuki/QR-Code-generator"},
      {"Notes", "Copyright © 2020 Project Nayuki.\nLicensed under MIT license"}}},
    {"lunasvg",
     {{"Official site", "https://github.com/sammycage/lunasvg"},
      {"Notes", "Copyright (c) 2020 Nwutobo Samuel Ugochukwu.\nLicensed under MIT license"}}},
    {"cpr",
     {{"Official site", "https://docs.libcpr.org"},
      {"GitHub", "https://github.com/libcpr/cpr"},
      {"Notes",
       "Copyright (c) 2017-2021 Huu Nguyen.\nCopyright (c) 2022 libcpr and many other contributors.\nLicensed under "
       "MIT license"}}},
#ifdef USE_WEBP
    {"libwebp",
     {{"Official site", "https://chromium.googlesource.com/webm/libwebp"},
      {"Notes",
       "Copyright (c) Google Inc. All Rights Reserved.\nLicensed under BSD 3-Clause \"New\" or \"Revised\" License"}}},
#endif
#ifdef __SWITCH__
    {"nx",
     {{"Official site", "https://github.com/switchbrew/libnx"},
      {"Notes", "Copyright 2017-2018 libnx Authors.\nPublic domain"}}},
    {"devkitPro",
     {{"Official site", "https://devkitpro.org"}, {"Notes", "Copyright devkitPro Authors.\nPublic domain"}}},
#endif
#ifdef __PSV__
    {"vitasdk",
     {{"Official site", "https://github.com/vitasdk"}, {"Notes", "Copyright vitasdk Authors.\nPublic domain"}}},
#endif
#ifdef PS4
    {"pacbrew",
     {{"Official site", "https://github.com/PacBrew/pacbrew-packages"},
      {"Notes", "Copyright PacBrew Authors.\nPublic domain"}}},
    {"OpenOrbis-PS4-Toolchain",
     {{"Official site", "https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain"},
      {"Notes", "Copyright OpenOrbis Authors.\nLicensed under GPL-3.0"}}},
#endif
};

SettingsActivity::SettingsActivity(std::function<void()> onClose) : onCloseCallback(onClose) {
    brls::Logger::debug("SettingsActivity: create");
    GA("open_setting")
}

void SettingsActivity::onContentAvailable() {
    brls::Logger::debug("SettingsActivity: onContentAvailable");

#ifdef __SWITCH__
    btnTutorialOpenApp->registerClickAction([](...) -> bool {
        Intent::openHint();
        return true;
    });
#else
    btnTutorialOpenApp->setVisibility(brls::Visibility::GONE);
#endif

#ifdef __SWITCH__
    btnTutorialError->registerClickAction([](...) -> bool {
        auto dialog =
            new brls::Dialog((brls::Box*)brls::View::createFromXMLResource("fragment/settings_tutorial_error.xml"));
        dialog->addButton("hints/ok"_i18n, []() {});
        dialog->open();
        return true;
    });
#else
    btnTutorialError->setVisibility(brls::Visibility::GONE);
#endif

#if defined(__SWITCH__) || defined(__PSV__) || defined(PS4)
    btnOpenConfig->title->setText("tsvitch/setting/tools/others/config_dir"_i18n);
#endif
#if defined(__linux__) && !defined(__ANDROID__)
    if (brls::isSteamDeck()) {
        btnOpenConfig->title->setText("tsvitch/setting/tools/others/config_dir"_i18n);
    }
#endif
    btnOpenConfig->registerClickAction([](...) -> bool {
        auto configPath = ProgramConfig::instance().getConfigDir();
        brls::Application::notify("tsvitch/setting/tools/others/config_dir"_i18n + ": " + configPath);
#if !defined(__SWITCH__) && !defined(__PSV__) && !defined(PS4)
#if defined(__linux__) && !defined(__ANDROID__)
        if (!brls::isSteamDeck())
#endif
        {
            auto* platform = brls::Application::getPlatform();
            if (platform) platform->openBrowser(configPath);
        }
#endif
        return true;
    });

    // Experimental Kodi addon host: only wired when built with TSVITCH_KODI_ADDONS.
    if (auto* kodiCell = this->getView("tools/kodi_addons")) {
#ifdef TSVITCH_KODI_ADDONS
        kodiCell->registerClickAction([](brls::View*) {
            Intent::openKodiAddonsScreen();
            return true;
        });
#else
        kodiCell->setVisibility(brls::Visibility::GONE);
#endif
    }

    btnTutorialFont->registerClickAction([](...) -> bool {
        auto dialog =
            new brls::Dialog((brls::Box*)brls::View::createFromXMLResource("fragment/settings_tutorial_font.xml"));
        dialog->addButton("hints/ok"_i18n, []() {});
        dialog->open();
        return true;
    });

    btnNetworkChecker->registerClickAction([](...) -> bool {
        auto dialog = new brls::Dialog((brls::Box*)new SettingNetwork());
        dialog->addButton("hints/ok"_i18n, []() {});
        dialog->open();
        return true;
    });

    btnProxyTest->registerClickAction([](...) -> bool {
        if (ProgramConfig::instance().getProxyUrl().empty()) {
            brls::Application::notify("tsvitch/setting/tools/test/proxy_none"_i18n);
            return true;
        }
        brls::Application::notify("tsvitch/setting/tools/test/proxy_testing"_i18n);
        tsvitch::testProxy([](bool ok, const std::string& message) {
            brls::Application::notify(ok ? "tsvitch/setting/tools/test/proxy_success"_i18n
                                         : "tsvitch/setting/tools/test/proxy_error"_i18n + ": " + message);
        });
        return true;
    });

#ifdef __SWITCH__
    btnVibrationTest->registerClickAction([](...) -> bool {
        auto dialog = new brls::Dialog((brls::Box*)new TestRumble());
        dialog->addButton("hints/ok"_i18n, []() {});
        dialog->open();
        return true;
    });
#else
    btnVibrationTest->setVisibility(brls::Visibility::GONE);
#endif

    std::string version = APPVersion::instance().git_tag.empty() ? "v" + APPVersion::instance().getVersionStr()
                                                                 : APPVersion::instance().git_tag;
    btnReleaseChecker->title->setText("tsvitch/setting/tools/others/release"_i18n + " (" + "hints/current"_i18n + ": " +
                                      version + ")");
    btnReleaseChecker->registerClickAction([](...) -> bool {
        brls::Application::notify("tsvitch/setting/tools/others/checking_update"_i18n);
        APPVersion::instance().checkUpdate(0, true);
        return true;
    });

    // "View what's new": reopens the latest release changelog at any time
    btnViewChangelog->registerClickAction([](...) -> bool {
        APPVersion::instance().showChangelog();
        return true;
    });

    labelAboutVersion->setText(version
#if defined(BOREALIS_USE_DEKO3D)
                               + " (deko3d)"
#elif defined(BOREALIS_USE_OPENGL)
#if defined(USE_GL2)
                               + " (OpenGL2)"
#elif defined(USE_GLES2)
                               + " (OpenGL ES2)"
#elif defined(USE_GLES3)
                               + " (OpenGL ES3)"
#else
                               + " (OpenGL)"
#endif
#elif defined(BOREALIS_USE_D3D11)
                               + " (D3D11)"
#endif
    );

    for (const auto& [name, data] : OPENSOURCE) {
        auto* header = new brls::Header();
        header->setTitle(name);
        header->setMarginBottom(20);
        this->boxOpensource->addView(header);

        for (const auto& [key, value] : data) {
            auto* label = new brls::Label();
            std::string text = key + ": " + value;
            label->setText(text);
            label->setMarginLeft(20);
            label->setMarginBottom(20);
            this->boxOpensource->addView(label);
        }
    }

#ifdef IOS
    btnQuit->setVisibility(brls::Visibility::GONE);
#else
    btnQuit->registerClickAction([](...) -> bool {
        auto dialog = new brls::Dialog("hints/exit_hint"_i18n);
        dialog->addButton("hints/cancel"_i18n, []() {});
        dialog->addButton("hints/ok"_i18n, []() { brls::Application::quit(); });
        dialog->open();
        return true;
    });
#endif

    auto& conf = ProgramConfig::instance();

    cellShowBar->init("tsvitch/setting/app/others/show_bottom"_i18n, !conf.getBoolOption(SettingItem::HIDE_BOTTOM_BAR),
                      [](bool value) {
                          value = !value;
                          ProgramConfig::instance().setSettingItem(SettingItem::HIDE_BOTTOM_BAR, value);

                          brls::AppletFrame::HIDE_BOTTOM_BAR = value;

                          auto stack = brls::Application::getActivitiesStack();
                          for (auto& activity : stack) {
                              auto* frame = dynamic_cast<brls::AppletFrame*>(activity->getContentView());
                              if (!frame) continue;
                              frame->setFooterVisibility(value ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
                          }
                      });

    cellShowFPS->init("tsvitch/setting/app/others/show_fps"_i18n, !conf.getBoolOption(SettingItem::HIDE_FPS),
                      [](bool value) {
                          ProgramConfig::instance().setSettingItem(SettingItem::HIDE_FPS, !value);
                          brls::Application::setFPSStatus(value);
                      });

    auto fpsOption = conf.getOptionData(SettingItem::LIMITED_FPS);
    selectorFPS->init("tsvitch/setting/app/others/limited_fps"_i18n,
                      {"tsvitch/setting/app/others/limited_fps_vsync"_i18n, "30", "60", "90", "120"},
                      (size_t)conf.getIntOptionIndex(SettingItem::LIMITED_FPS), [fpsOption](int data) {
                          int fps = fpsOption.rawOptionList[data];
                          brls::Application::setLimitedFPS(fps);
                          ProgramConfig::instance().setSettingItem(SettingItem::LIMITED_FPS, fps);
                          return true;
                      });

#ifdef __SWITCH__
    cellVibration->init("tsvitch/setting/app/others/vibration"_i18n, conf.getBoolOption(SettingItem::GAMEPAD_VIBRATION),
                        [](bool value) {
                            ProgramConfig::instance().setSettingItem(SettingItem::GAMEPAD_VIBRATION, value);
                            VibrationHelper::GAMEPAD_VIBRATION = value;
                        });
#else
    cellVibration->setVisibility(brls::Visibility::GONE);
#endif

#ifdef ALLOW_FULLSCREEN
    cellFullscreen->init("tsvitch/setting/app/others/fullscreen"_i18n, conf.getBoolOption(SettingItem::FULLSCREEN),
                         [](bool value) {
                             ProgramConfig::instance().setSettingItem(SettingItem::FULLSCREEN, value);
                             VideoContext::FULLSCREEN = value;
                             brls::Application::getPlatform()->getVideoContext()->fullScreen(value);
                         });

    auto setOnTopCell = [this](bool enabled) {
        if (enabled) {
            cellOnTopMode->setDetailTextColor(brls::Application::getTheme()["brls/list/listItem_value_color"]);
        } else {
            cellOnTopMode->setDetailTextColor(brls::Application::getTheme()["brls/text_disabled"]);
        }
    };
    setOnTopCell(conf.getIntOptionIndex(SettingItem::ON_TOP_MODE) != 0);
    int onTopModeIndex = conf.getIntOption(SettingItem::ON_TOP_MODE);
    cellOnTopMode->setText("tsvitch/setting/app/others/always_on_top"_i18n);
    std::vector<std::string> onTopOptionList = {"hints/off"_i18n, "hints/on"_i18n,
                                                "tsvitch/player/setting/aspect/auto"_i18n};
    cellOnTopMode->setDetailText(onTopOptionList[onTopModeIndex]);
    cellOnTopMode->registerClickAction([this, onTopOptionList, setOnTopCell](brls::View* view) {
        BaseDropdown::text(
            "tsvitch/setting/app/others/always_on_top"_i18n, onTopOptionList,
            [this, onTopOptionList, setOnTopCell](int data) {
                cellOnTopMode->setDetailText(onTopOptionList[data]);
                ProgramConfig::instance().setSettingItem(SettingItem::ON_TOP_MODE, data);
                ProgramConfig::instance().checkOnTop();
                setOnTopCell(data != 0);
            },
            ProgramConfig::instance().getIntOption(SettingItem::ON_TOP_MODE),
            "tsvitch/setting/app/others/always_on_top_hint"_i18n);
        return true;
    });

#else
    cellFullscreen->setVisibility(brls::Visibility::GONE);
    cellOnTopMode->setVisibility(brls::Visibility::GONE);
#endif

    static int themeData = conf.getStringOptionIndex(SettingItem::APP_THEME);
    selectorTheme->init("tsvitch/setting/app/others/theme/header"_i18n,
                        {"tsvitch/setting/app/others/theme/1"_i18n, "tsvitch/setting/app/others/theme/2"_i18n,
                         "tsvitch/setting/app/others/theme/3"_i18n},
                        themeData, [](int data) {
                            if (themeData == data) return false;
                            themeData       = data;
                            auto optionData = ProgramConfig::instance().getOptionData(SettingItem::APP_THEME);
                            ProgramConfig::instance().setSettingItem(SettingItem::APP_THEME,
                                                                     optionData.optionList[data]);
                            DialogHelper::quitApp();
                            return true;
                        });

    std::string customThemeID = conf.getSettingItem(SettingItem::APP_RESOURCES, std::string{""});
    conf.loadCustomThemes();
    auto customThemeList = conf.getCustomThemes();
    if (customThemeList.empty()) {
        selectorCustomTheme->setVisibility(brls::Visibility::GONE);
    } else {
        std::vector<std::string> customThemeNameList = {"hints/off"_i18n};
        int customThemeIndex                         = 0;
        for (size_t index = 0; index < customThemeList.size(); index++) {
            customThemeNameList.emplace_back(customThemeList[index].name);
            if (customThemeID == customThemeList[index].id) {
                customThemeIndex = index + 1;
            }
        }
        selectorCustomTheme->init("tsvitch/setting/app/others/custom_theme/header"_i18n, customThemeNameList,
                                  customThemeIndex, [customThemeIndex, customThemeList](int data) {
                                      if (customThemeIndex == data) return false;
                                      if (data <= 0) {
                                          ProgramConfig::instance().setSettingItem(SettingItem::APP_RESOURCES, "");
                                      } else {
                                          ProgramConfig::instance().setSettingItem(SettingItem::APP_RESOURCES,
                                                                                   customThemeList[data - 1].id);
                                      }

                                      DialogHelper::quitApp();
                                      return true;
                                  });
    }

    static int UIScaleIndex = conf.getStringOptionIndex(SettingItem::APP_UI_SCALE);
    selectorUIScale->init("tsvitch/setting/app/others/scale/header"_i18n,
                          {
                              "tsvitch/setting/app/others/scale/544p"_i18n,
                              "tsvitch/setting/app/others/scale/720p"_i18n,
                              "tsvitch/setting/app/others/scale/900p"_i18n,
                              "tsvitch/setting/app/others/scale/1080p"_i18n,
                          },
                          UIScaleIndex, [](int data) {
                              if (UIScaleIndex == data) return false;
                              UIScaleIndex    = data;
                              auto optionData = ProgramConfig::instance().getOptionData(SettingItem::APP_UI_SCALE);
                              ProgramConfig::instance().setSettingItem(SettingItem::APP_UI_SCALE,
                                                                       optionData.optionList[data]);
                              DialogHelper::quitApp();
                              return true;
                          });

#if !defined(__SWITCH__) && !defined(__PSV__) && !defined(PS4)
    static int keyIndex = conf.getStringOptionIndex(SettingItem::KEYMAP);
    selectorKeymap->init("tsvitch/setting/app/others/keymap/header"_i18n,
                         {
                             "tsvitch/setting/app/others/keymap/xbox"_i18n,
                             "tsvitch/setting/app/others/keymap/ps"_i18n,
                             "tsvitch/setting/app/others/keymap/keyboard"_i18n,
                         },
                         keyIndex, [](int data) {
                             if (keyIndex == data) return false;
                             keyIndex        = data;
                             auto optionData = ProgramConfig::instance().getOptionData(SettingItem::KEYMAP);
                             ProgramConfig::instance().setSettingItem(SettingItem::KEYMAP, optionData.optionList[data]);
                             DialogHelper::quitApp();
                             return true;
                         });
#else
    selectorKeymap->setVisibility(brls::Visibility::GONE);
#endif

    btnKeymapSwap->init("tsvitch/setting/app/others/keymap/swap"_i18n, conf.getBoolOption(SettingItem::APP_SWAP_ABXY),
                        [](bool data) {
                            ProgramConfig::instance().setSettingItem(SettingItem::APP_SWAP_ABXY, data);
                            DialogHelper::quitApp();
                        });

    btnTracking->init("tsvitch/setting/app/others/tracking"_i18n, conf.isTrackingEnabled(), [](bool value) {
        ProgramConfig::instance().setSettingItem(SettingItem::TRACKING_ENABLED, value);
    });

    static int langIndex = conf.getStringOptionIndex(SettingItem::APP_LANG);
    selectorLang->init(
        "tsvitch/setting/app/others/language/header"_i18n,
        {
            // In the order of the options of APP_LANG
            "tsvitch/setting/app/others/language/auto"_i18n, "English", "Italiano", "Afrikaans", "Català", "Čeština",
            "Dansk", "Deutsch", "Ελληνικά", "Español", "Suomi", "Français", "Magyar", "Nederlands", "Norsk", "Polski",
            "Português (Brasil)", "Português (Portugal)", "Română", "Русский", "Српски", "Svenska", "Türkçe",
            "Українська", "Tiếng Việt", "日本語", "한국어", "简体中文", "繁體中文"},
        langIndex, [](int data) {
            if (langIndex == data) return false;
            langIndex       = data;
            auto optionData = ProgramConfig::instance().getOptionData(SettingItem::APP_LANG);
            ProgramConfig::instance().setSettingItem(SettingItem::APP_LANG, optionData.optionList[data]);
            DialogHelper::quitApp();
            return true;
        });

#if defined(IOS) || defined(DISABLE_OPENCC)
    btnOpencc->setVisibility(brls::Visibility::GONE);
#else
    if (brls::Application::getLocale() == brls::LOCALE_ZH_HANT ||
        brls::Application::getLocale() == brls::LOCALE_ZH_TW) {
        btnOpencc->init("tsvitch/setting/app/others/opencc"_i18n, conf.getBoolOption(SettingItem::OPENCC_ON),
                        [](bool value) {
                            ProgramConfig::instance().setSettingItem(SettingItem::OPENCC_ON, value);
                            DialogHelper::quitApp();
                        });
    } else {
        btnOpencc->setVisibility(brls::Visibility::GONE);
    }
#endif

#if defined(__PSV__) || defined(PS4)
    selectorTexture->setVisibility(brls::Visibility::GONE);
#else
    selectorTexture->init("tsvitch/setting/app/image/texture"_i18n,
                          {"100", "200 (" + "hints/preset"_i18n + ")", "300", "400", "500"},
                          conf.getSettingItem(SettingItem::TEXTURE_CACHE_NUM, 200) / 100 - 1, [](int data) {
                              int num = 100 * data + 100;
                              ProgramConfig::instance().setSettingItem(SettingItem::TEXTURE_CACHE_NUM, num);
                              brls::TextureCache::instance().cache.setCapacity(num);
                          });
#endif

    auto threadOption = conf.getOptionData(SettingItem::IMAGE_REQUEST_THREADS);
    selectorThreads->init("tsvitch/setting/app/image/threads"_i18n, threadOption.optionList,
                          conf.getIntOptionIndex(SettingItem::IMAGE_REQUEST_THREADS), [threadOption](int data) {
                              ProgramConfig::instance().setSettingItem(SettingItem::IMAGE_REQUEST_THREADS,
                                                                       threadOption.rawOptionList[data]);
                              ImageHelper::setRequestThreads(threadOption.rawOptionList[data]);
                          });

    selectorInmemory->init("tsvitch/setting/app/playback/in_memory_cache"_i18n,
#ifdef __PSV__
                           {"0MB (" + "hints/off"_i18n + ")", "1MB", "5MB", "10MB"},
#else
        {"0MB (" + "hints/off"_i18n + ")", "10MB", "20MB", "50MB", "100MB"},
#endif
                           conf.getIntOptionIndex(SettingItem::PLAYER_INMEMORY_CACHE), [](int data) {
                               auto inmemoryOption =
                                   ProgramConfig::instance().getOptionData(SettingItem::PLAYER_INMEMORY_CACHE);
                               ProgramConfig::instance().setSettingItem(SettingItem::PLAYER_INMEMORY_CACHE,
                                                                        inmemoryOption.rawOptionList[data]);
                               if (MPVCore::INMEMORY_CACHE == inmemoryOption.rawOptionList[data]) return;
                               MPVCore::INMEMORY_CACHE = inmemoryOption.rawOptionList[data];
                               MPVCore::instance().restart();
                           });

    auto iptvModeOption = conf.getOptionData(SettingItem::IPTV_MODE);
    selectorIPTVMode->init("tsvitch/setting/iptv/mode"_i18n,
                           {"tsvitch/setting/iptv/mode_m3u8"_i18n, "tsvitch/setting/iptv/mode_xtream"_i18n},
                           conf.getIntOptionIndex(SettingItem::IPTV_MODE), [this, iptvModeOption](int data) {
                               ProgramConfig::instance().setSettingItem(SettingItem::IPTV_MODE,
                                                                        iptvModeOption.rawOptionList[data]);
                               this->updateIPTVSectionVisibility();
                               OnIPTVModeChanged.fire();
                           });

    btnM3U8Input->init(
        "tsvitch/setting/iptv/m3u8_url"_i18n, conf.getSettingItem(SettingItem::M3U8_URL_ITEM, std::string{""}),
        [](const std::string& data) {
            ProgramConfig::instance().setM3U8Url(pystring::strip(data));
            OnM3U8UrlChanged.fire();
        },
        "tsvitch/setting/iptv/m3u8_hint"_i18n, "http://example.com/playlist.m3u8", MAX_URL_LENGTH);
    // Long addresses would push the title out of the cell
    btnM3U8Input->detail->setMaxWidth(300);
    btnM3U8Input->detail->setSingleLine(true);

    auto m3u8TimeoutOption = conf.getOptionData(SettingItem::M3U8_TIMEOUT);
    selectorM3U8Timeout->init("tsvitch/setting/iptv/timeout"_i18n, m3u8TimeoutOption.optionList,
                              conf.getIntOptionIndex(SettingItem::M3U8_TIMEOUT), [m3u8TimeoutOption](int data) {
                                  ProgramConfig::instance().setSettingItem(SettingItem::M3U8_TIMEOUT,
                                                                           m3u8TimeoutOption.rawOptionList[data]);
                              });

    auto proxyUrl = conf.getSettingItem(SettingItem::PROXY_URL_ITEM, std::string{""});
    btnProxyInput->init(
        "tsvitch/setting/tools/proxy/input"_i18n, proxyUrl,
        [](const std::string& data) {
            std::string proxyUrl = pystring::strip(data);
            ProgramConfig::instance().setProxyUrl(proxyUrl);
        },
        "tsvitch/setting/tools/proxy/hint"_i18n, "tsvitch/setting/tools/proxy/hint"_i18n, 255);

#if defined(PS4) || defined(__PSV__)
    btnHWDEC->setVisibility(brls::Visibility::GONE);
#else
    btnHWDEC->init("tsvitch/setting/app/playback/hwdec"_i18n, conf.getBoolOption(SettingItem::PLAYER_HWDEC),
                   [](bool value) {
                       ProgramConfig::instance().setSettingItem(SettingItem::PLAYER_HWDEC, value);
                       if (MPVCore::HARDWARE_DEC == value) return;
                       MPVCore::HARDWARE_DEC = value;
                       MPVCore::instance().restart();
                   });
#endif
    btnQuality->init("tsvitch/setting/app/playback/low_quality"_i18n,
                     conf.getBoolOption(SettingItem::PLAYER_LOW_QUALITY), [](bool value) {
                         ProgramConfig::instance().setSettingItem(SettingItem::PLAYER_LOW_QUALITY, value);
                         if (MPVCore::LOW_QUALITY == value) return;
                         MPVCore::LOW_QUALITY = value;
                         MPVCore::instance().restart();
                     });
    btnXtreamServer->init(
        "tsvitch/setting/iptv/server"_i18n, conf.getXtreamServerUrl(),
        [this](const std::string& data) {
            ProgramConfig::instance().setXtreamServerUrl(pystring::strip(data));
            this->xtreamParamsChanged = true;
        },
        "tsvitch/setting/iptv/server_hint"_i18n, "http://example.com:8080", MAX_URL_LENGTH);
    btnXtreamServer->detail->setMaxWidth(300);
    btnXtreamServer->detail->setSingleLine(true);

    btnXtreamUsername->init(
        "tsvitch/setting/iptv/username"_i18n, conf.getXtreamUsername(),
        [this](const std::string& data) {
            ProgramConfig::instance().setXtreamUsername(pystring::strip(data));
            this->xtreamParamsChanged = true;
        },
        "tsvitch/setting/iptv/username_hint"_i18n, "", 255);

    btnXtreamPassword->init(
        "tsvitch/setting/iptv/password"_i18n, conf.getXtreamPassword(),
        [this](const std::string& data) {
            ProgramConfig::instance().setXtreamPassword(pystring::strip(data));
            this->xtreamParamsChanged = true;
            // After the cell has updated itself
            brls::sync([this]() { this->hidePassword(); });
        },
        "tsvitch/setting/iptv/password_hint"_i18n, "", 255);
    hidePassword();

    btnTestIptv->registerClickAction([this](brls::View* view) -> bool {
        this->testIptvConnection();
        return true;
    });

    this->setupParentalControls();

    this->updateIPTVSectionVisibility();

    this->setupDiscover();
}

void SettingsActivity::setupDiscover() {
    bool enabled = ProgramConfig::instance().getSettingItem(SettingItem::TMDB_ENABLED, 1) != 0;

    auto updateStatus = [this]() {
        auto& tmdb = tsvitch::TmdbService::instance();
        std::string value;
        if (!tmdb.hasKey())
            value = "tsvitch/setting/discover/status_nokey"_i18n;
        else if (tmdb.keyRejected())
            value = "tsvitch/setting/discover/status_rejected"_i18n;
        else if (ProgramConfig::instance().getSettingItem(SettingItem::TMDB_ENABLED, 1) == 0)
            value = "tsvitch/setting/discover/status_off"_i18n;
        else {
            size_t done = 0, total = 0;
            tmdb.progress(done, total);
            value = total > 0 ? std::to_string(done) + " / " + std::to_string(total) : "-";
        }
        this->cellTmdbStatus->title->setText("tsvitch/setting/discover/status"_i18n + std::string(": ") + value);
    };

    btnTmdbEnabled->init("tsvitch/setting/discover/tmdb"_i18n, enabled, [updateStatus](bool value) {
        auto& tmdb = tsvitch::TmdbService::instance();
        ProgramConfig::instance().setSettingItem(SettingItem::TMDB_ENABLED, value ? 1 : 0);
        if (value)
            tmdb.refresh();
        else
            tmdb.stopFetching();
        updateStatus();
    });

    updateStatus();

    btnTmdbClear->title->setText("tsvitch/setting/discover/clear"_i18n);
    btnTmdbClear->registerClickAction([updateStatus](brls::View*) -> bool {
        auto* dialog = new brls::Dialog("tsvitch/setting/discover/clear_confirm"_i18n);
        dialog->addButton("hints/cancel"_i18n, []() {});
        dialog->addButton("hints/ok"_i18n, [updateStatus]() {
            tsvitch::TmdbService::instance().clearData();
            updateStatus();
        });
        dialog->open();
        return true;
    });
}

// The screen may be shared: the password is not shown next to its title
void SettingsActivity::hidePassword() {
    if (!ProgramConfig::instance().getXtreamPassword().empty()) btnXtreamPassword->detail->setText("••••••••");
}

void SettingsActivity::updateIPTVSectionVisibility() {
    const bool xtream = tsvitch::isXtreamMode();
    // Borealis can still give the focus to the visible children of a hidden box
    auto show = [](brls::Box* section, bool visible) {
        const auto visibility = visible ? brls::Visibility::VISIBLE : brls::Visibility::GONE;
        section->setVisibility(visibility);
        for (auto* cell : section->getChildren()) cell->setVisibility(visibility);
    };
    show(boxM3U8Section, !xtream);
    show(boxXtreamSection, xtream);
}

void SettingsActivity::testIptvConnection() {
    brls::Application::notify("tsvitch/setting/tools/test/iptv_testing"_i18n);
    tsvitch::testSource([](bool, const std::string& message) {
        auto dialog = new brls::Dialog(message);
        dialog->addButton("hints/ok"_i18n, []() {});
        dialog->open();
    });
}

void SettingsActivity::setupParentalControls() {
    auto& conf = ProgramConfig::instance();

    // Asks for the current PIN and runs onOk only if it matches.
    auto promptCurrentPin = [](std::function<void()> onOk) {
        brls::Application::getImeManager()->openForText(
            [onOk = std::move(onOk)](const std::string& current) {
                if (current != ProgramConfig::instance().getParentalPin()) {
                    brls::Application::notify("tsvitch/parental/wrong_pin"_i18n);
                    return;
                }
                onOk();
            },
            "tsvitch/parental/current_pin"_i18n, "", 8, "", 0);
    };

    // Lock toggle: enabling asks for a NEW PIN; disabling requires the current PIN.
    btnParentalEnabled->init(
        "tsvitch/parental/enabled"_i18n, conf.isParentalEnabled(), [this](bool value) {
            brls::BooleanCell* cell = this->btnParentalEnabled;
            auto* ime               = brls::Application::getImeManager();
            if (value) {
                ime->openForText(
                    [cell](const std::string& newPin) {
                        if (newPin.empty()) {
                            cell->setOn(false, false);  // cancelled
                            return;
                        }
                        ProgramConfig::instance().setParentalPin(newPin);
                        ProgramConfig::instance().setParentalEnabled(true);
                        brls::Application::notify("tsvitch/parental/pin_changed"_i18n);
                    },
                    "tsvitch/parental/new_pin"_i18n, "", 8, "", 0);
            } else {
                ime->openForText(
                    [cell](const std::string& current) {
                        if (current != ProgramConfig::instance().getParentalPin()) {
                            brls::Application::notify("tsvitch/parental/wrong_pin"_i18n);
                            cell->setOn(true, false);
                            return;
                        }
                        ProgramConfig::instance().setParentalEnabled(false);
                    },
                    "tsvitch/parental/current_pin"_i18n, "", 8, "", 0);
            }
        });

    // Change PIN: asks for the current one and then the new one
    btnParentalPin->registerClickAction([promptCurrentPin](brls::View*) -> bool {
        promptCurrentPin([]() {
            brls::Application::getImeManager()->openForText(
                [](const std::string& newPin) {
                    if (newPin.empty()) return;
                    ProgramConfig::instance().setParentalPin(newPin);
                    brls::Application::notify("tsvitch/parental/pin_changed"_i18n);
                },
                "tsvitch/parental/new_pin"_i18n, "", 8, "", 0);
        });
        return true;
    });

    // Opens the category toggle list (locked first), filling the popup.
    auto showCategoryList = [](std::vector<std::string> names) {
        if (names.empty()) {
            brls::Application::notify("tsvitch/parental/no_categories"_i18n);
            return;
        }
        std::stable_sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
            bool la = ProgramConfig::instance().isCategoryLocked(a);
            bool lb = ProgramConfig::instance().isCategoryLocked(b);
            return la != lb ? la : a < b;
        });
        const float popupWidth = 720;
        auto* box              = new brls::Box(brls::Axis::COLUMN);
        box->setWidth(popupWidth);
        box->setAlignItems(brls::AlignItems::STRETCH);
        for (const auto& cat : names) {
            auto* cell = new brls::BooleanCell();
            cell->init(cat, ProgramConfig::instance().isCategoryLocked(cat),
                       [cat](bool v) { ProgramConfig::instance().setCategoryLocked(cat, v); });
            cell->title->setSingleLine(true);
            cell->title->setShrink(1);
            cell->title->setMinWidth(0);
            box->addView(cell);
        }
        auto* scroll = new brls::ScrollingFrame();
        scroll->setWidth(popupWidth);
        scroll->setHeight(440);
        scroll->setContentView(box);
        auto* dialog = new brls::Dialog((brls::Box*)scroll);
        dialog->addButton("hints/ok"_i18n, []() {});
        dialog->open();
    };

    auto openType = [showCategoryList](int type) {
        brls::Application::notify("tsvitch/parental/loading"_i18n);
        tsvitch::fetchCategories(type, showCategoryList,
                                 [](const std::string& message) { brls::Application::notify(message); });
    };

    // Locked categories: require the PIN, pick the type, fetch and open the list.
    btnParentalCategories->registerClickAction([promptCurrentPin, openType, showCategoryList](brls::View*) -> bool {
        promptCurrentPin([openType, showCategoryList]() {
            // The groups of a M3U playlist are known only after loading it
            if (!tsvitch::isXtreamMode()) {
                showCategoryList(ProgramConfig::instance().getKnownCategories());
                return;
            }
            auto* pick = new brls::Dialog("tsvitch/parental/choose_type"_i18n);
            pick->addButton("tsvitch/parental/type_live"_i18n, [openType]() { openType(0); });
            pick->addButton("tsvitch/parental/type_movies"_i18n, [openType]() { openType(1); });
            pick->addButton("tsvitch/parental/type_series"_i18n, [openType]() { openType(2); });
            pick->open();
        });
        return true;
    });

    // Clear history by type (Dialog allows at most 3 buttons -> use a list).
    btnClearHistory->registerClickAction([](brls::View*) -> bool {
        struct Option {
            std::string label;
            int type;  // -1 = everything
        };
        std::vector<Option> options = {
            {"tsvitch/parental/type_live"_i18n, 0},
            {"tsvitch/parental/type_movies"_i18n, 1},
            {"tsvitch/parental/type_series"_i18n, 2},
            {"tsvitch/parental/clear_history_all"_i18n, -1},
        };
        auto* box    = new brls::Box(brls::Axis::COLUMN);
        box->setWidthPercentage(100);
        auto* dialog = new brls::Dialog(box);
        for (const auto& op : options) {
            auto* cell = new brls::RadioCell();
            cell->title->setText(op.label);
            cell->registerClickAction([type = op.type, dialog](brls::View*) -> bool {
                if (type < 0)
                    HistoryManager::get()->clearAll();
                else
                    HistoryManager::get()->clearByType(type);
                brls::Application::notify("tsvitch/parental/history_cleared"_i18n);
                dialog->close();
                return true;
            });
            box->addView(cell);
        }
        dialog->open();
        return true;
    });

    std::vector<std::string> ttlLabels = {
        "tsvitch/xtream/cache/never"_i18n, "tsvitch/xtream/cache/h1"_i18n, "tsvitch/xtream/cache/h6"_i18n,
        "tsvitch/xtream/cache/h12"_i18n, "tsvitch/xtream/cache/h24"_i18n};
    std::vector<int> ttlValues = {0, 60, 360, 720, 1440};
    selectorCacheTtl->init("tsvitch/xtream/cache/ttl"_i18n, ttlLabels,
                           static_cast<int>(conf.getIntOptionIndex(SettingItem::XTREAM_CACHE_TTL)),
                           [ttlValues](int idx) {
                               if (idx >= 0 && idx < static_cast<int>(ttlValues.size()))
                                   ProgramConfig::instance().setXtreamCacheTtlMinutes(ttlValues[idx]);
                           });
}

void SettingsActivity::willDisappear(bool resetState) {
    brls::Logger::debug("SettingsActivity: willDisappear");
    if (xtreamParamsChanged) {
        xtreamParamsChanged = false;
        auto& conf          = ProgramConfig::instance();
        OnXtreamChanged.fire({conf.getXtreamServerUrl(), conf.getXtreamUsername(), conf.getXtreamPassword()});
    }
    if (onCloseCallback) {
        onCloseCallback();
        onCloseCallback = nullptr; // Clear the callback to avoid calling it again
    }
    brls::Activity::willDisappear(resetState);
}

SettingsActivity::~SettingsActivity() {
    brls::Logger::debug("SettingsActivity: destroy");
    // Callback moved to willDisappear to avoid calling it during destruction
}
