#include <borealis.hpp>
#include <cstring>

#ifdef __SWITCH__
#include <switch.h>
#include <sys/socket.h>

extern "C" long sysconf(int name) {
    // libdav1d may query the number of online processors on Switch builds.
    // libnx/newlib does not provide sysconf(), so return the Switch CPU count
    // for that query and a conservative default for any other value.
    (void)name;
    return 4;
}
#endif

#include "tsvitch.h"

#include "utils/config_helper.hpp"
#include "utils/activity_helper.hpp"
#include "view/mpv_core.hpp"

#include "core/DownloadManager.hpp"
#include "utils/download_helper.hpp"

#ifdef IOS
#include <SDL2/SDL_main.h>
#endif

#ifdef __ANDROID__
#include <SDL2/SDL_main.h>
#include <exception>
#endif

int main(int argc, char* argv[]) {
    bool nxlinkLog = false;
    // Install terminate handler to log unhandled C++ exceptions before crash
    std::set_terminate([]() {
        try {
            std::rethrow_exception(std::current_exception());
        } catch (const std::exception& e) {
            brls::Logger::error("UNHANDLED EXCEPTION: {}", e.what());
        } catch (...) {
            brls::Logger::error("UNHANDLED EXCEPTION: unknown");
        }
        std::abort();
    });
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "-d") == 0) {
            brls::Logger::setLogLevel(brls::LogLevel::LOG_DEBUG);
            nxlinkLog = true;
        } else if (std::strcmp(argv[i], "-v") == 0) {
            brls::Logger::setLogLevel(brls::LogLevel::LOG_VERBOSE);
            nxlinkLog = true;
        } else if (std::strcmp(argv[i], "-dv") == 0) {
            brls::Application::enableDebuggingView(true);
        } else if (std::strcmp(argv[i], "-t") == 0) {
            MPVCore::TERMINAL = true;
        } else if (std::strcmp(argv[i], "-o") == 0) {
            const char* path = (i + 1 < argc) ? argv[++i] : APP_NAME ".log";
            if (FILE* logFile = std::fopen(path, "w+")) {
                std::setvbuf(logFile, nullptr, _IONBF, 0);
                brls::Logger::setLogOutput(logFile);
            }
        }
    }

#if __SWITCH__
    // DEBUG BUILD (temporary): force verbose logging to an unbuffered SD file, so a
    // crash can be diagnosed even when launched from the homebrew menu without args.
    // Revert before release.
    brls::Logger::setLogLevel(brls::LogLevel::LOG_VERBOSE);
    if (FILE* dbgLog = std::fopen("sdmc:/switch/tsvitch-rai1.log", "w+")) {
        std::setvbuf(dbgLog, nullptr, _IONBF, 0);
        brls::Logger::setLogOutput(dbgLog);
    }

    if (nxlinkLog && brls::Logger::getLogLevel() >= brls::LogLevel::LOG_DEBUG) {
        socketInitializeDefault();
        nxlinkStdio();
    }
#endif

    ProgramConfig::instance().init();

#ifdef __SWITCH__
    bool canUseLed = false;
    if (R_SUCCEEDED(hidsysInitialize())) {
        canUseLed = true;
    }
#endif

    if (!brls::Application::init()) {
        brls::Logger::error("Unable to init application");
        return EXIT_FAILURE;
    }

    brls::Application::getPlatform()->exitToHomeMode(true);
    brls::Application::createWindow(APP_NAME);
    brls::Logger::info("createWindow done");
    Register::initFonts();

    Register::initCustomView();
    Register::initCustomTheme();
    Register::initCustomStyle();

    brls::Application::getPlatform()->disableScreenDimming(false);

    if (brls::Application::getPlatform()->isApplicationMode()) {
        Intent::openMain();
    } else {
        Intent::openHint();
    }

    CLIENT::check_in();

    tsvitch::initDownloads();

    GA("open_app", {{"version", APPVersion::instance().getVersionStr()},
                    {"language", brls::Application::getLocale()},
                    {"window", fmt::format("{}x{}", brls::Application::windowWidth, brls::Application::windowHeight)}});

    APPVersion::instance().checkUpdate();

    while (brls::Application::mainLoop()) {
    }

    brls::Logger::info("mainLoop done");

    // Before the network is shut down
    DownloadManager::instance().shutdown();

    ProgramConfig::instance().exit(argv);

#ifdef __SWITCH__
    if (canUseLed) hidsysExit();
    if (nxlinkLog && brls::Logger::getLogLevel() >= brls::LogLevel::LOG_DEBUG) {
        socketExit();
    }
#endif

    return EXIT_SUCCESS;
}

#ifdef __WINRT__
#include <borealis/core/main.hpp>
#endif
