#pragma once

#include <functional>

// How the Preferences dialog reads and changes the updater's "check for
// updates automatically" setting (UpdateSettings). Empty when the running
// package is not a release package with updates (portable ZIP, native builds): the
// dialog then shows no such option, since those packages never check on
// their own.
struct AutomaticUpdateChecksAccess final {
    std::function<bool()> enabled;
    std::function<void(bool)> setEnabled;

    [[nodiscard]] bool available() const { return enabled && setEnabled; }
};
