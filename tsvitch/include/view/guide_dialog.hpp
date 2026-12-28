#pragma once

#include <borealis/core/bind.hpp>
#include <borealis/core/box.hpp>
#include <functional>
#include <string>
#include <vector>

#include "core/epg_parser.hpp"

namespace brls {
class Label;
class ScrollingFrame;
}  // namespace brls
class TextBox;

// What is on air on a channel and what follows, shown over the video. It says that there is no
// information until the programmes are set.
class GuideDialog : public brls::Box {
public:
    explicit GuideDialog(const std::string& channel);
    ~GuideDialog() override;

    void setProgrammes(const std::vector<tsvitch::Programme>& programmes);

    // Called once, as soon as the dialog starts to close: it must not be used any more
    void setOnClose(std::function<void()> callback) { onClose = std::move(callback); }

    bool isTranslucent() override { return true; }

private:
    void close();
    void notifyClosed();

    std::function<void()> onClose;

    BRLS_BIND(brls::Box, outside, "guide/outside");
    BRLS_BIND(brls::Box, panel, "guide/panel");
    BRLS_BIND(brls::Label, title, "guide/title");
    BRLS_BIND(brls::Label, empty, "guide/empty");
    BRLS_BIND(brls::ScrollingFrame, frame, "guide/frame");
    BRLS_BIND(brls::Box, rows, "guide/rows");
    BRLS_BIND(TextBox, description, "guide/description");
};
