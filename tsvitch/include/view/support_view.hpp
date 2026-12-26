#pragma once

#include <borealis/core/box.hpp>

// Invitation to donate, with the links as QR codes because most users have no browser on their device
class SupportView : public brls::Box {
public:
    SupportView();

    static brls::View* create();

    // Opened by the user
    static void openDialog();

    // To be called once per launch: opens the dialog after some use of the app, then at most once a
    // month, and never again if the user asks so
    static void remind();
};
