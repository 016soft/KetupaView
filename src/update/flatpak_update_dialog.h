#pragma once

// A Flatpak cannot replace itself from inside its sandbox, and the release
// bundle has no repository that `flatpak update` could use. KetupaView finds
// the new version and shows the terminal commands that install it.

#include "update_dialogs.h"
#include "update_release.h"

#include <QString>

class QWidget;

namespace ketupaview::update {

// One chained command, over several lines: download the bundle, install it
// over the current version, delete the download. Built only from the version
// number, never from text of the release feed, because users paste it into a
// shell. systemInstallation: installed for all users (--system).
[[nodiscard]] QString flatpakUpdateCommands(const Version &version, bool systemInstallation);

// Returns OpenDownloadPage, SkipVersion or Later. Copying keeps the dialog open.
[[nodiscard]] OfferChoice askAboutFlatpakUpdate(QWidget *parent, const UpdateOffer &offer,
                                                bool systemInstallation, bool *automaticChecks);

} // namespace ketupaview::update
