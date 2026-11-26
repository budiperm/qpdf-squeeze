// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_CONTEXT_MENU_INSTALLER_HH
#define QPDF_SQUEEZE_CONTEXT_MENU_INSTALLER_HH

#include <QString>

namespace qpdf_squeeze
{

// Installs/uninstalls user-scoped right-click file manager context menus
// with a cascading submenu (Lossless, 75%, 50%, 25%, Custom) supporting
// both single-file and multi-file selections without requiring admin/sudo.
class ContextMenuInstaller
{
  public:
    static bool isSupported();
    static bool isInstalled();
    static bool install(QString* message = nullptr);
    static bool uninstall(QString* message = nullptr);
    static QString platformHelpText();
};

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_CONTEXT_MENU_INSTALLER_HH
